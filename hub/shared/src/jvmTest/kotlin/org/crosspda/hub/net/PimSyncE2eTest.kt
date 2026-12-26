package org.crosspda.hub.net

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.DEV
import org.crosspda.hub.store.FakeClock
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.HUB
import org.crosspda.hub.store.KnowledgeVector
import org.crosspda.hub.store.MemoryFiles
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.TestStore
import org.crosspda.hub.store.arr
import org.crosspda.hub.store.entryOf
import org.crosspda.hub.store.fixture
import org.crosspda.hub.store.fixtureJson
import org.crosspda.hub.store.logWith
import org.crosspda.hub.store.num
import org.crosspda.hub.store.obj
import org.crosspda.hub.store.toHex
import org.crosspda.hub.sync.HubSync
import org.crosspda.hub.sync.SessionResult
import org.crosspda.hub.sync.syncedState
import org.junit.Assume.assumeTrue
import java.io.File
import java.io.OutputStream
import java.net.InetAddress
import java.net.ServerSocket
import java.nio.file.Files
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertTrue

/**
 * Task 8.4: the C++ device session (lib/PimSync, test/pim_sync_e2e) against
 * the Kotlin hub over localhost, plain TCP (the TLS layer is tested on its
 * own in [HubServerTest]). The hub side is [HubServer.runSession], which is
 * internal: the shipped window has no plain-TCP mode.
 *
 * For every merge fixture: the hub holds the fixture's hub records, the
 * device a card holding the fixture's batches; one session, then both copies
 * must hold the same synced records and agree on the counts. Then again from
 * the start with the first session cut, followed by a full one.
 */
class PimSyncE2eTest {
    private val device = File(System.getProperty("pimSyncE2eDevice") ?: "")
    private val loopback = InetAddress.getLoopbackAddress()
    private val pairingId = PAIRING_ID

    companion object {
        val PAIRING_ID = RecordId(ByteArray(16) { (0x50 + it).toByte() })
    }

    /**
     * [seeded]: the device synced with this hub before, so it holds the hub's records that came from it and
     * the hub's vector covers them. Not for an abort fixture: its entry must reach the hub (a copy that never
     * synced), or the hub's vector would cover it (design Risks: a level clone isn't detected).
     */
    private class Hub(doc: JsonObject, seeded: Boolean, onEvent: (HubEvent) -> Unit = {}) {
        val t = TestStore.withLog(logWith(HUB, doc["hub"]!!.arr.map { entryOf(it) }), doc["hubWallClock"]!!.num)
        val peers: SyncFile
        val sync: HubSync
        val server: HubServer

        init {
            t.open()
            peers = SyncFile(t.files, "/CrossPDA", t.store.clock) { t.store.copyId }
            check(peers.open())
            check(peers.putPairing(Pairing(PAIRING_ID, ByteArray(32), DEV, "X4 Pro")))
            // The hub got its records from the device in earlier sessions: its vector covers them.
            val fromDevice = doc["hub"]!!.arr.map { entryOf(it) }.filter { it.origin == DEV }.map { it.version }
            if (seeded && fromDevice.isNotEmpty()) check(peers.raiseVector(KnowledgeVector(mapOf(DEV to fromDevice.max()))))
            sync = HubSync(t.store, peers) { doc["localDate"]!!.num.toInt() }
            server = HubServer(sync, "Desktop", CountingRandom(3), onEvent = onEvent)
        }
    }

    /** Closes the connection once the hub has written [frames] frames (one write per frame). */
    private class Cutting(val inner: OutputStream, var frames: Int, val cut: () -> Unit) : OutputStream() {
        override fun write(b: Int) = inner.write(b)
        override fun write(b: ByteArray, off: Int, len: Int) {
            if (frames-- <= 0) { cut(); throw java.io.IOException("cut") }
            inner.write(b, off, len)
        }
        override fun flush() = inner.flush()
    }

    private class Run(val hub: SessionResult, val device: JsonObject)

