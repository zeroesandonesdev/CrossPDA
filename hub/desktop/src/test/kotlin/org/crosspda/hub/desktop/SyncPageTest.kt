package org.crosspda.hub.desktop

import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.test.isRoot
import org.crosspda.hub.desktop.ui.panels.SyncFocus
import org.crosspda.hub.desktop.ui.panels.SyncDialogs
import androidx.compose.runtime.remember
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.ui.test.captureToImage
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.semantics.SemanticsActions
import org.crosspda.hub.desktop.ui.components.accentFillFor
import org.crosspda.hub.desktop.ui.components.legibleText
import org.crosspda.hub.desktop.ui.skin.SkinStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.test.getBoundsInRoot
import org.crosspda.hub.desktop.ui.panels.SyncPanel
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.semantics.SemanticsProperties
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.SemanticsMatcher
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.ui.Modifier
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasScrollAction
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.performScrollToIndex
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.hasText
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performScrollTo
import androidx.compose.ui.test.runComposeUiTest
import org.crosspda.hub.net.CANCEL_CODES_DIFFER
import org.crosspda.hub.net.CANCEL_MALFORMED
import org.crosspda.hub.net.CANCEL_TIMEOUT
import org.crosspda.hub.net.CANCEL_USER
import org.crosspda.hub.net.DevicePairing
import org.crosspda.hub.net.DevicePairingEnd
import org.crosspda.hub.net.DeviceTlsSession
import org.crosspda.hub.net.DeviceWaiting
import org.crosspda.hub.net.HubEvent
import org.crosspda.hub.net.HubPorts
import org.crosspda.hub.net.HubServer
import org.crosspda.hub.net.PairingEvent
import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Pin
import org.crosspda.hub.store.Role
import org.crosspda.hub.sync.SessionResult
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.note
import org.crosspda.hub.sync.pair
import org.crosspda.hub.sync.runSession
import org.crosspda.hub.sync.syncedState
import java.io.File
import java.net.InetAddress
import java.time.ZoneOffset
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertTrue

/** Task 9.6: the Sync page against a real HubServer on localhost and the fake device. */
@OptIn(ExperimentalTestApi::class)
class SyncPageTest {
    private val hub = HubSide()
    private val logDir = kotlin.io.path.createTempDirectory("crosspda-synclog").toFile()
    private val sync = SyncController(zone = { ZoneOffset.UTC }, logFolder = logDir)
    private val events = ArrayList<HubEvent>()
    private val server = HubServer(hub.sync, "Desktop", CountingRandom(7), HubPorts(0, 0, 0), InetAddress.getLoopbackAddress()) {
        synchronized(events) { events += it }
        sync.onEvent(it)
    }
    private val folder = File("/hub")
    private val models = ArrayList<AppModel>()

    @AfterTest
    fun stop() {
        server.stop()
        models.forEach(::closeModel)
        sync.close()
        logDir.deleteRecursively()
    }

    private fun start() {
        server.start()
        sync.attach(server)
    }

    private fun ComposeUiTest.until(what: String, check: () -> Boolean) {
        try {
            waitUntil(timeoutMillis = 10_000) { check() }
        } catch (e: Throwable) {
            throw AssertionError("timed out waiting for $what", e)
        }
        waitForIdle()
    }

    private fun ComposeUiTest.shown(tag: String) = onAllNodesWithTag(tag).fetchSemanticsNodes().isNotEmpty()

    // Scrolled into view first when on the page (a dialog over the window has nothing to scroll).
    private fun ComposeUiTest.click(tag: String) = onNodeWithTag(tag).also { n -> runCatching { n.performScrollTo() } }.performClick()

    /** New, untitled notes; read under the store lock, as a session may be merging. */
    private fun untitled(): Int = synchronized(server.storeLock) {
        hub.store.itemsWithRole(Role.NOTE).count { hub.store.item(it)!!.title.isEmpty() }
    }

    // The window scrolls the page (HubApp's Sync panel).
    /** The page alone, with its dialog over it as the window draws it. */
    private fun ComposeUiTest.showPage() = setContent {
        HubTheme {
            // As Main does once the window is composed: a read published during the first composition is drawn.
            LaunchedEffect(sync) { sync.windowShown() }
            val focus = remember { SyncFocus() }
            Box(Modifier.fillMaxSize()) {
                Column(Modifier.verticalScroll(rememberScrollState())) { SyncPanel(sync, focus = focus) }
                SyncDialogs(sync, focus)
            }
        }
    }

