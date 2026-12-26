package org.crosspda.hub.sync

import org.crosspda.hub.store.Field
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.export
import org.crosspda.hub.store.sha256
import org.crosspda.hub.store.toHex
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

class HubSessionTest {
    /** A paired hub and device that have synced once, then both edited. */
    private class Scenario {
        val hub = HubSide()
        val dev = FakeDevice()
        val taskId: RecordId
        val noteId: RecordId
        val goneId: RecordId

        init {
            pair(hub, dev)
            val d = dev.store
            check(d.ensureDefaultNotebook("Inbox"))
            val t = task("Order gravel").apply { priority = 1 }
            val n = note("Fence", "Measure the posts")
            val g = note("Old idea")
            check(d.createItem(t) && d.createItem(n) && d.createItem(g))
            check(d.attach(t.id, g.id))
            taskId = t.id; noteId = n.id; goneId = g.id
            val first = runSession(hub, dev)
            check(first.hub?.ok == true) { "first sync ${first.hub}" }
            // Both edit after the first sync.
            hub.clock.now += 60_000
            dev.clock.now += 50_000
            val ht = hub.store.item(taskId)!!.apply { priority = 3 }
            check(hub.store.saveItem(ht))
            val dt = d.item(taskId)!!.apply { dueDate = 20270110 }
            check(d.saveItem(dt))
            check(hub.store.saveItem(hub.store.item(noteId)!!.apply { body = "Measure the posts twice" }))
            check(d.saveItem(d.item(noteId)!!.apply { body = "Buy 12 posts" }))
            check(d.deleteItem(goneId))
            check(hub.store.createItem(note("From the desktop")))
            check(d.createItem(note("From the device")))
            check(hub.store.setCustomLabel(1, "Shoe size"))
            check(d.setCustomLabel(2, "Car"))
            hub.clock.now += 60_000
            dev.clock.now += 60_000
        }
    }

    private fun assertEqualStores(hub: HubSide, dev: FakeDevice) {
        val h = syncedState(hub.store)
        val d = syncedState(dev.store)
        assertEquals(h.keys, d.keys)
        for (k in h.keys) assertEquals(h[k], d[k], "record $k")
    }

    private fun conflictNotes(hub: HubSide) = hub.store.itemsInNotebook(CONFLICTS_NOTEBOOK, hidden = org.crosspda.hub.store.PimStore.Hidden.Include)

    @Test
    fun aSessionMergesBothSidesAndEndsEqual() {
        val s = Scenario()
        val r = runSession(s.hub, s.dev)
        assertEquals(true, r.hub?.ok, "${r.hub} ${s.dev.abort}")
        assertEqualStores(s.hub, s.dev)
        val t = s.dev.store.item(s.taskId)!!
        assertEquals(3, t.priority)
        assertEquals(20270110, t.dueDate)
        assertNull(s.dev.store.item(s.goneId))
        assertEquals(1, r.hub!!.conflicts)
        assertEquals(1, conflictNotes(s.hub).size)
        // The result names the note the merge made, for the desktop's sync log.
        assertEquals(conflictNotes(s.hub), r.hub!!.conflictNoteIds)
        assertEquals("Measure the posts twice", s.dev.store.item(s.noteId)!!.body) // the newer text stays (hub +60 s, device +50 s)
        assertEquals("Car", s.hub.store.customLabel(2))
        assertEquals("Shoe size", s.dev.store.customLabel(1))
        // Done carries the counts; the device stored the hub's vector as the peer vector.
        assertEquals(r.hub!!.conflicts.toLong(), s.dev.hubDone!!.conflicts)
        assertEquals(s.dev.pairing.peerVector, s.dev.hubDone!!.vector)
        assertNotNull(s.hub.peers.pairings.values.single().lastSession)
        // Nothing left to send either way.
        val logSize = s.hub.files.inner.files["/hub/records-1.log"]!!.size
        val again = runSession(s.hub, s.dev)
        assertEquals(true, again.hub?.ok)
        assertEquals(0, again.hub!!.sent)
        assertEquals(0, again.dev.sent)
        assertEquals(emptyList(), again.hub!!.conflictNoteIds) // made by the first session only
        assertEquals(logSize, s.hub.files.inner.files["/hub/records-1.log"]!!.size)
    }

