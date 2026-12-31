package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.panels.SyncFocus
import org.crosspda.hub.desktop.ui.panels.SyncDialogs
import androidx.compose.runtime.remember
import org.crosspda.hub.desktop.ui.panels.SyncPanel
import org.crosspda.hub.desktop.ui.panels.ThisComputerSection
import org.crosspda.hub.desktop.ui.panels.FirmwareDialog
import org.crosspda.hub.desktop.ui.components.CustomFrame

import org.crosspda.hub.desktop.ui.skin.SkinController

import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.snapshotFlow
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import org.crosspda.hub.net.AutoSyncGo
import org.crosspda.hub.net.CANCEL_CODES_DIFFER
import org.crosspda.hub.net.CANCEL_TIMEOUT
import org.crosspda.hub.net.CANCEL_USER
import org.crosspda.hub.net.HubEvent
import org.crosspda.hub.net.HubServer
import org.crosspda.hub.net.PORT_DISCOVERY
import org.crosspda.hub.net.PORT_PAIRING
import org.crosspda.hub.net.PORT_SESSION
import org.crosspda.hub.net.PairingEvent
import org.crosspda.hub.net.SessionStart
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.sync.ABORT_BUSY
import org.crosspda.hub.sync.ABORT_CANCELLED
import org.crosspda.hub.sync.ABORT_CANT_STORE
import org.crosspda.hub.sync.ABORT_CLOCK_AHEAD_CODE
import org.crosspda.hub.sync.ABORT_FORMAT_VERSION
import org.crosspda.hub.sync.ABORT_LOOKS_COPIED
import org.crosspda.hub.sync.ABORT_NOT_PAIRED
import org.crosspda.hub.sync.ABORT_PROTOCOL_VERSION
import org.crosspda.hub.sync.SessionResult
import java.io.File
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter
import java.util.concurrent.ConcurrentHashMap
import java.util.concurrent.ExecutorService
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit

// The Sync page's state (hub-sync task 9.6): paired devices with their last
// sync, pairing with the code, removing a pairing, and the "sync running"
// state; ui/panels/SyncPanel.kt draws it (redesign 16.9). Wording follows
// the device's Sync screens (STR_PIM_SYNC_*).

/** Where pairing stands, as the page shows it. */
sealed class PairStage {
    object Closed : PairStage()
    /** The pairing port is open; waiting for a device to connect. */
    object Waiting : PairStage()
    data class Code(val code: String, val deviceName: String) : PairStage()
    /** Confirm was pressed; waiting for the device's Match. */
    data class Confirming(val deviceName: String) : PairStage()
}

/** How a device's last session in this run ended. [atMs] is wall time. */
data class SessionOutcome(val atMs: Long, val ok: Boolean, val text: String, val from: String)

/** One paired device. [lastSyncMs] comes from the sync file (kept across restarts); [outcome] from this run. */
data class DeviceRow(val id: RecordId, val name: String, val lastSyncMs: Long?, val outcome: SessionOutcome?)

/** A paired device's state on the Sync page (design D12). Waiting and Live come with redesign groups 9 and 11. */
enum class DeviceState(val label: String) { NotConnected("Not connected"), Syncing("Syncing"), Waiting("Waiting"), Live("Live") }

/** A sync log entry for [r] with [device], at [atMs]: "Done" or the error in the device's words. */
fun logEntryFor(r: SessionResult, device: String, atMs: Long, startedBy: StartedBy = StartedBy.Device) = SyncLogEntry(
    atMs = atMs, device = device, startedBy = startedBy, sent = r.sent, received = r.merged, conflicts = r.conflicts,
    restored = r.restored, ok = r.ok, result = if (r.ok) "Done" else describeSession(r), conflictNotes = r.conflictNoteIds,
)

/** The device's result wording (STR_PIM_SYNC_*), seen from the computer. */
fun describeSession(r: SessionResult): String = if (r.ok) {
    buildList {
        add("Sync finished")
        add("Sent ${r.sent}, received ${r.merged}")
        if (r.conflicts > 0) add("${r.conflicts} conflicts: both copies kept")
        if (r.restored > 0) add("${r.restored} items restored")
    }.joinToString(". ")
} else when (r.abort) {
    null -> "The connection was lost. Sync again to finish."
    ABORT_BUSY -> "Another device was syncing. Sync again."
    ABORT_PROTOCOL_VERSION, ABORT_FORMAT_VERSION -> "Update the desktop app or the firmware."
    ABORT_LOOKS_COPIED -> "The device's data looks copied from another device or an old card. On the device use Advanced, Reset sync identity."
    ABORT_NOT_PAIRED -> "Not paired. Pair again."
    ABORT_CANT_STORE -> "Sync failed: could not save."
    ABORT_CANCELLED -> "Sync cancelled. The next sync finishes the exchange."
    ABORT_CLOCK_AHEAD_CODE -> "A clock is more than a day ahead. Fix it, then sync again."
    else -> "Sync failed."
}

