package org.crosspda.hub.desktop

import org.crosspda.hub.firmware.FirmwareImage
import org.crosspda.hub.firmware.ImageCheck
import org.crosspda.hub.firmware.ImageProblem
import java.io.File
import java.io.IOException
import java.security.MessageDigest
import java.util.Locale

// hub-firmware-update task 2.2: "Choose a file..." and the image checks'
// messages (design D3); task 4.1 adds the full (factory) image that
// "Reinstall everything" writes.

const val FIRMWARE_WRONG_DEVICE = "This firmware is for a different device."
const val FIRMWARE_NO_TAG = "This file doesn't say which device it is for. Use it only if you know it was built for the X4 Pro."
const val FIRMWARE_UNREADABLE = "Can't read this file."
const val FIRMWARE_NOT_FULL = "This file is not a full firmware image."
const val FIRMWARE_LAYOUT_DIFFERS = "This full image divides the X4 Pro's memory differently, so the hub can't write it."

/** A full image (`firmware.factory.bin`, `crosspda-<version>-x4pro-factory.bin`): bootloader at 0, partition table at 0x8000, the app at 0x10000. */
const val FACTORY_APP_OFFSET = 0x10000
const val FACTORY_MAX_SIZE = FACTORY_APP_OFFSET + FirmwareImage.APP_SLOT_SIZE
private const val PARTITION_TABLE_OFFSET = 0x8000
private const val PARTITION_TABLE_SIZE = 0xC00
private const val PARTITION_ENTRY = 32
private const val FLASH_SECTOR = 0x1000L
private const val IMAGE_MAGIC = 0xE9
/** The image header's chip ID (u16 at byte 12); 9 is the ESP32-S3. */
private const val CHIP_ID_OFFSET = 12

/** What a firmware file holds: an app image (Update) or a full image (Reinstall everything). */
enum class FirmwareKind { App, Factory }

/** What the page says when an image fails a check; null when it passed. */
fun imageProblemMessage(problem: ImageProblem): String? = when (problem) {
    ImageProblem.OK -> null
    ImageProblem.NOT_AN_IMAGE -> "This file is not a firmware image."
    ImageProblem.WRONG_CHIP, ImageProblem.WRONG_BOARD -> FIRMWARE_WRONG_DEVICE
    ImageProblem.TOO_LARGE -> "This file is too large to be firmware for the X4 Pro."
    // TOO_SMALL: under the device's 64 KB minimum (FirmwareFlasher.cpp), so a cut-off file.
    ImageProblem.TOO_SMALL, ImageProblem.BAD_SEGMENTS, ImageProblem.BAD_SIZE -> "This file is incomplete or damaged."
    ImageProblem.BAD_CHECKSUM, ImageProblem.BAD_SHA -> "This file is damaged: its checksum doesn't match."
}

/**
 * A firmware file and what its checks found. [problem] keeps Update
 * disabled; [warning] is shown but allows it (an image with no board tag).
 */
data class CheckedFirmware(
    val file: File,
    val size: Long,
    val version: String? = null,
    val problem: String? = null,
    val warning: String? = null,
) {
    val usable get() = problem == null

    /** "firmware.bin, 5.2 MB, version 0.1.0", as the page shows the file. */
    val summary: String
        get() = listOfNotNull(file.name, formatMegabytes(size), version?.let { "version $it" }).joinToString(", ")
}

/** [check] of [file] as the page shows it. */
fun checkedFirmware(file: File, check: ImageCheck) = CheckedFirmware(
    file = file,
    size = check.size.toLong(),
    version = check.version,
    problem = imageProblemMessage(check.problem),
    warning = if (check.ok && check.board == null) FIRMWARE_NO_TAG else null,
)

/**
 * Checks a file the owner chose. A file larger than the app slot is refused
 * by its length, without reading it. Blocks (reads and hashes up to 6.5 MB):
 * call off the UI thread.
 */
fun checkFirmwareFile(file: File): CheckedFirmware {
    val length = file.length()
    if (!file.isFile) return CheckedFirmware(file, length, problem = FIRMWARE_UNREADABLE)
    if (length > FirmwareImage.APP_SLOT_SIZE) {
        return CheckedFirmware(file, length, problem = imageProblemMessage(ImageProblem.TOO_LARGE))
    }
    val bytes = try {
        file.readBytes()
    } catch (e: IOException) {
        return CheckedFirmware(file, length, problem = FIRMWARE_UNREADABLE)
    }
    return checkedFirmware(file, FirmwareImage.check(bytes))
}

/** One partition table entry (ESP-IDF's format: AA 50, type, subtype, offset, size, a 16-byte name, flags). */
data class Partition(val name: String, val type: Int, val subtype: Int, val offset: Long, val size: Long)

/**
 * The partition table at [at] in [bytes], up to its end marker; null when
 * it isn't one, or when its MD5 entry doesn't match the entries before it.
 */
fun readPartitionTable(bytes: ByteArray, at: Int = PARTITION_TABLE_OFFSET): List<Partition>? {
    val found = ArrayList<Partition>()
    var pos = at
    while (pos + PARTITION_ENTRY <= bytes.size && pos < at + PARTITION_TABLE_SIZE) {
        val m0 = u8(bytes, pos)
        val m1 = u8(bytes, pos + 1)
        when {
            m0 == 0xAA && m1 == 0x50 -> {
                val name = String(bytes, pos + 12, 16, Charsets.US_ASCII).substringBefore('\u0000')
                found += Partition(name, u8(bytes, pos + 2), u8(bytes, pos + 3), u32(bytes, pos + 4), u32(bytes, pos + 8))
            }
            m0 == 0xEB && m1 == 0xEB -> {
                val md5 = MessageDigest.getInstance("MD5").apply { update(bytes, at, pos - at) }.digest()
                if (!md5.contentEquals(bytes.copyOfRange(pos + 16, pos + 32))) return null
            }
            m0 == 0xFF && m1 == 0xFF -> return found.takeIf { it.isNotEmpty() }
            else -> return null
        }
        pos += PARTITION_ENTRY
    }
    return null
}

