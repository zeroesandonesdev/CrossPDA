package org.crosspda.hub.sync

import org.crosspda.hub.store.CopyId
import org.crosspda.hub.store.Field
import org.crosspda.hub.store.Entry
import org.crosspda.hub.store.KnowledgeVector
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.SyncFile
import org.crosspda.hub.store.TAG_FIELD_STAMPS
import org.crosspda.hub.store.TYPE_SETTINGS
import org.crosspda.hub.store.VersionClock
import org.crosspda.hub.store.export
import org.crosspda.hub.store.idList
import org.crosspda.hub.store.tidyTasksWithBackup
import org.crosspda.hub.store.versionCompare
import kotlin.concurrent.Volatile
import kotlin.jvm.Synchronized

/** Hub-only pairing fields (docs/pim-record-format.md, "Pairing"): Inbox adoption pending, and the device's area 1. */
const val TAG_ADOPT_PENDING = 64
const val TAG_DEVICE_AREA1 = 65

const val MARKER_KEEP_MS = 30L * 24 * 3600 * 1000
const val IDLE_TIMEOUT_MS = 30_000L
const val KEEPALIVE_AFTER_MS = 10_000L
private const val CLOCK_AHEAD_MS = 86_400_000L

/**
 * The hub's sync engine around one store and its sync file: one session at a
 * time (design D12), UI edits queued while it runs, and compaction with the
 * marker rule (design D8). [localDate] gives today's local date as YYYYMMDD
 * for conflict-note titles; it and [localSeconds] (seconds since local
 * midnight) name the update backup before a session's splitting tidy.
 */
class HubSync(
    val store: PimStore, val peers: SyncFile, private val localSeconds: () -> Int = { 0 }, private val localDate: () -> Int,
) {
    private var active: HubSession? = null
    private var draining = false
    private val queued = ArrayList<(PimStore) -> Unit>()

    /** Called with what a queued or direct edit threw; the edits after it still run. */
    var onEditError: (Throwable) -> Unit = {}

    /** Called with a line for the hub's log: a session's task tidy that didn't run or had failed steps. */
    var onLog: (String) -> Unit = {}

    /** Set once the hub has removed a deletion marker; kept as a file in the store folder (design D8). */
    val markersRemovedPath: String get() = "${store.dir}/markers-removed"
    val markersRemoved: Boolean get() = store.files.exists(markersRemovedPath)

    /**
     * True while a session runs or its queued edits drain. Lock-free, so a
     * window can poll it without waiting on this object's monitor.
     */
    @Volatile
    var busy: Boolean = false
        private set

    /**
     * Called when [busy] turns true (a session took the store) and false
     * (it ended and its queued edits are written). Runs under this object's
     * monitor, inside the session's storeLock: it must not block or take
     * storeLock. Never use it to decide whether an edit is safe; [edit]
     * queues on its own. What it throws is ignored, so a listener can't
     * leave the store held.
     */
    var onBusyChange: (Boolean) -> Unit = {}

    /**
     * Called after an [edit] wrote a change of this copy's own (a new item,
     * setting or deletion version), now or from the queue after a session.
     * Sessions never call it: what a sync merges is not a local change, so
     * automatic sync can't answer a sync with another (hub-desktop-redesign
     * 11.4). Same rules as [onBusyChange]: under this object's monitor, must
     * not block or take storeLock; what it throws goes to [onEditError].
     */
    var onLocalChange: () -> Unit = {}

    private fun notifyBusy(b: Boolean) {
        try {
            onBusyChange(b)
        } catch (t: Throwable) {
            // A display hook: the session goes on either way, but say why.
            onEditError(t)
        }
    }

    /**
     * Runs [change] now, or after the running session ends (design D12). The
     * UI, compaction and backups go through here so nothing else writes the
     * store while a session does. [change] runs under this object's monitor
     * and must never take the server's storeLock: sessions take storeLock
     * then this monitor, so the reverse order deadlocks.
     */
    @Synchronized
    fun edit(change: (PimStore) -> Unit) {
        if (active != null || draining) queued += change else runIsolated(change)
    }

    private fun runIsolated(change: (PimStore) -> Unit) {
        val before = store.log.ownWrites
        try {
            change(store)
        } catch (t: Throwable) {
            onEditError(t)
        }
        if (store.log.ownWrites != before) {
            try {
                onLocalChange()
            } catch (t: Throwable) {
                onEditError(t)
            }
        }
    }

    /** The pairing whose session holds the store, or null (for the Sync page's device state). */
    val activePairing: RecordId?
        @Synchronized get() = active?.pairingId

    /** A session for one connection; [tlsIdentity] is the PSK identity the TLS handshake used. */
    fun session(tlsIdentity: RecordId): HubSession = HubSession(this, tlsIdentity)

    @Synchronized
    internal fun begin(s: HubSession): Boolean {
        if (active != null) return false
        active = s
        busy = true
        notifyBusy(true)
        return true
    }

    /**
     * Releases the lock and runs the queued edits in order, each on its own
     * (one that throws doesn't stop the rest). Edits made meanwhile queue
     * behind them, so none jumps ahead.
     */
    @Synchronized
    internal fun end(s: HubSession) {
        if (active !== s) return
        active = null
        draining = true
        try {
            while (queued.isNotEmpty()) runIsolated(queued.removeAt(0))
        } finally {
            draining = false
            busy = false
            notifyBusy(false)
        }
    }

    internal fun localDateNow(): Int = localDate()
    internal fun localSecondsNow(): Int = localSeconds()

    /**
     * Deletion markers compaction may drop: at least one pairing, every
     * pairing's peer vector covers the marker, and it is older than 30 days.
     */
    fun expiredMarkers(): Set<RecordId> {
        val pairings = peers.pairings.values
        val now = store.wallClock.nowMs()
        if (pairings.isEmpty() || now <= 0) return emptySet()
        return store.log.slots.values.map { it.entry }.filter { e ->
            e.isDeleted && VersionClock.timeOf(e.version) + MARKER_KEEP_MS <= now &&
                pairings.all { it.peerVector.covers(e.origin, e.version) }
        }.map { it.id }.toSet()
    }

    /**
     * Compacts the store, dropping expired markers. The "markers removed"
     * file is written first, so a cut never leaves a removal unrecorded.
     * Runs after the session if one is running.
     */
    fun compact(onDone: (Boolean) -> Unit = {}) = edit {
        val drop = expiredMarkers()
        var ok = true
        if (drop.isNotEmpty() && !markersRemoved) ok = store.files.append(markersRemovedPath, ByteArray(0)) || markersRemoved
        if (ok) ok = store.log.compact(drop)
        if (ok) for (id in drop) store.refresh(id)
        onDone(ok)
    }
}

