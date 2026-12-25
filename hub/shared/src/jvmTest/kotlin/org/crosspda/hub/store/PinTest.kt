package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The device's PIN form (lib/PimUi PimPin), mirroring test/pim_ui/PimPinTest.cpp. */
class PinTest {
    private val salt = ByteArray(Pin.SALT_SIZE) { (it + 1).toByte() } // PimPinTest's kSalt

    private fun derive(password: String, salt: String, iterations: Int, size: Int) =
        Pin.pbkdf2Sha256(password.encodeToByteArray(), salt.encodeToByteArray(), iterations, size).toHex()

    @Test
    fun pbkdf2Sha256MatchesPublishedVectors() {
        assertEquals(
            "55ac046e56e3089fec1691c22544b605f94185216dde0465e68b9d57c20dacbc" +
                "49ca9cccf179b645991664b39d77ef317c71b845b1e30bd509112041d3a19783",
            derive("passwd", "salt", 1, 64),
        )
        assertEquals("120fb6cffcf8b32c43e7225256c4f837a86548c92ccc35480805987cb70be17b", derive("password", "salt", 1, 32))
        assertEquals("ae4d0c95af6b46d32d0adff928f06dd02a303f8ef3c251dfd6e2d85a95474c43", derive("password", "salt", 2, 32))
        assertEquals("c5e478d59288c841aa530db6845c4c8d962893a001ce4e11a4963873aa98134a", derive("password", "salt", 4096, 32))
        assertEquals(
            "348c89dbcbd32b2f32d814b8116e84cf2b17347ebc1800181c4e2a1fb8dd53e1c635518c7dac47e9",
            derive("passwordPASSWORDpassword", "saltSALTsaltSALTsaltSALTsaltSALTsalt", 4096, 40),
        )
    }

    @Test
    fun onlyFourToEightDigitsArePins() {
        assertTrue(Pin.valid("1234"))
        assertTrue(Pin.valid("12345678"))
        assertFalse(Pin.valid("123"))
        assertFalse(Pin.valid("123456789"))
        assertFalse(Pin.valid("12a4"))
        assertNull(Pin.make("123", salt))
    }

    @Test
    fun hashChecksOnlyTheRightPin() {
        assertFalse(Pin.check(emptyList(), "1234")) // no PIN set
        val stored = Pin.make("2580", salt, 100)!!
        assertEquals(Pin.STORED_SIZE, stored.size)
        assertEquals(100, Pin.iterations(stored))
        assertTrue(Pin.check(listOf(stored), "2580"))
        assertFalse(Pin.check(listOf(stored), "2581"))
        assertFalse(Pin.check(listOf(stored), "25800"))
        val other = Pin.make("2580", salt.copyOf().also { it[0] = (it[0].toInt() xor 0xFF).toByte() }, 100)!!
        assertFalse(stored.contentEquals(other))
        assertTrue(Pin.check(listOf(other), "2580"))
    }

    /** Unreadable stored forms match nothing (fails closed); the first readable field is the PIN, as decodeTyping. */
    @Test
    fun unreadablePinsFailClosed() {
        val good = Pin.make("1234", salt, 100)!!
        assertFalse(Pin.check(listOf(ByteArray(52) { 7 }), "1234")) // count above the limit
        assertFalse(Pin.check(listOf(byteArrayOf(1, 2, 3)), "1234"))
        assertFalse(Pin.check(listOf(good.copyOf().also { for (i in 0..3) it[i] = 0 }), "1234")) // count 0
        assertNull(Pin.make("1234", salt, Pin.MAX_ITERATIONS + 1))
        assertTrue(Pin.check(listOf(byteArrayOf(1, 2, 3), good), "1234"))
        val second = Pin.make("5678", salt, 100)!!
        assertFalse(Pin.check(listOf(good, second), "5678"))
    }

    @Test
    fun wrongTriesWaitLonger() {
        for (f in 0 until Pin.FREE_TRIES) assertEquals(0, Pin.waitMs(f))
        assertEquals(30_000, Pin.waitMs(5))
        assertEquals(60_000, Pin.waitMs(6))
        assertEquals(120_000, Pin.waitMs(7))
        assertEquals(240_000, Pin.waitMs(8))
        assertEquals(300_000, Pin.waitMs(9))
        assertEquals(300_000, Pin.waitMs(200))
    }

