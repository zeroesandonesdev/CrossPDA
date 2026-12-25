package org.crosspda.hub.sync

import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.CountingRandom
import org.crosspda.hub.store.Entry
import org.crosspda.hub.store.FailingFiles
import org.crosspda.hub.store.FakeClock
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.KnowledgeVector
import org.crosspda.hub.store.MemoryFiles
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.applyIdList
import org.crosspda.hub.store.applyReceived
import org.crosspda.hub.store.ApplyStatus
import org.crosspda.hub.store.export
import org.crosspda.hub.store.syncedRecord
import org.crosspda.hub.store.toHex
import org.crosspda.hub.store.versionCompare

const val T_START = 1_798_113_600_000L // 2026-12-24T12:00Z

fun note(title: String, body: String = "") = Item(title = title, body = body, roles = Role.NOTE)
fun task(title: String) = Item(title = title, roles = Role.TASK)

fun copyFiles(from: MemoryFiles): MemoryFiles = MemoryFiles().also { m ->
    for ((k, v) in from.files) m.files[k] = v.copyOf()
    m.makeDirs("/CrossPDA"); m.makeDirs("/hub")
}

/** The desktop side: a store, its sync file and the engine, over files that can fail. */
class HubSide(val clock: FakeClock = FakeClock(T_START), val files: FailingFiles = FailingFiles(), seed: Int = 500) {
    lateinit var store: PimStore
    lateinit var peers: SyncFile
    lateinit var sync: HubSync
    private var nextSeed = seed

    init { reopen() }

    /** Opens the store again from its files, as after a restart. */
    fun reopen(): HubSide {
        files.fail = false
        files.appendsLeft = Int.MAX_VALUE
        store = PimStore(files, clock, CountingRandom(nextSeed++), "/hub")
        store.open()
        peers = SyncFile(files, "/hub", store.clock) { store.copyId }
        check(peers.open())
        sync = HubSync(store, peers) { 20261224 }
        return this
    }
}

/**
 * A Kotlin fake of the device side (docs/pim-sync-protocol.md, "Session"):
 * newest-wins writes through [applyReceived], its own sync file, and the
 * client's half of every step. Drive it with [start] and [receive].
 */
class FakeDevice(val clock: FakeClock = FakeClock(T_START), val files: MemoryFiles = MemoryFiles(), seed: Int = 1) {
    var store = PimStore(files, clock, CountingRandom(seed), "/CrossPDA")
    var peers: SyncFile
    var areas = SYNCED_AREAS
    lateinit var pairingId: RecordId

    private enum class State { AwaitHello, Sending, Receiving, Finished }

    private var state = State.Finished
    private var trusted = 0L
    private var hubHello: Msg.Hello? = null
    private var shared = emptySet<Int>()
    private var outgoing: List<List<Entry>> = emptyList()
    private var out = 0
    private val ids = ArrayList<RecordId>()
    var abort: Int? = null; private set
    var hubDone: Msg.Done? = null; private set
    var sent = 0; private set
    var received = 0; private set
    var idListChunks = 0; private set
    val finished get() = state == State.Finished

    init {
        store.open()
        peers = SyncFile(files, "/CrossPDA", store.clock) { store.copyId }
        check(peers.open())
    }

    fun reopen(seed: Int = 99): FakeDevice {
        store = PimStore(files, clock, CountingRandom(seed), "/CrossPDA")
        store.open()
        peers = SyncFile(files, "/CrossPDA", store.clock) { store.copyId }
        check(peers.open())
        return this
    }

    val pairing: Pairing get() = peers.pairings.getValue(pairingId)

    fun start(): List<Msg> {
        state = State.AwaitHello
        abort = null; hubDone = null; sent = 0; received = 0; idListChunks = 0
        ids.clear()
        return listOf(Msg.Hello(PROTOCOL_VERSION, FORMAT_VERSION, store.copyId, pairingId, clock.now, ROLE_DEVICE, areas, peers.wireVector()))
    }

    fun lost() { state = State.Finished }

    private fun fail(code: Int): List<Msg> {
        abort = code
        state = State.Finished
        return listOf(Msg.Abort(code))
    }

    fun receive(m: Msg): List<Msg> {
        if (m is Msg.Abort) { abort = m.code; state = State.Finished; return emptyList() }
        if (m is Msg.Keepalive) return emptyList()
        return when {
            state == State.AwaitHello && m is Msg.Hello -> hello(m)
            state == State.Sending && m is Msg.Ack -> if (m.sequence == out.toLong()) next() else fail(ABORT_PROTOCOL_ERROR)
            state == State.Receiving && m is Msg.Batch -> batch(m)
            state == State.Receiving && m is Msg.End -> { peers.raiseVector(m.vector); emptyList() }
            state == State.Receiving && m is Msg.IdList -> { ids += m.ids; idListChunks++; emptyList() }
            state == State.Receiving && m is Msg.Done -> done(m)
            else -> fail(ABORT_PROTOCOL_ERROR)
        }
    }

