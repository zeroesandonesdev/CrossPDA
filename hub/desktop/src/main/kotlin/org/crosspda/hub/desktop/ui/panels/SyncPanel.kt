package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.layout.Box
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.type
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext
import org.crosspda.hub.desktop.AppModel
import org.crosspda.hub.desktop.DeviceRow
import org.crosspda.hub.desktop.DeviceState
import org.crosspda.hub.desktop.NoteRef
import org.crosspda.hub.desktop.PairStage
import org.crosspda.hub.desktop.SYNC_LOG_MAX
import org.crosspda.hub.desktop.SYNC_NOW_HINT
import org.crosspda.hub.desktop.SyncController
import org.crosspda.hub.desktop.SyncLogEntry
import org.crosspda.hub.desktop.localAddresses
import org.crosspda.hub.desktop.shownDeviceName
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.BusyBar
import org.crosspda.hub.desktop.ui.components.Cell
import org.crosspda.hub.desktop.ui.components.DialogCard
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.QUESTION_WIDTH
import org.crosspda.hub.desktop.ui.components.RowRule
import org.crosspda.hub.desktop.ui.components.StatusDot
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.components.ModalScrim
import org.crosspda.hub.desktop.ui.components.fieldGroupFill
import org.crosspda.hub.desktop.ui.components.rowLegible
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import java.io.File

// The Sync page (design D12, redesign 16.9), drawn from the SyncController:
// headed sections as the mock-up, each with its button at the right. Paired
// devices (Pair a device...) with the pairing steps, the Sync log (last 100
// syncs); the window adds Backup and then This computer below. Skin metrics
// only.

/** Heights of the log tables. */
private const val LOG_HEIGHT = 220f
private const val LOG_NOTES_HEIGHT = 120f

/**
 * The Sync page's own sections: the status, Paired devices (with pairing
 * and the Remove question) and the Sync log. [model] lists a log entry's
 * conflict notes and opens one; without it (tests) the log shows no notes.
 */
@Composable
fun SyncPanel(sync: SyncController, model: AppModel? = null, focus: SyncFocus = remember { SyncFocus() }) {
    val skin = LocalSkin.current
    val p = skin.colors
    // Reads the pairings once composed: a read published during the first
    // composition can be missed, and later equal reads wouldn't redraw.
    LaunchedEffect(sync, sync.server) { sync.refresh() }
    Column(Modifier.fillMaxWidth(), verticalArrangement = Arrangement.spacedBy(skin.metrics.xlDp)) {
        Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            Label(sync.status, TextRole.Detail, p.secondary, tag = "sync-status")
            if (sync.running) SyncProgress(sync)
        }
        FieldGroup("Paired devices", "sync-devices", actions = {
            if (sync.stage == PairStage.Closed) {
                Box(Modifier.focusRequester(focus.pair)) {
                    ActionLink("Pair a device\u2026", "pair-open", { sync.openPairing() }, enabled = sync.server != null)
                }
            }
        }) {
            if (sync.devices.isEmpty()) Label("None yet. Use Pair a device.", TextRole.Detail, p.secondary, tag = "no-devices")
            sync.devices.forEachIndexed { i, d ->
                if (i > 0) RowRule()
                DeviceLine(sync, d, focus)
            }
            if (sync.devices.isNotEmpty() && sync.waiting.isEmpty()) Label(SYNC_NOW_HINT, TextRole.Small, p.secondary, tag = "sync-page-hint")
            if (sync.refused.isNotEmpty()) Label(sync.refused, TextRole.Detail, p.secondary, tag = "refused")
            PairingSteps(sync)
            if (sync.pairingNote.isNotEmpty()) Label(sync.pairingNote, tag = "pairing-note")
        }
        SyncLogSection(sync, model)
    }
}

/**
 * Where the focus goes when the Remove question closes: back to that
 * device's Remove button after Cancel or Escape, to Pair a device... after
 * Remove pairing. Shared by the page and its dialog (drawn on the window's
 * dialog layer); the window calls [restore] once the dialog has gone.
 */
class SyncFocus {
    val pair = FocusRequester()
    internal val removes = HashMap<RecordId, FocusRequester>()
    private var back: RecordId? = null
    private var toPair = false

    internal fun cancelled(id: RecordId) {
        back = id
        toPair = false
    }

    internal fun removed() {
        back = null
        toPair = true
    }

    /** Moves the focus as the last answer asks; false if there was none or its control has gone. */
    fun restore(): Boolean {
        val target = if (toPair) pair else back?.let { removes[it] }
        back = null
        toPair = false
        return target != null && runCatching { target.requestFocus(FocusDirection.Enter) }.getOrDefault(false)
    }
}

