package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.fluent
import org.crosspda.hub.desktop.ui.components.ModalScrim
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.Button
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.SkinController
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.withFrameNanos
import androidx.compose.foundation.layout.Row
import org.crosspda.hub.desktop.ui.components.ActionLink
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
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
import java.awt.Dimension
import java.io.File
import androidx.compose.runtime.snapshots.Snapshot
import java.util.concurrent.atomic.AtomicBoolean
import java.util.concurrent.atomic.AtomicReference
import java.awt.event.WindowAdapter
import java.awt.event.WindowEvent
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

/** Longest the saved skin may take to load before the window opens with the built-in one. */
private const val SKIN_FIRST_FRAME_WAIT_MS = 300L

fun main() {
    // The saved skin is read here, before the window, so the first frame is drawn with it;
    // a slow skin folder just shows the built-in skin until it's ready.
    val folder = storeFolder()
    val options = Options(folder)
    val skins = SkinController(folder, options)
    skins.start()
    skins.awaitIdle(SKIN_FIRST_FRAME_WAIT_MS)
    hubApplication(folder, options, skins)
}

private fun hubApplication(folder: File, options: Options, skins: SkinController) = application {
    Window(onCloseRequest = ::exitApplication, title = "CrossPDA Hub", icon = remember { appIcon() }, state = rememberWindowState(width = 1100.dp, height = 720.dp)) {
        // Coming back to the window: Windows' accent or light or dark may have changed (design D17).
        DisposableEffect(window) {
            val listener = object : WindowAdapter() {
                override fun windowActivated(e: WindowEvent?) = skins.windowActivated()
            }
            window.addWindowListener(listener)
            onDispose { window.removeWindowListener(listener) }
        }
        MainWindow(folder, options, skins, files = remember { systemFileChooser(window) }, onMinimumSize = { window.minimumSize = it?.let { m -> fitToScreen(m, usableScreen(window)) } }, onExit = ::exitApplication, onFatal = { message ->
            JOptionPane.showMessageDialog(null, message, "CrossPDA Hub", JOptionPane.ERROR_MESSAGE)
            exitApplication()
        })
    }
}

/**
 * The smallest window for [skin]: the Native skin's taller rows and larger text
 * still fit the toolbar, the Tasks filters and the edit windows at 960 x 600.
 * Other skins keep having no minimum.
 */
fun minimumWindowSize(skin: Skin): Dimension? = if (skin.fluent) Dimension(960, 600) else null

/** [minimum] cut down to [usable], so on a small or scaled screen the window still fits. */
fun fitToScreen(minimum: Dimension, usable: Dimension?): Dimension =
    if (usable == null) minimum else Dimension(minOf(minimum.width, usable.width), minOf(minimum.height, usable.height))

/** The window's screen in logical units, less the taskbar; null if unknown. */
private fun usableScreen(window: java.awt.Window): Dimension? = runCatching {
    val config = window.graphicsConfiguration ?: return null
    val b = config.bounds
    val i = java.awt.Toolkit.getDefaultToolkit().getScreenInsets(config)
    Dimension(b.width - i.left - i.right, b.height - i.top - i.bottom)
}.getOrNull()

// Store and network calls run off the UI thread.
private fun background(work: () -> Unit) = thread(isDaemon = true) { work() }