/** How a session ended, for the Sync page. */
data class SessionResult(
    val ok: Boolean,
    val abort: Int? = null,
    val peer: CopyId? = null,
    val merged: Int = 0,
    val sent: Int = 0,
    val conflicts: Int = 0,
    val restored: Int = 0,
    /** The device's time from its Hello minus the hub's, or null if the device sent none. */
    val deviceClockOffsetMs: Long? = null,
    /** The pairing the session's TLS handshake used. */
    val pairingId: RecordId? = null,
    /** The conflict notes the merge made, for the desktop's sync log. */
    val conflictNoteIds: List<RecordId> = emptyList(),
)

/**
 * The hub's side of one session (docs/pim-sync-protocol.md, "Session"), with
 * no transport: feed each received message to [receive] and send what it
 * returns, in order. After [closed] the connection is closed. [receive] and
 * [connectionLost] are synchronised; [keepaliveIfIdle] and [idleExpired] take
 * no lock, so a timer thread can send a Keepalive while [receive] is busy
 * merging (the caller serialises writes to the connection). An exception
 * while handling a message ends the session with Abort 6 and releases the lock.
 */
class HubSession internal constructor(private val sync: HubSync, private val tlsIdentity: RecordId) {
    internal val pairingId: RecordId get() = tlsIdentity
    private enum class State { AwaitHello, Receiving, Sending, AwaitDone, Closed }

    @Volatile private var state = State.AwaitHello
    private var owner = false
    private var pairing: Pairing? = null
    private var deviceHello: Msg.Hello? = null
    private var shared = emptySet<Int>()
    private var previousShared = emptySet<Int>()
    private var expect = 1L
    private var outgoing: List<List<Entry>> = emptyList()
    private var outIndex = 0
    private var sentCount = 0
    private val merge = HubMerge(sync.store, sync::localDateNow)
    private var clockOffset: Long? = null

    @Volatile private var lastReceived = now()
    @Volatile private var lastSent = now()

    var result: SessionResult? = null
        private set
    val closed: Boolean get() = state == State.Closed

    private val store get() = sync.store
    private val peers get() = sync.peers
    private fun now() = sync.store.wallClock.nowMs()

