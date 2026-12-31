package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.DialogWindow
import org.crosspda.hub.desktop.ui.components.SMALL_DIALOG_WIDTH
import org.crosspda.hub.desktop.ui.components.DIALOG_BUTTON_MIN_WIDTH
import org.crosspda.hub.desktop.ui.components.fluent
import org.crosspda.hub.desktop.ui.components.CaptionPointer
import org.crosspda.hub.desktop.ui.components.CustomFrame
import org.crosspda.hub.desktop.ui.components.TitleBar
import org.crosspda.hub.desktop.ui.components.TitleBarGeometryRef
import org.crosspda.hub.desktop.ui.components.WindowControls
import org.crosspda.hub.desktop.ui.skin.windows.FrameInputs
import org.crosspda.hub.desktop.ui.skin.windows.FrameKind
import org.crosspda.hub.desktop.ui.skin.windows.FrameOverride
import org.crosspda.hub.desktop.ui.skin.windows.chooseFrame
import androidx.compose.ui.window.WindowPlacement
import androidx.compose.ui.window.WindowState
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.isSystemInDarkTheme
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.skin.SkinController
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

/** Asked before the hub closes; the firmware page says no while it writes. */
class ExitGuard {
    @Volatile var mayExit: () -> Boolean = { true }
}

/** The store folder's subfolder for release downloads and the blank otadata image. */
const val FIRMWARE_CACHE_FOLDER = "firmware"

/** Longest the saved skin may take to load before the window opens with the built-in one. */
private const val SKIN_FIRST_FRAME_WAIT_MS = 300L

/** In the store folder while the custom frame is drawing its first frame; left behind if that crashed. */
const val FRAME_START_MARKER = "mica-starting"

/**
 * Whether this start uses the custom frame. Until the switch-over (14.10) only
 * `-Dhub.frame=custom` asks for it. A marker left by a start whose frame never
 * drew turns it off this once (and is removed), as the skin marker does.
 */
fun customFrameThisStart(override: FrameOverride, osName: String, marker: File): Boolean {
    val crashed = marker.exists()
    if (crashed) marker.delete()
    if (override != FrameOverride.Custom) return false
    val inputs = FrameInputs(osName, windowsBuild = null, transparency = null, nativeSkin = false, micaOption = true, crashedLastStart = crashed, override = override)
    if (chooseFrame(inputs) != FrameKind.Custom) return false
    return runCatching { marker.writeText("") }.isSuccess
}

fun main() {
    // The saved skin is read here, before the window, so the first frame is drawn with it;
    // a slow skin folder just shows the built-in skin until it's ready.
    val folder = storeFolder()
    val options = Options(folder)
    val skins = SkinController(folder, options)
    skins.start()
    val marker = File(folder, FRAME_START_MARKER)
    val custom = customFrameThisStart(FrameOverride.parse(System.getProperty("hub.frame")), System.getProperty("os.name").orEmpty(), marker)
    skins.awaitIdle(SKIN_FIRST_FRAME_WAIT_MS)
    hubApplication(folder, options, skins, if (custom) marker else null)
}

/** The window's own state behind the title bar's buttons (clicks that reach Compose). */
private class WindowStateControls(private val state: WindowState, private val close: () -> Unit) : WindowControls {
    override val maximised: Boolean get() = state.placement == WindowPlacement.Maximized
    override fun minimise() { state.isMinimized = true }
    override fun toggleMaximise() {
        state.placement = if (maximised) WindowPlacement.Floating else WindowPlacement.Maximized
    }
    override fun close() = close.invoke()
}

