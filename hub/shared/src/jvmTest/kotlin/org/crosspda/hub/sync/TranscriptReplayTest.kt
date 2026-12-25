package org.crosspda.hub.sync

import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.boolean
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.FakeClock
import org.crosspda.hub.store.KnowledgeVector
import org.crosspda.hub.store.MemoryFiles
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.crc32
import org.crosspda.hub.store.fixture
import org.crosspda.hub.store.fixtureJson
import org.crosspda.hub.store.hexToBytes
import org.crosspda.hub.store.toHex
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue
import kotlin.test.fail

/**
 * Task 8.3: replays the C++ device's recorded sessions
 * (test/pim_fixtures/sync/transcripts/, written by test/pim_sync/SessionTest.cpp).
 *
 * - Kotlin device vs the C++ device: the transcript's hub messages are played
 *   to [FakeDevice] built from the same card, and every message it sends must
 *   equal the C++ device's, byte for byte.
 * - Kotlin hub vs the C++ device: the transcript's device messages are played
 *   to the real [HubSession] built from the same hub card and kept state. The
 *   transcripts' hub is the C++ test's fake, which leaves out what the real
 *   hub adds, so its messages can't match byte for byte (README,
 *   `sync/transcripts/`): no Inbox adoption on the first session (design
 *   D14), its own vector entry counts record versions only (the Kotlin hub's
 *   clock also stamps its sync-file entries), its ID list comes in chunks of 2
 *   with made-up removed IDs, and its Abort carries no reason text. This half
 *   checks what the device relies on instead: the same message types in the
 *   same order (an ID list as one or more IdList chunks), the same Abort
 *   codes, every record the device sent held by the hub byte for byte, Acks
 *   byte for byte, and the same merged count. The byte-level exchange between
 *   the two real implementations is task 8.4 (PimSyncE2eTest).
 */
class TranscriptReplayTest {
    private class Line(val fromDevice: Boolean, val bytes: ByteArray) {
        val msg: Msg get() = Frames.decode(bytes)
        override fun toString() = "${if (fromDevice) "device" else "hub"} ${runCatching { msg.toString() }.getOrElse { "?" }.take(300)}"
    }

    private val names = fixture("sync/transcripts").listFiles()!!.filter { it.name.endsWith(".json") }
        .map { it.name.removeSuffix(".json") }.sorted()

    private fun lines(doc: JsonObject) = doc["messages"]!!.jsonArray.map {
        val o = it.jsonObject
        Line(o["from"]!!.jsonPrimitive.content == "device", hexToBytes(o["hex"]!!.jsonPrimitive.content)!!)
    }

    /** The card's files, moved into [dir]. */
    private fun card(doc: JsonObject, key: String, dir: String) = MemoryFiles().also { m ->
        m.makeDirs(dir)
        for ((k, v) in doc[key]!!.jsonObject) m.files[dir + "/" + k.substringAfterLast('/')] = hexToBytes(v.jsonPrimitive.content)!!
    }

    @Test
    fun everyTranscriptIsReplayed() {
        assertEquals(listOf("clock-ahead", "first-session", "id-list", "looks-copied"), names)
    }

    @Test
    fun kotlinDeviceMatchesTheCppDeviceByteForByte() {
        for (name in names) {
            val doc = fixtureJson("sync/transcripts/$name.json")
            val dev = FakeDevice(FakeClock(doc["deviceTimeMs"]!!.jsonPrimitive.long), card(doc, "deviceCard", "/CrossPDA"))
            dev.pairingId = dev.peers.pairings.keys.single()
            val want = lines(doc)
            val got = ArrayList<Line>()
            got += dev.start().map { Line(true, Frames.encode(it)) }
            for (l in want.filter { !it.fromDevice }) {
                got += l
                if (!dev.finished) got += dev.receive(l.msg).map { Line(true, Frames.encode(it)) }
            }
            for (i in 0 until maxOf(want.size, got.size)) {
                val w = want.getOrNull(i)
                val g = got.getOrNull(i)
                if (w == null || g == null || w.fromDevice != g.fromDevice || !w.bytes.contentEquals(g.bytes)) {
                    fail("$name: message $i differs\n want $w\n      ${w?.bytes?.toHex()}\n got  $g\n      ${g?.bytes?.toHex()}")
                }
            }
        }
    }

