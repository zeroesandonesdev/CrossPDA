package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.CustomFrame

import org.crosspda.hub.desktop.ui.components.ActionButton
import org.crosspda.hub.desktop.ui.skin.SkinController

import org.crosspda.hub.desktop.ui.components.BusyBar
import org.crosspda.hub.desktop.ui.components.Cell
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.remember
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.snapshotFlow
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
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

// The Sync page (hub-sync task 9.6): paired devices with their last sync,
// pairing with the code, removing a pairing, and the "sync running" state.
// Wording follows the device's Sync screens (STR_PIM_SYNC_*).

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
        goWorker.execute { server?.syncNow(start = SessionStart.Automatic) }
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
    HubApp(model, files, options, skins, onFirewallNote, onExit, frame = frame) { SyncPage(sync, folder, model) }
}

/**
 * The Sync page (design D12): paired devices with their state, pairing, the
 * sync log and this computer's address. The window adds the Backup section
 * below and scrolls the page. [model] lists a log entry's conflict notes and
 * opens one; without it (tests) the log shows no notes.
 */
@Composable
fun SyncPage(sync: SyncController, folder: File, model: AppModel? = null) {
    val p = LocalSkin.current.colors
    // Asks the network interfaces off the UI thread.
    val addresses by produceState<List<String>?>(null) {
        value = withContext(Dispatchers.IO) { runCatching { localAddresses() }.getOrDefault(emptyList()) }
    }
    // Reads the pairings once composed: a read published during the first
    // composition can be missed, and later equal reads wouldn't redraw.
    LaunchedEffect(sync, sync.server) { sync.refresh() }
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
        Label("Sync", TextRole.EditorTitle, bold = true)
        Label(sync.status, TextRole.Detail, p.secondary)
        if (sync.running) SyncProgress(sync)

        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Label("Paired devices", TextRole.Heading)
            Spacer(Modifier.weight(1f))
            if (sync.stage == PairStage.Closed) ActionButton("Pair a device…", "pair-open", sync.server != null) { sync.openPairing() }
        }
        if (sync.devices.isEmpty()) Label("None yet. Use Pair a device.", TextRole.Detail, p.secondary, tag = "no-devices")
        for (d in sync.devices) DeviceCard(sync, d)
        if (sync.devices.isNotEmpty() && sync.waiting.isEmpty()) Label(SYNC_NOW_HINT, TextRole.Small, p.faint, tag = "sync-page-hint")
        sync.removing?.let { r ->
            Column(Modifier.border(1.dp, p.secondary).padding(10.dp).testTag("remove-confirm"), verticalArrangement = Arrangement.spacedBy(6.dp)) {
                Label("Remove pairing with ${shownDeviceName(r.name)}?", bold = true)
                Label("This device will need pairing again to sync.", TextRole.Detail)
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    ActionButton("Remove pairing", "remove-yes") { sync.confirmRemove() }
                    ActionButton("Cancel", "remove-no") { sync.cancelRemove() }
                }
            }
        }
        if (sync.refused.isNotEmpty()) Label(sync.refused, TextRole.Detail, p.secondary, tag = "refused")

        PairingPanel(sync)
        if (sync.pairingNote.isNotEmpty()) Label(sync.pairingNote, tag = "pairing-note")

        SyncLogSection(sync, model)

        Label("This computer", TextRole.Heading)
        val shown = addresses?.ifEmpty { listOf("no network address") }?.joinToString(", ") ?: "…"
        Label("Address: $shown", tag = "addresses")
        val (discovery, session, pairing) = sync.ports
        Label("Ports: UDP $discovery (finding), TCP $session (sync), TCP $pairing (pairing)", TextRole.Detail, p.secondary)
        Label("Store folder: ${folder.path}", TextRole.Detail, p.secondary)
    }
}

