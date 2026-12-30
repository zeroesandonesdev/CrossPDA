package org.crosspda.hub.firmware

import org.crosspda.hub.store.sha256
import java.io.File
import java.security.MessageDigest
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

// hub-firmware-update tasks 1.1 and 1.2: the image checks of design D3 against
// the fixtures of test/pim_fixtures/firmware (make_firmware_fixtures.py).

private val FIRMWARE = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures", "firmware")

class FirmwareImageTest {
    private fun fixture(name: String) = File(FIRMWARE, name).readBytes()

    private fun ByteArray.u32(at: Int) = (0 until 4).sumOf { (this[at + it].toInt() and 0xFF) shl (8 * it) }

    /** [image] with its checksum byte and SHA-256 made right again after an edit. */
    private fun resealed(image: ByteArray): ByteArray {
        val body = image.copyOfRange(0, image.size - 32)
        var sum = 0xEF
        var pos = 24
        repeat(image[1].toInt()) {
            val len = image.u32(pos + 4)
            pos += 8
            for (k in pos until pos + len) sum = sum xor (image[k].toInt() and 0xFF)
            pos += len
        }
        body[body.size - 1] = sum.toByte()
        return body + sha256(body)
    }

    /** [image] with the first [from] replaced by [to] (same length) and resealed. */
    private fun edited(image: ByteArray, from: String, to: String): ByteArray {
        require(from.length == to.length)
        val at = String(image, Charsets.ISO_8859_1).indexOf(from)
        require(at >= 0)
        return resealed(image.copyOf().also { to.encodeToByteArray().copyInto(it, at) })
    }

    @Test
    fun aValidImagePassesWithItsBoardAndVersion() {
        val image = fixture("x4pro.bin")
        val check = FirmwareImage.check(image)
        assertEquals(ImageProblem.OK, check.problem)
        assertTrue(check.ok)
        assertEquals("x4pro", check.board)
        assertEquals("0.1.0", check.version)
        assertEquals(image.size, check.size)
    }

    @Test
    fun aTruncatedImageFails() {
        assertEquals(ImageProblem.BAD_SEGMENTS, FirmwareImage.check(fixture("x4pro-truncated.bin")).problem)
        // Cut inside the padding and hash: the segments still fit, the length doesn't.
        val image = fixture("x4pro.bin")
        assertEquals(ImageProblem.BAD_SIZE, FirmwareImage.check(image.copyOf(image.size - 1)).problem)
    }

    @Test
    fun anImageUnderTheDevicesMinimumIsTooSmall() {
        val image = fixture("x4pro.bin")
        assertEquals(ImageProblem.TOO_SMALL, FirmwareImage.check(image.copyOf(FirmwareImage.MIN_SIZE - 1)).problem)
        assertEquals(ImageProblem.TOO_SMALL, FirmwareImage.check(ByteArray(0), minSize = 0).problem)
        assertEquals(ImageProblem.TOO_SMALL, FirmwareImage.check(image, minSize = image.size + 1).problem)
        // Below the minimum the segment checks still apply when the minimum is lowered.
        assertEquals(ImageProblem.BAD_SEGMENTS, FirmwareImage.check(image.copyOf(1000), minSize = 0).problem)
    }

    @Test
    fun anotherBoardsImageIsRefused() {
        val check = FirmwareImage.check(fixture("other-board.bin"))
        assertEquals(ImageProblem.WRONG_BOARD, check.problem)
        assertEquals("sticky", check.board)
    }

    @Test
    fun theVersionComesFromTheVersionTag() {
        // No version tag: no version, though esp_app_desc_t has the Arduino core's.
        val noVersion = FirmwareImage.check(fixture("no-version.bin"))
        assertEquals(ImageProblem.OK, noVersion.problem)
        assertEquals("x4pro", noVersion.board)
        assertNull(noVersion.version)
        val image = fixture("x4pro.bin")
        assertEquals("0.9.9", FirmwareImage.check(edited(image, "VERSION-V1:0.1.0;", "VERSION-V1:0.9.9;")).version)
        assertNull(FirmwareImage.check(edited(image, "VERSION-V1:0.1.0;", "VERSION-V1:0.1 0;")).version) // not printable
        assertNull(FirmwareImage.check(edited(image, "VERSION-V1:0.1.0;", "VERSION-V1:;\u0000\u0000\u0000\u0000\u0000")).version) // empty
    }

    @Test
    fun anImageWithNoTagPassesWithNoBoard() {
        val check = FirmwareImage.check(fixture("no-tag.bin"))
        assertEquals(ImageProblem.OK, check.problem)
        assertNull(check.board)
        assertNull(check.version)
    }