    @Test
    fun aCutAtEveryMessageBoundaryResumesWithoutDuplicatesOrLosses() {
        val total = Scenario().let { runSession(it.hub, it.dev).delivered }
        val reference = Scenario().let { runSession(it.hub, it.dev); syncedState(it.hub.store).size }
        for (cut in 1 until total + 2) {
            val s = Scenario()
            runSession(s.hub, s.dev, cutAfter = cut)
            val r = runSession(s.hub, s.dev)
            assertEquals(true, r.hub?.ok, "cut $cut: ${r.hub} dev abort ${s.dev.abort}")
            assertEqualStores(s.hub, s.dev)
            assertEquals(1, conflictNotes(s.hub).size, "cut $cut")
            assertEquals(reference, syncedState(s.hub.store).size, "cut $cut")
            val again = runSession(s.hub, s.dev)
            assertEquals(0, again.hub!!.sent + again.dev.sent, "cut $cut")
        }
        assertTrue(total > 6)
    }

    @Test
    fun aWriteFailureOnTheHubPartWayThroughAMergeLosesNothing() {
        // Every append the hub makes in the session, cut in turn: a crash between
        // receiving a record and writing its merge, or between merge writes.
        var k = 0
        var sawFailure = true
        while (sawFailure) {
            val s = Scenario()
            s.hub.files.appendsLeft = k
            val r = runSession(s.hub, s.dev)
            sawFailure = r.hub?.ok != true
            if (sawFailure) assertTrue(r.hub?.abort == ABORT_CANT_STORE || r.hub?.abort == null || s.dev.abort != null, "append $k: ${r.hub}")
            s.hub.reopen()
            s.dev.reopen()
            val again = runSession(s.hub, s.dev)
            assertEquals(true, again.hub?.ok, "append $k: ${again.hub} dev ${s.dev.abort}")
            assertEqualStores(s.hub, s.dev)
            assertEquals(1, conflictNotes(s.hub).size, "append $k")
            k++
        }
        assertTrue(k > 5)
    }

    @Test
    fun aSecondDeviceIsToldBusyAndUiEditsWaitForTheSession() {
        val s = Scenario()
        val other = FakeDevice(seed = 40)
        pair(s.hub, other, 0x30)
        val first = s.hub.sync.session(s.dev.pairingId)
        val replies = first.receive(s.dev.start().single())
        assertTrue(replies.single() is Msg.Hello)
        val second = runSession(s.hub, other)
        assertEquals(ABORT_BUSY, second.dev.abort)
        assertEquals(ABORT_BUSY, second.hub?.abort)
        var ran = false
        var busyWhileDraining = false
        s.hub.sync.edit { ran = true; busyWhileDraining = s.hub.sync.busy }
        assertFalse(ran)
        assertTrue(s.hub.sync.busy)
        first.connectionLost()
        assertTrue(ran)
        assertTrue(busyWhileDraining) // the window stays read-only until queued edits are written
        assertFalse(s.hub.sync.busy)
        // The busy device syncs fine afterwards.
        assertEquals(true, runSession(s.hub, other).hub?.ok)
    }

    @Test
    fun theBusyListenerSeesWhichPairingHoldsTheStore() {
        val s = Scenario()
        val seen = ArrayList<RecordId?>()
        s.hub.sync.onBusyChange = { seen += s.hub.sync.activePairing }
        assertNull(s.hub.sync.activePairing)
        assertEquals(true, runSession(s.hub, s.dev).hub?.ok)
        assertEquals(listOf(s.dev.pairingId, null), seen)
        assertNull(s.hub.sync.activePairing)
    }

