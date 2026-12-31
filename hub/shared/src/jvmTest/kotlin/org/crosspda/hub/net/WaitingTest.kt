package org.crosspda.hub.net

import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.sync.ABORT_CANCELLED
import org.crosspda.hub.sync.ABORT_PROTOCOL_ERROR
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.Msg
import org.crosspda.hub.sync.note
import org.crosspda.hub.sync.pair
import org.crosspda.hub.sync.syncedState
import java.net.InetAddress
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

// Waiting devices and Sync now over localhost (protocol "Waiting for the
// desktop", hub-desktop-redesign design D13). The hub's wall clock is a fake
// one: the timeout tests move it.
class WaitingTest {
    private val hub = HubSide()
    private val events = LinkedBlockingQueue<HubEvent>()
    private val server = HubServer(hub.sync, "Desktop", CountingRandom(7), HubPorts(0, 0, 0), InetAddress.getLoopbackAddress()) { events += it }
    private val open = ArrayList<DeviceWaiting>()

    @AfterTest
    fun stop() {
        open.forEach { it.close() }
        server.stop()
    }

    private inline fun <reified T : HubEvent> next(): T {
        while (true) {
            val e = events.poll(10, TimeUnit.SECONDS) ?: error("no ${T::class.simpleName}")
            if (e is T) return e
        }
    }

    private fun device(seed: Int, idByte: Int) = FakeDevice(seed = seed).also { pair(hub, it, idByte) }

    private fun waitWith(dev: FakeDevice, sendWait: Boolean = true) =
        DeviceWaiting(server.sessionPort, dev, hub.peers.pairings[dev.pairingId]!!.key, sendWait).also { open += it }

    private fun waitFor(what: String, f: () -> Boolean) {
        val until = System.currentTimeMillis() + 10_000
        while (!f()) {
            check(System.currentTimeMillis() < until) { "timed out: $what" }
            Thread.sleep(20)
        }
    }

    @Test
    fun goThenHelloRunsANormalSessionAndWaitingHoldsNoLock() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        assertEquals(dev.pairingId, next<HubEvent.WaitingStarted>().pairingId)
        assertEquals(setOf(dev.pairingId), server.waiting)

        // Waiting is not a sync: an edit on the desktop is written at once.
        assertFalse(hub.sync.busy)
        var wrote = false
        hub.sync.edit { wrote = it.createItem(note("While waiting")) }
        assertTrue(wrote, "written at once, not queued")