/** [frameMarker] non-null: install the custom frame (Windows only) and remove the marker once it drew. */
private fun hubApplication(folder: File, options: Options, skins: SkinController, frameMarker: File?) = application {
    val windowState = rememberWindowState(width = 1100.dp, height = 720.dp)
    // The window's close, the title bar's close and File > Exit ask first: not while firmware is written.
    val exitGuard = remember { ExitGuard() }
    val exit = { if (exitGuard.mayExit()) exitApplication() }
    Window(onCloseRequest = exit, title = APP_TITLE, icon = remember { appIcon() }, state = windowState) {
        var frame by remember { mutableStateOf<CustomFrame?>(null) }
        if (frameMarker != null) {
            DisposableEffect(window) {
                var procedure: WindowProcedure? = null
                fun install() {
                    val geometry = TitleBarGeometryRef()
                    val pointer = CaptionPointer()
                    procedure = WindowProcedure.install(window, geometry, pointer)
                    if (procedure != null) {
                        frame = CustomFrame(WindowStateControls(windowState, exit), appIcon(), { geometry.value = it }, pointer)
                    } else {
                        frameMarker.delete()
                    }
                }
                val opened = object : WindowAdapter() {
                    override fun windowOpened(e: WindowEvent?) = install()
                }
                if (window.isShowing) install() else window.addWindowListener(opened)
                onDispose {
                    window.removeWindowListener(opened)
                    procedure?.uninstall()
                }
            }
            // Drawn with the custom frame: safe to use at the next start.
            LaunchedEffect(frame) {
                if (frame == null) return@LaunchedEffect
                withFrameNanos {}
                withFrameNanos {}
                frameMarker.delete()
            }
        }
        // Coming back to the window: Windows' accent or light or dark may have changed (design D17).
        DisposableEffect(window) {
            val listener = object : WindowAdapter() {
                override fun windowActivated(e: WindowEvent?) = skins.windowActivated()
            }
            window.addWindowListener(listener)
            onDispose { window.removeWindowListener(listener) }
        }
        MainWindow(folder, options, skins, files = remember { systemFileChooser(window) }, frame = frame, onMinimumSize = { window.minimumSize = it?.let { m -> fitToScreen(m, usableScreen(window)) } }, onExit = exit, exitGuard = exitGuard, onFatal = { message ->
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
    frame: CustomFrame? = null,
    onMinimumSize: (Dimension?) -> Unit = {}, onExit: () -> Unit, onFatal: (String) -> Unit,
    exitGuard: ExitGuard? = null,
) {
    val sync = remember { SyncController(logFolder = folder) }
    // Release downloads are kept in the store folder's firmware folder (D4).
    val firmware = remember {
        val cache = File(folder, FIRMWARE_CACHE_FOLDER)
        FirmwareController(FirmwareReleases(configuredReleasesUrl(), cache), cache, sync = sync.firmwareHold)
    }
    DisposableEffect(exitGuard, firmware) {
        exitGuard?.mayExit = firmware::mayExit
        onDispose { exitGuard?.mayExit = { true } }
    }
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
                        AppModel(
                            svc.store, svc.server.storeLock, svc.sync, pinWaitFile = File(folder, "pin-wait"), start = settings.startIn,
                            attachments = svc.attachments, computerName = hubName(),
                        )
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
                Column {
                    // With the custom frame the title bar is the only way to move or close the window.
                    if (frame != null) TitleBar(APP_TITLE, frame) {}
                    Column(Modifier.padding(16.dp)) { Label(if (firewallNote) "Waiting to start" else sync.status) }
                }
            } else {
                // Help's firewall note on the window's dialog layer, so the frame's keys wait and the focus comes back.
                val notice = if (firewallHelp) PageDialog(true, { false }) { FirewallNote { firewallHelp = false } } else null
                HubWindow(m, sync, folder, files, appOptions, skins, onFirewallNote = { firewallHelp = true }, onExit = onExit, frame = frame, notice = notice, firmware = firmware)
            }
            // Before the window's status bar exists: why the chosen skin isn't fully in use.
            if (m == null) skins.notice?.let { notice -> SkinNotice(notice, Modifier.align(Alignment.BottomStart)) { skins.dismissNotice() } }
            // At the first start, before the hub listens (so before the window exists).
            if (m == null && firewallNote) FirewallNote { markFirewallNoteShown(folder); firewallNote = false }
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

/** The start-up notice: why a firewall may ask about the hub, and its ports. OK, Escape or the close mark closes it. */
@Composable
fun FirewallNote(onOk: () -> Unit) {
    val p = LocalSkin.current.colors
    DialogWindow(
        title = "Allow CrossPDA Hub on your network",
        tag = "firewall-note",
        onClose = onOk,
        width = SMALL_DIALOG_WIDTH.dp,
        footerEnd = { ActionLink("OK", "firewall-ok", onOk, primary = true, minWidth = DIALOG_BUTTON_MIN_WIDTH.dp) },
    ) {
        Label(
            "Your CrossPDA device finds and syncs with this computer over Wi-Fi. The first time the hub " +
                "listens, Windows (or another firewall) may ask whether to allow Java or CrossPDA Hub. " +
                "Allow it on private networks, such as your home Wi-Fi.",
        )
        Label("It uses UDP port $PORT_DISCOVERY to be found, and TCP ports $PORT_SESSION (sync) and $PORT_PAIRING (pairing).", TextRole.Detail, p.secondary)
    }
}

/** The window and taskbar icon, from icons/icon.png (packed as a resource); none if it's missing. */
private fun appIcon(): BitmapPainter? = runCatching {
    val bytes = Thread.currentThread().contextClassLoader.getResourceAsStream("icon.png")!!.use { it.readAllBytes() }
    BitmapPainter(Image.makeFromEncoded(bytes).toComposeImageBitmap())
}.getOrNull()