    private fun session(hub: Hub, card: File, time: Long, cutAfter: Int = Int.MAX_VALUE): Run {
        ServerSocket(0, 1, loopback).use { ss ->
            var result: SessionResult? = null
            val t = thread {
                ss.accept().use { s ->
                    s.soTimeout = 20_000
                    val session = hub.sync.session(pairingId)
                    val out = Cutting(s.getOutputStream(), cutAfter) { s.close() }
                    hub.server.runSession(session, s.getInputStream(), out) { s.close() }
                    result = session.result
                }
            }
            val p = ProcessBuilder(device.path, card.path, ss.localPort.toString(), time.toString(),
                pairingId.bytes().toHex(), hub.t.store.copyId.bytes().toHex()).redirectErrorStream(true).start()
            check(p.waitFor(30, TimeUnit.SECONDS)) { "device hung" }
            val text = p.inputStream.bufferedReader().readText()
            check(p.exitValue() == 0) { "device exit ${p.exitValue()}: $text" }
            t.join(10_000)
            return Run(result!!, Json.parseToJsonElement(text.trim().lines().last()).jsonObject)
        }
    }

    private fun deviceStore(card: File): PimStore {
        val files = MemoryFiles()
        files.makeDirs("/CrossPDA")
        for (f in card.listFiles()!!) files.files["/CrossPDA/${f.name}"] = f.readBytes()
        return PimStore(files, FakeClock(0), CountingRandom(9), "/CrossPDA").also { it.open() }
    }

    private fun newCard(doc: JsonObject, seeded: Boolean): File {
        val dir = Files.createTempDirectory("pim-e2e").toFile()
        // What the device held before: the hub's records that came from it, then the fixture's batches.
        val before = doc["hub"]!!.arr.map { entryOf(it) }.filter { seeded && it.origin == DEV }
        val batches = doc["batches"]!!.arr.flatMap { it.arr.map { e -> entryOf(e) } }
        File(dir, "records-1.log").writeBytes(logWith(DEV, before + batches))
        return dir
    }

    private fun diff(a: PimStore, b: PimStore): String {
        val x = syncedState(a); val y = syncedState(b)
        return (x.keys + y.keys).filter { x[it] != y[it] }.joinToString("") { "\n  $it\n   hub ${x[it]}\n   dev ${y[it]}" }
    }

    private fun JsonObject.n(k: String) = this[k]!!.jsonPrimitive.int

    @Test
    fun cppDeviceAgainstKotlinHubForEveryMergeFixture() {
        val required = System.getenv("PIM_SYNC_E2E_REQUIRED") == "1"
        if (required) check(device.canExecute()) { "no C++ device at $device" }
        assumeTrue("C++ device not built: $device", device.canExecute())
        val names = fixture("sync/merge").listFiles()!!.filter { it.name.endsWith(".json") }.map { it.name.removeSuffix(".json") }.sorted()
        assertTrue(names.size >= 30)
        val failures = ArrayList<String>()
        for ((i, name) in names.withIndex()) {
            val doc = fixtureJson("sync/merge/$name.json")
            val time = doc["hubWallClock"]!!.num
            val expect = doc["expect"]!!.obj

            // One full session.
            val abort = expect["abort"]?.let { it.num.toInt() }
            val hub = Hub(doc, abort == null)
            val card = newCard(doc, abort == null)
            val r = session(hub, card, time)
            if (abort != null) {
                if (r.hub.abort != abort || r.device["outcome"]!!.jsonPrimitive.content != "hubRefused" || r.device.n("code") != abort)
                    failures += "$name: want abort $abort, hub ${r.hub}, device ${r.device}"
                card.deleteRecursively()
                continue
            }
            val d = r.device
            if (!r.hub.ok || d["outcome"]!!.jsonPrimitive.content != "done") failures += "$name: hub ${r.hub}, device $d"
            if (syncedState(hub.t.store) != syncedState(deviceStore(card))) failures += "$name: stores differ" + diff(hub.t.store, deviceStore(card))
            // Received counts records written; the hub may send one the device already holds (the first
            // session sends every settings record of a newly shared area, the device's own included).
            if (d.n("sent") != r.hub.merged || d.n("received") > r.hub.sent ||
                d.n("conflicts") != r.hub.conflicts || d.n("restored") != r.hub.restored)
                failures += "$name: counts device $d, hub ${r.hub}"
            if (r.hub.conflicts != expect["conflicts"]!!.num.toInt() || r.hub.restored != expect["restored"]!!.num.toInt())
                failures += "$name: conflicts/restored ${r.hub.conflicts}/${r.hub.restored}, fixture ${expect["conflicts"]}/${expect["restored"]}"
            card.deleteRecursively()

            // From the start again: a cut session, then a full one.
            val hub2 = Hub(doc, true)
            val card2 = newCard(doc, true)
            val cut = session(hub2, card2, time, cutAfter = 1 + i % 4)
            if (cut.hub.ok) failures += "$name: cut session finished"
            val again = session(hub2, card2, time)
            if (!again.hub.ok || again.device["outcome"]!!.jsonPrimitive.content != "done") failures += "$name after cut: hub ${again.hub}, device ${again.device}"
            if (syncedState(hub2.t.store) != syncedState(deviceStore(card2))) failures += "$name after cut: stores differ"
            card2.deleteRecursively()
        }
        assertEquals(emptyList(), failures, failures.joinToString("\n"))
    }