        assertEquals(1, server.syncNow())
        assertTrue(w.syncOnGo())
        assertEquals(dev.pairingId, next<HubEvent.WaitingEnded>().pairingId)
        val done = next<HubEvent.SessionDone>()
        assertTrue(done.result.ok, "${done.result}")
        assertEquals(SessionStart.SyncNow, done.startedBy)
        assertTrue(w.awaitClosed())
        assertEquals(syncedState(hub.store), syncedState(dev.store))
        assertEquals(emptySet(), server.waiting)
    }

    @Test
    fun severalSyncsFromTheDesktopWithAnEditBetween() {
        val dev = device(1, 0xA0)
        server.start()
        repeat(2) { round ->
            check(hub.store.createItem(note("Desktop edit $round")))
            val w = waitWith(dev)
            next<HubEvent.WaitingStarted>()
            server.syncNow()
            assertTrue(w.syncOnGo(), "round $round")
            assertTrue(next<HubEvent.SessionDone>().result.ok)
            assertTrue(w.awaitClosed())
            assertEquals(syncedState(hub.store), syncedState(dev.store), "round $round")
        }
    }

    @Test
    fun aHelloWithoutGoIsADeviceStartedSession() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        w.session()
        next<HubEvent.WaitingEnded>()
        val done = next<HubEvent.SessionDone>()
        assertTrue(done.result.ok)
        assertEquals(SessionStart.Device, done.startedBy)
    }

    @Test
    fun anotherDeviceSyncsWhileOneWaits() {
        val waiter = device(1, 0xA0)
        val other = device(2, 0x10)
        check(other.store.createItem(note("From the other device")))
        server.start()
        waitWith(waiter)
        next<HubEvent.WaitingStarted>()
        DeviceTlsSession(server.sessionPort, other, hub.peers.pairings[other.pairingId]!!.key).run()
        val done = next<HubEvent.SessionDone>()
        assertTrue(done.result.ok)
        assertEquals(other.pairingId, done.result.pairingId)
        assertEquals(setOf(waiter.pairingId), server.waiting)
    }

    @Test
    fun syncNowGoesToSeveralDevicesInTurn() {
        val a = device(1, 0xA0)
        val b = device(2, 0x10)
        server.start()
        val wa = waitWith(a)
        val wb = waitWith(b)
        next<HubEvent.WaitingStarted>(); next<HubEvent.WaitingStarted>()
        assertEquals(2, server.syncNow())
        assertEquals(0, server.syncNow(), "already queued")
        // One gets Go; the other waits for that session to end.
        val (first, second) = if (wa.next(5_000) is Msg.Go) wa to wb else wb to wa
        assertNull(second.next(800), "no Go while the first runs")
        first.session()
        assertTrue(next<HubEvent.SessionDone>().result.ok)
        assertTrue(second.syncOnGo())
        assertTrue(next<HubEvent.SessionDone>().result.ok)
        assertEquals(syncedState(hub.store), syncedState(a.store))
        assertEquals(syncedState(hub.store), syncedState(b.store))
    }

    // --- Sync automatically (hub-desktop-redesign 11.4) ---

    private var autoOn = true
    private val auto = AutoSyncGo({ autoOn }, delayMs = 1_500) { server.syncNow(start = SessionStart.Automatic) }

    @AfterTest
    fun stopAuto() = auto.close()

    @Test
    fun savedChangesSendOneAutomaticGoToEveryWaitingDeviceAfterTheLastOne() {
        hub.sync.onLocalChange = { auto.changed() }
        val a = device(1, 0xA0)
        val b = device(2, 0x10)
        server.start()
        val wa = waitWith(a)
        val wb = waitWith(b)
        next<HubEvent.WaitingStarted>(); next<HubEvent.WaitingStarted>()
        // Edits in quick succession: the wait starts again at each.
        repeat(3) {
            hub.sync.edit { st -> check(st.createItem(note("Desktop edit $it"))) }
            Thread.sleep(100)
        }
        // Wide margins against a slow machine: 900 ms checked, 1.5 s delay.
        assertNull(wa.next(400), "no Go before the last change is 1.5 s old")
        assertNull(wb.next(400), "no Go before the last change is 1.5 s old")
        val (first, second) = if (wa.next(5_000) is Msg.Go) wa to wb else wb to wa
        first.session()
        assertEquals(SessionStart.Automatic, next<HubEvent.SessionDone>().startedBy)
        assertTrue(second.syncOnGo(), "the next device after the first session")
        assertEquals(SessionStart.Automatic, next<HubEvent.SessionDone>().startedBy)
        assertEquals(syncedState(hub.store), syncedState(a.store))
        assertEquals(syncedState(hub.store), syncedState(b.store))
    }

    @Test
    fun aSessionThatMergesDeviceChangesSendsNoGoBack() {
        hub.sync.onLocalChange = { auto.changed() }
        val dev = device(1, 0xA0)
        repeat(3) { check(dev.store.createItem(note("From the device $it"))) }
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        w.session() // the device's own Hello: its changes merge into the hub
        assertTrue(next<HubEvent.SessionDone>().result.ok)
        val again = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        assertNull(again.next(3_000), "no automatic Go for what the sync merged: no ping-pong")
    }

    @Test
    fun switchedOffSendsNoGo() {
        hub.sync.onLocalChange = { auto.changed() }
        autoOn = false
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        hub.sync.edit { st -> check(st.createItem(note("Desktop edit"))) }
        assertNull(w.next(3_000), "Sync automatically off")
    }

    @Test
    fun aSyncNowForADeviceQueuedAutomaticallyCountsAsSyncNow() {
        val waiter = device(1, 0xA0)
        val other = device(2, 0x10)
        server.start()
        val w = waitWith(waiter)
        next<HubEvent.WaitingStarted>()
        val running = DeviceTlsSession(server.sessionPort, other, hub.peers.pairings[other.pairingId]!!.key)
        running.start()
        next<HubEvent.SessionStarted>()
        assertEquals(1, server.syncNow(start = SessionStart.Automatic)) // held back by the session
        assertEquals(0, server.syncNow(), "already queued; now a Sync now")
        running.finish()
        next<HubEvent.SessionDone>()
        assertTrue(w.syncOnGo())
        assertEquals(SessionStart.SyncNow, next<HubEvent.SessionDone>().startedBy)
    }

    @Test
    fun aSyncNowAfterTheAutomaticGoWentOutCountsAsSyncNow() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        assertEquals(1, server.syncNow(start = SessionStart.Automatic))
        assertIs<Msg.Go>(w.next(5_000)) // the automatic Go is out
        assertEquals(0, server.syncNow(), "nothing new to queue")
        w.session()
        assertEquals(SessionStart.SyncNow, next<HubEvent.SessionDone>().startedBy)
    }

    @Test
    fun goWaitsForARunningSession() {
        val waiter = device(1, 0xA0)
        val other = device(2, 0x10)
        server.start()
        val w = waitWith(waiter)
        next<HubEvent.WaitingStarted>()
        // The other device's Hello takes the store; its session is left open.
        val running = DeviceTlsSession(server.sessionPort, other, hub.peers.pairings[other.pairingId]!!.key)
        running.start()
        next<HubEvent.SessionStarted>()
        assertEquals(1, server.syncNow())
        assertNull(w.next(800), "Go held back while a session runs")
        running.finish()
        assertTrue(next<HubEvent.SessionDone>().result.ok)
        assertTrue(w.syncOnGo())
        assertTrue(next<HubEvent.SessionDone>().result.ok)
    }

    /** "Update firmware..." pauses Go: none goes out, and a Go already out keeps the hub from being idle until its session ends. */
    @Test
    fun pausedGoWaitsUntilResumed() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        assertTrue(server.goIdle)
        server.pauseGo()
        assertEquals(1, server.syncNow())
        assertNull(w.next(800), "no Go while paused")
        assertTrue(server.goIdle)
        server.resumeGo()
        assertIs<Msg.Go>(w.next(5_000))
        // The Go is out: not idle until its session has run.
        assertFalse(server.goIdle)
        w.session()
        assertTrue(next<HubEvent.SessionDone>().result.ok)
        waitFor("idle after the session") { server.goIdle }
    }

    /** A Go sent just after the device's own Hello arrived: that session ends Sync now's turn, so a later device still gets Go. */
    @Test
    fun aGoCrossingTheDevicesHelloDoesNotStallSyncNow() {
        val a = device(1, 0xA0)
        val b = device(2, 0x10)
        server.start()
        val wa = waitWith(a)
        next<HubEvent.WaitingStarted>()
        var crossed = false
        server.beforeWaitingHello = {
            if (!crossed) {
                crossed = true
                server.syncNow(listOf(a.pairingId))
                // The Go is out (to a connection that already sent Hello) before the Hello is handled.
                waitFor("the crossing Go") { wa.hasGo() }
            }
        }
        wa.session()
        val first = next<HubEvent.SessionDone>()
        assertTrue(first.result.ok)
        assertEquals(SessionStart.Device, first.startedBy)
        val wb = waitWith(b)
        next<HubEvent.WaitingStarted>()
        assertEquals(1, server.syncNow(listOf(b.pairingId)))
        assertTrue(wb.syncOnGo(), "Sync now didn't stall on the crossed Go")
        assertTrue(next<HubEvent.SessionDone>().result.ok)
    }

    /** A Wait that replaces a connection whose Go was out gets the Go instead. */
    @Test
    fun aReplacementGetsTheGoTheOlderConnectionHad() {
        val dev = device(1, 0xA0)
        server.start()
        val old = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        server.syncNow()
        assertIs<Msg.Go>(old.next())
        val new = waitWith(dev)
        assertTrue(old.awaitClosed())
        assertTrue(new.syncOnGo(), "the Go went to the new connection")
        assertEquals(SessionStart.SyncNow, next<HubEvent.SessionDone>().startedBy)
    }

    /** Sync now asked for a device that then left: a later waiting connection of that device gets no Go from it. */
    @Test
    fun aQueuedGoIsDroppedWhenTheDeviceLeaves() {
        val a = device(1, 0xA0)
        val b = device(2, 0x10)
        server.start()
        val wb = waitWith(b)
        next<HubEvent.WaitingStarted>()
        val wa = waitWith(a)
        next<HubEvent.WaitingStarted>()
        server.syncNow(listOf(b.pairingId, a.pairingId))
        assertIs<Msg.Go>(wb.next())
        // a leaves while b's Go is out, then waits again.
        wa.send(Msg.Abort(ABORT_CANCELLED, "back"))
        assertTrue(wa.awaitClosed())
        val wa2 = waitWith(a)
        waitFor("a waiting again") { a.pairingId in server.waiting }
        wb.session()
        assertTrue(next<HubEvent.SessionDone>().result.ok)
        assertNull(wa2.next(800), "the old Sync now doesn't reach the new connection")
    }

    @Test
    fun noDeviceWaitingQueuesNothing() {
        device(1, 0xA0)
        server.start()
        assertEquals(0, server.syncNow())
        assertEquals(emptySet(), server.waiting)
    }

    @Test
    fun aNewerWaitReplacesTheOlder() {
        val dev = device(1, 0xA0)
        server.start()
        val old = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        val new = waitWith(dev)
        assertTrue(old.awaitClosed(), "the older connection is closed")
        assertEquals(setOf(dev.pairingId), server.waiting)
        // Still waiting: the replacement sent no WaitingEnded.
        assertNull(events.poll(300, TimeUnit.MILLISECONDS)?.takeIf { it is HubEvent.WaitingEnded })
        server.syncNow()
        assertTrue(new.syncOnGo())
        assertTrue(next<HubEvent.SessionDone>().result.ok)
    }

    @Test
    fun waitingSendsKeepalivesAndClosesAfter30sOfSilence() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        hub.clock.now += 10_000
        assertIs<Msg.Keepalive>(w.poll(5_000))
        // The device's Keepalive counts as hearing from it.
        w.send(Msg.Keepalive)
        Thread.sleep(700)
        hub.clock.now += 25_000
        assertFalse(w.awaitClosed(1_000), "heard from 25 s ago")
        hub.clock.now += 6_000
        assertTrue(w.awaitClosed(5_000))
        next<HubEvent.WaitingEnded>()
        assertEquals(emptySet(), server.waiting)
    }

    @Test
    fun aGoNotAnsweredIsDroppedAndSyncNowMovesOn() {
        val a = device(1, 0xA0)
        val b = device(2, 0x10)
        server.goAnswerMs = 5_000
        server.start()
        val wa = waitWith(a)
        next<HubEvent.WaitingStarted>()
        val wb = waitWith(b)
        next<HubEvent.WaitingStarted>()
        server.syncNow(listOf(a.pairingId, b.pairingId))
        assertIs<Msg.Go>(wa.next())
        // a never answers with Hello.
        hub.clock.now += 5_001
        assertTrue(wa.awaitClosed(5_000))
        assertTrue(wb.syncOnGo())
        assertTrue(next<HubEvent.SessionDone>().result.ok)
    }

    @Test
    fun abortEndsWaitingWithoutASession() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        w.send(Msg.Abort(ABORT_CANCELLED, "back"))
        assertTrue(w.awaitClosed())
        next<HubEvent.WaitingEnded>()
        assertEquals(emptySet(), server.waiting)
        assertNull(events.poll(300, TimeUnit.MILLISECONDS)?.takeIf { it is HubEvent.SessionDone })
    }

    @Test
    fun anUnexpectedMessageWhileWaitingGetsAbort8() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        w.send(Msg.Wait)
        assertEquals(ABORT_PROTOCOL_ERROR, assertIs<Msg.Abort>(w.next()).code)
        assertTrue(w.awaitClosed())
        next<HubEvent.WaitingEnded>()
    }

    @Test
    fun aGoSentDuringAStopIsHarmless() {
        val dev = device(1, 0xA0)
        server.start()
        val w = waitWith(dev)
        next<HubEvent.WaitingStarted>()
        val t = thread { repeat(20) { server.syncNow() } }
        server.stop()
        t.join(5_000)
        assertTrue(w.awaitClosed())
    }
}