    @Test
    fun theStoreKeepsEveryPinFieldInOrder() {
        val t = TestStore()
        t.open()
        assertTrue(t.store.pinValues().isEmpty())
        val pin = Pin.make("2468", salt, 100)!!
        assertTrue(t.store.setPin(pin))
        assertEquals(1, t.store.pinValues().size)
        assertContentEquals(pin, t.store.pinValues().single())
        assertTrue(t.store.setPin(null))
        assertTrue(t.store.pinValues().isEmpty())
    }

    /**
     * Cross-read with the firmware: `pin/device-pin.bin` is area 13's PIN field as the C++
     * `saveTyping` writes it for "2580" (PimPin.SharedPinFixtures), and `pin/hub-pin.bin` is the
     * hub's for "1357", which the same C++ test checks. Both use the real iteration count. The
     * hub's must not drift: PIM_FIXTURES_REGENERATE=1 rewrites it after a deliberate change.
     */
    @Test
    fun pinsCrossReadWithTheDevice() {
        val device = fixture("pin/device-pin.bin").readBytes()
        assertEquals(Pin.ITERATIONS, Pin.iterations(device))
        assertTrue(Pin.check(listOf(device), "2580"))
        assertFalse(Pin.check(listOf(device), "2581"))
        val t = TestStore()
        t.open()
        assertTrue(t.store.setPin(device))
        assertTrue(Pin.check(t.store.pinValues(), "2580"))

        val made = Pin.make("1357", salt)!!
        val path = fixture("pin/hub-pin.bin")
        if (System.getenv("PIM_FIXTURES_REGENERATE") != null) {
            path.parentFile.mkdirs()
            path.writeBytes(made)
        }
        assertContentEquals(made, path.readBytes(), "the hub's PIN form changed; regenerate only after a deliberate change")
    }

    /** Other area 13 fields stay when the PIN is set or removed, as the device's saveTyping keeps them. */
    @Test
    fun savingThePinKeepsOtherAreaThirteenFields() {
        val t = TestStore()
        t.open()
        val extra = Field(9, byteArrayOf(4, 2))
        assertTrue(t.store.writeSettings(SettingsArea.SHARED_SECURITY, listOf(extra)))
        val pin = Pin.make("2468", salt, 100)!!
        assertEquals(PimStore.PinSave.Saved, t.store.savePin(pin))
        val fields = t.store.readSettings(SettingsArea.SHARED_SECURITY)!!
        assertEquals(listOf(1, 9), fields.map { it.tag })
        assertContentEquals(pin, fields[0].value)
        assertContentEquals(extra.value, fields[1].value)
        assertEquals(PimStore.PinSave.Saved, t.store.savePin(null))
        assertEquals(listOf(9), t.store.readSettings(SettingsArea.SHARED_SECURITY)!!.map { it.tag })
        assertTrue(t.store.pinValues().isEmpty())
    }

    /** A store from before hub-sync keeps its PIN in area 7; saving moves it to area 13. */
    @Test
    fun anAreaSevenPinIsReadAndMoved() {
        val t = TestStore()
        t.open()
        val old = Pin.make("1357", salt, 100)!!
        assertTrue(t.store.writeSettings(SettingsArea.SECURITY, listOf(Field(2, byteArrayOf(1)), Field(4, old))))
        assertEquals(1, t.store.pinValues().size)
        assertTrue(Pin.check(t.store.pinValues(), "1357"))
        val pin = Pin.make("2468", salt, 100)!!
        assertEquals(PimStore.PinSave.Saved, t.store.savePin(pin))
        assertTrue(Pin.check(t.store.pinValues(), "2468"))
        assertEquals(listOf(2), t.store.readSettings(SettingsArea.SECURITY)!!.map { it.tag })
    }

    /** Area 13 written but area 7's old copy not dropped: the new PIN still counts, and that is reported. */
    @Test
    fun anOldCopyLeftBehindIsReported() {
        val files = FailingFiles()
        val store = PimStore(files, FakeClock(1_798_804_800_000), CountingRandom(), "/CrossPDA")
        store.open()
        val old = Pin.make("1357", salt, 100)!!
        assertTrue(store.writeSettings(SettingsArea.SECURITY, listOf(Field(4, old))))
        files.appendsLeft = 1 // area 13's write, not area 7's
        val pin = Pin.make("2468", salt, 100)!!
        assertEquals(PimStore.PinSave.SavedOldCopyLeft, store.savePin(pin))
        files.appendsLeft = Int.MAX_VALUE
        assertTrue(Pin.check(store.pinValues(), "2468")) // area 13 wins
        assertFalse(Pin.check(store.pinValues(), "1357"))
    }
}