    private fun hello(h: Msg.Hello): List<Msg> {
        if (h.protocol != PROTOCOL_VERSION) return fail(ABORT_PROTOCOL_VERSION)
        if (h.format > FORMAT_VERSION) return fail(ABORT_FORMAT_VERSION)
        if (h.pairingId != pairingId) return fail(ABORT_NOT_PAIRED)
        var p = pairing
        if (h.copyId != p.peerCopyId) {
            p = p.copy(peerCopyId = h.copyId, peerVector = KnowledgeVector(), peerOwnHighest = 0)
            peers.putPairing(p)
        }
        hubHello = h
        if (h.time > 0) trusted = h.time
        shared = areas.toSet() intersect h.areas.toSet()
        val previous = (p.peerAreas ?: emptyList()).toSet() intersect areas.toSet()
        outgoing = batchesOf(store.export(h.vector, shared, previous))
        out = 0
        state = State.Sending
        return next()
    }

    private fun next(): List<Msg> {
        if (out < outgoing.size) {
            val b = outgoing[out++]
            sent += b.size
            return listOf(Msg.Batch(out.toLong(), b))
        }
        state = State.Receiving
        return listOf(Msg.End(peers.wireVector()))
    }

    private fun batch(b: Msg.Batch): List<Msg> {
        val v = peers.vector
        val r = store.applyReceived(b.entries, trusted, v, shared)
        return when (r.status) {
            ApplyStatus.Ok -> {
                received += r.written.size
                peers.raiseVector(v)
                // The hub's own highest, after the vector (design D16), as the C++ device does.
                val p = pairing
                val highest = b.entries.filter { it.origin == p.peerCopyId }.maxOfOrNull { it.version } ?: 0
                if (versionCompare(highest, p.peerOwnHighest) > 0) peers.putPairing(p.copy(peerOwnHighest = highest))
                listOf(Msg.Ack(b.sequence))
            }
            ApplyStatus.ClockAhead -> fail(ABORT_CLOCK_AHEAD_CODE)
            ApplyStatus.Damaged -> fail(ABORT_PROTOCOL_ERROR)
            ApplyStatus.Failed -> fail(ABORT_CANT_STORE)
        }
    }

    private fun done(d: Msg.Done): List<Msg> {
        if (idListChunks > 0) store.applyIdList(ids, d.vector, shared)
        peers.putPairing(pairing.copy(peerVector = d.vector, lastSession = clock.now, peerAreas = hubHello!!.areas))
        hubDone = d
        state = State.Finished
        return listOf(Msg.Done(peers.wireVector()))
    }
}

/** Pairs [dev] with [hub] directly (pairing itself is group 8). */
fun pair(hub: HubSide, dev: FakeDevice, idByte: Int = 0xA0) {
    val id = RecordId(ByteArray(16) { (idByte + it).toByte() })
    val key = ByteArray(32) { (idByte + 3 * it).toByte() }
    check(hub.peers.putPairing(Pairing(id, key, dev.store.copyId, "X4 Pro")))
    check(dev.peers.putPairing(Pairing(id, key, hub.store.copyId, "Desktop")))
    dev.pairingId = id
}

class Run(val delivered: Int, val hub: SessionResult?, val dev: FakeDevice)

/**
 * Runs one session through the framing, one message at a time. With
 * [cutAfter], the connection drops once that many messages have crossed.
 */
fun runSession(hub: HubSide, dev: FakeDevice, cutAfter: Int = Int.MAX_VALUE, tls: RecordId = dev.pairingId): Run {
    val s = hub.sync.session(tls)
    val toHub = ArrayDeque(dev.start())
    val toDev = ArrayDeque<Msg>()
    var n = 0
    while (toHub.isNotEmpty() || toDev.isNotEmpty()) {
        if (n == cutAfter) {
            s.connectionLost(); dev.lost()
            return Run(n, s.result, dev)
        }
        n++
        if (toHub.isNotEmpty()) {
            val frame = Frames.encode(toHub.removeFirst())
            toDev += s.receive(frame).map { Frames.decode(it) }
        } else {
            val m = toDev.removeFirst()
            if (dev.finished && m !is Msg.Abort) continue
            toHub += dev.receive(Frames.decode(Frames.encode(m)))
        }
    }
    if (!s.closed) s.connectionLost() // the device closed after its Done or Abort
    return Run(n, s.result, dev)
}

/** Every synced record's winning entry, as hex by ID. */
fun syncedState(store: PimStore): Map<RecordId, String> = store.log.slots.values.map { it.entry }
    .filter { syncedRecord(it, SYNCED_AREAS.toSet()) }.associate { it.id to it.encode().toHex() }

fun maxVersion(store: PimStore, origin: CopyId): Long =
    store.log.slots.values.map { it.entry }.filter { it.origin == origin }.map { it.version }.maxWithOrNull { a, b -> versionCompare(a, b) } ?: 0