    private class HubRun(val sync: HubSync, val session: HubSession, val got: List<Line>)

    private fun runHub(name: String, doc: JsonObject): HubRun {
        val keep = doc["hubKeep"]!!.jsonObject
        val files = card(doc, "hubCard", "/hub")
        val store = PimStore(files, FakeClock(doc["hubTimeMs"]!!.jsonPrimitive.long), CountingRandom(5), "/hub")
        store.open()
        val peers = SyncFile(files, "/hub", store.clock) { store.copyId }
        check(peers.open())
        val first = keep["firstSessionDone"]!!.jsonPrimitive.boolean
        // The pairing ID as the device's Hello names it (and TLS would have).
        val dev = (lines(doc).first().msg as Msg.Hello).pairingId
        check(peers.putPairing(Pairing(dev, ByteArray(32), CopyId.parse(keep["deviceCopyId"]!!.jsonPrimitive.content)!!, "X4 Pro",
            peerOwnHighest = keep["fromDevice"]!!.jsonPrimitive.long,
            lastSession = if (first) doc["hubTimeMs"]!!.jsonPrimitive.long else null,
            peerAreas = if (first) SYNCED_AREAS else null)))
        check(peers.raiseVector(KnowledgeVector.decode(hexToBytes(keep["knownVector"]!!.jsonPrimitive.content)!!)!!))
        val sync = HubSync(store, peers) { 20261224 }
        // The scenario's premise: the hub has removed a deletion marker.
        if (name == "id-list") check(files.append(sync.markersRemovedPath, ByteArray(0)))
        val s = sync.session(dev)
        val got = ArrayList<Line>()
        for (l in lines(doc).filter { it.fromDevice }) {
            got += l
            got += s.receive(l.bytes).map { Line(false, it) }
        }
        if (!s.closed) s.connectionLost()
        return HubRun(sync, s, got)
    }

    /** Message types, a run of IdList chunks counted as one. */
    private fun shape(ls: List<Line>): List<String> = ls.map { "${if (it.fromDevice) "d" else "h"}:${it.msg.javaClass.simpleName}" }
        .fold(ArrayList()) { acc, t -> if (t == "h:IdList" && acc.lastOrNull() == t) acc else acc.apply { add(t) } }

    @Test
    fun kotlinHubAcceptsTheCppDevice() {
        for (name in names) {
            val doc = fixtureJson("sync/transcripts/$name.json")
            val want = lines(doc)
            val run = runHub(name, doc)
            assertEquals(shape(want), shape(run.got), name)
            val wantHub = want.filter { !it.fromDevice }
            val gotHub = run.got.filter { !it.fromDevice }
            // Abort codes and Acks: identical.
            for ((w, g) in wantHub.zip(gotHub)) {
                val wm = w.msg
                if (wm is Msg.Abort) assertEquals(wm.code, assertIs<Msg.Abort>(g.msg).code, name)
                if (wm is Msg.Ack) assertTrue(w.bytes.contentEquals(g.bytes), "$name: $w / $g")
            }
            // Every record the device sent is held, byte for byte.
            val sentByDevice = want.filter { it.fromDevice }.map { it.msg }.filterIsInstance<Msg.Batch>().flatMap { it.entries }
            for (e in sentByDevice) {
                val b = e.encode()
                assertEquals(crc32(b, 0, b.size - 4), run.sync.store.log.heldCrc(e.id, e.origin, e.version), "$name: ${e.id}")
            }
            // The session's outcome agrees with the transcript's end.
            val r = run.session.result!!
            val deviceAbort = want.lastOrNull { it.fromDevice }?.msg as? Msg.Abort
            val hubAbort = wantHub.lastOrNull()?.msg as? Msg.Abort
            when {
                hubAbort != null -> assertEquals(hubAbort.code, r.abort, name)
                deviceAbort != null -> assertEquals(deviceAbort.code, r.abort, name)
                else -> {
                    assertTrue(r.ok, "$name: $r")
                    assertNull(r.abort)
                    val wantDone = wantHub.last().msg as Msg.Done
                    val gotDone = gotHub.last().msg as Msg.Done
                    assertEquals(wantDone.merged, gotDone.merged, name)
                    assertEquals(sentByDevice.size.toLong(), gotDone.merged, name)
                }
            }
        }
    }
}
