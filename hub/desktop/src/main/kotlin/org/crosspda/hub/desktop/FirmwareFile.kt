package org.crosspda.hub.desktop

import org.crosspda.hub.firmware.FirmwareImage
import org.crosspda.hub.firmware.ImageCheck
import org.crosspda.hub.firmware.ImageProblem
import java.io.File
import java.io.IOException
import java.util.Locale

// hub-firmware-update task 2.2: "Choose a file..." and the image checks'
// messages (design D3). The page that shows them is task 4.1.

const val FIRMWARE_WRONG_DEVICE = "This firmware is for a different device."
const val FIRMWARE_NO_TAG = "This file doesn't say which device it is for. Use it only if you know it was built for the X4 Pro."
const val FIRMWARE_UNREADABLE = "Can't read this file."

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

/** [bytes] in megabytes with one decimal, as "5.2 MB". */
fun formatMegabytes(bytes: Long): String = String.format(Locale.ROOT, "%.1f MB", bytes / 1_000_000.0)
