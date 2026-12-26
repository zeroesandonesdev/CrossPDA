package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.skin.HubTheme
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextEquals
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
import org.crosspda.hub.net.HubEvent
import org.crosspda.hub.net.HubPorts
import org.crosspda.hub.net.HubServer
import org.crosspda.hub.net.PairingEvent
import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.Role
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.note
import org.crosspda.hub.sync.pair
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
    private val sync = SyncController(zone = { ZoneOffset.UTC })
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
        models.forEach { it.close() }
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

    private fun ComposeUiTest.click(tag: String) = onNodeWithTag(tag).performScrollTo().performClick()

    /** New, untitled notes; read under the store lock, as a session may be merging. */
    private fun untitled(): Int = synchronized(server.storeLock) {
        hub.store.itemsWithRole(Role.NOTE).count { hub.store.item(it)!!.title.isEmpty() }
    }

    private fun ComposeUiTest.showPage() = setContent { HubTheme { SyncPage(sync, folder) } }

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
                kotlin.concurrent.thread { sync.onEvent(HubEvent.SessionStarted) }.join()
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
}