    /** Frame in, frames out; a malformed frame ends the session with Abort 8. */
    @Synchronized
    fun receive(frame: ByteArray): List<ByteArray> {
        val m = try {
            Frames.decode(frame)
        } catch (e: ProtocolError) {
            return abort(ABORT_PROTOCOL_ERROR, e.message ?: "").map { Frames.encode(it) }
        }
        return receive(m).map { Frames.encode(it) }
    }

    @Synchronized
    fun receive(m: Msg): List<Msg> {
        if (closed) return emptyList()
        lastReceived = now()
        val out = try {
            handle(m)
        } catch (t: Throwable) {
            if (closed) emptyList() else abort(ABORT_CANT_STORE, "internal error")
        } finally {
            if (closed && owner) finish(ok = false)
        }
        if (out.isNotEmpty()) lastSent = now()
        return out
    }

    private fun handle(m: Msg): List<Msg> {
        return when {
            m is Msg.Abort -> finish(ok = false, abort = m.code)
            m is Msg.Keepalive -> emptyList()
            state == State.AwaitHello && m is Msg.Hello -> hello(m)
            state == State.Receiving && m is Msg.Batch -> batch(m)
            state == State.Receiving && m is Msg.End -> deviceEnd(m)
            state == State.Sending && m is Msg.Ack -> ack(m)
            state == State.AwaitDone && m is Msg.Done -> done(m)
            else -> abort(ABORT_PROTOCOL_ERROR, "unexpected message")
        }
    }

    /** The byte stream broke the framing (a bad length): Abort 8, as a frame to send before closing. */
    @Synchronized
    fun streamError(reason: String): List<ByteArray> =
        if (closed) emptyList() else abort(ABORT_PROTOCOL_ERROR, reason).map { Frames.encode(it) }

    /** The connection dropped or timed out: nothing more is sent; what was acked stays. */
    @Synchronized
    fun connectionLost() {
        if (!closed) finish(ok = false)
    }

    /** True once the device has sent nothing for 30 s (the caller then closes the connection). */
    fun idleExpired(nowMs: Long): Boolean = !closed && nowMs - lastReceived > IDLE_TIMEOUT_MS

    /** A Keepalive frame if the hub is busy and has sent nothing for 10 s. */
    fun keepaliveIfIdle(nowMs: Long): ByteArray? {
        if (closed || nowMs - lastSent < KEEPALIVE_AFTER_MS) return null
        lastSent = nowMs
        return Frames.encode(Msg.Keepalive)
    }

    private fun abort(code: Int, reason: String): List<Msg> = listOf(Msg.Abort(code, reason)) + finish(ok = false, abort = code)

    private fun finish(ok: Boolean, abort: Int? = null): List<Msg> {
        state = State.Closed
        result = SessionResult(ok, abort, deviceHello?.copyId, merge.merged, sentCount, merge.conflicts, merge.restored, clockOffset, tlsIdentity, merge.conflictNoteIds.toList())
        if (owner) sync.end(this)
        owner = false
        return emptyList()
    }

    private fun hello(h: Msg.Hello): List<Msg> {
        if (!sync.begin(this)) return listOf(Msg.Abort(ABORT_BUSY, "busy")).also { finish(ok = false, abort = ABORT_BUSY) }
        owner = true
        deviceHello = h
        if (h.protocol != PROTOCOL_VERSION) return abort(ABORT_PROTOCOL_VERSION, "protocol version")
        if (h.format > FORMAT_VERSION) return abort(ABORT_FORMAT_VERSION, "record format")
        if (h.role != ROLE_DEVICE) return abort(ABORT_PROTOCOL_ERROR, "role")
        var p = peers.pairings[h.pairingId]
        if (p == null || tlsIdentity != h.pairingId) return abort(ABORT_NOT_PAIRED, "not paired")
        if (h.copyId != p.peerCopyId) {
            // A new copy ID behind an authenticated pairing (design D10): its old peer state no longer applies.
            p = p.copy(peerCopyId = h.copyId, peerVector = KnowledgeVector(), peerOwnHighest = 0)
            if (!peers.putPairing(p)) return abort(ABORT_CANT_STORE, "sync file")
        } else if (versionCompare(h.vector[h.copyId], p.peerOwnHighest) < 0) {
            return abort(ABORT_LOOKS_COPIED, "looks copied") // design D16
        }
        if (p.lastSession == null && p.unknown.none { it.tag == TAG_ADOPT_PENDING }) {
            val inbox = store.defaultNotebook()
            if (!inbox.isZero) {
                // Kept with the pairing, so a cut first session still adopts (design D13).
                p = p.copy(unknown = p.unknown + Field(TAG_ADOPT_PENDING, inbox.bytes()))
                if (!peers.putPairing(p)) return abort(ABORT_CANT_STORE, "sync file")
            }
        }
        pairing = p
        shared = h.areas.toSet() intersect SYNCED_AREAS.toSet()
        previousShared = (p.peerAreas ?: emptyList()).toSet() intersect SYNCED_AREAS.toSet()
        val t = now()
        if (h.time > 0 && t > 0) clockOffset = h.time - t
        state = State.Receiving
        expect = 1
        return listOf(
            Msg.Hello(PROTOCOL_VERSION, FORMAT_VERSION, store.copyId, h.pairingId, t, ROLE_HUB, SYNCED_AREAS, peers.wireVector()),
        )
    }

