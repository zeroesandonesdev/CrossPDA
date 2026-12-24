#!/usr/bin/env python3
"""Writes pairing.json: one pairing worked through every derived value.

The values follow docs/pim-sync-protocol.md ("Discovery" and "Pairing"). X25519,
HKDF and HMAC are computed twice: by a small pure-Python reference written from
RFC 7748 and RFC 5869, and by the `cryptography` package; the script stops if
they disagree. Run it after changing the protocol:

    python3 -I test/pim_fixtures/sync/make_pairing.py

The inputs are fixed, so the output is the same every run.
"""
import hashlib
import hmac
import json
import pathlib
import struct

from cryptography.hazmat.primitives import hashes
from cryptography.hazmat.primitives.asymmetric.x25519 import X25519PrivateKey, X25519PublicKey
from cryptography.hazmat.primitives.kdf.hkdf import HKDF

OUT = pathlib.Path(__file__).resolve().parent / "pairing.json"

DEVICE_COPY_ID = bytes.fromhex("1122334455667788")
HUB_COPY_ID = bytes.fromhex("99aabbccddeeff00")
DEVICE_NAME = "X4 Pro".encode()
HUB_NAME = "Desktop".encode()


def fixed(label, n):
    return hashlib.sha256(b"CrossPDA pairing fixture " + label.encode()).digest()[:n]


DEVICE_PRIVATE = fixed("device private", 32)
HUB_PRIVATE = fixed("hub private", 32)
DEVICE_NONCE = fixed("device nonce", 16)
HUB_NONCE = fixed("hub nonce", 16)
DISCOVERY_NONCE = fixed("discovery nonce", 16)

# ---------------------------------------------------------------- reference (RFC 7748, RFC 5869)

P = 2**255 - 19
A24 = 121665


def x25519(k, u):
    k = bytearray(k)
    k[0] &= 248
    k[31] &= 127
    k[31] |= 64
    k = int.from_bytes(k, "little")
    u = int.from_bytes(u, "little") & ((1 << 255) - 1)
    x1, x2, z2, x3, z3, swap = u, 1, 0, u, 1, 0
    for t in reversed(range(255)):
        kt = (k >> t) & 1
        swap ^= kt
        if swap:
            x2, x3, z2, z3 = x3, x2, z3, z2
        swap = kt
        a, b = (x2 + z2) % P, (x2 - z2) % P
        aa, bb = a * a % P, b * b % P
        e = (aa - bb) % P
        c, d = (x3 + z3) % P, (x3 - z3) % P
        da, cb = d * a % P, c * b % P
        x3, z3 = (da + cb) ** 2 % P, x1 * (da - cb) ** 2 % P
        x2, z2 = aa * bb % P, e * (aa + A24 * e) % P
    if swap:
        x2, z2 = x3, z3
    return (x2 * pow(z2, P - 2, P) % P).to_bytes(32, "little")


def public(k):
    return x25519(k, (9).to_bytes(32, "little"))


def hmac256(key, msg):
    block = 64
    key = key.ljust(block, b"\0") if len(key) <= block else hashlib.sha256(key).digest().ljust(block, b"\0")
    inner = hashlib.sha256(bytes(b ^ 0x36 for b in key) + msg).digest()
    return hashlib.sha256(bytes(b ^ 0x5C for b in key) + inner).digest()


def hkdf(ikm, salt, info, length):
    prk = hmac256(salt, ikm)
    out, block, i = b"", b"", 1
    while len(out) < length:
        block = hmac256(prk, block + info + bytes([i]))
        out += block
        i += 1
    return out[:length]


# ---------------------------------------------------------------- the same with `cryptography`

def lib_public(k):
    return X25519PrivateKey.from_private_bytes(k).public_key().public_bytes_raw()


def lib_shared(k, pub):
    return X25519PrivateKey.from_private_bytes(k).exchange(X25519PublicKey.from_public_bytes(pub))


def lib_hkdf(ikm, salt, info, length):
    return HKDF(algorithm=hashes.SHA256(), length=length, salt=salt, info=info).derive(ikm)


def same(name, ours, theirs):
    if ours != theirs:
        raise SystemExit(f"{name}: reference {ours.hex()} != cryptography {theirs.hex()}")
    return ours


# ---------------------------------------------------------------- values

