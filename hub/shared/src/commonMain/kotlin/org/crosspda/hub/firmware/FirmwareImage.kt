package org.crosspda.hub.firmware

import org.crosspda.hub.store.sha256

// The firmware image checks of hub-firmware-update design D3, ported from the
// device's own (src/network/FirmwareFlasher.cpp, validateImageFile, and the
// board tag scanner in src/network/FirmwareBoardTag.cpp). They run before the
// hub writes anything to the device.

/** Why an image was refused, or [OK]. */
enum class ImageProblem {
    OK,

    /** Smaller than the device accepts (its TOO_SMALL). */
    TOO_SMALL,

    /** Not starting with the image magic 0xE9. */
    NOT_AN_IMAGE,

    /** An image for another chip than the ESP32-S3. */
    WRONG_CHIP,

    /** Larger than the app slot. */
    TOO_LARGE,

    /** The segment table runs past the end of the file. */
    BAD_SEGMENTS,

    /** The file is not the length its segments, padding and hash add up to. */
    BAD_SIZE,

    /** The image's XOR checksum does not match. */
    BAD_CHECKSUM,

    /** The appended SHA-256 does not match. */
    BAD_SHA,

    /** The board tag names another board. */
    WRONG_BOARD,
}

/**
 * The result of [FirmwareImage.check]. [board] is the board the tag names,
 * null when the image has no tag (allowed, after a warning). [version] comes
 * from the version tag and is null when the image has none.
 */
data class ImageCheck(
    val problem: ImageProblem,
    val size: Int,
    val board: String? = null,
    val version: String? = null,
) {
    val ok get() = problem == ImageProblem.OK
}

object FirmwareImage {
    /** The X4 Pro's app slots, app0 and app1 in partitions.csv. */
    const val APP_SLOT_SIZE = 0x640000

    /** The smallest image the device accepts (FirmwareFlasher.cpp, MIN_FIRMWARE_SIZE). */
    const val MIN_SIZE = 64 * 1024

    /** The board name the X4 Pro's firmware carries in its tag. */
    const val BOARD = "x4pro"

    const val CHIP_ESP32S3 = 9

    /** "CROSSPOINT-BOARD-V1:<board>;" (FirmwareBoardTag.cpp). */
    const val BOARD_TAG = "CROSSPOINT-BOARD-V1:"

    /** "CROSSPDA-VERSION-V1:<version>;", the firmware's CROSSPOINT_VERSION (task 1.2). */
    const val VERSION_TAG = "CROSSPDA-VERSION-V1:"

    private const val MAGIC = 0xE9
    private const val HEADER_SIZE = 24
    private const val SEG_HEADER_SIZE = 8
    private const val SHA_SIZE = 32
    private const val CHECKSUM_SEED = 0xEF
    private const val MAX_BOARD = 23
    private const val MAX_VERSION = 47

    /** Checks [image] as an X4 Pro app image, in the device's order. */
    fun check(image: ByteArray, board: String = BOARD, slotSize: Int = APP_SLOT_SIZE, minSize: Int = MIN_SIZE): ImageCheck {
        val size = image.size
        fun fail(p: ImageProblem, tag: String? = null) = ImageCheck(p, size, tag)
        if (size < minSize || size < HEADER_SIZE) return fail(ImageProblem.TOO_SMALL)
        if (size > slotSize) return fail(ImageProblem.TOO_LARGE)
        if (image.u8(0) != MAGIC) return fail(ImageProblem.NOT_AN_IMAGE)
        if (image.u16(12) != CHIP_ESP32S3) return fail(ImageProblem.WRONG_CHIP)
        val segCount = image.u8(1)
        val hashAppended = image.u8(23) != 0

        var checksum = CHECKSUM_SEED
        var own = false
        var other: String? = null
        var version: String? = null
        val boards = TagScanner(BOARD_TAG, MAX_BOARD) { if (it == board) own = true else if (other == null) other = it }
        val versions = TagScanner(VERSION_TAG, MAX_VERSION) { if (version == null && it.isNotEmpty()) version = it }
        var pos = HEADER_SIZE
        for (i in 0 until segCount) {
            if (pos + SEG_HEADER_SIZE > size) return fail(ImageProblem.BAD_SEGMENTS)
            val length = image.u32(pos + 4)
            pos += SEG_HEADER_SIZE
            if (pos + length > size) return fail(ImageProblem.BAD_SEGMENTS)
            val end = pos + length.toInt()
            for (k in pos until end) checksum = checksum xor image.u8(k)
            boards.feed(image, pos, end)
            versions.feed(image, pos, end)
            pos = end
        }
        other?.let { return fail(ImageProblem.WRONG_BOARD, it) }
        val found = if (own) board else null

        // The checksum byte is the last of the padding to the next 16-byte boundary.
        val padEnd = (pos + 16) and 15.inv()
        if (padEnd + (if (hashAppended) SHA_SIZE else 0) != size) return fail(ImageProblem.BAD_SIZE, found)
        if (image.u8(padEnd - 1) != checksum) return fail(ImageProblem.BAD_CHECKSUM, found)
        if (hashAppended && !sha256(image, 0, padEnd).contentEquals(image.copyOfRange(padEnd, size))) {
            return fail(ImageProblem.BAD_SHA, found)
        }
        return ImageCheck(ImageProblem.OK, size, found, version)
    }

    private fun ByteArray.u8(at: Int) = this[at].toInt() and 0xFF
    private fun ByteArray.u16(at: Int) = u8(at) or (u8(at + 1) shl 8)
    private fun ByteArray.u32(at: Int) = (u16(at).toLong()) or (u16(at + 2).toLong() shl 16)
}

/**
 * Finds "<magic><name>;" in a byte stream as the device's board tag scanner
 * does (FirmwareBoardTag.cpp): up to [maxName] printable characters (0x21 to
 * 0x7E) before the ';'; anything else ends the match. The magic's first
 * character must not recur in it. [found] gets each name, in order; feeds may
 * split a tag.
 */
internal class TagScanner(private val magic: String, private val maxName: Int, private val found: (String) -> Unit) {
    private var matched = 0
    private var name: StringBuilder? = null

    fun feed(data: ByteArray, from: Int, to: Int) {
        for (i in from until to) {
            val c = (data[i].toInt() and 0xFF).toChar()
            val n = name
            if (n != null) {
                when {
                    c == ';' -> {
                        name = null
                        found(n.toString())
                    }
                    n.length < maxName && c > ' ' && c < '\u007F' -> n.append(c)
                    else -> name = null // a chance match, not a tag
                }
                continue
            }
            if (c == magic[matched]) {
                if (++matched == magic.length) {
                    matched = 0
                    name = StringBuilder()
                }
            } else {
                matched = if (c == magic[0]) 1 else 0
            }
        }
    }
}