    @Test
    fun aThrowingBusyListenerDoesNotHoldTheStore() {
        val s = Scenario()
        var calls = 0
        s.hub.sync.onBusyChange = { calls++; throw IllegalStateException("listener") }
        val first = s.hub.sync.session(s.dev.pairingId)
        assertTrue(first.receive(s.dev.start().single()).single() is Msg.Hello)
        var ran = false
        s.hub.sync.edit { ran = true }
        assertFalse(ran)
        first.connectionLost()
        assertTrue(ran, "queued edit written after the session")
        assertFalse(s.hub.sync.busy)
        assertEquals(2, calls)
        // The next session isn't told busy.
        val again = runSession(s.hub, s.dev)
        assertEquals(true, again.hub?.ok, "${again.hub}")
        assertEquals(4, calls)
    }

    @Test
    fun helloChecksRefuseVersionsPairingAndRole() {
        fun hello(s: Scenario, change: (Msg.Hello) -> Msg.Hello, tls: RecordId = s.dev.pairingId): Msg {
            val session = s.hub.sync.session(tls)
            val out = session.receive(change(s.dev.start().single() as Msg.Hello))
            assertTrue(session.closed)
            assertFalse(s.hub.sync.busy)
            return out.single()
        }
        val s = Scenario()
        assertEquals(Msg.Abort(ABORT_PROTOCOL_VERSION, "protocol version"), hello(s, { it.copy(protocol = 2) }))
        assertEquals(ABORT_FORMAT_VERSION, (hello(s, { it.copy(format = 2) }) as Msg.Abort).code)
        assertEquals(ABORT_NOT_PAIRED, (hello(s, { it.copy(pairingId = RecordId(ByteArray(16) { 7 })) }, RecordId(ByteArray(16) { 7 })) as Msg.Abort).code)
        assertEquals(ABORT_NOT_PAIRED, (hello(s, { it }, RecordId(ByteArray(16) { 9 })) as Msg.Abort).code)
        assertEquals(ABORT_PROTOCOL_ERROR, (hello(s, { it.copy(role = ROLE_HUB) }) as Msg.Abort).code)
    }

    @Test
    fun protocolErrorsEndTheSession() {
        val s = Scenario()
        val session = s.hub.sync.session(s.dev.pairingId)
        session.receive(s.dev.start().single())
        val out = session.receive(Msg.Batch(2, emptyList()))
        assertEquals(ABORT_PROTOCOL_ERROR, (out.single() as Msg.Abort).code)
        assertTrue(session.closed)
        // A malformed frame, an unknown type, and a settings record of an area not synced.
        val s2 = s.hub.sync.session(s.dev.pairingId)
        s2.receive(s.dev.start().single())
        assertEquals(ABORT_PROTOCOL_ERROR, (Frames.decode(s2.receive(byteArrayOf(5, 0, 0, 0, 0x7F)).single()) as Msg.Abort).code)
        val s3 = s.hub.sync.session(s.dev.pairingId)
        s3.receive(s.dev.start().single())
        assertTrue(s.dev.store.writeSettings(11, listOf(Field(1, byteArrayOf(1)))))
        val clockState = s.dev.store.log.find(RecordId.settings(11))!!.entry
        assertEquals(ABORT_PROTOCOL_ERROR, (s3.receive(Msg.Batch(1, listOf(clockState))).single() as Msg.Abort).code)
    }