/**
 * The Sync page's dialog, on the window's dialog layer as the other dialogs
 * (the window draws it): "Remove pairing with <device>?" while a Remove is
 * asked. Cancel, the close mark or Escape keep the pairing.
 */
@Composable
fun SyncDialogs(sync: SyncController, focus: SyncFocus) {
    val r = sync.removing ?: return
    val skin = LocalSkin.current
    val cancel = {
        focus.cancelled(r.id)
        sync.cancelRemove()
    }
    ModalScrim(onPreviewKey = { e ->
        val esc = e.key == Key.Escape
        if (esc && e.type == KeyEventType.KeyDown) cancel()
        esc
    }) {
        DialogCard(
            tag = "remove-confirm",
            onClose = cancel,
            width = QUESTION_WIDTH.dp,
            header = {
                Column(Modifier.padding(bottom = skin.metrics.mDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    Label("Remove pairing with ${shownDeviceName(r.name)}?", TextRole.Body, bold = true, tag = "remove-confirm-title")
                    Label("This device will need pairing again to sync.", TextRole.Detail)
                }
            },
            // A destructive answer stays a plain button.
            footerEnd = {
                ActionLink("Remove pairing", "remove-yes", { focus.removed(); sync.confirmRemove() })
                ActionLink("Cancel", "remove-no", cancel)
            },
        )
    }
}

/** While a session runs: who with, and that editing waits (hub-sync D12). */
@Composable
private fun SyncProgress(sync: SyncController) {
    val skin = LocalSkin.current
    val p = skin.colors
    val with = sync.devices.firstOrNull { it.id == sync.syncing }?.name?.let(::shownDeviceName)
    Column(Modifier.fillMaxWidth().testTag("sync-progress"), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        Label(if (with != null) "Syncing with $with" else "Syncing", TextRole.Body, bold = true, tag = "sync-running")
        // The session reports no counts while it runs, so the bar shows only that one is under way.
        BusyBar(Modifier.fillMaxWidth())
        Label("Editing waits until it ends.", TextRole.Small, p.secondary)
    }
}

/**
 * A paired device's row: its name, its state with a dot (the accent while
 * it waits, syncs or is live, faint when not connected), the last sync and
 * this run's outcome; Sync now (the accent button only while it waits) and
 * Remove at the right.
 */
@Composable
private fun DeviceLine(sync: SyncController, d: DeviceRow, focus: SyncFocus) {
    val skin = LocalSkin.current
    val removeFocus = remember { FocusRequester() }
    DisposableEffect(d.id) {
        focus.removes[d.id] = removeFocus
        onDispose { focus.removes.remove(d.id) }
    }
    val p = skin.colors
    val state = sync.stateOf(d)
    val connected = state != DeviceState.NotConnected
    Row(
        Modifier.fillMaxWidth().testTag("device-${d.name}"),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
    ) {
        Column(Modifier.weight(1f), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp), verticalAlignment = Alignment.CenterVertically) {
                Label(shownDeviceName(d.name), bold = true)
                StatusDot(if (connected) p.accent else p.faint, tag = "dot-${d.name}")
                Label(state.label, TextRole.Small, if (connected) p.text else p.secondary, bold = connected, tag = "state-${d.name}")
            }
            Label(d.lastSyncMs?.let { "Last sync: ${sync.time(it)}" } ?: "Never synced", TextRole.Detail, p.secondary, tag = "last-sync-${d.name}")
            d.outcome?.let { o ->
                Label("${sync.time(o.atMs)}: ${o.text}", TextRole.Detail, tag = "outcome-${d.name}")
                if (o.from.isNotEmpty()) Label("From ${o.from}", TextRole.Small, p.secondary)
            }
        }
        val waits = state == DeviceState.Waiting
        ActionLink("Sync now", "sync-now-${d.name}", { sync.syncNow(d.id) }, enabled = waits, primary = waits)
        Box(Modifier.focusRequester(removeFocus)) {
            ActionLink("Remove", "remove-${d.name}", { sync.askRemove(d) }, enabled = sync.removing == null, description = "Remove pairing with ${shownDeviceName(d.name)}")
        }
    }
}