    /**
     * Redesign 7.1: what the Notes screen does to notebooks and notes reaches
     * the device. The edits are the store calls AppModel makes (renameNotebook,
     * moveNotebookTo, setNotebook and moveNoteBefore, which is
     * dragging in the list), through HubSync.edit as the app runs them.
     */
    @Test
    fun desktopNotebookAndNoteMovesReachTheDevice() {
        val required = System.getenv("PIM_SYNC_E2E_REQUIRED") == "1"
        if (required) check(device.canExecute()) { "no C++ device at $device" }
        assumeTrue("C++ device not built: $device", device.canExecute())
        val doc = fixtureJson("sync/merge/one-side-change.json")
        var time = doc["hubWallClock"]!!.num
        val hub = Hub(doc, true)
        val card = newCard(doc, true)
        try {
            fun sync(what: String) {
                time += 60_000
                hub.t.clock.now = time
                val r = session(hub, card, time)
                assertTrue(r.hub.ok && r.device["outcome"]!!.jsonPrimitive.content == "done", "$what: hub ${r.hub}, device ${r.device}")
                assertEquals(syncedState(hub.t.store), syncedState(deviceStore(card)), "$what: stores differ" + diff(hub.t.store, deviceStore(card)))
            }
            lateinit var home: RecordId
            lateinit var garden: RecordId
            val notes = ArrayList<RecordId>()
            hub.sync.edit { st ->
                home = st.createNotebook("Home")!!
                garden = st.createNotebook("Garden")!!
                for (t in listOf("Gift list", "Kitchen fixes", "Recipes")) {
                    val item = Item(title = t, roles = Role.NOTE, notebook = home)
                    check(st.createItem(item))
                    notes += item.id
                }
            }
            sync("first")

            hub.sync.edit { st ->
                check(st.renameNotebook(home, "House"))
                check(st.moveNotebook(garden, home, RecordId.ZERO)) // Move: Garden into House
                val moved = st.item(notes[0])!!.also { it.notebook = garden } // a note dragged onto Garden
                check(st.saveItem(moved))
                check(st.moveNoteBefore(notes[2], notes[1])) // Recipes dragged above Kitchen fixes
            }
            sync("moves")
            val dev = deviceStore(card)
            assertEquals("House", dev.notebook(home)!!.name)
            assertEquals(home, dev.notebook(garden)!!.parent)
            assertEquals(garden, dev.item(notes[0])!!.notebook)
            assertEquals(listOf(notes[2], notes[1]), dev.notesInNotebook(home))
            assertEquals(listOf(notes[0]), dev.notesInNotebook(garden))
        } finally {
            card.deleteRecursively()
        }
    }

