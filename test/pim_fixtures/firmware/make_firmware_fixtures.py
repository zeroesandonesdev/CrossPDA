#!/usr/bin/env python3
"""Writes the firmware image fixtures for the hub's image checker.

openspec/changes/hub-firmware-update, design D3 and tasks 1.1-1.2. Each image
is a minimal ESP32-S3 app image laid out as esptool writes one: the 24-byte
image header, two segments (the first starts with esp_app_desc_t, filled in as
the prebuilt Arduino core fills it), padding to 16 bytes with the XOR checksum
in the last byte, then the SHA-256 of all of it. The second segment is mostly
zeros, so each image is just over the device's 64 KB minimum and compresses
to almost nothing. The board tag is the firmware's
"CROSSPOINT-BOARD-V1:<board>;" (src/network/FirmwareBoardTag.cpp); the version
tag is "CROSSPDA-VERSION-V1:<version>;" (task 1.2). The checks they exercise
are those of src/network/FirmwareFlasher.cpp (validateImageFile).

  x4pro.bin            a valid X4 Pro image, version 0.1.0
  x4pro-truncated.bin  the same image cut short
  other-board.bin      a valid image tagged for another board (sticky)
  no-version.bin       a valid X4 Pro image with no version tag
  no-tag.bin           a valid image with neither tag
  releases.json        a GitHub releases API answer (GET /repos/<owner>/<repo>/releases,
                       trimmed to the fields the hub reads) offering x4pro.bin as 0.1.0
                       after a draft, a pre-release and a release with no X4 Pro image

Run: python3 -I test/pim_fixtures/firmware/make_firmware_fixtures.py
"""

import hashlib
import json
import struct
from pathlib import Path

HERE = Path(__file__).resolve().parent
CHIP_ESP32S3 = 9
APP_DESC_MAGIC = 0xABCD5432


def app_desc() -> bytes:
    # esp_app_desc_t, 256 bytes, as the prebuilt Arduino core sets it: not our version.
    d = struct.pack("<II2I", APP_DESC_MAGIC, 0, 0, 0)
    d += b"ee57070".ljust(32, b"\0")  # version
    d += b"arduino-lib-builder".ljust(32, b"\0")  # project_name
    d += b"12:00:00".ljust(16, b"\0")  # time
    d += b"Dec 30 2026".ljust(16, b"\0")  # date
    d += b"v5.5".ljust(32, b"\0")  # idf_ver
    d += bytes(32)  # app_elf_sha256
    d += bytes(256 - len(d))  # min_efuse_blk_rev, reserv2
    assert len(d) == 256
    return d


def image(tags: bytes) -> bytes:
    rodata = app_desc() + b"some rodata\0" + tags + bytes(range(64))
    rodata += bytes(-len(rodata) % 4)
    code = bytes((i * 7 + 3) & 0xFF for i in range(512)) + bytes(68 * 1024)
    segments = [(0x3C000020, rodata), (0x42000020, code)]

    header = bytes([0xE9, len(segments), 2, 0x2F])  # magic, count, SPI mode, speed/size
    header += struct.pack("<I", 0x40375000)  # entry address
    header += bytes([0xEE, 0, 0, 0])  # wp_pin, SPI pin drive
    header += struct.pack("<HBHH", CHIP_ESP32S3, 0, 0, 0xFFFF)  # chip_id, revisions
    header += bytes(4) + bytes([1])  # reserved, hash_appended
    assert len(header) == 24

    body = bytearray(header)
    checksum = 0xEF
    for addr, data in segments:
        body += struct.pack("<II", addr, len(data)) + data
        for b in data:
            checksum ^= b
    body += bytes(15 - len(body) % 16)
    body.append(checksum)
    return bytes(body) + hashlib.sha256(body).digest()


REPO = "https://github.com/zeroesandonesdev/CrossPDA"


def release(n: int, tag: str, draft: bool, prerelease: bool, assets: list) -> dict:
    # assets: (name, size, digest or None)
    return {
        "url": f"https://api.github.com/repos/zeroesandonesdev/CrossPDA/releases/{n}",
        "html_url": f"{REPO}/releases/tag/{tag}",
        "id": n,
        "tag_name": tag,
        "name": tag,
        "draft": draft,
        "prerelease": prerelease,
        "created_at": "2026-12-30T12:00:00Z",
        "published_at": None if draft else "2026-12-30T12:00:00Z",
        "assets": [
            {
                "id": n * 10 + i,
                "name": name,
                "content_type": "application/octet-stream",
                "state": "uploaded",
                "size": size,
                "digest": digest,
                "created_at": "2026-12-30T12:00:00Z",
                "updated_at": "2026-12-30T12:05:00Z",
                "browser_download_url": f"{REPO}/releases/download/{tag}/{name}",
            }
            for i, (name, size, digest) in enumerate(assets)
        ],
    }


def releases(app: bytes) -> list:
    size = len(app)
    digest = "sha256:" + hashlib.sha256(app).hexdigest()
    return [
        release(4, "crosspda-v0.3.0", True, False, [("crosspda-0.3.0-x4pro.bin", size, digest)]),
        release(3, "crosspda-v0.2.0-rc1", False, True, [("crosspda-0.2.0-rc1-x4pro.bin", size, digest)]),
        release(2, "crosspda-v0.1.1", False, False, [("LICENSE", 1000, None)]),
        release(1, "crosspda-v0.1.0", False, False, [
            ("LICENSE", 1000, None),
            ("crosspda-0.1.0-x4pro-factory.bin", 65536 + size, None),
            ("crosspda-0.1.0-x4pro.bin", size, digest),
        ]),
    ]


def main() -> None:
    version = b"CROSSPDA-VERSION-V1:0.1.0;\0"
    good = image(b"CROSSPOINT-BOARD-V1:x4pro;\0" + version)
    files = {
        "x4pro.bin": good,
        "x4pro-truncated.bin": good[: len(good) - 4096],
        "other-board.bin": image(b"CROSSPOINT-BOARD-V1:sticky;\0" + version),
        "no-version.bin": image(b"CROSSPOINT-BOARD-V1:x4pro;\0"),
        "no-tag.bin": image(b""),
    }
    for name, data in files.items():
        (HERE / name).write_bytes(data)
        print(f"{name}: {len(data)} B")
    (HERE / "releases.json").write_text(json.dumps(releases(good), indent=2) + "\n")
    print("releases.json")


if __name__ == "__main__":
    main()