    private fun valid(e: Entry): Boolean {
        if (!e.isRecord || e.id.isZero) return false
        if (e.type == TYPE_SETTINGS) return e.id.settingsArea?.let { it in shared } == true
        return true
    }

    /** The hub's vector on the wire holds its own entry too, so at most 255 other origins. */
    private fun tooManyOrigins(v: KnowledgeVector) = v.entries.count { it.value != 0L && it.key != store.copyId } + 1 > KnowledgeVector.MAX_ENTRIES

    private fun batch(b: Msg.Batch): List<Msg> {
        if (b.sequence != expect) return abort(ABORT_PROTOCOL_ERROR, "sequence")
        val bytes = b.entries.sumOf { org.crosspda.hub.store.EntryCodec.encodedSize(it) }
        if (b.entries.size > BATCH_MAX_ENTRIES || (b.entries.size > 1 && bytes > BATCH_MAX_BYTES)) {
            return abort(ABORT_PROTOCOL_ERROR, "batch too large")
        }
        if (!b.entries.all { valid(it) }) return abort(ABORT_PROTOCOL_ERROR, "record not synced")
        val hub = store.copyId
        val raised = peers.vector
        for (e in b.entries) if (e.origin != hub) raised.raise(e.origin, e.version)
        if (tooManyOrigins(raised)) return abort(ABORT_CANT_STORE, "too many copies")
        val t = now()
        if (t > 0 && b.entries.any { VersionClock.timeOf(it.version) - t > CLOCK_AHEAD_MS }) {
            return abort(ABORT_CLOCK_AHEAD_CODE, "clock ahead")
        }
        if (!merge.receiveBatch(b.entries)) {
            return abort(merge.abort ?: ABORT_CANT_STORE, if (merge.abort != null) "looks copied" else "could not save")
        }
        // The batch is durable (every append is flushed); raise the vector, then ack.
        val p = pairing!!
        var np = p
        for (e in b.entries) if (e.origin == p.peerCopyId && versionCompare(e.version, np.peerOwnHighest) > 0) np = np.copy(peerOwnHighest = e.version)
        if (p.unknown.any { it.tag == TAG_ADOPT_PENDING }) {
            // The device's area 1 as received, kept with the pairing until the adoption is done.
            val area1 = b.entries.lastOrNull { it.id == RecordId.settings(1) && !it.isDeleted && it.origin == p.peerCopyId }
            val held = np.unknown.firstOrNull { it.tag == TAG_DEVICE_AREA1 }?.let { org.crosspda.hub.store.EntryCodec.decode(it.value) }
            if (area1 != null && (held == null || area1.winsOver(held))) {
                np = np.copy(unknown = np.unknown.filter { it.tag != TAG_DEVICE_AREA1 } + Field(TAG_DEVICE_AREA1, area1.encode()))
            }
        }
        // The vector first, then the pairing (own-highest): a cut between them only leaves own-highest lower.
        if (!peers.raiseVector(raised)) return abort(ABORT_CANT_STORE, "sync file")
        if (np != p) {
            if (!peers.putPairing(np)) return abort(ABORT_CANT_STORE, "sync file")
            pairing = np
        }
        expect++
        return listOf(Msg.Ack(b.sequence))
    }