    @Test
    fun pairingWithMatchingCodesListsTheDevice() = runComposeUiTest {
        start()
        showPage()
        onNodeWithTag("no-devices").assertIsDisplayed()
        click("pair-open")
        until("the waiting step") { shown("pair-waiting") }

        val dev = FakeDevice()
        val device = DevicePairing(server.pairingPort, dev)
        val code = device.code.get(10, TimeUnit.SECONDS)
        until("the code") { shown("pair-code") }
        onNodeWithTag("pair-code").assertTextEquals(code.chunked(3).joinToString(" "))
        onNodeWithText("Pairing with X4 Pro. Check the device shows this code:").assertIsDisplayed()

        click("pair-confirm")
        assertEquals(DevicePairingEnd.Paired, device.end.get(10, TimeUnit.SECONDS))
        until("the paired device") { shown("device-X4 Pro") }
        onNodeWithTag("pairing-note").assertTextEquals("Paired with X4 Pro")
        onNodeWithTag("last-sync-X4 Pro").assertTextEquals("Never synced")
        // Done, as on the device: the pairing port closes.
        until("pairing closed") { shown("pair-open") }
        assertFalse(server.pairingOpen)
        assertEquals(dev.pairingId, hub.peers.pairings.values.single().id)
    }

    @Test
    fun codesThatDifferStoreNothing() = runComposeUiTest {
        start()
        showPage()
        click("pair-open")
        until("the waiting step") { shown("pair-waiting") }
        val device = DevicePairing(server.pairingPort, FakeDevice())
        device.code.get(10, TimeUnit.SECONDS)
        until("the code") { shown("pair-code") }

        click("pair-differ")
        assertEquals(DevicePairingEnd.Cancelled(CANCEL_CODES_DIFFER), device.end.get(10, TimeUnit.SECONDS))
        until("the outcome") { shown("pairing-note") }
        onNodeWithTag("pairing-note").assertTextEquals("The codes did not match. Not paired.")
        // Still open for another try, with nothing stored.
        assertTrue(shown("pair-waiting"))
        assertTrue(hub.peers.pairings.isEmpty())
        onNodeWithTag("no-devices").assertIsDisplayed()
    }

    @Test
    fun aDeviceThatDropsAfterConfirmingDoesNotLeaveThePageWaiting() = runComposeUiTest {
        start()
        showPage()
        click("pair-open")
        until("the waiting step") { shown("pair-waiting") }
        val confirmed = CountDownLatch(1)
        val dev = FakeDevice()
        val device = DevicePairing(server.pairingPort, dev, beforeConfirm = { confirmed.await(10, TimeUnit.SECONDS) }, dropAfterConfirm = true)
        device.code.get(10, TimeUnit.SECONDS)
        until("the code") { shown("pair-code") }
        click("pair-confirm")
        until("confirming") { shown("pair-confirming") }
        assertTrue(shown("pair-stop"))
        // The device sends its Confirm, then drops before the hub's reaches it.
        confirmed.countDown()
        assertEquals(DevicePairingEnd.Lost, device.end.get(10, TimeUnit.SECONDS))
        until("pairing over") { shown("pair-open") }
        assertFalse(shown("pair-confirming"))
        // Whether the hub's last write failed or not depends on timing: either way it says so and keeps the pairing.
        val note = sync.pairingNote
        assertTrue(note == "Paired with X4 Pro" || note.startsWith("Saved the pairing with X4 Pro, but"), note)
        until("the device") { shown("device-X4 Pro") }
        assertEquals(1, hub.peers.pairings.size)
    }

    @Test
    fun pairingEndsSayWhoEndedThem() {
        assertEquals("Pairing was cancelled.", describePairingEnd(PairingEvent.Cancelled(CANCEL_USER, false)))
        assertEquals("Pairing was cancelled on the device.", describePairingEnd(PairingEvent.Cancelled(CANCEL_USER, true)))
        assertEquals("The codes did not match. Not paired.", describePairingEnd(PairingEvent.Cancelled(CANCEL_CODES_DIFFER, false)))
        assertEquals("The device says the codes did not match. Not paired.", describePairingEnd(PairingEvent.Cancelled(CANCEL_CODES_DIFFER, true)))
        assertEquals("Could not save the pairing. Try again.", describePairingEnd(PairingEvent.Cancelled(CANCEL_USER, false, saveFailed = true)))
        assertEquals("Pairing timed out.", describePairingEnd(PairingEvent.Cancelled(CANCEL_TIMEOUT, false)))
        assertEquals("The device stopped pairing. Try again.", describePairingEnd(PairingEvent.Cancelled(CANCEL_MALFORMED, true)))
    }