/**
 * How a pairing ended, saying who ended it. The device's wording
 * (STR_PIM_SYNC_CODES_DIFFER and friends) where it has one.
 */
fun describePairingEnd(e: PairingEvent.Cancelled): String = when {
    e.saveFailed -> "Could not save the pairing. Try again."
    e.reason == CANCEL_CODES_DIFFER -> if (e.byDevice) "The device says the codes did not match. Not paired." else "The codes did not match. Not paired."
    e.reason == CANCEL_TIMEOUT -> "Pairing timed out."
    // A dropped connection also shows as cancelled by the device.
    e.reason == CANCEL_USER -> if (e.byDevice) "Pairing was cancelled on the device." else "Pairing was cancelled."
    else -> if (e.byDevice) "The device stopped pairing. Try again." else "Pairing failed. Try again."
}

/** Longest [SyncController.holdSync] waits for a Go being sent. */
private const val GO_DRAIN_SECONDS = 5L

private val WHEN = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm")
private val SHORT_WHEN = DateTimeFormatter.ofPattern("d MMM HH:mm", java.util.Locale.ENGLISH)

/** "/192.168.1.5:50123" → "192.168.1.5". */
internal fun hostOf(from: String): String = from.removePrefix("/").substringBeforeLast(':').ifEmpty { from }

/**
 * The Sync page's state. [onEvent] takes the server's events on its network
 * threads. Every change goes through [publish]: one lock and one snapshot,
 * so changes from the UI and the network can't conflict or interleave.
 * Store calls run on one worker and pairing calls on another, in order,
 * never on the UI thread.
 */