@Composable
fun MainWindow(
    folder: File, options: Options, skins: SkinController, files: FileChooser,
    onMinimumSize: (Dimension?) -> Unit = {}, onExit: () -> Unit, onFatal: (String) -> Unit,
) {
    val sync = remember { SyncController(logFolder = folder) }
    var model by remember { mutableStateOf<AppModel?>(null) }
    var appOptions by remember { mutableStateOf<AppOptions?>(null) }
    // The note comes before the hub listens, so it explains the firewall prompt before Windows shows it.
    var firewallNote by remember { mutableStateOf(firewallNoteNeeded(folder)) }
    // Help > Firewall note shows it again; separate, as the first-run note holds the hub's start back.
    var firewallHelp by remember { mutableStateOf(false) }

    DisposableEffect(firewallNote) {
        if (firewallNote) return@DisposableEffect onDispose {}
        val started = AtomicReference<HubService?>(null)
        val built = AtomicReference<AppModel?>(null)
        val opts = AtomicReference<AppOptions?>(null)
        val disposed = AtomicBoolean(false)
        sync.onSessionDone = { built.get()?.reload() }
        background {
            try {
                val svc = HubService(folder) { e -> sync.onEvent(e) }
                started.set(svc)
                try {
                    // Options > Start in, read here off the UI thread, picks the first screen.
                    val settings = readSettings(options)
                    opts.set(AppOptions(options, settings))
                    built.set(
                        AppModel(svc.store, svc.server.storeLock, svc.sync, pinWaitFile = File(folder, "pin-wait"), start = settings.startIn)
                            .also { it.setAgendaFilter(settings.agenda) },
                    )
                    // Edits HubSync ran from its queue after a session: log and show what threw.
                    svc.sync.onEditError = { e -> built.get()?.queuedEditFailed(e) ?: e.printStackTrace() }
                    // Sync automatically (design D14): only the desktop's own saved changes start it.
                    sync.syncAutomatically = { opts.get()?.settings?.syncAutomatically ?: true }
                    svc.sync.onLocalChange = { sync.localChange() }
                    sync.attach(svc.server)
                } catch (e: Exception) {
                    // Don't leave the hub listening with the folder locked behind a window that failed.
                    started.set(null)
                    built.getAndSet(null)?.close()
                    opts.getAndSet(null)?.close()
                    svc.stop()
                    throw e
                }
                if (disposed.get()) {
                    started.getAndSet(null)?.stop()
                    built.getAndSet(null)?.close()
                    opts.getAndSet(null)?.close()
                } else {
                    Snapshot.withMutableSnapshot {
                        appOptions = opts.get()
                        model = built.get()
                    }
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
            opts.getAndSet(null)?.close()
            started.getAndSet(null)?.stop()
        }
    }

    val m = model
    // Windows' own setting when it could be read (re-read on activation), else the toolkit's.
    val dark = skins.look.dark ?: isSystemInDarkTheme()
    val loaded = skins.loaded
    val look = skins.look
    val skin = remember(skins.choice, loaded, dark, look) { skins.skin(dark) }
    val minimum = minimumWindowSize(skin)
    LaunchedEffect(minimum) { onMinimumSize(minimum) }
    // Once a frame with this user skin is drawn, it is safe to load at the next start.
    LaunchedEffect(loaded, skin) {
        withFrameNanos {}
        withFrameNanos {}
        skins.frameDrawn(loaded)
    }
    // States written off the UI thread during the first composition could be missed: write them again.
    // (model is set only after it, from the DisposableEffect's thread.)
    LaunchedEffect(Unit) {
        sync.windowShown()
        skins.windowShown()
    }
    HubTheme(skin = skin) {
        Box(Modifier.fillMaxSize().background(LocalSkin.current.colors.background)) {
            if (m == null) {
                Column(Modifier.padding(16.dp)) { Label(if (firewallNote) "Waiting to start" else sync.status) }
            } else {
                HubWindow(m, sync, folder, files, appOptions, skins, onFirewallNote = { firewallHelp = true }, onExit = onExit)
            }
            // Before the window's status bar exists: why the chosen skin isn't fully in use.
            if (m == null) skins.notice?.let { notice -> SkinNotice(notice, Modifier.align(Alignment.BottomStart)) { skins.dismissNotice() } }
            if (firewallNote) FirewallNote { markFirewallNoteShown(folder); firewallNote = false }
            if (firewallHelp) FirewallNote { firewallHelp = false }
        }
    }
}

@Composable
fun SkinNotice(notice: String, modifier: Modifier = Modifier, onDismiss: () -> Unit) {
    val p = LocalSkin.current.colors
    Row(
        modifier.background(p.header).padding(horizontal = 8.dp, vertical = 2.dp).testTag("skin-notice"),
        horizontalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Label(notice, TextRole.Small, p.secondary)
        ActionLink("Dismiss", "skin-notice-dismiss", onDismiss)
    }
}

@Composable
fun FirewallNote(onOk: () -> Unit) {
    val p = LocalSkin.current.colors
    ModalScrim {
        Column(
            Modifier.width(480.dp).background(p.background).border(1.dp, p.secondary).padding(20.dp).testTag("firewall-note"),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            Label("Allow CrossPDA Hub on your network", TextRole.Title, bold = true)
            Label(
                "Your CrossPDA device finds and syncs with this computer over Wi-Fi. The first time the hub " +
                    "listens, Windows (or another firewall) may ask whether to allow Java or CrossPDA Hub. " +
                    "Allow it on private networks, such as your home Wi-Fi.",
            )
            Label("It uses UDP port $PORT_DISCOVERY to be found, and TCP ports $PORT_SESSION (sync) and $PORT_PAIRING (pairing).", TextRole.Detail, p.secondary)
            Button("OK", onOk)
        }
    }
}

/** The window and taskbar icon, from icons/icon.png (packed as a resource); none if it's missing. */
private fun appIcon(): BitmapPainter? = runCatching {
    val bytes = Thread.currentThread().contextClassLoader.getResourceAsStream("icon.png")!!.use { it.readAllBytes() }
    BitmapPainter(Image.makeFromEncoded(bytes).toComposeImageBitmap())
}.getOrNull()