/** While a session runs: who with, and that editing waits (hub-sync D12). */
@Composable
private fun SyncProgress(sync: SyncController) {
    val p = LocalSkin.current.colors
    val with = sync.devices.firstOrNull { it.id == sync.syncing }?.name?.let(::shownDeviceName)
    Column(Modifier.fillMaxWidth().testTag("sync-progress"), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Label(if (with != null) "Syncing with $with" else "Syncing", TextRole.Body, bold = true, tag = "sync-running")
        // The session reports no counts while it runs, so the bar shows only that one is under way.
        BusyBar(Modifier.fillMaxWidth())
        Label("Editing waits until it ends.", TextRole.Small, p.secondary)
    }
}

/** Heights of the log tables. */
private const val LOG_HEIGHT_DP = 220
private const val LOG_NOTES_HEIGHT_DP = 120

@Composable
private fun SyncLogSection(sync: SyncController, model: AppModel?) {
    val p = LocalSkin.current.colors
    // Keyed per entry, so a new entry (or the oldest dropping off) doesn't move the selection.
    val keyed = sync.log
    var picked by remember { mutableStateOf(emptySet<Long>()) }
    val entry = keyed.firstOrNull { it.key in picked }?.entry
    LaunchedEffect(model, entry) { model?.showLogNotes(entry?.conflictNotes?.takeIf { it.isNotEmpty() }) }
    if (model != null) DisposableEffect(model) { onDispose { model.showLogNotes(null) } }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Label("Sync log", TextRole.Heading)
        Spacer(Modifier.weight(1f))
        Label("last $SYNC_LOG_MAX syncs", TextRole.Small, p.secondary)
    }
    sync.logNotice?.let { Label(it, TextRole.Detail, p.secondary, tag = "sync-log-notice") }
    if (keyed.isEmpty()) {
        Label("No syncs yet.", TextRole.Detail, p.secondary, tag = "sync-log-empty")
        return
    }
    Table(
        rows = keyed,
        key = { it.key },
        columns = listOf(
            TableColumn("When", widthDp = 110f, sortable = false) { Cell(sync.shortTime(it.entry.atMs)) },
            TableColumn("Device", weight = 1f, sortable = false) { Cell(shownDeviceName(it.entry.device)) },
            TableColumn("Started by", widthDp = 90f, sortable = false) { Cell(it.entry.startedBy.label) },
            TableColumn("Sent", widthDp = 50f, sortable = false) { Cell(it.entry.sent.toString()) },
            TableColumn("Received", widthDp = 70f, sortable = false) { Cell(it.entry.received.toString()) },
            TableColumn("Conflicts", widthDp = 70f, sortable = false) { Cell(it.entry.conflicts.toString()) },
            TableColumn("Result", weight = 2f, sortable = false) { Cell(resultText(it.entry), if (it.entry.ok) null else p.today) },
        ),
        selection = picked,
        onSelectionChange = { picked = it.take(1).toSet() },
        tag = "sync-log",
        modifier = Modifier.fillMaxWidth().height(LOG_HEIGHT_DP.dp).border(1.dp, p.divider),
    )
    if (entry != null && entry.conflicts > 0) LogNotes(entry, model)
}

/** "Done", with what else the sync did; or the error. */
private fun resultText(e: SyncLogEntry): String = if (!e.ok) e.result else buildList {
    add(e.result)
    if (e.conflicts > 0) add(if (e.conflicts == 1) "1 conflict note" else "${e.conflicts} conflict notes")
    if (e.restored > 0) add("${e.restored} restored")
}.joinToString(" \u00b7 ")