    @Test
    fun aSyncShowsItsResultOnTheDevice() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        check(dev.store.createItem(note("From the device")))
        start()
        showPage()
        until("the device") { shown("device-X4 Pro") }
        onNodeWithTag("last-sync-X4 Pro").assertTextEquals("Never synced")

        DeviceTlsSession(server.sessionPort, dev, hub.peers.pairings[dev.pairingId]!!.key).run()
        until("the result") { shown("outcome-X4 Pro") }
        onNodeWithText("Sync finished. Sent 0, received 1", substring = true).assertIsDisplayed()
        // The time of the last sync comes from the sync file, so it is there after a restart too.
        val lastSession = hub.peers.pairings[dev.pairingId]!!.lastSession!!
        until("the last sync time") { onAllNodesWithTag("last-sync-X4 Pro").fetchSemanticsNodes().isNotEmpty() && sync.devices.single().lastSyncMs != null }
        onNodeWithTag("last-sync-X4 Pro").assertTextEquals("Last sync: ${sync.time(lastSession)}")
        assertEquals(syncedState(hub.store), syncedState(dev.store))
    }

    @Test
    fun removingAPairingAsksFirst() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        start()
        showPage()
        until("the device") { shown("device-X4 Pro") }

        click("remove-X4 Pro")
        onNodeWithText("Remove pairing with X4 Pro?").assertIsDisplayed()
        onNodeWithText("This device will need pairing again to sync.").assertIsDisplayed()
        click("remove-no")
        waitForIdle()
        assertFalse(shown("remove-confirm"))
        assertEquals(1, hub.peers.pairings.size)

        click("remove-X4 Pro")
        click("remove-yes")
        until("the device gone") { !shown("device-X4 Pro") }
        assertTrue(hub.peers.pairings.isEmpty())
        onNodeWithTag("no-devices").assertIsDisplayed()
    }

    // 16.9 review: the Remove question is on the window's dialog layer (the frame's keys wait while it is
    // open); Cancel or Escape gives the focus back to that device's Remove button, Remove pairing to
    // Pair a device...
    @Test
    fun theRemoveQuestionGivesTheFocusBack() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        until("the device") { shown("device-X4 Pro") }

        click("remove-X4 Pro")
        onNodeWithTag("remove-confirm").assertIsDisplayed()
        // One dialog layer: no popup over the window.
        assertEquals(1, onAllNodes(isRoot()).fetchSemanticsNodes().size)
        click("remove-no")
        until("the focus on Remove") { focusedTag() == "remove-X4 Pro" }

        click("remove-X4 Pro")
        onNodeWithTag("remove-confirm").performKeyInput { pressKey(Key.Escape) }
        until("the focus on Remove after Escape") { focusedTag() == "remove-X4 Pro" }
        assertFalse(shown("remove-confirm"))
        assertEquals(1, hub.peers.pairings.size)

        click("remove-X4 Pro")
        click("remove-yes")
        until("the device gone") { !shown("device-X4 Pro") }
        until("the focus on Pair a device") { focusedTag() == "pair-open" }
        assertTrue(hub.peers.pairings.isEmpty())
    }

    // 16.2 review: at the smallest window (960 x 600) no button label on the Sync page is cut short: the pairing
    // code's row of four, the paired device's row and its Remove question, in Classic and Native.
    @Test
    fun noButtonLabelIsCutAtTheSmallestWindowClassic() {
        noButtonLabelIsCut(LightSkin)
    }

    @Test
    fun noButtonLabelIsCutAtTheSmallestWindowNative() {
        noButtonLabelIsCut(NativeLightSkin)
    }

    private fun noButtonLabelIsCut(skin: Skin): Unit = androidx.compose.ui.test.v2.runSkikoComposeUiTest(size = Size(960f, 600f)) {
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme(skin = skin) { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        waitForIdle()
        assertEquals(emptyList(), cutButtonLabels(), "the Sync page")
        click("pair-open")
        until("the waiting step") { shown("pair-waiting") }
        val device = DevicePairing(server.pairingPort, FakeDevice())
        device.code.get(10, TimeUnit.SECONDS)
        until("the code") { shown("pair-code") }
        assertEquals(emptyList(), cutButtonLabels(), "the pairing code")
        click("pair-confirm")
        assertEquals(DevicePairingEnd.Paired, device.end.get(10, TimeUnit.SECONDS))
        until("the paired device") { shown("device-X4 Pro") }
        assertEquals(emptyList(), cutButtonLabels(), "the paired device")
        click("remove-X4 Pro")
        waitForIdle()
        assertEquals(emptyList(), cutButtonLabels(), "the Remove question")
        click("remove-no")
        waitForIdle()
    }

    // 16.9: the Sync page's sections as the mock-up, at 960 x 600 in Classic and Native: Paired devices (Pair a device...
    // at the right), Sync log ("last 100 syncs" at the right), Backup (Back up... and Restore... at the right), then This
    // computer last; a device row's dot and Sync now (the accent only while it waits); Remove asks in a dialog, and
    // Cancel or Escape keeps the pairing; a failed log result is in the today colour.
    @Test
    fun theSectionsAsTheMockUpClassic() = sectionsAsTheMockUp(LightSkin)

    @Test
    fun theSectionsAsTheMockUpNative() = sectionsAsTheMockUp(NativeLightSkin)

    private fun sectionsAsTheMockUp(skin: Skin): Unit = androidx.compose.ui.test.v2.runSkikoComposeUiTest(size = Size(960f, 600f)) {
        val c = skin.colors
        val dev = FakeDevice()
        pair(hub, dev)
        SyncLogFile(File(logDir, SYNC_LOG_FILE)).write(
            listOf(
                SyncLogEntry(2000L, "X4 Pro", StartedBy.Device, 0, 0, 0, 0, false, "The connection was lost. Sync again to finish.", emptyList()),
                SyncLogEntry(1000L, "X4 Pro", StartedBy.Device, 1, 2, 0, 0, true, "Done", emptyList()),
            ),
        )
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme(skin = skin) { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        until("the device and the log") { shown("device-X4 Pro") && sync.log.size == 2 }
        fun box(tag: String) = onNodeWithTag(tag).getBoundsInRoot()
        // The sections in order, This computer last.
        // (Unclipped: the page scrolls, and This computer may be below the window.)
        val order = listOf("sync-devices", "sync-log-section", "backup-section", "this-computer").map { tag ->
            onNodeWithTag(tag).fetchSemanticsNode().let { n -> n.positionInRoot.y to n.positionInRoot.y + n.size.height }
        }
        for (i in 1 until order.size) assertTrue(order[i].first >= order[i - 1].second, "section $i after the one before: $order")
        // Each header's button or note at its right, on the title's line.
        for ((section, right) in listOf("sync-devices" to "pair-open", "sync-log-section" to "sync-log-reach", "backup-section" to "restore")) {
            val title = box("$section-title")
            val at = box(right)
            assertTrue(at.left > title.left && at.top < title.bottom + 8.dp && box(section).right - at.right < 16.dp, "$right at the right of $section: $title $at")
        }
        assertTrue(box("backup").right <= box("restore").left, "Back up... then Restore...")
        // Not connected: a faint dot, Sync now greyed and not the accent.
        onNodeWithTag("state-X4 Pro").assertTextEquals("Not connected")
        fun centre(tag: String) = onNodeWithTag(tag).captureToImage().toPixelMap().let { m -> m[m.width / 2, m.height / 2] }
        fun inside(tag: String) = onNodeWithTag(tag).captureToImage().toPixelMap().let { m -> m[m.width / 2, 3] }
        assertEquals(c.faint, centre("dot-X4 Pro"))
        onNodeWithTag("sync-now-X4 Pro").assertIsNotEnabled()
        assertTrue(inside("sync-now-X4 Pro") !in setOf(c.accent, accentFillFor(c)), "Sync now is plain while nothing waits")
        // Waiting: the accent dot, and Sync now the accent button.
        val w = DeviceWaiting(server.sessionPort, dev, hub.peers.pairings[dev.pairingId]!!.key)
        try {
            until("waiting") { model.deviceWaiting }
            onNodeWithTag("state-X4 Pro").assertTextEquals("Waiting")
            assertEquals(c.accent, centre("dot-X4 Pro"))
            onNodeWithTag("sync-now-X4 Pro").assertIsEnabled()
            assertTrue(inside("sync-now-X4 Pro") in setOf(c.accent, accentFillFor(c)), "Sync now is the accent button while the device waits")
        } finally {
            w.close()
        }
        until("not waiting") { !model.deviceWaiting }
        assertTrue(inside("sync-now-X4 Pro") !in setOf(c.accent, accentFillFor(c)), "plain again")
        // The failed entry's result in the today colour (legible on the section's fill), the other in the text colour.
        fun color(tag: String): androidx.compose.ui.graphics.Color {
            val out = mutableListOf<androidx.compose.ui.text.TextLayoutResult>()
            onNodeWithTag(tag, useUnmergedTree = true).fetchSemanticsNode().config[SemanticsActions.GetTextLayoutResult].action!!.invoke(out)
            return out.single().layoutInput.style.color
        }
        val failed = sync.log.single { !it.entry.ok }.key
        val done = sync.log.single { it.entry.ok }.key
        val fill = if (skin.style == SkinStyle.Fluent) c.sidebar.compositeOver(c.background) else c.background
        assertEquals(legibleText(c.today, fill, c), color("sync-log-result-$failed"))
        assertEquals(c.text, color("sync-log-result-$done"))
        // Remove asks in a dialog over the window; Cancel keeps the pairing, and so does Escape.
        click("remove-X4 Pro")
        onNodeWithTag("remove-confirm").assertIsDisplayed()
        onNodeWithTag("remove-confirm-title").assertTextEquals("Remove pairing with X4 Pro?")
        val check = controlProblems("remove-confirm")
        assertTrue(check.visited >= 2 && check.problems.isEmpty(), check.problems.joinToString())
        assertEquals(emptyList(), cutButtonLabels())
        click("remove-no")
        waitForIdle()
        assertFalse(shown("remove-confirm"))
        click("remove-X4 Pro")
        onNodeWithTag("remove-confirm").performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        assertFalse(shown("remove-confirm"))
        sync.awaitIdle()
        assertEquals(1, hub.peers.pairings.size)
        onNodeWithTag("device-X4 Pro").assertExists()
        // This computer: the ports the hub listens on and the store folder.
        val (discovery, session, pairing) = sync.ports
        onNodeWithTag("ports").assertTextEquals("Ports: UDP $discovery (finding), TCP $session (sync), TCP $pairing (pairing)")
        onNodeWithTag("store-folder").assertTextEquals("Store folder: ${folder.path}")
        for (line in listOf("addresses", "ports", "store-folder")) {
            onNode(hasTestTag(line) and hasAnyAncestor(hasTestTag("this-computer"))).assertExists()
        }
        // The page's controls have a role and a name.
        for (part in listOf("sync-devices", "backup-section")) {
            val p = controlProblems(part)
            assertTrue(p.visited >= 2 && p.problems.isEmpty(), "$part: " + p.problems.joinToString())
        }
    }

    /** A session that starts while the window is first composed still makes the editor read-only. */
    @Test
    fun aSessionStartedDuringTheFirstCompositionIsShown() = runComposeUiTest {
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        var first = true
        setContent {
            if (first) {
                first = false
                // From a network thread, as the server sends it, landing mid-composition.
                kotlin.concurrent.thread { sync.onEvent(HubEvent.SessionStarted()) }.join()
            }
            HubTheme { HubWindow(model, sync, folder) }
        }
        model.awaitIdle()
        waitForIdle()
        until("the running state") { model.syncRunning }
        onNodeWithText("Sync running: editing waits").assertIsDisplayed()
        sync.onEvent(HubEvent.SessionEnded)
        until("the session's end") { !model.syncRunning }
    }

    @Test
    fun editsWaitForASessionThenShow() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        sync.onSessionDone = { model.reload() }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()

        // The device's Hello: the session holds the store until it ends.
        val session = DeviceTlsSession(server.sessionPort, dev, hub.peers.pairings[dev.pairingId]!!.key)
        session.start()
        until("the running state") { model.syncRunning }
        onNodeWithText("Sync running: editing waits").assertIsDisplayed()
        assertFalse(model.editable)
        // An edit made meanwhile (the model doesn't gate on the flag) waits in HubSync's queue.
        model.createItem(Role.NOTE)
        model.awaitIdle()
        assertTrue(hub.sync.busy)
        assertEquals(0, untitled())

        session.finish()
        until("the session's end") { !model.syncRunning }
        until("the edit written") { untitled() == 1 }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("row-(untitled)").assertIsDisplayed()
        synchronized(events) {
            val order = events.filter { it is HubEvent.SessionStarted || it is HubEvent.SessionEnded || it is HubEvent.SessionDone }.map { it::class.simpleName }
            assertEquals(listOf("SessionStarted", "SessionEnded", "SessionDone"), order)
        }
    }

    @Test
    fun aShortSessionStillReportsStartAndEnd() {
        // Sessions shorter than any poll: the events still come, in order.
        val dev = FakeDevice()
        pair(hub, dev)
        start()
        DeviceTlsSession(server.sessionPort, dev, hub.peers.pairings[dev.pairingId]!!.key).run()
        val deadline = System.currentTimeMillis() + 10_000
        while (synchronized(events) { events.none { it is HubEvent.SessionDone } } && System.currentTimeMillis() < deadline) Thread.sleep(20)
        val kinds = synchronized(events) { events.map { it::class.simpleName } }
        assertTrue(kinds.indexOf("SessionStarted") in 0 until kinds.indexOf("SessionEnded"), "$kinds")
        assertTrue(kinds.indexOf("SessionEnded") < kinds.indexOf("SessionDone"), "$kinds")
        assertFalse(sync.running)
    }

    // --- Redesign group 8: device state, the sync log and the status bar ---

    /** A device's sync is logged (named as paired, started by the device), its row shows Syncing meanwhile, and the status bar gives the last sync. */
    @Test
    fun aSyncIsLoggedAndTheStatusBarShowsIt() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        check(dev.store.createItem(note("From the device")))
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        until("the device") { shown("device-X4 Pro") }
        onNodeWithTag("state-X4 Pro").assertTextEquals("Not connected")
        onNodeWithTag("sync-now-X4 Pro").assertIsNotEnabled()
        onNodeWithTag("sync-page-hint").assertTextEquals(SYNC_NOW_HINT)
        onNodeWithTag("sync-log-empty").assertExists()
        onNodeWithTag("status-sync").assertTextEquals("No device waiting")

        val session = DeviceTlsSession(server.sessionPort, dev, hub.peers.pairings[dev.pairingId]!!.key)
        session.start()
        until("the running state") { model.syncRunning }
        onNodeWithTag("state-X4 Pro").assertTextEquals("Syncing")
        onNodeWithTag("sync-running").assertTextEquals("Syncing with X4 Pro")
        onNodeWithTag("busy-bar").assertExists()
        session.finish()
        until("the log entry") { sync.log.isNotEmpty() }
        sync.awaitIdle()
        val e = sync.log.single().entry
        assertEquals("X4 Pro", e.device)
        assertEquals(StartedBy.Device, e.startedBy)
        assertEquals(listOf(0, 1, 0), listOf(e.sent, e.received, e.conflicts))
        assertEquals("Done", e.result)
        until("the log row") { shown("sync-log-row-1") }
        onNodeWithTag("state-X4 Pro").assertTextEquals("Not connected")
        val lastSession = hub.peers.pairings[dev.pairingId]!!.lastSession!!
        until("the status bar") { model.lastSync != null }
        onNodeWithTag("status-sync").assertTextEquals("No device waiting \u00b7 last sync ${sync.shortTime(lastSession)}")

        // Kept in the store folder: the next start reads it.
        val again = SyncController(zone = { ZoneOffset.UTC }, logFolder = logDir)
        try {
            assertTrue(again.log.isEmpty()) // not opened until the hub runs (the folder is locked)
            again.attach(server)
            again.awaitIdle()
            assertEquals(listOf(e), again.log.map { it.entry })
        } finally {
            again.close()
        }
    }

    /** hub-app "Log entry after a sync": the entry's counts, and choosing it lists its conflict notes (not hidden private ones); a double-click opens one. */
    @Test
    fun choosingALogEntryListsItsConflictNotes() = runComposeUiTest {
        val shown = Item(title = "Kitchen fixes (conflict)", roles = Role.NOTE)
        val secret = Item(title = "Secret (conflict)", roles = Role.NOTE, isPrivate = true)
        val gone = Item(title = "Deleted (conflict)", roles = Role.NOTE)
        check(hub.store.ensureDefaultNotebook("Inbox"))
        for (n in listOf(shown, secret, gone)) check(hub.store.createItem(n))
        check(hub.store.deleteItem(gone.id))
        check(hub.store.setPin(Pin.make("2580", ByteArray(Pin.SALT_SIZE) { 1 }, 100))) // private items hidden
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        sync.onEvent(HubEvent.SessionDone(SessionResult(ok = false), "/192.168.1.5:50123")) // Wi-Fi lost
        sync.onEvent(
            HubEvent.SessionDone(
                SessionResult(ok = true, sent = 3, merged = 1, conflicts = 3, conflictNoteIds = listOf(shown.id, secret.id, gone.id)),
                "/192.168.1.5:50124",
            ),
        )
        sync.awaitIdle()
        until("both rows") { shown("sync-log-row-2") }
        assertEquals(listOf("Done", "The connection was lost. Sync again to finish."), sync.log.map { it.entry.result })
        assertEquals("192.168.1.5", sync.log.first().entry.device) // no pairing named it
        onNodeWithText("The connection was lost. Sync again to finish.").assertExists()

        click("sync-log-row-2") // the newest
        model.awaitIdle()
        until("the notes") { shown("log-notes-row-${shown.id}") }
        assertFalse(shown("log-notes-row-${secret.id}"))
        assertFalse(shown("log-notes-row-${gone.id}"))
        onNodeWithTag("log-notes-row-${shown.id}").performScrollTo().performMouseInput { doubleClick() }
        model.awaitIdle()
        until("the note open") { model.section == Section.Notes }
        assertEquals(shown.id, model.selected?.id)
    }

    /** The status bar has the last sync as soon as the window opens, before the Sync page is visited. */
    @Test
    fun theStatusBarShowsTheLastSyncAtStartup() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        assertEquals(true, runSession(hub, dev).hub?.ok)
        val lastSession = hub.peers.pairings[dev.pairingId]!!.lastSession!!
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        start()
        until("the last sync") { model.lastSync != null }
        assertEquals(Section.Notes, model.section)
        onNodeWithTag("status-sync").assertTextEquals("No device waiting \u00b7 last sync ${sync.shortTime(lastSession)}")
    }

    // --- Redesign group 9: waiting devices and Sync now ---

    /** hub-app "Desktop-started sync": a waiting device shows as Waiting; the toolbar's Sync now syncs it, the log says Sync now, and it can wait again. */
    @Test
    fun desktopStartedSync() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        check(hub.store.createItem(note("From the desktop")))
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        until("the device") { shown("device-X4 Pro") }
        val key = hub.peers.pairings[dev.pairingId]!!.key

        val w = DeviceWaiting(server.sessionPort, dev, key)
        try {
            until("waiting") { model.deviceWaiting }
            onNodeWithTag("state-X4 Pro").assertTextEquals("Waiting")
            onNodeWithTag("status-sync").assertTextEquals("X4 Pro waiting")
            onNodeWithTag("tool-sync").assertTextEquals("Sync now", "\u00b7 X4 Pro waiting")
            onNodeWithTag("sync-page-hint").assertDoesNotExist()
            onNodeWithTag("sync-now-X4 Pro").assertIsEnabled()
            onNodeWithTag("tool-sync").assertIsEnabled().performClick()
            assertTrue(w.syncOnGo(), "the device got Go")
            assertTrue(w.awaitClosed())
        } finally {
            w.close()
        }
        until("the log entry") { sync.log.isNotEmpty() }
        sync.awaitIdle()
        val e = sync.log.single().entry
        assertEquals(StartedBy.SyncNow, e.startedBy)
        assertEquals("Done", e.result)
        assertEquals(syncedState(hub.store), syncedState(dev.store))
        until("not waiting") { !model.deviceWaiting }
        onNodeWithTag("state-X4 Pro").assertTextEquals("Not connected")
        onNodeWithTag("tool-sync").assertIsNotEnabled()

        // The device waits again; its own row's Sync now syncs it too.
        check(hub.store.createItem(note("Second desktop edit")))
        val again = DeviceWaiting(server.sessionPort, dev, key)
        try {
            until("waiting again") { sync.stateOf(sync.devices.single()) == DeviceState.Waiting }
            click("sync-now-X4 Pro")
            assertTrue(again.syncOnGo())
        } finally {
            again.close()
        }
        until("the second entry") { sync.log.size == 2 }
        assertEquals(syncedState(hub.store), syncedState(dev.store))
    }

    /** 16.2 review: a device's name has its control, format and separator characters taken out wherever it is shown. */
    @Test
    fun aWaitingDevicesNameIsCleaned() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        val pairing = hub.peers.pairings[dev.pairingId]!!
        val raw = " \u202EX4\u200B Pro\u2028"
        check(hub.peers.putPairing(pairing.copy(peerName = raw)))
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        val w = DeviceWaiting(server.sessionPort, dev, pairing.key)
        try {
            until("waiting") { model.deviceWaiting }
            assertEquals(listOf("X4 Pro"), model.waitingDevices)
            onNodeWithTag("status-sync").assertTextEquals("X4 Pro waiting")
            onNodeWithTag("tool-sync").assertTextEquals("Sync now", "\u00b7 X4 Pro waiting")
        } finally {
            w.close()
        }
        // The Sync page's device card and the Remove question show it cleaned too; tags keep the stored name.
        onNodeWithTag("section-Sync").performClick()
        until("the device") { shown("device-$raw") }
        onNode(hasText("X4 Pro") and hasAnyAncestor(hasTestTag("device-$raw"))).assertIsDisplayed()
        click("remove-$raw")
        waitForIdle()
        onNodeWithText("Remove pairing with X4 Pro?").assertIsDisplayed()
        click("remove-no")
        waitForIdle()
    }

    /** hub-app "No device waiting": Sync now is greyed and says how to make the device wait; F9 says it too. */
    @Test
    fun noDeviceWaiting() = runComposeUiTest {
        val dev = FakeDevice()
        pair(hub, dev)
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        // The greyed button's reason (its tooltip) says how to make the device wait.
        onNodeWithTag("tool-sync").assertIsNotEnabled()
            .assert(SemanticsMatcher.expectValue(SemanticsProperties.StateDescription, SYNC_NOW_HINT))
        onNodeWithTag("sync-hint").assertDoesNotExist()
        model.onSyncNow()
        assertEquals(0, server.waiting.size)
        assertFalse(synchronized(events) { events.any { it is HubEvent.SessionStarted } })
    }

    /** The log table's scrolling list (rows off screen aren't composed). */
    private fun ComposeUiTest.logTable() = onNode(hasScrollAction() and hasAnyAncestor(hasTestTag("sync-log")))

    /** With the log full, a new entry doesn't move the chosen entry; the chosen one dropping off clears the choice. */
    @Test
    fun theChosenEntryStaysChosenAsTheLogFills() = runComposeUiTest {
        check(hub.store.ensureDefaultNotebook("Inbox"))
        val kept = Item(title = "Kept (conflict)", roles = Role.NOTE)
        val oldest = Item(title = "Oldest (conflict)", roles = Role.NOTE)
        check(hub.store.createItem(kept))
        check(hub.store.createItem(oldest))
        // A full log: entry n has sent = n; entry 50 and entry 1 name a conflict note each.
        SyncLogFile(File(logDir, SYNC_LOG_FILE)).write(
            (SYNC_LOG_MAX downTo 1).map { n ->
                val notes = when (n) { 50 -> listOf(kept.id); 1 -> listOf(oldest.id); else -> emptyList() }
                SyncLogEntry(n * 1000L, "X4 Pro", StartedBy.Device, n, 0, notes.size, 0, true, "Done", notes)
            },
        )
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        until("the full log") { sync.log.size == SYNC_LOG_MAX }
        val key50 = sync.log.single { it.entry.sent == 50 }.key
        logTable().performScrollToIndex(sync.log.indexOfFirst { it.key == key50 })
        waitForIdle()
        click("sync-log-row-$key50")
        model.awaitIdle()
        until("its note") { shown("log-notes-row-${kept.id}") }

        val oldestKey = sync.log.last().key
        sync.onEvent(HubEvent.SessionDone(SessionResult(ok = true, sent = 101), "/192.168.1.5:50123"))
        sync.awaitIdle()
        until("the new entry") { sync.log.first().entry.sent == 101 }
        waitForIdle()
        model.awaitIdle()
        waitForIdle()
        assertTrue(shown("log-notes-row-${kept.id}"), "entry 50 is still the one chosen")

        assertFalse(sync.log.any { it.key == oldestKey }) // entry 1 fell off
        val key2 = sync.log.single { it.entry.sent == 2 }.key
        logTable().performScrollToIndex(sync.log.lastIndex)
        waitForIdle()
        click("sync-log-row-$key2")
        model.awaitIdle()
        waitForIdle()
        assertFalse(shown("log-notes-row-${kept.id}"))
        sync.onEvent(HubEvent.SessionDone(SessionResult(ok = true, sent = 102), "/192.168.1.5:50124"))
        sync.awaitIdle()
        until("entry 2 gone") { sync.log.none { it.key == key2 } }
        waitForIdle()
        assertFalse(shown("sync-log-row-$key2"))
        assertFalse(shown("log-notes"))
    }

    /** An entry whose note IDs were capped says how many the log kept. */
    @Test
    fun aCappedEntrySaysHowManyItKept() = runComposeUiTest {
        check(hub.store.ensureDefaultNotebook("Inbox"))
        val n = Item(title = "One (conflict)", roles = Role.NOTE)
        check(hub.store.createItem(n))
        start()
        val model = AppModel(hub.store, server.storeLock, hub.sync).also { models += it }
        setContent { HubTheme { HubWindow(model, sync, folder) } }
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("section-Sync").performClick()
        sync.onEvent(HubEvent.SessionDone(SessionResult(ok = true, conflicts = 250, conflictNoteIds = listOf(n.id) + List(249) { i -> org.crosspda.hub.store.RecordId(ByteArray(16) { b -> (i + b + 1).toByte() }) }), "/192.168.1.5:1"))
        sync.awaitIdle()
        until("the row") { sync.log.isNotEmpty() }
        click("sync-log-row-${sync.log.single().key}")
        model.awaitIdle()
        waitForIdle()
        onNodeWithTag("log-notes-capped").assertTextEquals("The log keeps the first $SYNC_LOG_NOTES_MAX of 250; all are in the Conflicts notebook.")
    }
}