class SyncController(
    private val nowMs: () -> Long = System::currentTimeMillis,
    private val zone: () -> ZoneId = ZoneId::systemDefault,
    /** The store folder, for the sync log (opened by [attach], once the folder is locked); null keeps no log. */
    private val logFolder: File? = null,
) {
    // Declared before the states that use it.
    private val rp = Republisher()

    /** Set once the hub runs. The page reads the pairings when it appears and when this changes. */
    var server by mutableStateOf<HubServer?>(null, rp.policy())
        private set

    var status by mutableStateOf("Starting…", rp.policy())
        private set
    var stage by mutableStateOf<PairStage>(PairStage.Closed, rp.policy())
        private set
    /** The last pairing's outcome ("Paired with …", "The codes did not match. …"). */
    var pairingNote by mutableStateOf("", rp.policy())
        private set
    var devices by mutableStateOf(emptyList<DeviceRow>(), rp.policy())
        private set
    /** A session holds the store; edits queue until it ends (design D12). Display only. */
    var running by mutableStateOf(false, rp.policy())
        private set
    /** The pairing waiting for "Remove pairing" to be confirmed. */
    var removing by mutableStateOf<DeviceRow?>(null, rp.policy())
        private set
    /** The last connection that never became a session. */
    var refused by mutableStateOf("", rp.policy())
        private set
    var ports by mutableStateOf(Triple(PORT_DISCOVERY, PORT_SESSION, PORT_PAIRING), rp.policy())
        private set
    /** The pairing whose session runs, if the server said. */
    var syncing by mutableStateOf<RecordId?>(null, rp.policy())
        private set
    /** Devices waiting for Sync now (on the device: Sync > Wait for computer). */
    var waiting by mutableStateOf(emptySet<RecordId>(), rp.policy())
        private set
    /** The sync log, newest first. */
    var log by mutableStateOf(emptyList<LoggedSync>(), rp.policy())
        private set
    /** Why the sync log can't be read or saved, or null. */
    var logNotice by mutableStateOf<String?>(null, rp.policy())
        private set

    /** The newest session was started by Sync automatically (for the status bar). */
    var lastAutomatic by mutableStateOf(false, rp.policy())
        private set

    /** Called after a session ends, so the window reads the store again. */
    var onSessionDone: () -> Unit = {}

    /** Options > Sync automatically; read on the auto-sync timer. Set by the window. */
    @Volatile var syncAutomatically: () -> Boolean = { true }
    private val autoGo = AutoSyncGo({ syncAutomatically() }) {
        goWorker.execute {
            // Checked on the worker, so a hold that came in after the timer still stops it.
            val send = synchronized(holdLock) {
                if (holding) goAfterHold = true
                !holding
            }
            if (send) server?.syncNow(start = SessionStart.Automatic)
        }
    }

    // "Update firmware..." holds sync while it writes (hub-firmware-update D6): no Go is sent.
    private val holdLock = Any()
    private var holding = false
    private var goAfterHold = false

    /** Sync is held by [holdSync]. */
    val held: Boolean get() = synchronized(holdLock) { holding }

    /**
     * Holds sync: Sync now and automatic syncs send no Go until
     * [releaseSync], and a Go already being sent is waited for (up to a few
     * seconds). A session already running carries on. Call off the UI thread.
     */
    fun holdSync() {
        synchronized(holdLock) { holding = true }
        try {
            goWorker.submit {}.get(GO_DRAIN_SECONDS, TimeUnit.SECONDS)
        } catch (e: Exception) {
            // Closed, or a Go still sending: the session it starts is waited for as any other.
        }
    }

    /** Ends [holdSync]; an automatic sync that came due meanwhile goes out after the usual delay. */
    fun releaseSync() {
        val again = synchronized(holdLock) {
            holding = false
            goAfterHold.also { goAfterHold = false }
        }
        if (again) autoGo.changed()
    }

    /**
     * A change was saved on the desktop (HubSync.onLocalChange; never a
     * merge). About 5 s after the last one, Go goes to every waiting device.
     */
    fun localChange() = autoGo.changed()

    private val lock = Any()
    /** The pairing [pairingNote] is about, so removing another device keeps it. */
    private var noteAbout: RecordId? = null
    private val outcomes = ConcurrentHashMap<RecordId, SessionOutcome>()
    private val storeWorker = worker("hub-sync-store")
    private val pairWorker = worker("hub-sync-pair")
    /** Sends Go: a network write, never on the UI thread. */
    private val goWorker = worker("hub-sync-go")
    @Volatile private var syncLog: SyncLog? = null

    /**
     * Called once the hub runs, so the store folder is locked: opens the sync
     * log (a second copy of the app never touches it) and reads the pairings,
     * so the status bar has the last sync before the Sync page is opened.
     */
    fun attach(server: HubServer) {
        publish { this.server = server }
        if (syncLog == null && logFolder != null) {
            syncLog = SyncLog(logFolder) { entries, notice ->
                publish {
                    log = entries
                    logNotice = notice
                }
            }.also { it.load() }
        }
        refresh()
    }

    /** Writes every value again once the window is composed (see [Republisher]). */
    fun windowShown() = publish {
        rp.all {
            server = server; status = status; stage = stage; pairingNote = pairingNote; devices = devices
            running = running; removing = removing; refused = refused; ports = ports
            syncing = syncing; waiting = waiting; log = log; logNotice = logNotice; lastAutomatic = lastAutomatic
        }
    }

    /** A startup failure, shown in place of the listening line. */
    fun failed(message: String) = publish { status = message }

    internal fun time(ms: Long): String = Instant.ofEpochMilli(ms).atZone(zone()).format(WHEN)

    /** "26 Dec 09:12": the log's and the status bar's times. */
    fun shortTime(ms: Long): String = Instant.ofEpochMilli(ms).atZone(zone()).format(SHORT_WHEN)

    /**
     * Sync now: Go to [id], or to every waiting device in turn. Off the UI
     * thread; a device that stopped waiting meanwhile is skipped.
     */
    fun syncNow(id: RecordId? = null) = goWorker.execute {
        if (held) return@execute
        val s = server ?: return@execute
        if (id == null) s.syncNow() else s.syncNow(listOf(id))
    }

    /** [d]'s state now. */
    fun stateOf(d: DeviceRow): DeviceState = when {
        running && syncing == d.id -> DeviceState.Syncing
        d.id in waiting -> DeviceState.Waiting
        else -> DeviceState.NotConnected
    }

    /** The newest finished sync of any paired device (kept in the sync file), or null. */
    val lastSyncMs: Long? get() = devices.mapNotNull { it.lastSyncMs }.maxOrNull()

    fun onEvent(e: HubEvent) {
        when (e) {
            is HubEvent.Listening -> publish {
                status = "Listening"
                ports = Triple(e.discoveryPort, e.sessionPort, ports.third)
            }
            is HubEvent.PairingOpen -> publish {
                stage = PairStage.Waiting
                note("")
                ports = Triple(ports.first, ports.second, e.port)
            }
            is HubEvent.PairingClosed -> publish { stage = PairStage.Closed }
            is HubEvent.PairingStep -> when (val p = e.event) {
                is PairingEvent.Code -> publish { stage = PairStage.Code(p.code, p.deviceName) }
                is PairingEvent.Paired -> paired(p.pairingId, "Paired with ${shownDeviceName(p.deviceName)}")
                is PairingEvent.Unconfirmed -> paired(
                    p.pairingId,
                    "Saved the pairing with ${shownDeviceName(p.deviceName)}, but the connection dropped before the device got the last step. " +
                        "If the device doesn't show it as paired, pair again.",
                )
                is PairingEvent.Cancelled -> publish {
                    note(describePairingEnd(p))
                    if (stage != PairStage.Closed) stage = PairStage.Waiting
                }
            }
            is HubEvent.SessionStarted -> publish {
                running = true
                syncing = e.pairingId
            }
            is HubEvent.SessionEnded -> publish {
                running = false
                syncing = null
            }
            is HubEvent.SessionDone -> {
                val at = nowMs()
                val id = e.result.pairingId
                publish { lastAutomatic = e.startedBy == SessionStart.Automatic }
                id?.let { outcomes[it] = SessionOutcome(at, e.result.ok, describeSession(e.result), hostOf(e.from)) }
                storeWorker.execute {
                    // Named as the pairing has it, read before a Remove asked for later can drop it.
                    val name = runCatching { server?.pairings()?.firstOrNull { it.id == id } }.getOrNull()
                        ?.let { it.peerName.ifEmpty { it.peerCopyId.toString() } }
                    val by = when (e.startedBy) {
                        SessionStart.Device -> StartedBy.Device
                        SessionStart.SyncNow -> StartedBy.SyncNow
                        SessionStart.Automatic -> StartedBy.Automatic
                    }
                    syncLog?.add(logEntryFor(e.result, name ?: hostOf(e.from), at, by))
                    readPairings()
                }
                onSessionDone()
            }
            is HubEvent.WaitingStarted -> publish { waiting = waiting + e.pairingId }
            is HubEvent.WaitingEnded -> publish { waiting = waiting - e.pairingId }
            is HubEvent.ConnectionRefused -> publish {
                refused = "${time(nowMs())} Refused a connection from ${hostOf(e.from)}: ${e.why}"
            }
        }
    }

    private fun paired(id: RecordId, text: String) {
        publish { note(text, id) }
        refresh()
        // Done, as on the device: the pairing port closes.
        pairWorker.execute { server?.closePairing() }
    }

    /** Reads the pairings again, on the store worker (in order, so the last read wins). */
    fun refresh() {
        storeWorker.execute { readPairings() }
    }

    private fun readPairings() {
        val s = server ?: return
        val held = s.pairings()
        // A replaced or removed pairing's outcome is no longer shown.
        outcomes.keys.retainAll(held.map { it.id }.toSet())
        val rows = held.sortedBy { it.peerName.lowercase() }.map {
            DeviceRow(it.id, it.peerName.ifEmpty { it.peerCopyId.toString() }, it.lastSession, outcomes[it.id])
        }
        publish {
            devices = rows
            removing = removing?.let { r -> rows.firstOrNull { it.id == r.id } }
        }
    }

    fun openPairing() = pairWorker.execute {
        val s = server ?: return@execute
        runCatching { s.openPairing() }.onFailure { e -> publish { note("Can't open pairing: ${e.message}") } }
    }

    fun stopPairing() = pairWorker.execute { server?.closePairing() }

    fun confirmCode() {
        // Checked and set under the lock: a Cancelled that already arrived wins.
        var go = false
        publish {
            val c = stage as? PairStage.Code
            if (c != null) {
                stage = PairStage.Confirming(c.deviceName)
                go = true
            }
        }
        if (go) pairWorker.execute { server?.confirmPairing() }
    }

    fun codesDiffer() = endPairing(CANCEL_CODES_DIFFER)

    fun cancelPairing() = endPairing(CANCEL_USER)

    /** If the pairing already ended with no word from the server, stops pairing so the page can't stick. */
    private fun endPairing(reason: Int) = pairWorker.execute {
        val s = server ?: return@execute
        if (!s.cancelPairing(reason)) s.closePairing()
    }

    fun askRemove(row: DeviceRow) = publish { removing = row }

    fun cancelRemove() = publish { removing = null }

    fun confirmRemove() {
        var row: DeviceRow? = null
        publish {
            row = removing
            removing = null
        }
        val r = row ?: return
        storeWorker.execute {
            val s = server ?: return@execute
            if (s.removePairing(r.id)) {
                outcomes.remove(r.id)
                publish { if (noteAbout == r.id) note("") }
            } else {
                publish { note("Couldn't remove ${shownDeviceName(r.name)}: the sync file can't be written.") }
            }
            readPairings()
        }
    }

    /** Call inside [publish]. */
    private fun note(text: String, about: RecordId? = null) {
        pairingNote = text
        noteAbout = about
    }

    private fun publish(block: () -> Unit) {
        synchronized(lock) { Snapshot.withMutableSnapshot(block) }
    }

    /**
     * Stops the workers before the hub stops, letting a Remove already asked
     * for finish while the store folder is still locked. Later work is dropped.
     */
    fun close() {
        autoGo.close()
        goWorker.shutdown()
        pairWorker.shutdown()
        storeWorker.shutdown()
        storeWorker.awaitTermination(2, TimeUnit.SECONDS)
        syncLog?.close()
    }

    /**
     * What "Update firmware..." holds while it writes (D6): no Go from this
     * page or the server's queue, and idle once no Go is out and no session
     * runs. A session a device starts on its own is not held back.
     */
    val firmwareHold: SyncHold = object : SyncHold {
        override fun hold() {
            holdSync()
            server?.pauseGo()
        }

        override fun release() {
            server?.resumeGo()
            releaseSync()
        }

        override fun idle() = server?.goIdle ?: !running
    }

    /** Waits for the store worker and the log's writer (tests). */
    internal fun awaitIdle() {
        storeWorker.submit {}.get()
        syncLog?.awaitIdle()
    }

    // Work handed over after close() is dropped, not thrown at the caller (often a network thread).
    private fun worker(name: String): ExecutorService = ThreadPoolExecutor(
        1, 1, 0, TimeUnit.MILLISECONDS, LinkedBlockingQueue(),
        { r -> Thread(r, name).apply { isDaemon = true } }, ThreadPoolExecutor.DiscardPolicy(),
    )
}

