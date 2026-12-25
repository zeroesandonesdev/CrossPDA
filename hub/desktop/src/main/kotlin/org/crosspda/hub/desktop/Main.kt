package org.crosspda.hub.desktop

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Window
import androidx.compose.ui.window.application
import androidx.compose.ui.window.rememberWindowState
import kotlinx.coroutines.delay
import org.crosspda.hub.net.CANCEL_CODES_DIFFER
import org.crosspda.hub.net.HubEvent
import org.crosspda.hub.net.PORT_DISCOVERY
import org.crosspda.hub.net.PORT_PAIRING
import org.crosspda.hub.net.PORT_SESSION
import org.crosspda.hub.net.PairingEvent
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.sync.SessionResult
import java.io.File
import java.time.LocalTime
import java.time.format.DateTimeFormatter
import androidx.compose.runtime.snapshots.Snapshot
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import javax.swing.JOptionPane
import javax.swing.SwingUtilities
import kotlin.concurrent.thread

// The hub window (hub-sync group 9): the four apps and the Sync page.

private val CANCEL_TEXT = mapOf(
    1 to "cancelled", 2 to "the codes didn't match", 3 to "key check failed",
    4 to "confirm check failed", 5 to "timed out", 6 to "malformed message",
)

private fun describe(r: SessionResult): String = if (r.ok) {
    "Synced: ${r.merged} received, ${r.sent} sent, ${r.conflicts} conflicts, ${r.restored} restored"
} else {
    "Not finished (abort ${r.abort ?: "none: connection lost"})"
}

/** Marks that the first-run firewall note was shown; kept in the store folder. */
private const val FIREWALL_NOTE_FLAG = "firewall-note-shown"

fun firewallNoteNeeded(folder: File): Boolean = !File(folder, FIREWALL_NOTE_FLAG).exists()

fun markFirewallNoteShown(folder: File) {
    try {
        folder.mkdirs()
        File(folder, FIREWALL_NOTE_FLAG).writeText("")
    } catch (_: Exception) {
        // Shown again next time; harmless.
    }
}

fun main() = application {
    Window(onCloseRequest = ::exitApplication, title = "CrossPDA Hub", state = rememberWindowState(width = 1100.dp, height = 720.dp)) {
        MainWindow(onFatal = { message ->
            JOptionPane.showMessageDialog(null, message, "CrossPDA Hub", JOptionPane.ERROR_MESSAGE)
            exitApplication()
        })
    }
}

/** What the Sync page shows; written from the server's event threads. */
class SyncState {
    var status by mutableStateOf("Starting…")
    var pairing by mutableStateOf<String?>(null)
    var code by mutableStateOf<PairingEvent.Code?>(null)
    var lastSession by mutableStateOf("No session yet")
    var lastPairing by mutableStateOf("")
    var devices by mutableStateOf(emptyList<Pairing>())
}

// Store and network calls run off the UI thread.
private fun background(work: () -> Unit) = thread(isDaemon = true) { work() }

