package org.crosspda.hub.desktop

import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.captureToImage
import org.crosspda.hub.desktop.ui.components.accentFillFor
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin

import org.crosspda.hub.desktop.ui.skin.HubTheme
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.platform.ClipboardManager
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.semantics.Role as UiRole
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertIsOff
import androidx.compose.ui.test.assertIsOn
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performTextInput
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.test.onNodeWithText
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Pin
import org.crosspda.hub.store.Role
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.pair
import org.crosspda.hub.sync.runSession
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

private val PIN_WINDOW = Size(1100f, 720f)
/** Tall enough for a contact's Private tick and Copy. */
private val TALL_WINDOW = Size(1100f, 1600f)
private val SALT = ByteArray(Pin.SALT_SIZE) { (it + 1).toByte() }

/** Task 9.5: private items behind the PIN, set and changed on the desktop, with a fake device. */
@OptIn(ExperimentalTestApi::class)
class PinTest {
    private val models = ArrayList<AppModel>()
    private val hub = HubSide()
    private val dev = FakeDevice()
    private val contact = Item(title = "Dr Private", roles = Role.CONTACT, isPrivate = true)
    private var now = 1_798_804_800_000

    @AfterTest
    fun cleanUp() = models.forEach { it.close() }

    /** A private contact made on the device with PIN [pin] (few iterations, as the device stores the count), then synced. */
    private fun syncedWithDevicePin(pin: String?): AppModel {
        pair(hub, dev)
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        assertTrue(dev.store.createItem(contact))
        assertTrue(dev.store.createItem(Item(title = "Ann Open", roles = Role.CONTACT)))
        if (pin != null) assertTrue(dev.store.setPin(Pin.make(pin, SALT, 100)))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        step()
        return model()
    }

    private fun model(waitFile: java.io.File? = null) =
        AppModel(hub.store, Any(), hub.sync, today = { 20261224 }, nowMs = { now }, monoMs = { now }, pinWaitFile = waitFile).also { models += it }

    private fun ComposeUiTest.showWith(model: AppModel, clipboard: ClipboardManager) {
        setContent { CompositionLocalProvider(LocalClipboardManager provides clipboard) { HubTheme { HubApp(model) {} } } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
    }

    private fun step() {
        hub.clock.now += 60_000
        dev.clock.now += 60_000
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        repeat(2) {
            model.awaitIdle()
            waitForIdle()
        }
    }

    private fun ComposeUiTest.show(model: AppModel) {
        setContent { HubTheme { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
    }

    private fun ComposeUiTest.click(model: AppModel, tag: String) {
        onNodeWithTag(tag).performClick()
        settle(model)
    }

    private fun ComposeUiTest.type(tag: String, text: String) = onNodeWithTag(tag).performTextInput(text)

    /** Tools > PIN… */
    private fun ComposeUiTest.pinMenu(model: AppModel) {
        onNodeWithTag("menu-tools").performClick()
        waitForIdle()
        click(model, "menu-tools-pin")
    }

    /** Whether the button [tag] is mostly the accent fill (of the Light or Dark skin, whichever the test shows). */
    private fun ComposeUiTest.onAccentFill(tag: String): Boolean {
        val m = onNodeWithTag(tag).captureToImage().toPixelMap()
        val fills = listOf(accentFillFor(LightSkin.colors), accentFillFor(DarkSkin.colors))
        val n = (0 until m.height).sumOf { y -> (0 until m.width).count { x -> m[x, y] in fills } }
        return n > m.width * m.height / 2
    }

    private fun ComposeUiTest.listed(title: String) = onAllNodesWithTag("row-$title").fetchSemanticsNodes().isNotEmpty()

    private fun ComposeUiTest.enterPin(model: AppModel, pin: String) {
        click(model, "private-toggle")
        type("pin-current", pin)
        click(model, "pin-ok")
    }

    /** hub-app spec "Private contact": not listed without the PIN; shown once it is entered. */
    @Test
    fun aPrivateContactIsListedOnlyAfterThePin() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin("2580")
        show(model)
        assertTrue(listed("Ann Open"))
        assertFalse(listed("Dr Private"))
        onNodeWithTag("private-toggle").assertTextEquals("Private: hidden").assertIsOff()

        enterPin(model, "2581")
        onNodeWithTag("pin-message").assertTextEquals("Wrong PIN")
        assertFalse(listed("Dr Private"))
        click(model, "pin-cancel")

        enterPin(model, "2580") // the device's PIN, checked against the device's bytes
        assertTrue(listed("Dr Private"))
        assertEquals(0, onAllNodesWithTag("pin-dialog").fetchSemanticsNodes().size)
        onNodeWithTag("private-toggle").assertTextEquals("Private: shown").assertIsOn()
            .assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "On"))

        click(model, "private-toggle") // hides again
        assertFalse(listed("Dr Private"))
    }