    @Test
    fun aChangedByteFailsTheChecksumOrTheHash() {
        val image = fixture("x4pro.bin")
        val code = image.size - 32 - 16 - 10 // inside the second segment
        val edited = image.copyOf().also { it[code] = (it[code] + 1).toByte() }
        assertEquals(ImageProblem.BAD_CHECKSUM, FirmwareImage.check(edited).problem)
        val hash = image.copyOf().also { it[it.size - 1] = (it[it.size - 1] + 1).toByte() }
        assertEquals(ImageProblem.BAD_SHA, FirmwareImage.check(hash).problem)
        // Without the hash flag there is no SHA-256 to check, so the length is then wrong.
        val noHash = image.copyOf().also { it[23] = 0 }
        assertEquals(ImageProblem.BAD_SIZE, FirmwareImage.check(noHash).problem)
        assertEquals(ImageProblem.OK, FirmwareImage.check(noHash.copyOf(image.size - 32)).problem)
    }

    @Test
    fun theHeaderIsChecked() {
        val image = fixture("x4pro.bin")
        assertEquals(ImageProblem.NOT_AN_IMAGE, FirmwareImage.check(image.copyOf().also { it[0] = 0x7F }).problem)
        val esp32c3 = image.copyOf().also { it[12] = 5 }
        assertEquals(ImageProblem.WRONG_CHIP, FirmwareImage.check(esp32c3).problem)
        val tooManySegments = image.copyOf().also { it[1] = 40 }
        assertEquals(ImageProblem.BAD_SEGMENTS, FirmwareImage.check(tooManySegments).problem)
    }

    @Test
    fun anImageLargerThanTheSlotIsRefused() {
        val image = fixture("x4pro.bin")
        assertEquals(ImageProblem.TOO_LARGE, FirmwareImage.check(image, slotSize = image.size - 1).problem)
        assertEquals(ImageProblem.OK, FirmwareImage.check(image, slotSize = image.size).problem)
        assertEquals(ImageProblem.TOO_LARGE, FirmwareImage.check(ByteArray(FirmwareImage.APP_SLOT_SIZE + 1)).problem)
    }

    @Test
    fun theTagScannerFollowsTheDevice() {
        fun scan(text: String, magic: String = FirmwareImage.BOARD_TAG): List<String> {
            val names = ArrayList<String>()
            val b = text.encodeToByteArray()
            TagScanner(magic, 23) { names += it }.feed(b, 0, b.size)
            return names
        }
        assertEquals(listOf("x4pro"), scan("..CROSSPOINT-BOARD-V1:x4pro;.."))
        assertEquals(listOf("x4c"), scan("CCROSSPOINT-BOARD-V1:x4c;"))
        assertEquals(listOf(""), scan("CROSSPOINT-BOARD-V1:;")) // the device refuses an empty board name too
        assertEquals(emptyList(), scan("CROSSPOINT-BOARD-V1:x4 pro;")) // a space ends the match
        assertEquals(emptyList(), scan("CROSSPOINT-BOARD-V1:" + "a".repeat(24) + ";")) // too long
        assertEquals(listOf("x4pro", "sticky"), scan("CROSSPOINT-BOARD-V1:x4pro;CROSSPOINT-BOARD-V1:sticky;"))
        assertEquals(listOf("0.1.0-rc+abc1234"), scan("CCROSSPDA-VERSION-V1:0.1.0-rc+abc1234;", FirmwareImage.VERSION_TAG))
        // A tag split across two feeds (two segments) is still found.
        val names = ArrayList<String>()
        val s = TagScanner(FirmwareImage.BOARD_TAG, 23) { names += it }
        val a = "CROSSPOINT-BOA".encodeToByteArray()
        val b = "RD-V1:sticky;".encodeToByteArray()
        s.feed(a, 0, a.size)
        s.feed(b, 0, b.size)
        assertEquals(listOf("sticky"), names)
        val x4c = FirmwareImage.check(edited(fixture("x4pro.bin"), "BOARD-V1:x4pro;", "BOARD-V1:x4c;\u0000\u0000"))
        assertEquals(ImageProblem.WRONG_BOARD, x4c.problem)
        assertEquals("x4c", x4c.board)
    }

    @Test
    fun sha256OfARangeMatchesTheJdk() {
        val data = ByteArray(300) { (it * 31 + 7).toByte() }
        for (from in listOf(0, 1, 13)) {
            for (to in from..data.size step 1) {
                val jdk = MessageDigest.getInstance("SHA-256").apply { update(data, from, to - from) }.digest()
                assertContentEquals(jdk, sha256(data, from, to), "$from..$to")
            }
        }
        assertContentEquals(MessageDigest.getInstance("SHA-256").digest(data), sha256(data.copyOf(100), data.copyOfRange(100, 300)))
    }
}