@Composable
fun MainWindow(onFatal: (String) -> Unit) {
    val sync = remember { SyncState() }
    var service by remember { mutableStateOf<HubService?>(null) }
    var model by remember { mutableStateOf<AppModel?>(null) }
    val folder = remember { storeFolder() }
    // The note comes before the hub listens, so it explains the firewall prompt before Windows shows it.
    var firewallNote by remember { mutableStateOf(firewallNoteNeeded(folder)) }

    DisposableEffect(firewallNote) {
        if (firewallNote) return@DisposableEffect onDispose {}
        val stamp = { LocalTime.now().format(DateTimeFormatter.ofPattern("HH:mm:ss")) }
        val started = AtomicReference<HubService?>(null)
        val built = AtomicReference<AppModel?>(null)
        val disposed = AtomicBoolean(false)
        background {
            try {
                val svc = HubService(folder) { e ->
                    when (e) {
                        is HubEvent.Listening -> sync.status = "Listening on port ${e.sessionPort} (discovery ${e.discoveryPort})"
                        is HubEvent.PairingOpen -> { sync.pairing = "Pairing open on port ${e.port}. On the device: Sync, Pair."; sync.lastPairing = "" }
                        is HubEvent.PairingClosed -> { sync.pairing = null; sync.code = null }
                        is HubEvent.PairingStep -> when (val p = e.event) {
                            is PairingEvent.Code -> sync.code = p
                            is PairingEvent.Paired -> {
                                sync.code = null
                                sync.lastPairing = "${stamp()} Paired with ${p.deviceName}"
                                started.get()?.let { sync.devices = it.pairings() }
                            }
                            is PairingEvent.Cancelled -> {
                                sync.code = null
                                sync.lastPairing = "${stamp()} Pairing ${if (p.byDevice) "ended by the device" else "stopped"}: ${CANCEL_TEXT[p.reason] ?: p.reason}"
                            }
                        }
                        is HubEvent.SessionDone -> {
                            sync.lastSession = "${stamp()} ${describe(e.result)}"
                            built.get()?.reload()
                        }
                        is HubEvent.ConnectionRefused -> sync.lastSession = "${stamp()} Refused ${e.from}: ${e.why}"
                    }
                }
                started.set(svc)
                try {
                    built.set(AppModel(svc.store, svc.server.storeLock, svc.sync, pinWaitFile = File(folder, "pin-wait")))
                    // Edits HubSync ran from its queue after a session: log and show what threw.
                    svc.sync.onEditError = { e -> built.get()?.queuedEditFailed(e) ?: e.printStackTrace() }
                    sync.devices = svc.pairings()
                } catch (e: Exception) {
                    // Don't leave the hub listening with the folder locked behind a window that failed.
                    started.set(null)
                    built.getAndSet(null)?.close()
                    svc.stop()
                    throw e
                }
                if (disposed.get()) {
                    started.getAndSet(null)?.stop()
                    built.getAndSet(null)?.close()
                } else {
                    Snapshot.withMutableSnapshot {
                        model = built.get()
                        service = svc
                    }
                }
            } catch (e: AlreadyRunning) {
                SwingUtilities.invokeLater { onFatal(e.message!!) }
            } catch (e: Exception) {
                sync.status = "Can't start: ${e.message}"
            }
        }
        onDispose {
            disposed.set(true)
            built.getAndSet(null)?.close()
            started.getAndSet(null)?.stop()
        }
    }

    // There is no session-start event; poll the lock-free flag so the editor turns read-only (design D12).
    val svc = service
    val m = model
    LaunchedEffect(svc, m) {
        if (svc == null || m == null) return@LaunchedEffect
        while (true) {
            m.syncRunning = svc.sync.busy
            delay(300)
        }
    }

    HubTheme {
        Box(Modifier.fillMaxSize().background(LocalPalette.current.background)) {
            if (m == null) {
                Column(Modifier.padding(16.dp)) { Label(if (firewallNote) "Waiting to start" else sync.status) }
            } else {
                HubApp(m) { SyncPage(sync, svc, folder) }
            }
            if (firewallNote) FirewallNote { markFirewallNoteShown(folder); firewallNote = false }
        }
    }
}

@Composable
fun FirewallNote(onOk: () -> Unit) {
    val p = LocalPalette.current
    Box(Modifier.fillMaxSize().background(p.scrim), contentAlignment = Alignment.Center) {
        Column(
            Modifier.width(480.dp).background(p.background).border(1.dp, p.secondary).padding(20.dp).testTag("firewall-note"),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Label("Allow CrossPDA Hub on your network", 18, bold = true)
            Label(
                "Your CrossPDA device finds and syncs with this computer over Wi-Fi. The first time the hub " +
                    "listens, Windows (or another firewall) may ask whether to allow Java or CrossPDA Hub. " +
                    "Allow it on private networks, such as your home Wi-Fi.",
            )
            Label("It uses UDP port $PORT_DISCOVERY to be found, and TCP ports $PORT_SESSION (sync) and $PORT_PAIRING (pairing).", 13, p.secondary)
            Button("OK", onOk)
        }
    }
}

@Composable
fun SyncPage(sync: SyncState, svc: HubService?, folder: File) {
    val addresses = remember { localAddresses() }
    Column(Modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Label("Sync", 20, bold = true)
        Label(sync.status)
        Label("This PC: " + addresses.ifEmpty { listOf("no network address") }.joinToString(", "))
        Label("Store folder: ${folder.path}")
        Label("Paired devices:" + if (sync.devices.isEmpty()) " none" else "")
        for (d in sync.devices) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Label(d.peerName.ifEmpty { d.peerCopyId.toString() })
                if (svc != null) Button("Remove") {
                    background {
                        val name = d.peerName.ifEmpty { d.peerCopyId.toString() }
                        if (!svc.remove(d.id)) sync.lastPairing = "Couldn't remove $name: the sync file can't be written"
                        sync.devices = svc.pairings()
                    }
                }
            }
        }
        if (svc != null) {
            val c = sync.code
            val pairing = sync.pairing
            when {
                c != null -> {
                    Label("Pairing with ${c.deviceName}. Check the device shows the same code:")
                    Label(c.code.chunked(3).joinToString(" "), 32)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Button("Confirm") { background { svc.server.confirmPairing() } }
                        Button("Codes differ") { background { svc.server.cancelPairing(CANCEL_CODES_DIFFER) } }
                        Button("Cancel") { background { svc.server.cancelPairing() } }
                    }
                }
                pairing != null -> {
                    Label(pairing)
                    Button("Stop pairing") { background { svc.server.closePairing() } }
                }
                else -> Button("Pair a device") {
                    background { runCatching { svc.server.openPairing() }.onFailure { sync.lastPairing = "Can't open pairing: ${it.message}" } }
                }
            }
        }
        if (sync.lastPairing.isNotEmpty()) Label(sync.lastPairing)
        Label("Last session: ${sync.lastSession}")
    }
}