    @Test
    fun withNoPinPrivateItemsShowAndTheToggleDoesNothing() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin(null)
        show(model)
        assertTrue(listed("Dr Private"))
        assertFalse(model.pinSet)
        onNodeWithTag("private-toggle").assertIsNotEnabled()
            .assert(SemanticsMatcher.expectValue(SemanticsProperties.Role, UiRole.Switch))
            .assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, "Set a PIN first (Tools, PIN\u2026)"))
        click(model, "private-toggle")
        assertTrue(listed("Dr Private"))
        assertEquals(0, onAllNodesWithTag("pin-dialog").fetchSemanticsNodes().size)
    }

    /** Wrong tries: five free, then a wait during which even the right PIN isn't checked (PimPin pinWaitMs). */
    @Test
    fun wrongTriesWaitLongerAsOnTheDevice() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin("2580")
        show(model)
        click(model, "private-toggle")
        repeat(Pin.FREE_TRIES) {
            type("pin-current", "1111")
            click(model, "pin-ok")
            onNodeWithTag("pin-message").assertTextEquals("Wrong PIN")
        }
        type("pin-current", "2580")
        click(model, "pin-ok")
        onNodeWithTag("pin-message").assertTextEquals("Too many wrong tries: wait and try again")
        assertFalse(listed("Dr Private"))
        now += 30_000
        type("pin-current", "2580")
        click(model, "pin-ok")
        assertTrue(listed("Dr Private"))
    }

    /** hub-app spec "PIN changed on the desktop": the device then hides private items until the new PIN. */
    @Test
    fun aPinChangedOnTheDesktopReachesTheDevice() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin("2580")
        show(model)
        pinMenu(model)
        click(model, "pin-change")
        type("pin-current", "2580")
        type("pin-new", "13579")
        type("pin-confirm", "13579")
        click(model, "pin-ok")
        assertEquals(0, onAllNodesWithTag("pin-dialog").fetchSemanticsNodes().size)
        assertFalse(listed("Dr Private")) // a new PIN hides them here too
        assertTrue(Pin.check(hub.store.pinValues(), "13579"))
        assertEquals(Pin.ITERATIONS, Pin.iterations(hub.store.pinValues().single()))

        // The device hides private items when a received PIN differs (C++ Sync.ReceivedPinChangeHidesPrivateItems)
        // and accepts the hub's form (PimPin.SharedPinFixtures); here: the bytes arrive and only the new PIN matches.
        val before = dev.store.pinValues()
        assertEquals(true, runSession(hub, dev).hub?.ok)
        val after = dev.store.pinValues()
        assertFalse(before.single().contentEquals(after.single()))
        assertTrue(Pin.check(after, "13579"))
        assertFalse(Pin.check(after, "2580"))

        enterPin(model, "13579")
        assertTrue(listed("Dr Private"))
    }

    /** A sync bringing a new PIN from the device hides private items again until it is entered. */
    @Test
    fun aSyncBringingANewPinHidesThemAgain() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin("2580")
        show(model)
        enterPin(model, "2580")
        assertTrue(listed("Dr Private"))

        assertTrue(dev.store.setPin(Pin.make("4321", SALT.reversedArray(), 100)))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        model.reload() // SessionDone does this in the app
        settle(model)
        assertFalse(listed("Dr Private"))
        onNodeWithTag("private-toggle").assertTextEquals("Private: hidden")
        enterPin(model, "2580")
        onNodeWithTag("pin-message").assertTextEquals("Wrong PIN")
        click(model, "pin-cancel")
        enterPin(model, "4321")
        assertTrue(listed("Dr Private"))
    }

    @Test
    fun setAndRemoveOnTheDesktop() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin(null)
        show(model)
        pinMenu(model)
        assertTrue(onAccentFill("pin-ok"), "16.2: OK is the accent button")
        type("pin-new", "123")
        type("pin-confirm", "123")
        click(model, "pin-ok")
        onNodeWithTag("pin-message").assertTextEquals("A PIN is 4 to 8 digits")
        type("pin-new", "1234")
        type("pin-confirm", "1243")
        click(model, "pin-ok")
        onNodeWithTag("pin-message").assertTextEquals("PINs don't match")
        type("pin-new", "1234")
        type("pin-confirm", "1234")
        click(model, "pin-ok")
        assertFalse(listed("Dr Private"))
        assertTrue(model.pinSet)

        pinMenu(model)
        click(model, "pin-remove")
        onNodeWithTag("pin-ok").assertTextEquals("Remove")
        assertFalse(onAccentFill("pin-ok"), "16.2: Remove stays a plain button")
        type("pin-current", "9999")
        click(model, "pin-ok")
        onNodeWithTag("pin-message").assertTextEquals("Wrong PIN")
        type("pin-current", "1234")
        click(model, "pin-ok")
        assertTrue(listed("Dr Private"))
        assertFalse(model.pinSet)
        assertTrue(hub.store.pinValues().isEmpty())
        // Removal syncs as "no PIN" (an empty area 13), which beats the device's own.
        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertTrue(dev.store.pinValues().isEmpty())
    }

    // 16.2 review: at the smallest window (960 x 600) no button label is cut in the PIN dialogs (set, show, the
    // choice, change and remove), in Classic and Native.
    @Test
    fun noButtonLabelIsCutInThePinDialogsClassic() {
        noButtonLabelIsCutInThePinDialogs(LightSkin)
    }

    @Test
    fun noButtonLabelIsCutInThePinDialogsNative() {
        noButtonLabelIsCutInThePinDialogs(NativeLightSkin)
    }

    private fun noButtonLabelIsCutInThePinDialogs(skin: Skin): Unit = runSkikoComposeUiTest(size = Size(960f, 600f)) {
        val model = syncedWithDevicePin(null)
        setContent { HubTheme(skin = skin) { HubApp(model) {} } }
        settle(model)
        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        pinMenu(model)
        assertEquals(emptyList(), cutButtonLabels(), "setting a PIN")
        type("pin-new", "1234")
        type("pin-confirm", "1234")
        click(model, "pin-ok")
        assertTrue(model.pinSet)
        click(model, "private-toggle")
        onNodeWithTag("pin-current").assertExists()
        assertEquals(emptyList(), cutButtonLabels(), "showing private items")
        click(model, "pin-cancel")
        pinMenu(model)
        onNodeWithTag("pin-change").assertExists()
        assertEquals(emptyList(), cutButtonLabels(), "the choice")
        click(model, "pin-change")
        assertEquals(emptyList(), cutButtonLabels(), "changing the PIN")
        click(model, "pin-cancel")
        pinMenu(model)
        click(model, "pin-remove")
        onNodeWithTag("pin-ok").assertTextEquals("Remove")
        assertEquals(emptyList(), cutButtonLabels(), "removing the PIN")
        click(model, "pin-cancel")
    }

    /** An unreadable PIN matches nothing; it is changed without it, as on the device (choosePin). */
    @Test
    fun anUnreadablePinHidesAndIsChangedWithoutIt() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin(null)
        assertTrue(hub.store.setPin(ByteArray(52) { 7 })) // the `stamps` fixture's unreadable form
        show(model)
        assertFalse(listed("Dr Private"))
        click(model, "private-toggle") // Show says why no PIN will do
        onNodeWithTag("pin-unreadable").assertIsDisplayed()
        click(model, "pin-cancel")
        pinMenu(model)
        onNodeWithText("The PIN can't be read; change or remove it").assertIsDisplayed()
        click(model, "pin-change")
        assertEquals(0, onAllNodesWithTag("pin-current").fetchSemanticsNodes().size)
        type("pin-new", "8642")
        type("pin-confirm", "8642")
        click(model, "pin-ok")
        enterPin(model, "8642")
        assertTrue(listed("Dr Private"))
    }

    // --- Review fixes ---

    /** Hiding private items (by hand, or by a new PIN) closes a private item left open, Copy with it. */
    @Test
    fun hidingClosesAPrivateItemLeftOpen() = runSkikoComposeUiTest(size = TALL_WINDOW) {
        val model = syncedWithDevicePin("2580")
        show(model)
        enterPin(model, "2580")
        // Made private in its window while shown: still picked once saved.
        onNodeWithTag("row-Ann Open").performMouseInput { doubleClick() }
        settle(model)
        click(model, "private")
        click(model, "contact-window-ok")
        assertEquals("Ann Open", model.selected?.title)
        click(model, "private-toggle") // hide
        assertEquals(null, model.selected)
        assertEquals(emptySet(), model.contactSelection)
        onNodeWithTag("tool-copy").assertIsNotEnabled()
        assertFalse(listed("Ann Open"))

        enterPin(model, "2580")
        click(model, "row-Dr Private")
        assertTrue(dev.store.setPin(Pin.make("4321", SALT, 100)))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        model.reload()
        settle(model)
        assertEquals(null, model.selected) // a new PIN hid it: closed too
    }

    /** Hiding clears the clipboard only if it still holds a private item's text Copy put there. */
    @Test
    fun hidingClearsPrivateTextCopied() = runSkikoComposeUiTest(size = TALL_WINDOW) {
        val board = object : ClipboardManager {
            var text: String? = null
            override fun getText() = text?.let { AnnotatedString(it) }
            override fun setText(annotatedString: AnnotatedString) { text = annotatedString.text }
        }
        val model = syncedWithDevicePin("2580")
        showWith(model, board)
        enterPin(model, "2580")
        click(model, "row-Dr Private")
        click(model, "tool-copy")
        assertTrue(board.text!!.startsWith("Dr Private"), board.text)
        click(model, "private-toggle")
        assertEquals("", board.text)

        enterPin(model, "2580")
        click(model, "row-Ann Open")
        click(model, "tool-copy") // not private: kept
        val open = board.text
        click(model, "private-toggle")
        assertEquals(open, board.text)

        enterPin(model, "2580")
        click(model, "row-Dr Private")
        click(model, "tool-copy")
        board.text = "something else" // replaced since: kept
        click(model, "private-toggle")
        assertEquals("something else", board.text)
    }

    /** A sync changing the PIN between the check and acting on it: nothing is shown or written for a PIN never entered. */
    @Test
    fun aPinChangedDuringTheCheckIsNotUsed() = runSkikoComposeUiTest(size = PIN_WINDOW) {
        val model = syncedWithDevicePin("2580")
        show(model)
        val other = Pin.make("4321", SALT, 100)!!
        model.afterPinCheck = { assertTrue(hub.store.setPin(other)) }
        enterPin(model, "2580")
        onNodeWithTag("pin-message").assertTextEquals("The PIN changed on another copy: enter the new one")
        assertFalse(listed("Dr Private")) // checked "2580", but the store now holds "4321"
        model.afterPinCheck = {}
        click(model, "pin-cancel")
        model.afterPinCheck = { assertTrue(hub.store.setPin(other)) }

        assertTrue(hub.store.setPin(Pin.make("2580", SALT, 100)))
        model.reload()
        settle(model)
        pinMenu(model)
        click(model, "pin-change")
        type("pin-current", "2580")
        type("pin-new", "11111")
        type("pin-confirm", "11111")
        click(model, "pin-ok")
        onNodeWithTag("pin-message").assertTextEquals("Not saved: the PIN changed on another copy")
        assertTrue(hub.store.pinValues().single().contentEquals(other))

        model.afterPinCheck = {}
        click(model, "pin-cancel")
        pinMenu(model)
        click(model, "pin-remove")
        model.afterPinCheck = { assertTrue(hub.store.setPin(null)) }
        type("pin-current", "4321")
        click(model, "pin-ok")
        onNodeWithTag("pin-message").assertTextEquals("Not saved: the PIN changed on another copy")
    }

    /** Wrong tries are kept across a restart (the device keeps them in RTC memory); time away counts. */
    @Test
    fun wrongTriesAreKeptAcrossARestart() {
        val dir = java.nio.file.Files.createTempDirectory("hub-pinwait").toFile()
        try {
            val file = java.io.File(dir, "pin-wait")
            syncedWithDevicePin("2580").close()
            fun AppModel.tryPin(pin: String): PinResult {
                var r: PinResult? = null
                showPrivate(pin) { r = it }
                awaitIdle()
                awaitIdle()
                return r!!
            }
            val first = model(file)
            repeat(Pin.FREE_TRIES) { assertEquals(PinResult.Wrong, first.tryPin("1111")) }
            first.close()
            assertTrue(file.exists())

            val second = model(file) // restarted: the wait goes on
            assertEquals(PinResult.Wait, second.tryPin("2580"))
            second.close()

            now += 30_000 // away for the wait
            val third = model(file)
            assertEquals(PinResult.Ok, third.tryPin("2580"))
            assertEquals(PinResult.Ok, model(file).tryPin("2580")) // the count was reset and kept
        } finally {
            dir.deleteRecursively()
        }
    }
}