/**
 * The window's content once the hub runs: the apps, with the Sync page in the
 * Sync section. The editor turns read-only while a session runs (design D12);
 * correctness never depends on it, HubSync.edit queues on its own.
 */
@Composable
fun HubWindow(
    model: AppModel, sync: SyncController, folder: File, files: FileChooser = AwtFileChooser(null),
    options: AppOptions? = null, skins: SkinController? = null, onFirewallNote: (() -> Unit)? = null, onExit: (() -> Unit)? = null,
    frame: CustomFrame? = null,
    /** The start-up notice, shown over the window while given. */
    notice: PageDialog? = null,
    /** "Update firmware..." (hub-firmware-update 4.1); null leaves it out. */
    firmware: FirmwareController? = null,
) {
    // Follows sync.running from outside composition, so a change during the first
    // composition isn't missed. Display only: HubSync.edit queues edits itself.
    LaunchedEffect(model, sync) { snapshotFlow { sync.running }.collect { model.syncRunning = it } }
    // The status bar's last sync.
    LaunchedEffect(model, sync) { snapshotFlow { sync.lastSyncMs?.let { sync.shortTime(it) + if (sync.lastAutomatic) ", automatic" else "" } }.collect { model.lastSync = it } }
    // The waiting devices' and the running sync's names, for Sync now and the status bar.
    LaunchedEffect(model, sync) {
        snapshotFlow { sync.waiting.map { id -> shownDeviceName(sync.devices.firstOrNull { it.id == id }?.name ?: "") }.sorted() }.collect { model.waitingDevices = it }
    }
    LaunchedEffect(model, sync) { snapshotFlow { sync.devices.firstOrNull { it.id == sync.syncing }?.name?.let(::shownDeviceName) }.collect { model.syncingWith = it } }
    DisposableEffect(model, sync) {
        model.onSyncNow = { sync.syncNow() }
        onDispose { model.onSyncNow = {} }
    }
    val syncFocus = remember { SyncFocus() }
    val openFirmware = firmware?.let { f -> { f.open() } }
    HubApp(
        model, files, options, skins, onFirewallNote, onExit, onUpdateFirmware = openFirmware, frame = frame,
        syncFoot = { ThisComputerSection(sync, folder, openFirmware) },
        pageDialogs = listOfNotNull(
            PageDialog(sync.removing != null, syncFocus::restore) { SyncDialogs(sync, syncFocus) },
            firmware?.let { f -> PageDialog(f.isOpen, { false }) { FirmwareDialog(f, files) } },
            notice,
        ),
    ) { SyncPanel(sync, model, syncFocus) }
}
