package org.crosspda.hub.desktop

import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.painter.BitmapPainter
import androidx.compose.ui.graphics.toComposeImageBitmap
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Window
import androidx.compose.ui.window.application
import androidx.compose.ui.window.rememberWindowState
import org.crosspda.hub.net.PORT_DISCOVERY
import org.crosspda.hub.net.PORT_PAIRING
import org.crosspda.hub.net.PORT_SESSION
import org.jetbrains.skia.Image
import java.io.File
import androidx.compose.runtime.snapshots.Snapshot
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import javax.swing.JOptionPane
import javax.swing.SwingUtilities
import kotlin.concurrent.thread

// The hub window (hub-sync group 9): the four apps and the Sync page.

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
    Window(onCloseRequest = ::exitApplication, title = "CrossPDA Hub", icon = remember { appIcon() }, state = rememberWindowState(width = 1100.dp, height = 720.dp)) {
        MainWindow(files = remember { AwtFileChooser(window) }, onFatal = { message ->
            JOptionPane.showMessageDialog(null, message, "CrossPDA Hub", JOptionPane.ERROR_MESSAGE)
            exitApplication()
        })
    }
}

// Store and network calls run off the UI thread.
private fun background(work: () -> Unit) = thread(isDaemon = true) { work() }

@Composable
fun MainWindow(files: FileChooser, onFatal: (String) -> Unit) {
    val sync = remember { SyncController() }
    var model by remember { mutableStateOf<AppModel?>(null) }
    val folder = remember { storeFolder() }
    // The note comes before the hub listens, so it explains the firewall prompt before Windows shows it.
    var firewallNote by remember { mutableStateOf(firewallNoteNeeded(folder)) }

    DisposableEffect(firewallNote) {
        if (firewallNote) return@DisposableEffect onDispose {}
        val started = AtomicReference<HubService?>(null)
        val built = AtomicReference<AppModel?>(null)
        val disposed = AtomicBoolean(false)
        sync.onSessionDone = { built.get()?.reload() }
        background {
            try {
                val svc = HubService(folder) { e -> sync.onEvent(e) }
                started.set(svc)
                try {
                    built.set(AppModel(svc.store, svc.server.storeLock, svc.sync, pinWaitFile = File(folder, "pin-wait")))
                    // Edits HubSync ran from its queue after a session: log and show what threw.
                    svc.sync.onEditError = { e -> built.get()?.queuedEditFailed(e) ?: e.printStackTrace() }
                    sync.attach(svc.server)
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
                    Snapshot.withMutableSnapshot { model = built.get() }
                }
            } catch (e: AlreadyRunning) {
                SwingUtilities.invokeLater { onFatal(e.message!!) }
            } catch (e: Exception) {
                sync.failed("Can't start: ${e.message}")
            }
        }
        onDispose {
            disposed.set(true)
            sync.close()
            built.getAndSet(null)?.close()
            started.getAndSet(null)?.stop()
        }
    }

    val m = model
    HubTheme {
        Box(Modifier.fillMaxSize().background(LocalPalette.current.background)) {
            if (m == null) {
                Column(Modifier.padding(16.dp)) { Label(if (firewallNote) "Waiting to start" else sync.status) }
            } else {
                HubWindow(m, sync, folder, files)
            }
            if (firewallNote) FirewallNote { markFirewallNoteShown(folder); firewallNote = false }
        }
    }
}

@Composable
fun FirewallNote(onOk: () -> Unit) {
    val p = LocalPalette.current
    ModalScrim {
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

/** The window and taskbar icon, from icons/icon.png (packed as a resource); none if it's missing. */
private fun appIcon(): BitmapPainter? = runCatching {
    val bytes = Thread.currentThread().contextClassLoader.getResourceAsStream("icon.png")!!.use { it.readAllBytes() }
    BitmapPainter(Image.makeFromEncoded(bytes).toComposeImageBitmap())
}.getOrNull()