    @Test
    fun keepaliveIdleTimeoutAndCancel() {
        val s = Scenario()
        val session = s.hub.sync.session(s.dev.pairingId)
        session.receive(s.dev.start().single())
        assertTrue(session.receive(Msg.Keepalive).isEmpty())
        assertFalse(session.idleExpired(s.hub.clock.now + 30_000))
        assertTrue(session.idleExpired(s.hub.clock.now + 30_001))
        assertNull(session.keepaliveIfIdle(s.hub.clock.now + 5_000))
        assertEquals(Msg.Keepalive, Frames.decode(session.keepaliveIfIdle(s.hub.clock.now + 10_000)!!))
        // Cancel (Abort 7) after one acked batch keeps that batch.
        val first = s.dev.store.export(s.hub.peers.wireVector(), SYNCED_AREAS.toSet(), SYNCED_AREAS.toSet())
            .filter { s.hub.store.log.find(it.id) == null }.take(1) // a record new to the hub is written as it is
        assertTrue(session.receive(Msg.Batch(1, first)).single() is Msg.Ack)
        session.receive(Msg.Abort(ABORT_CANCELLED))
        assertTrue(session.closed)
        assertEquals(ABORT_CANCELLED, session.result!!.abort)
        assertEquals(first.single().encode().toHex(), s.hub.store.log.find(first.single().id)!!.entry.encode().toHex())
    }

    @Test
    fun aDeviceClockMoreThanADayAheadIsRefused() {
        val s = Scenario()
        val session = s.hub.sync.session(s.dev.pairingId)
        session.receive(s.dev.start().single())
        s.dev.clock.now += 2 * 86_400_000L
        val n = note("From the future")
        assertTrue(s.dev.store.createItem(n))
        val e = s.dev.store.log.find(n.id)!!.entry
        assertEquals(ABORT_CLOCK_AHEAD_CODE, (session.receive(Msg.Batch(1, listOf(e))).single() as Msg.Abort).code)
        assertNull(s.hub.store.log.find(n.id))
    }

    // --- 5.1: vectors, relaying, newly shared areas ---

    @Test
    fun recordsFromAThirdCopyAreRelayedWithTheirOriginAndVersion() {
        val hub = HubSide()
        val dev = FakeDevice(seed = 1)
        val phone = FakeDevice(seed = 70)
        pair(hub, dev, 0xA0)
        pair(hub, phone, 0x50)
        val p = note("From the phone")
        assertTrue(phone.store.createItem(p))
        assertEquals(true, runSession(hub, phone).hub?.ok)
        assertEquals(true, runSession(hub, dev).hub?.ok)
        val atDevice = dev.store.log.find(p.id)!!.entry
        assertEquals(phone.store.copyId, atDevice.origin)
        assertEquals(phone.store.log.find(p.id)!!.entry.encode().toHex(), atDevice.encode().toHex())
        assertTrue(dev.peers.vector.covers(phone.store.copyId, atDevice.version))
        // The device edits it; the phone gets the edit through the hub.
        dev.clock.now += 10_000
        assertTrue(dev.store.saveItem(dev.store.item(p.id)!!.apply { body = "seen on the X4" }))
        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertEquals(true, runSession(hub, phone).hub?.ok)
        assertEquals("seen on the X4", phone.store.item(p.id)!!.body)
        // Stored vectors only rise.
        val before = hub.peers.vector.entries
        assertEquals(true, runSession(hub, dev).hub?.ok)
        for ((o, v) in before) assertTrue(hub.peers.vector[o] >= v)
    }

    @Test
    fun anAreaSharedForTheFirstTimeIsSentWhateverTheVectors() {
        val hub = HubSide()
        val dev = FakeDevice()
        pair(hub, dev)
        assertTrue(hub.store.setPin(byteArrayOf(1, 2, 3, 4)))
        dev.areas = listOf(1)
        assertEquals(true, runSession(hub, dev).hub?.ok)
        assertNull(dev.store.log.find(RecordId.settings(13)))
        // The hub's vector now covers the PIN record for this device; it is sent once the area is shared.
        dev.areas = listOf(1, 13)
        val r = runSession(hub, dev)
        assertEquals(true, r.hub?.ok)
        assertNotNull(dev.store.log.find(RecordId.settings(13)))
        assertEquals(1, r.hub!!.sent)
        assertEquals(0, runSession(hub, dev).hub!!.sent)
    }

