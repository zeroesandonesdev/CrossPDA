package org.crosspda.hub.desktop

import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.window.Window
import androidx.compose.ui.window.application
import androidx.compose.ui.window.rememberWindowState
import org.crosspda.hub.net.CANCEL_CODES_DIFFER
import org.crosspda.hub.net.HubEvent
import org.crosspda.hub.net.PairingEvent
import org.crosspda.hub.store.Pairing
import org.crosspda.hub.sync.SessionResult
import java.time.LocalTime
import java.time.format.DateTimeFormatter
import java.util.concurrent.atomic.AtomicReference
import javax.swing.JOptionPane
import javax.swing.SwingUtilities
import kotlin.concurrent.thread

// A minimal Sync window for testing sync on a PC (hub-sync 8.1/8.2). The
// real hub screens (group 9, task 9.6) replace it.

private val CANCEL_TEXT = mapOf(
    1 to "cancelled", 2 to "the codes didn't match", 3 to "key check failed",
    4 to "confirm check failed", 5 to "timed out", 6 to "malformed message",
)

private fun describe(r: SessionResult): String = if (r.ok) {
    "Synced: ${r.merged} received, ${r.sent} sent, ${r.conflicts} conflicts, ${r.restored} restored"
} else {
    "Not finished (abort ${r.abort ?: "none: connection lost"})"
}

fun main() = application {
    Window(onCloseRequest = ::exitApplication, title = "CrossPDA Hub", state = rememberWindowState()) {
        SyncWindow(onFatal = { message ->
            JOptionPane.showMessageDialog(null, message, "CrossPDA Hub", JOptionPane.ERROR_MESSAGE)
            exitApplication()
        })
    }
}

@Composable
fun SyncWindow(onFatal: (String) -> Unit) {
    var status by remember { mutableStateOf("Starting…") }
    var pairing by remember { mutableStateOf<String?>(null) }
    var code by remember { mutableStateOf<PairingEvent.Code?>(null) }
    var lastSession by remember { mutableStateOf("No session yet") }
    var lastPairing by remember { mutableStateOf("") }
    var devices by remember { mutableStateOf(emptyList<Pairing>()) }
    var service by remember { mutableStateOf<HubService?>(null) }
    val folder = remember { storeFolder() }
    val addresses = remember { localAddresses() }
    // Store and network calls run off the UI thread.
    fun background(work: () -> Unit) = thread(isDaemon = true) { work() }
    fun refreshDevices() = background { service?.let { devices = it.pairings() } }

    DisposableEffect(Unit) {
        val stamp = { LocalTime.now().format(DateTimeFormatter.ofPattern("HH:mm:ss")) }
        val started = AtomicReference<HubService?>(null)
        background {
            try {
                started.set(HubService(folder) { e ->
                    when (e) {
                        is HubEvent.Listening -> status = "Listening on port ${e.sessionPort} (discovery ${e.discoveryPort})"
                        is HubEvent.PairingOpen -> { pairing = "Pairing open on port ${e.port}. On the device: Sync, Pair."; lastPairing = "" }
                        is HubEvent.PairingClosed -> { pairing = null; code = null }
                        is HubEvent.PairingStep -> when (val p = e.event) {
                            is PairingEvent.Code -> code = p
                            is PairingEvent.Paired -> { code = null; lastPairing = "${stamp()} Paired with ${p.deviceName}"; refreshDevices() }
                            is PairingEvent.Cancelled -> {
                                code = null
                                lastPairing = "${stamp()} Pairing ${if (p.byDevice) "ended by the device" else "stopped"}: ${CANCEL_TEXT[p.reason] ?: p.reason}"
                            }
                        }
                        is HubEvent.SessionDone -> lastSession = "${stamp()} ${describe(e.result)}"
                        is HubEvent.ConnectionRefused -> lastSession = "${stamp()} Refused ${e.from}: ${e.why}"
                    }
                }.also { service = it; devices = it.pairings() })
            } catch (e: AlreadyRunning) {
                SwingUtilities.invokeLater { onFatal(e.message!!) }
            } catch (e: Exception) {
                status = "Can't start: ${e.message}"
            }
        }
        onDispose { started.get()?.stop() }
    }

    val svc = service
    Column(Modifier.fillMaxSize().padding(16.dp), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Text("Sync", 20)
        Text(status)
        Text("This PC: " + addresses.ifEmpty { listOf("no network address") }.joinToString(", "))
        Text("Store folder: ${folder.path}")
        Text("Paired devices:" + if (devices.isEmpty()) " none" else "")
        for (d in devices) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Text(d.peerName.ifEmpty { d.peerCopyId.toString() })
                if (svc != null) Button("Remove") { background { svc.remove(d.id); devices = svc.pairings() } }
            }
        }
        if (svc != null) {
            val c = code
            when {
                c != null -> {
                    Text("Pairing with ${c.deviceName}. Check the device shows the same code:")
                    Text(c.code.chunked(3).joinToString(" "), 32)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        Button("Confirm") { background { svc.server.confirmPairing() } }
                        Button("Codes differ") { background { svc.server.cancelPairing(CANCEL_CODES_DIFFER) } }
                        Button("Cancel") { background { svc.server.cancelPairing() } }
                    }
                }
                pairing != null -> {
                    Text(pairing!!)
                    Button("Stop pairing") { background { svc.server.closePairing() } }
                }
                else -> Button("Pair a device") {
                    background { runCatching { svc.server.openPairing() }.onFailure { lastPairing = "Can't open pairing: ${it.message}" } }
                }
            }
        }
        if (lastPairing.isNotEmpty()) Text(lastPairing)
        Text("Last session: $lastSession")
    }
}

@Composable
private fun Text(s: String, size: Int = 14) = BasicText(s, style = TextStyle(fontSize = size.sp))

@Composable
private fun Button(label: String, onClick: () -> Unit) {
    Box(Modifier.border(1.dp, Color.DarkGray).clickable(onClick = onClick).padding(horizontal = 12.dp, vertical = 6.dp)) {
        BasicText(label)
    }
}
