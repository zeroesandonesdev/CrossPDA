package org.crosspda.hub.net

import org.bouncycastle.crypto.agreement.X25519Agreement
import org.bouncycastle.crypto.digests.SHA256Digest
import org.bouncycastle.crypto.generators.HKDFBytesGenerator
import org.bouncycastle.crypto.macs.HMac
import org.bouncycastle.crypto.params.HKDFParameters
import org.bouncycastle.crypto.params.KeyParameter
import org.bouncycastle.crypto.params.X25519PrivateKeyParameters
import org.bouncycastle.crypto.params.X25519PublicKeyParameters
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.toHex

// The pairing and session maths of docs/pim-sync-protocol.md ("Pairing"),
// on BouncyCastle's lightweight API.

object SyncCrypto {
    fun hmac(key: ByteArray, vararg parts: ByteArray): ByteArray {
        val mac = HMac(SHA256Digest())
        mac.init(KeyParameter(key))
        for (p in parts) mac.update(p, 0, p.size)
        return ByteArray(32).also { mac.doFinal(it, 0) }
    }

    fun hkdf(ikm: ByteArray, salt: ByteArray, info: ByteArray, length: Int): ByteArray {
        val g = HKDFBytesGenerator(SHA256Digest())
        g.init(HKDFParameters(ikm, salt, info))
        return ByteArray(length).also { g.generateBytes(it, 0, length) }
    }

    /** A sub-key of the pairing key: the PSK, the discovery key or the confirm key. */
    fun subKey(pairingKey: ByteArray, info: String): ByteArray = hkdf(pairingKey, ByteArray(0), info.encodeToByteArray(), 32)

    fun pskKey(pairingKey: ByteArray) = subKey(pairingKey, "CrossPDA psk")
    fun discoveryKey(pairingKey: ByteArray) = subKey(pairingKey, "CrossPDA discovery key")
    fun confirmKey(pairingKey: ByteArray) = subKey(pairingKey, "CrossPDA confirm key")

    /** The TLS PSK identity: the pairing ID as 32 lowercase hex characters. */
    fun pskIdentity(pairingId: RecordId): String = pairingId.bytes().toHex()

    fun x25519Public(privateKey: ByteArray): ByteArray = X25519PrivateKeyParameters(privateKey, 0).generatePublicKey().encoded

    /** The shared secret, or null when it is all zero (the other key is a low-order point). */
    fun x25519(privateKey: ByteArray, otherPublic: ByteArray): ByteArray? {
        val a = X25519Agreement()
        a.init(X25519PrivateKeyParameters(privateKey, 0))
        val out = ByteArray(32)
        return try {
            a.calculateAgreement(X25519PublicKeyParameters(otherPublic, 0), out, 0)
            out.takeIf { r -> r.any { it.toInt() != 0 } }
        } catch (_: IllegalStateException) {
            null
        }
    }
}