    private fun deviceEnd(m: Msg.End): List<Msg> {
        // The device's direction is over: files left with no note are swept, and their markers go back in step 5.
        if (!merge.endOfDirection()) return abort(ABORT_CANT_STORE, "could not save")
        val v = peers.vector.also { it.raiseAll(m.vector.without(store.copyId)) }
        if (tooManyOrigins(v)) return abort(ABORT_CANT_STORE, "too many copies")
        if (!peers.raiseVector(m.vector)) return abort(ABORT_CANT_STORE, "sync file")
        if (!adoptInbox()) return abort(ABORT_CANT_STORE, "could not save")
        // What the device sent may hold mixed items or tasks with a notebook from older copies: tidied here
        // (tasks-without-notebooks D4), so the splits and clears go back in step 5 and both copies end the same.
        // An update backup first if it splits; if that fails nothing is tidied, as at open. A step that fails is
        // tried again by the next session or the next open.
        when (val failed = store.tidyTasksWithBackup(sync.localDateNow(), sync.localSecondsNow())) {
            null -> sync.onLog("no backup before tidying tasks; they are tidied at the next session or start")
            0 -> {}
            else -> sync.onLog("$failed task tidy steps failed; they are tried again at the next session or start")
        }
        outgoing = batchesOf(store.export(deviceHello!!.vector, shared, previousShared))
        outIndex = 0
        state = State.Sending
        return nextOut()
    }

    /**
     * Inbox adoption, while the pairing holds "adoption pending" (design D13;
     * protocol "First session of a pairing"): the hub's Inbox items and child
     * notebooks move into the device's Inbox, the hub's Inbox is deleted, and
     * area 1 is written with exactly the device's values. These are hub edits
     * and go to the device in step 5. Every step can run again, so a cut or a
     * failed write is finished by the next session. Waits while the device's
     * area 1 or its Inbox notebook isn't held. False if a write failed.
     */
    private fun adoptInbox(): Boolean {
        val p = pairing!!
        val hubInbox = p.unknown.firstOrNull { it.tag == TAG_ADOPT_PENDING && it.value.size == 16 }?.let { RecordId(it.value) } ?: return true
        val dev = p.unknown.firstOrNull { it.tag == TAG_DEVICE_AREA1 }?.let { org.crosspda.hub.store.EntryCodec.decode(it.value) } ?: return true
        val fields = dev.fields.filter { it.tag != TAG_FIELD_STAMPS }
        val devInbox = fields.lastOrNull { it.tag == 1 && it.value.size == 16 }?.let { RecordId(it.value) }
        if (devInbox != null && devInbox != hubInbox) {
            if (store.notebook(devInbox) == null) return true
            if (!store.adoptNotebook(hubInbox, devInbox)) return false
            if (!store.writeSettings(1, fields)) return false
        }
        return clearAdoption()
    }

    private fun clearAdoption(): Boolean {
        val p = pairing!!
        if (p.unknown.none { it.tag == TAG_ADOPT_PENDING || it.tag == TAG_DEVICE_AREA1 }) return true
        val np = p.copy(unknown = p.unknown.filter { it.tag != TAG_ADOPT_PENDING && it.tag != TAG_DEVICE_AREA1 })
        if (!peers.putPairing(np)) return false
        pairing = np
        return true
    }

    private fun ack(a: Msg.Ack): List<Msg> {
        if (a.sequence != (outIndex).toLong()) return abort(ABORT_PROTOCOL_ERROR, "sequence")
        return nextOut()
    }

    /** The next batch (its Ack moves on), or End, the ID list if needed, and Done. */
    private fun nextOut(): List<Msg> {
        if (outIndex < outgoing.size) {
            val b = outgoing[outIndex++]
            sentCount += b.size
            return listOf(Msg.Batch(outIndex.toLong(), b))
        }
        val out = ArrayList<Msg>()
        val vector = peers.wireVector()
        out += Msg.End(vector)
        if (pairing!!.lastSession == null && sync.markersRemoved) {
            val ids = store.idList(shared)
            val chunks = ids.chunked(ID_LIST_CHUNK).ifEmpty { listOf(emptyList()) }
            chunks.forEachIndexed { i, c -> out += Msg.IdList(i.toLong(), i == chunks.lastIndex, c) }
        }
        out += Msg.Done(vector, merge.merged.toLong(), sentCount.toLong(), merge.conflicts.toLong(), merge.restored.toLong())
        state = State.AwaitDone
        return out
    }

    private fun done(d: Msg.Done): List<Msg> {
        val p = pairing!!.copy(
            peerVector = d.vector, lastSession = now(), peerAreas = deviceHello!!.areas,
            // The first session is over: an adoption still waiting is dropped.
            unknown = pairing!!.unknown.filter { it.tag != TAG_ADOPT_PENDING && it.tag != TAG_DEVICE_AREA1 },
        )
        if (!peers.putPairing(p)) return abort(ABORT_CANT_STORE, "sync file")
        pairing = p
        return finish(ok = true)
    }
}