private fun u8(b: ByteArray, i: Int) = b[i].toInt() and 0xFF

private fun u32(b: ByteArray, i: Int): Long = (0..3).fold(0L) { acc, k -> acc or (u8(b, i + k).toLong() shl (8 * k)) }

/** Where a full image's NVS partition lies, which Reinstall everything leaves as it is (owner, 2026-12-30). */
data class FactoryLayout(val nvsOffset: Long, val nvsSize: Long) {
    val nvsEnd get() = nvsOffset + nvsSize
}

/**
 * The NVS partition of the full image [bytes], from its own partition table,
 * if the table is the X4 Pro's: one NVS partition in whole sectors after the
 * table and before otadata, otadata and app0 where Update writes them, and no
 * factory app partition. Null otherwise.
 */
fun factoryLayout(bytes: ByteArray): FactoryLayout? {
    val table = readPartitionTable(bytes) ?: return null
    val nvs = table.filter { it.type == 1 && it.subtype == 2 }.singleOrNull() ?: return null
    val otadata = table.filter { it.type == 1 && it.subtype == 0 }.singleOrNull() ?: return null
    val app0 = table.firstOrNull { it.type == 0 && it.subtype == 0x10 } ?: return null
    if (otadata.offset != OTADATA_OFFSET || otadata.size != OTADATA_SIZE.toLong()) return null
    if (app0.offset != APP0_OFFSET || app0.size != FirmwareImage.APP_SLOT_SIZE.toLong()) return null
    if (nvs.offset < PARTITION_TABLE_OFFSET + PARTITION_TABLE_SIZE || nvs.size <= 0 || nvs.offset + nvs.size > otadata.offset) return null
    // Whole flash sectors, so writing around it never erases part of it.
    if (nvs.offset % FLASH_SECTOR != 0L || nvs.size % FLASH_SECTOR != 0L) return null
    // A factory app partition would be booted in place of app0.
    if (table.any { it.type == 0 && it.subtype == 0 }) return null
    return FactoryLayout(nvs.offset, nvs.size)
}

/**
 * Checks a full image: an ESP32-S3 image (the bootloader) at 0, the X4
 * Pro's partition table at 0x8000 ([factoryLayout]), and the app part at
 * 0x10000 passing the app checks (D3). [size][CheckedFirmware.size] is the
 * whole file's.
 */
fun checkFactoryImage(file: File, bytes: ByteArray): CheckedFirmware {
    val size = bytes.size.toLong()
    fun problem(text: String?) = CheckedFirmware(file, size, problem = text)
    if (bytes.size > FACTORY_MAX_SIZE) return problem(imageProblemMessage(ImageProblem.TOO_LARGE))
    if (bytes.size <= FACTORY_APP_OFFSET) return problem(imageProblemMessage(ImageProblem.TOO_SMALL))
    if (!looksFull(bytes)) return problem(FIRMWARE_NOT_FULL)
    if (u8(bytes, CHIP_ID_OFFSET) or (u8(bytes, CHIP_ID_OFFSET + 1) shl 8) != FirmwareImage.CHIP_ESP32S3) return problem(FIRMWARE_WRONG_DEVICE)
    if (factoryLayout(bytes) == null) return problem(FIRMWARE_LAYOUT_DIFFERS)
    val app = FirmwareImage.check(bytes.copyOfRange(FACTORY_APP_OFFSET, bytes.size))
    return checkedFirmware(file, app).copy(size = size)
}

private fun looksFull(bytes: ByteArray) = bytes.size > PARTITION_TABLE_OFFSET + 1 &&
    (bytes[0].toInt() and 0xFF) == IMAGE_MAGIC &&
    (bytes[PARTITION_TABLE_OFFSET].toInt() and 0xFF) == 0xAA && (bytes[PARTITION_TABLE_OFFSET + 1].toInt() and 0xFF) == 0x50

/** A file the owner chose, checked as what it holds. */
data class ChosenFirmware(val kind: FirmwareKind, val checked: CheckedFirmware)

/**
 * Checks a file the owner chose for either button: an app image, or a full
 * image when it has a full image's layout. Blocks (reads up to 6.6 MB): call
 * off the UI thread.
 */
fun checkChosenFirmware(file: File): ChosenFirmware {
    val length = file.length()
    if (!file.isFile) return ChosenFirmware(FirmwareKind.App, CheckedFirmware(file, length, problem = FIRMWARE_UNREADABLE))
    if (length > FACTORY_MAX_SIZE) return ChosenFirmware(FirmwareKind.App, CheckedFirmware(file, length, problem = imageProblemMessage(ImageProblem.TOO_LARGE)))
    val bytes = try {
        file.readBytes()
    } catch (e: IOException) {
        return ChosenFirmware(FirmwareKind.App, CheckedFirmware(file, length, problem = FIRMWARE_UNREADABLE))
    }
    val app = checkedFirmware(file, FirmwareImage.check(bytes))
    if (app.usable || bytes.size <= FACTORY_APP_OFFSET || !looksFull(bytes)) return ChosenFirmware(FirmwareKind.App, app)
    return ChosenFirmware(FirmwareKind.Factory, checkFactoryImage(file, bytes))
}

/** [bytes] in megabytes with one decimal, as "5.2 MB". */
fun formatMegabytes(bytes: Long): String = String.format(Locale.ROOT, "%.1f MB", bytes / 1_000_000.0)