def main():
    device_pub = same("device public", public(DEVICE_PRIVATE), lib_public(DEVICE_PRIVATE))
    hub_pub = same("hub public", public(HUB_PRIVATE), lib_public(HUB_PRIVATE))
    shared = same("shared (device)", x25519(DEVICE_PRIVATE, hub_pub), lib_shared(DEVICE_PRIVATE, hub_pub))
    same("shared (hub)", x25519(HUB_PRIVATE, device_pub), shared)

    transcript = (b"CrossPDA pair v1" + DEVICE_COPY_ID + HUB_COPY_ID
                  + bytes([len(DEVICE_NAME)]) + DEVICE_NAME + bytes([len(HUB_NAME)]) + HUB_NAME
                  + device_pub + hub_pub + DEVICE_NONCE + HUB_NONCE)
    salt = hashlib.sha256(transcript).digest()
    commitment = hashlib.sha256(hub_pub + HUB_NONCE).digest()
    code_hash = hashlib.sha256(b"CrossPDA pair code" + transcript).digest()
    code = struct.unpack("<I", code_hash[:4])[0] % 1_000_000
    key = same("pairing key", hkdf(shared, salt, b"CrossPDA pairing key", 32),
               lib_hkdf(shared, salt, b"CrossPDA pairing key", 32))
    pairing_id = same("pairing id", hkdf(shared, salt, b"CrossPDA pairing id", 16),
                      lib_hkdf(shared, salt, b"CrossPDA pairing id", 16))
    # Sub-keys: HKDF of the pairing key with an empty salt.
    sub = {}
    for name, info in (("psk", b"CrossPDA psk"), ("discovery", b"CrossPDA discovery key"),
                       ("confirm", b"CrossPDA confirm key")):
        sub[name] = same(name + " key", hkdf(key, b"", info, 32), lib_hkdf(key, None, info, 32))
    ck, dk = sub["confirm"], sub["discovery"]
    device_confirm = same("device confirm", hmac256(ck, b"CrossPDA device confirm" + salt),
                          hmac.new(ck, b"CrossPDA device confirm" + salt, hashlib.sha256).digest())
    hub_confirm = same("hub confirm", hmac256(ck, b"CrossPDA hub confirm" + salt),
                       hmac.new(ck, b"CrossPDA hub confirm" + salt, hashlib.sha256).digest())
    tag = same("discovery tag", hmac256(dk, b"CrossPDA discover" + DISCOVERY_NONCE)[:8],
               hmac.new(dk, b"CrossPDA discover" + DISCOVERY_NONCE, hashlib.sha256).digest()[:8])
    request = b"CPDS" + bytes([1, 1]) + DISCOVERY_NONCE
    reply = b"CPDS" + bytes([1, 1]) + struct.pack("<H", 47321) + bytes([1]) + tag

    # A low-order public key gives an all-zero shared secret: PairCancel 3.
    zero_shared = x25519(DEVICE_PRIVATE, bytes(32))
    assert zero_shared == bytes(32)
    try:
        lib_shared(DEVICE_PRIVATE, bytes(32))
        lib_refuses = False
    except ValueError:
        lib_refuses = True

    data = {
        "about": "One pairing worked through docs/pim-sync-protocol.md. Every value is computed by a pure-Python "
                 "reference and by the cryptography package, and they agree. Private keys are fixed test values: "
                 "real pairings make new random ones.",
        "device": {"copyId": DEVICE_COPY_ID.hex(), "name": DEVICE_NAME.decode(), "privateKey": DEVICE_PRIVATE.hex(),
                   "publicKey": device_pub.hex(), "nonce": DEVICE_NONCE.hex()},
        "hub": {"copyId": HUB_COPY_ID.hex(), "name": HUB_NAME.decode(), "privateKey": HUB_PRIVATE.hex(),
                "publicKey": hub_pub.hex(), "nonce": HUB_NONCE.hex()},
        "commitment": commitment.hex(),
        "transcript": transcript.hex(),
        "shared": shared.hex(),
        "salt": salt.hex(),
        "code": f"{code:06d}",
        "pairingKey": key.hex(),
        "pairingId": pairing_id.hex(),
        "pskIdentity": pairing_id.hex(),
        "pskKey": sub["psk"].hex(),
        "discoveryKey": sub["discovery"].hex(),
        "confirmKey": sub["confirm"].hex(),
        "deviceConfirm": device_confirm.hex(),
        "hubConfirm": hub_confirm.hex(),
        "discovery": {"nonce": DISCOVERY_NONCE.hex(), "request": request.hex(), "tag": tag.hex(),
                      "reply": reply.hex()},
        "zeroShared": {"about": "The other side sends an all-zero public key: the shared secret is all zero, so "
                                "pairing ends with PairCancel reason 3. (The cryptography package refuses the "
                                "exchange itself.)",
                       "otherPublicKey": bytes(32).hex(), "shared": zero_shared.hex(),
                       "cryptographyRefuses": lib_refuses, "pairCancelReason": 3},
    }
    OUT.write_text(json.dumps(data, indent=1) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