/** The pairing steps, in the Paired devices section. */
@Composable
private fun PairingSteps(sync: SyncController) {
    val skin = LocalSkin.current
    val p = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.mDp)
    when (val s = sync.stage) {
        PairStage.Closed -> Label("To pair: press Pair a device\u2026, then on the device choose Sync, Pair with a computer...", TextRole.Detail, p.secondary)
        PairStage.Waiting -> {
            Label("Waiting for the device. On the device choose Sync, Pair with a computer...", tag = "pair-waiting")
            Label("If it finds no computer, choose Enter address... and type this computer's address shown below.", TextRole.Detail, p.secondary)
            Row(horizontalArrangement = gap) { ActionLink("Stop pairing", "pair-stop", { sync.stopPairing() }) }
        }
        is PairStage.Code -> {
            Label("Pairing with ${shownDeviceName(s.deviceName)}. Check the device shows this code:")
            Label(s.code.chunked(3).joinToString(" "), TextRole.Display, bold = true, tag = "pair-code")
            Label("Press Confirm only if both show the same number.", TextRole.Detail, p.secondary)
            Row(horizontalArrangement = gap, modifier = Modifier.padding(top = skin.metrics.xsDp)) {
                ActionLink("Confirm", "pair-confirm", { sync.confirmCode() })
                ActionLink("Codes differ", "pair-differ", { sync.codesDiffer() })
                ActionLink("Cancel", "pair-cancel", { sync.cancelPairing() })
                ActionLink("Stop pairing", "pair-stop", { sync.stopPairing() })
            }
        }
        is PairStage.Confirming -> {
            Label("Waiting for ${shownDeviceName(s.deviceName)}: press Match on the device.", tag = "pair-confirming")
            Row(horizontalArrangement = gap) {
                ActionLink("Cancel", "pair-cancel", { sync.cancelPairing() })
                ActionLink("Stop pairing", "pair-stop", { sync.stopPairing() })
            }
        }
    }
}

/** The Sync log section: "last 100 syncs" at the right, the table (failed results in the today colour), a chosen entry's conflict notes. */
@Composable
private fun SyncLogSection(sync: SyncController, model: AppModel?) {
    val p = LocalSkin.current.colors
    // Keyed per entry, so a new entry (or the oldest dropping off) doesn't move the selection.
    val keyed = sync.log
    var picked by remember { mutableStateOf(emptySet<Long>()) }
    val entry = keyed.firstOrNull { it.key in picked }?.entry
    LaunchedEffect(model, entry) { model?.showLogNotes(entry?.conflictNotes?.takeIf { it.isNotEmpty() }) }
    if (model != null) DisposableEffect(model) { onDispose { model.showLogNotes(null) } }
    val fill = fieldGroupFill()
    FieldGroup("Sync log", "sync-log-section", actions = { Label("last $SYNC_LOG_MAX syncs", TextRole.Small, p.secondary, tag = "sync-log-reach") }) {
        sync.logNotice?.let { Label(it, TextRole.Detail, p.secondary, tag = "sync-log-notice") }
        if (keyed.isEmpty()) {
            Label("No syncs yet.", TextRole.Detail, p.secondary, tag = "sync-log-empty")
        } else {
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
                    TableColumn("Result", weight = 2f, sortable = false) { row ->
                        Label(
                            resultText(row.entry), TextRole.Detail, if (row.entry.ok) p.text else rowLegible(p.today, fill), maxLines = 1,
                            tag = "sync-log-result-${row.key}",
                        )
                    },
                ),
                selection = picked,
                onSelectionChange = { picked = it.take(1).toSet() },
                tag = "sync-log",
                modifier = Modifier.fillMaxWidth().height(LOG_HEIGHT.dp),
            )
            if (entry != null && entry.conflicts > 0) LogNotes(entry, model)
        }
    }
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
        modifier = Modifier.fillMaxWidth().height(LOG_NOTES_HEIGHT.dp),
        onOpen = { model?.openItem(it.id) },
    )
}

/**
 * This computer, the Sync page's last section (owner, 2026-12-28): its
 * addresses, the ports and the store folder; Update firmware... at the right
 * when [onUpdateFirmware] is given (hub-firmware-update 4.1).
 */
@Composable
fun ThisComputerSection(sync: SyncController, folder: File, onUpdateFirmware: (() -> Unit)? = null) {
    val p = LocalSkin.current.colors
    // Asks the network interfaces off the UI thread.
    val addresses by produceState<List<String>?>(null) {
        value = withContext(Dispatchers.IO) { runCatching { localAddresses() }.getOrDefault(emptyList()) }
    }
    FieldGroup("This computer", "this-computer", actions = onUpdateFirmware?.let { open -> { ActionLink("Update firmware…", "update-firmware", open) } }) {
        val shown = addresses?.ifEmpty { listOf("no network address") }?.joinToString(", ") ?: "\u2026"
        Label("Address: $shown", tag = "addresses")
        val (discovery, session, pairing) = sync.ports
        Label("Ports: UDP $discovery (finding), TCP $session (sync), TCP $pairing (pairing)", TextRole.Detail, p.secondary, tag = "ports")
        Label("Store folder: ${folder.path}", TextRole.Detail, p.secondary, tag = "store-folder")
    }
}