/** The chosen entry's conflict notes that still exist and aren't hidden as private; double-click opens one in Notes. */
@Composable
private fun LogNotes(entry: SyncLogEntry, model: AppModel?) {
    val p = LocalSkin.current.colors
    val notes = model?.logNotes.orEmpty().filter { it.id in entry.conflictNotes }
    Label("Conflict notes from this sync", TextRole.Small, p.secondary)
    if (entry.conflictNotes.size < entry.conflicts) {
        Label("The log keeps the first ${entry.conflictNotes.size} of ${entry.conflicts}; all are in the Conflicts notebook.", TextRole.Small, p.secondary, tag = "log-notes-capped")
    }
    if (notes.isEmpty()) {
        Label("None left to show: deleted, or private and hidden.", TextRole.Detail, p.secondary, tag = "log-notes-none")
        return
    }
    var picked by remember(entry) { mutableStateOf(emptySet<RecordId>()) }
    Table(
        rows = notes,
        key = { it.id },
        columns = listOf(TableColumn<NoteRef>("Note", sortable = false) { Cell(it.title) }),
        selection = picked,
        onSelectionChange = { picked = it },
        tag = "log-notes",
        modifier = Modifier.fillMaxWidth().height(LOG_NOTES_HEIGHT_DP.dp).border(1.dp, p.divider),
        onOpen = { model?.openItem(it.id) },
    )
}

@Composable
private fun DeviceCard(sync: SyncController, d: DeviceRow) {
    val p = LocalSkin.current.colors
    val state = sync.stateOf(d)
    Row(
        Modifier.fillMaxWidth().border(1.dp, p.divider).padding(10.dp).testTag("device-${d.name}"),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), verticalAlignment = Alignment.CenterVertically) {
                Label(shownDeviceName(d.name), bold = true)
                Label(state.label, TextRole.Small, if (state == DeviceState.NotConnected) p.secondary else p.accent, bold = state != DeviceState.NotConnected, tag = "state-${d.name}")
            }
            Label(d.lastSyncMs?.let { "Last sync: ${sync.time(it)}" } ?: "Never synced", TextRole.Detail, tag = "last-sync-${d.name}")
            d.outcome?.let { o ->
                Label("${sync.time(o.atMs)}: ${o.text}", TextRole.Detail, tag = "outcome-${d.name}")
                if (o.from.isNotEmpty()) Label("From ${o.from}", TextRole.Small, p.secondary)
            }
        }
        ActionButton("Sync now", "sync-now-${d.name}", enabled = state == DeviceState.Waiting) { sync.syncNow(d.id) }
        ActionButton("Remove pairing", "remove-${d.name}", sync.removing == null) { sync.askRemove(d) }
    }
}

@Composable
private fun PairingPanel(sync: SyncController) {
    val p = LocalSkin.current.colors
    when (val s = sync.stage) {
        PairStage.Closed -> Label("To pair: press Pair a device…, then on the device choose Sync, Pair with a computer...", TextRole.Detail, p.secondary)
        PairStage.Waiting -> {
            Label("Waiting for the device. On the device choose Sync, Pair with a computer...", tag = "pair-waiting")
            Label("If it finds no computer, choose Enter address... and type this computer's address shown below.", TextRole.Detail, p.secondary)
            ActionButton("Stop pairing", "pair-stop") { sync.stopPairing() }
        }
        is PairStage.Code -> {
            Label("Pairing with ${shownDeviceName(s.deviceName)}. Check the device shows this code:")
            Label(s.code.chunked(3).joinToString(" "), TextRole.Display, bold = true, tag = "pair-code")
            Label("Press Confirm only if both show the same number.", TextRole.Detail, p.secondary)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp), modifier = Modifier.padding(top = 4.dp)) {
                ActionButton("Confirm", "pair-confirm") { sync.confirmCode() }
                ActionButton("Codes differ", "pair-differ") { sync.codesDiffer() }
                ActionButton("Cancel", "pair-cancel") { sync.cancelPairing() }
                ActionButton("Stop pairing", "pair-stop") { sync.stopPairing() }
            }
        }
        is PairStage.Confirming -> {
            Label("Waiting for ${shownDeviceName(s.deviceName)}: press Match on the device.", tag = "pair-confirming")
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                ActionButton("Cancel", "pair-cancel") { sync.cancelPairing() }
                ActionButton("Stop pairing", "pair-stop") { sync.stopPairing() }
            }
        }
    }
}