    // --- 5.4: marker removal and the ID list ---

    @Test
    fun aMarkerGoesOnlyWhenEveryPairingCoversItAndANewPairingGetsTheIdList() {
        val hub = HubSide()
        val a = FakeDevice(seed = 1)
        val b = FakeDevice(seed = 30)
        pair(hub, a, 0xA0)
        pair(hub, b, 0x40)
        val r = note("Gravel quote")
        assertTrue(hub.store.createItem(r))
        assertEquals(true, runSession(hub, a).hub?.ok)
        assertEquals(true, runSession(hub, b).hub?.ok)
        val bBefore = copyFiles(b.files)
        assertTrue(hub.store.deleteItem(r.id))
        assertEquals(true, runSession(hub, a).hub?.ok)
        for (c in listOf(hub.clock, a.clock, b.clock)) c.now += 31L * 86_400_000
        assertEquals(true, runSession(hub, a).hub?.ok)
        var ok = false
        hub.sync.compact { ok = it }
        assertTrue(ok)
        assertNotNull(hub.store.log.find(r.id), "B's vector doesn't cover the marker yet")
        assertFalse(hub.sync.markersRemoved)
        val rb = runSession(hub, b)
        assertEquals(true, rb.hub?.ok)
        assertEquals(0, b.idListChunks) // not B's first session
        hub.sync.compact { ok = it }
        assertTrue(ok)
        assertNull(hub.store.log.find(r.id))
        assertTrue(hub.sync.markersRemoved)
        // C: a copy of B from before the deletion, meeting the hub under a new pairing.
        val c = FakeDevice(clock = b.clock, files = bBefore, seed = 90).reopen(91)
        assertTrue(c.store.log.resetCopyId())
        assertNotNull(c.store.item(r.id))
        pair(hub, c, 0x60)
        val rc = runSession(hub, c)
        assertEquals(true, rc.hub?.ok, "${rc.hub} ${c.abort}")
        assertTrue(c.idListChunks >= 1)
        assertNull(c.store.log.find(r.id), "deleted without a marker")
        assertEqualStores(hub, c)
        // Later sessions of that pairing send no list.
        assertEquals(true, runSession(hub, c).hub?.ok)
        assertEquals(0, c.idListChunks)
    }

    @Test
    fun withOnePairingOnlyOldCoveredMarkersGo() {
        val hub = HubSide()
        val a = FakeDevice()
        pair(hub, a)
        val r = note("x")
        assertTrue(hub.store.createItem(r))
        assertTrue(hub.store.deleteItem(r.id))
        assertTrue(hub.sync.expiredMarkers().isEmpty()) // not covered, not old
        assertEquals(true, runSession(hub, a).hub?.ok)
        assertTrue(hub.sync.expiredMarkers().isEmpty()) // covered, not old
        hub.clock.now += 30L * 86_400_000 + 120_000
        assertEquals(setOf(r.id), hub.sync.expiredMarkers())
        assertTrue(hub.peers.removePairing(a.pairingId))
        assertTrue(hub.sync.expiredMarkers().isEmpty()) // no pairings: markers are kept
    }

    // --- 5.5: copy IDs and copied stores ---