    /**
     * hub-desktop-redesign 10.1: the C++ device's Wait for computer against the
     * Kotlin hub's waiting (plain TCP, [HubServer.serve]). Two Sync nows each
     * run a session (a desktop edit between them reaches the device), then the
     * device leaves with Abort 7.
     */
    @Test
    fun cppDeviceWaitsAndSyncsOnEachSyncNow() {
        val required = System.getenv("PIM_SYNC_E2E_REQUIRED") == "1"
        if (required) check(device.canExecute()) { "no C++ device at $device" }
        assumeTrue("C++ device not built: $device", device.canExecute())
        val doc = fixtureJson("sync/merge/one-side-change.json")
        val time = doc["hubWallClock"]!!.num
        val events = LinkedBlockingQueue<HubEvent>()
        val hub = Hub(doc, true) { events.add(it) }
        val card = newCard(doc, true)
        val log = File.createTempFile("pim-e2e-wait", ".txt")
        val seen = ArrayList<HubEvent>() // every event, for the failure message
        val pending = ArrayList<HubEvent>()
        // The oldest unmatched event of [type]: events of other types are kept, as the device's next Wait
        // may come before the hub reports the session that ended.
        fun <T : HubEvent> await(type: Class<T>): T {
            val until = System.currentTimeMillis() + 20_000
            while (true) {
                val at = pending.indexOfFirst { type.isInstance(it) }
                if (at >= 0) return type.cast(pending.removeAt(at))
                val left = until - System.currentTimeMillis()
                check(left > 0) { "no ${type.simpleName} after $seen; device: ${log.readText()}" }
                val e = events.poll(left, TimeUnit.MILLISECONDS) ?: continue
                seen += e
                pending += e
            }
        }
        try {
            ServerSocket(0, 4, loopback).use { ss ->
                thread(isDaemon = true) {
                    while (true) {
                        val s = try { ss.accept() } catch (_: java.io.IOException) { break }
                        thread(isDaemon = true) {
                            s.use { hub.server.serve(pairingId, it.getInputStream(), it.getOutputStream(), "device") { runCatching { it.close() } } }
                        }
                    }
                }
                val p = ProcessBuilder(device.path, card.path, ss.localPort.toString(), time.toString(),
                    pairingId.bytes().toHex(), hub.t.store.copyId.bytes().toHex(), "--wait", "2")
                    .redirectErrorStream(true).redirectOutput(log).start()
                lateinit var note: RecordId
                for (i in 0 until 2) {
                    await(HubEvent.WaitingStarted::class.java)
                    if (i == 1) hub.sync.edit { st ->
                        val item = Item(title = "From the desktop", roles = Role.NOTE)
                        check(st.createItem(item))
                        note = item.id
                    }
                    assertEquals(1, hub.server.syncNow(), "sync now $i")
                    val done = await(HubEvent.SessionDone::class.java)
                    assertTrue(done.result.ok, "session $i: ${done.result}")
                    assertEquals(SessionStart.SyncNow, done.startedBy)
                }
                await(HubEvent.WaitingStarted::class.java)
                await(HubEvent.WaitingEnded::class.java) // Abort 7
                check(p.waitFor(30, TimeUnit.SECONDS)) { "device hung" }
                val text = log.readText()
                check(p.exitValue() == 0) { "device exit ${p.exitValue()}: $text" }
                val out = Json.parseToJsonElement(text.trim().lines().last()).jsonObject
                assertEquals(listOf("go", "go", "left"), out["waits"]!!.arr.map { it.jsonPrimitive.content }, text)
                val sessions = out["sessions"]!!.arr
                assertEquals(2, sessions.size, text)
                assertTrue(sessions.all { it.jsonObject["outcome"]!!.jsonPrimitive.content == "done" }, text)
                assertEquals(1, sessions[1].jsonObject["received"]!!.jsonPrimitive.int, text)
                val dev = deviceStore(card)
                assertEquals("From the desktop", dev.item(note)!!.title)
                assertEquals(syncedState(hub.t.store), syncedState(dev), "stores differ" + diff(hub.t.store, dev))
            }
        } finally {
            card.deleteRecursively()
            log.delete()
        }
    }
}