    @Test
    fun aChangedCopyIdResetsThePeerStateAndEndsEqual() {
        val s = Scenario()
        assertEquals(true, runSession(s.hub, s.dev).hub?.ok)
        val oldId = s.dev.store.copyId
        assertTrue(s.hub.peers.pairings.values.single().peerOwnHighest != 0L)
        assertTrue(s.dev.store.log.resetCopyId()) // the device's copy ID changes behind the same pairing
        val newId = s.dev.store.copyId
        assertTrue(newId != oldId)
        s.dev.clock.now += 5_000
        assertTrue(s.dev.store.createItem(note("After the reset")))
        val r = runSession(s.hub, s.dev)
        assertEquals(true, r.hub?.ok, "${r.hub}")
        val p = s.hub.peers.pairings.values.single()
        assertEquals(newId, p.peerCopyId)
        assertEquals(maxVersion(s.dev.store, newId), p.peerOwnHighest)
        assertEqualStores(s.hub, s.dev)
        assertEquals(1, conflictNotes(s.hub).size)
        assertEquals(0, runSession(s.hub, s.dev).let { it.hub!!.sent + it.dev.sent })
    }

    @Test
    fun aClonedStoreIsRefused() {
        val s = Scenario()
        assertEquals(true, runSession(s.hub, s.dev).hub?.ok)
        val x = note("Gate hinges")
        assertTrue(s.dev.store.createItem(x))
        assertEquals(true, runSession(s.hub, s.dev).hub?.ok) // the hub holds x as the device wrote it
        val snapshot = copyFiles(s.dev.files)
        val firstX = s.dev.store.log.find(x.id)!!.entry
        s.dev.clock.now += 1_000
        assertTrue(s.dev.store.saveItem(s.dev.store.item(x.id)!!.apply { title = "Gate hinges, black" }))
        assertEquals(true, runSession(s.hub, s.dev).hub?.ok)
        // A copy of the card from before that session: its clock is behind what the hub
        // has received from that copy ID, so it is refused at Hello.
        val older = FakeDevice(clock = org.crosspda.hub.store.FakeClock(s.dev.clock.now), files = copyFiles(snapshot), seed = 8).reopen(9)
        older.pairingId = s.dev.pairingId
        assertEquals(s.dev.store.copyId, older.store.copyId)
        val ro = runSession(s.hub, older)
        assertEquals(ABORT_LOOKS_COPIED, ro.hub?.abort)
        assertEquals(ABORT_LOOKS_COPIED, older.abort)
        assertEquals(2, ro.delivered) // Hello, then Abort
        // A record with an origin and version the hub holds but different bytes: refused, nothing written.
        val held = s.hub.store.log.find(x.id)!!.entry
        assertEquals(s.dev.store.copyId, held.origin)
        val forged = held.copy(fields = held.fields.map { if (it.tag == 1) Field(1, "Gate latch".encodeToByteArray()) else it })
        val session = s.hub.sync.session(s.dev.pairingId)
        session.receive(s.dev.start().single())
        val size = s.hub.files.inner.files["/hub/records-1.log"]!!.size
        assertEquals(ABORT_LOOKS_COPIED, (session.receive(Msg.Batch(1, listOf(note("ok").let { n ->
            assertTrue(s.dev.store.createItem(n)); s.dev.store.log.find(n.id)!!.entry
        }, forged))).single() as Msg.Abort).code)
        assertEquals(size, s.hub.files.inner.files["/hub/records-1.log"]!!.size)
        // A superseded entry still in the log counts as held: sent again, it is ignored.
        val s2 = s.hub.sync.session(s.dev.pairingId)
        s2.receive(s.dev.start().single())
        assertTrue(s2.receive(Msg.Batch(1, listOf(firstX))).single() is Msg.Ack)
        assertEquals(size, s.hub.files.inner.files["/hub/records-1.log"]!!.size)
    }

    @Test
    fun sha256KnownAnswers() {
        assertEquals("e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855", sha256(ByteArray(0)).toHex())
        assertEquals("ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad", sha256("abc".encodeToByteArray()).toHex())
        assertEquals(
            "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1",
            sha256("abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq".encodeToByteArray()).toHex(),
        )
        assertEquals("cdc76e5c9914fb9281a1c7e284d73e67f1809a48a497200e046d39ccc7112cd0", sha256(ByteArray(1_000_000) { 'a'.code.toByte() }).toHex())
    }
}
