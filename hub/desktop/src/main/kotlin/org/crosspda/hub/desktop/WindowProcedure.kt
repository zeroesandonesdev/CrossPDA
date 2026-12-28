package org.crosspda.hub.desktop

import com.sun.jna.CallbackReference
import com.sun.jna.IntegerType
import com.sun.jna.Library
import com.sun.jna.Memory
import com.sun.jna.Native
import com.sun.jna.Pointer
import com.sun.jna.Structure
import com.sun.jna.win32.StdCallLibrary
import org.crosspda.hub.desktop.ui.components.CaptionPart
import org.crosspda.hub.desktop.ui.components.CaptionPointer
import org.crosspda.hub.desktop.ui.components.TitleBarGeometryRef
import java.awt.Component
import java.awt.Container
import java.awt.Window
import java.util.Collections
import javax.swing.SwingUtilities

// The custom frame's window procedure (design "Window frame", task 14.9),
// through JNA core. Loaded only on Windows when the custom frame is asked for
// (Main.kt). It runs on AWT's toolkit thread: it never calls Compose; its
// only contact with the UI thread is posting pointer state to the EventQueue
// (SwingUtilities.invokeLater). It reads only the immutable geometry and
// passes every message it doesn't handle, and any exception, to the
// procedure it replaced, once. Values and decisions are in FrameValues.kt.

/** WPARAM, LPARAM and LRESULT: pointer-sized (BaseTsd.h: UINT_PTR, LONG_PTR). */
class WParam(value: Long) : IntegerType(Native.POINTER_SIZE, value, true) {
    constructor() : this(0)
    override fun toByte(): Byte = toLong().toByte()
    override fun toShort(): Short = toLong().toShort()
}

class LParam(value: Long) : IntegerType(Native.POINTER_SIZE, value) {
    constructor() : this(0)
    override fun toByte(): Byte = toLong().toByte()
    override fun toShort(): Short = toLong().toShort()
}

class LResult(value: Long) : IntegerType(Native.POINTER_SIZE, value) {
    constructor() : this(0)
    override fun toByte(): Byte = toLong().toByte()
    override fun toShort(): Short = toLong().toShort()
}

/** `WNDPROC` (WinUser.h): LRESULT CALLBACK (HWND, UINT, WPARAM, LPARAM). */
interface WndProc : StdCallLibrary.StdCallCallback {
    fun callback(hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): LResult
}

/** `TRACKMOUSEEVENT` (WinUser.h 2766). */
@Structure.FieldOrder("cbSize", "dwFlags", "hwndTrack", "dwHoverTime")
class TrackMouseEventData : Structure() {
    @JvmField var cbSize = 0
    @JvmField var dwFlags = 0
    @JvmField var hwndTrack: Pointer? = null
    @JvmField var dwHoverTime = 0
}

/** `APPBARDATA` (shellapi.h 215), its RECT written out as four LONGs. */
@Structure.FieldOrder("cbSize", "hWnd", "uCallbackMessage", "uEdge", "left", "top", "right", "bottom", "lParam")
class AppBarData : Structure() {
    @JvmField var cbSize = 0
    @JvmField var hWnd: Pointer? = null
    @JvmField var uCallbackMessage = 0
    @JvmField var uEdge = 0
    @JvmField var left = 0
    @JvmField var top = 0
    @JvmField var right = 0
    @JvmField var bottom = 0
    @JvmField var lParam = LParam()
}

@Suppress("FunctionName")
private interface FrameUser32 : Library {
    fun SetWindowLongPtrW(hWnd: Pointer, index: Int, proc: WndProc): Pointer?
    fun SetWindowLongPtrW(hWnd: Pointer, index: Int, proc: Pointer?): Pointer?
    fun GetWindowLongPtrW(hWnd: Pointer, index: Int): Pointer?
    fun CallWindowProcW(prev: Pointer, hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): LResult
    fun ScreenToClient(hWnd: Pointer, point: IntArray): Boolean
    fun ClientToScreen(hWnd: Pointer, point: IntArray): Boolean
    fun IsZoomed(hWnd: Pointer): Boolean
    fun PostMessageW(hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): Boolean
    fun SetWindowPos(hWnd: Pointer, after: Pointer?, x: Int, y: Int, cx: Int, cy: Int, flags: Int): Boolean
    fun TrackMouseEvent(data: TrackMouseEventData): Boolean
    fun GetClientRect(hWnd: Pointer, rect: IntArray): Boolean
    fun GetSystemMenu(hWnd: Pointer, revert: Boolean): Pointer?
    fun GetMenuState(menu: Pointer, item: Int, flags: Int): Int
    fun GetMenuDefaultItem(menu: Pointer, byPosition: Int, flags: Int): Int
    fun EnableMenuItem(menu: Pointer, item: Int, flags: Int): Int
    fun SetMenuDefaultItem(menu: Pointer, item: Int, byPosition: Int): Boolean
    fun TrackPopupMenu(menu: Pointer, flags: Int, x: Int, y: Int, reserved: Int, hWnd: Pointer, rect: Pointer?): Int
    fun GetDpiForWindow(hWnd: Pointer): Int
    fun GetSystemMetricsForDpi(index: Int, dpi: Int): Int
    fun GetSystemMetrics(index: Int): Int
    fun MonitorFromWindow(hWnd: Pointer, flags: Int): Pointer?
    fun GetMonitorInfoW(monitor: Pointer, info: Pointer): Boolean
}

@Suppress("FunctionName")
private interface FrameShell32 : Library {
    fun SHAppBarMessage(message: Int, data: AppBarData): LParam
}

/** The custom frame on one window; [uninstall] puts the old procedures back. */
class WindowProcedure private constructor(
    private val user32: FrameUser32,
    private val shell32: FrameShell32?,
    private val frame: Pointer,
    private val canvas: Pointer,
    private val geometry: TitleBarGeometryRef,
    private val pointer: CaptionPointer,
) {
    // Held by this object, which [retired] keeps for the whole run: a collected callback crashes the process.
    private val frameProc = object : WndProc {
        override fun callback(hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): LResult = frameMessage(hWnd, msg, wParam, lParam)
    }
    private val canvasProc = object : WndProc {
        override fun callback(hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): LResult = canvasMessage(hWnd, msg, wParam, lParam)
    }
    @Volatile private var framePrev: Pointer? = null
    @Volatile private var canvasPrev: Pointer? = null

    // Pointer state, touched only on AWT's toolkit thread.
    private var hovered: CaptionPart? = null
    private var pressed: CaptionPart? = null

    // The old procedure is stored before ours goes in: AWT's thread may call ours at once, and
    // must never find nothing to pass to. If it changed in between, the one replaced wins.
    private fun install(): Boolean {
        canvasPrev = user32.GetWindowLongPtrW(canvas, Win.GWLP_WNDPROC) ?: return false
        canvasPrev = user32.SetWindowLongPtrW(canvas, Win.GWLP_WNDPROC, canvasProc) ?: return false
        framePrev = user32.GetWindowLongPtrW(frame, Win.GWLP_WNDPROC)
        val replaced = if (framePrev != null) user32.SetWindowLongPtrW(frame, Win.GWLP_WNDPROC, frameProc) else null
        if (replaced == null) {
            restore(canvas, canvasProc, canvasPrev)
            return false
        }
        framePrev = replaced
        user32.SetWindowPos(frame, null, 0, 0, 0, 0, Win.SWP_REFRAME)
        return true
    }

    /**
     * Puts the old procedures back and gives the window its caption again. Call on the UI thread.
     * A procedure someone else put in after ours stays, and ours keeps passing messages on to the old one.
     */
    fun uninstall() {
        restore(canvas, canvasProc, canvasPrev)
        if (restore(frame, frameProc, framePrev)) user32.SetWindowPos(frame, null, 0, 0, 0, 0, Win.SWP_REFRAME)
    }

    /** Restores [prev] on [hWnd] only if [proc] is still its procedure: someone else's later subclass stays intact. */
    private fun restore(hWnd: Pointer, proc: WndProc, prev: Pointer?): Boolean = runCatching {
        if (prev == null) return false
        val ours = CallbackReference.getFunctionPointer(proc)
        if (user32.GetWindowLongPtrW(hWnd, Win.GWLP_WNDPROC) != ours) return false
        user32.SetWindowLongPtrW(hWnd, Win.GWLP_WNDPROC, prev)
        true
    }.getOrDefault(false)

    private fun pass(prev: Pointer?, hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): LResult =
        if (prev != null) user32.CallWindowProcW(prev, hWnd, msg, wParam, lParam) else LResult(0)

    /** The hit-test code for a screen point, from the published geometry; null when there is none yet. */
    private fun hitAt(lParam: Long): Int? {
        val g = geometry.value ?: return null
        val pt = intArrayOf(lParamX(lParam), lParamY(lParam))
        if (!user32.ScreenToClient(canvas, pt)) return null
        return hitTest(g, pt[0], pt[1], user32.IsZoomed(frame))
    }

    private fun canvasMessage(hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): LResult {
        val prev = canvasPrev
        try {
            when (msg) {
                // Wherever the frame decides, let the hit-test fall through to it (same thread).
                Wm.NCHITTEST -> {
                    val hit = hitAt(lParam.toLong())
                    if (hit != null && hit != Ht.CLIENT) return LResult(Ht.TRANSPARENT.toLong())
                }
                Wm.NCDESTROY -> restore(hWnd, canvasProc, prev)
            }
        } catch (_: Throwable) {
            // Fall through to the old procedure.
        }
        return pass(prev, hWnd, msg, wParam, lParam)
    }

    private fun frameMessage(hWnd: Pointer, msg: Int, wParam: WParam, lParam: LParam): LResult {
        val prev = framePrev
        val passed = PassOnce { pass(prev, hWnd, msg, wParam, lParam) }
        try {
            when (msg) {
                Wm.NCCALCSIZE -> return calcSize(passed, hWnd, lParam)
                Wm.NCHITTEST -> {
                    val default = passed.get()
                    // The side and bottom frames are Windows' own; only its client answer is ours to refine.
                    if (default.toInt() != Ht.CLIENT) return default
                    return LResult((hitAt(lParam.toLong()) ?: Ht.CLIENT).toLong())
                }
                Wm.NCMOUSEMOVE -> {
                    val part = captionPart(wParam.toInt())
                    setHovered(part)
                    if (part != null) {
                        trackLeave(hWnd)
                        return LResult(0)
                    }
                }
                Wm.NCMOUSELEAVE -> {
                    setHovered(null)
                    setPressed(null)
                }
                Wm.NCLBUTTONDOWN, Wm.NCLBUTTONDBLCLK -> {
                    val part = captionPart(wParam.toInt())
                    if (part != null) {
                        setPressed(part)
                        // A touch or pen press can come with no move before it.
                        trackLeave(hWnd)
                        return LResult(0)
                    }
                    setPressed(null)
                }
                Wm.NCLBUTTONUP -> {
                    val part = captionPart(wParam.toInt())
                    if (part != null) {
                        val was = pressed
                        setPressed(null)
                        if (was == part) user32.PostMessageW(hWnd, Wm.SYSCOMMAND, WParam(systemCommandFor(part, user32.IsZoomed(hWnd)).toLong()), LParam(0))
                        return LResult(0)
                    }
                    setPressed(null)
                }
                Wm.NCRBUTTONUP -> {
                    val hit = wParam.toInt()
                    if (hit == Ht.CAPTION || hit == Ht.SYSMENU || captionPart(hit) != null) {
                        systemMenu(hWnd, lParamX(lParam.toLong()), lParamY(lParam.toLong()))
                        return LResult(0)
                    }
                }
                // Alt+Space: the system menu under the title bar's left end.
                Wm.SYSCOMMAND -> if ((wParam.toInt() and Sc.MASK) == Sc.KEYMENU && lParam.toLong() == ' '.code.toLong()) {
                    val pt = intArrayOf(0, geometry.value?.captionHeight ?: 0)
                    if (user32.ClientToScreen(canvas, pt)) {
                        systemMenu(hWnd, pt[0], pt[1])
                        return LResult(0)
                    }
                }
                // A maximised window gets no WM_SIZE after a DPI change, so AWT's bounds would stay at the
                // old scale. AWT has moved the window by the time its procedure returns; the client rect
                // is what WM_SIZE carries (not the suggested window rect in lParam).
                Wm.DPICHANGED -> {
                    val result = passed.get()
                    val client = IntArray(4)
                    if (user32.IsZoomed(hWnd) && user32.GetClientRect(hWnd, client)) {
                        pass(prev, hWnd, Wm.SIZE, WParam(Win.SIZE_MAXIMIZED.toLong()), LParam(sizeLParam(client[2] - client[0], client[3] - client[1])))
                    }
                    return result
                }
                Wm.NCDESTROY -> restore(hWnd, frameProc, prev)
            }
        } catch (_: Throwable) {
            // Fall through to the old procedure, or its answer if it already had the message.
        }
        return passed.get()
    }

    /**
     * WM_NCCALCSIZE: the default keeps the side and bottom frames and takes a
     * caption off the top; putting the top back removes the caption. The
     * rectangle is the first RECT at lParam either way (NCCALCSIZE_PARAMS.rgrc[0],
     * WinUser.h 2706, or a RECT when wParam is FALSE).
     */
    private fun calcSize(passed: PassOnce<LResult>, hWnd: Pointer, lParam: LParam): LResult {
        val r = Pointer(lParam.toLong())
        val top = r.getInt(4)
        val result = passed.get()
        val maximised = user32.IsZoomed(hWnd)
        val after = ClientRect(r.getInt(0), r.getInt(4), r.getInt(8), r.getInt(12))
        val client = captionlessClient(top, after, maximised, if (maximised) frameThickness(hWnd) else 0, if (maximised) autoHideEdges(hWnd) else emptySet())
        r.setInt(0, client.left)
        r.setInt(4, client.top)
        r.setInt(8, client.right)
        r.setInt(12, client.bottom)
        return result
    }

    /** SM_CYFRAME + SM_CXPADDEDBORDER at the window's DPI (Windows 10 1607+), else at the system's. */
    private fun frameThickness(hWnd: Pointer): Int = try {
        val dpi = user32.GetDpiForWindow(hWnd)
        user32.GetSystemMetricsForDpi(Win.SM_CYFRAME, dpi) + user32.GetSystemMetricsForDpi(Win.SM_CXPADDEDBORDER, dpi)
    } catch (_: Throwable) {
        user32.GetSystemMetrics(Win.SM_CYFRAME) + user32.GetSystemMetrics(Win.SM_CXPADDEDBORDER)
    }

    /** The edges of this window's monitor with an auto-hiding taskbar (ABE_* values). */
    private fun autoHideEdges(hWnd: Pointer): Set<Int> {
        val shell = shell32 ?: return emptySet()
        return try {
            val state = AppBarData().apply { cbSize = size() }
            if ((shell.SHAppBarMessage(Win.ABM_GETSTATE, state).toLong() and Win.ABS_AUTOHIDE.toLong()) == 0L) return emptySet()
            val monitor = user32.MonitorFromWindow(hWnd, Win.MONITOR_DEFAULTTONEAREST) ?: return emptySet()
            // MONITORINFO (WinUser.h 13747): cbSize, rcMonitor, rcWork, dwFlags = 40 bytes.
            val info = Memory(40).apply { clear(); setInt(0, 40) }
            if (!user32.GetMonitorInfoW(monitor, info)) return emptySet()
            listOf(Win.ABE_LEFT, Win.ABE_TOP, Win.ABE_RIGHT, Win.ABE_BOTTOM).filter { edge ->
                val bar = AppBarData().apply {
                    cbSize = size(); uEdge = edge
                    left = info.getInt(4); top = info.getInt(8); right = info.getInt(12); bottom = info.getInt(16)
                }
                shell.SHAppBarMessage(Win.ABM_GETAUTOHIDEBAREX, bar).toLong() != 0L
            }.toSet()
        } catch (_: Throwable) {
            emptySet()
        }
    }

    /** The system menu at a screen point, its entries enabled as for the window's state; the choice is posted back. */
    /**
     * The system menu at a screen point, its entries enabled as for the window's state; the choice
     * is posted back. The menu is the window's own, which Windows and AWT show too, so its entries
     * and default are put back as they were afterwards.
     */
    private fun systemMenu(hWnd: Pointer, x: Int, y: Int) {
        val menu = user32.GetSystemMenu(hWnd, false) ?: return
        val states = systemMenuStates(user32.IsZoomed(hWnd))
        val before = states.keys.associateWith { user32.GetMenuState(menu, it, Win.MF_BYCOMMAND) }
        val defaultBefore = user32.GetMenuDefaultItem(menu, 0, 0)
        val command = try {
            for ((item, on) in states) {
                user32.EnableMenuItem(menu, item, Win.MF_BYCOMMAND or if (on) Win.MF_ENABLED else Win.MF_GRAYED)
            }
            user32.SetMenuDefaultItem(menu, Sc.CLOSE, 0)
            user32.TrackPopupMenu(menu, Win.TPM_RETURNCMD or Win.TPM_RIGHTBUTTON or Win.TPM_LEFTALIGN or Win.TPM_TOPALIGN, x, y, 0, hWnd, null)
        } finally {
            for ((item, state) in before) restoreFlags(state)?.let { user32.EnableMenuItem(menu, item, it) }
            user32.SetMenuDefaultItem(menu, defaultBefore, 0)
        }
        if (command != 0) user32.PostMessageW(hWnd, Wm.SYSCOMMAND, WParam(command.toLong()), LParam(0))
    }

    /** Asks for WM_NCMOUSELEAVE, so hover ends when the pointer leaves the buttons. */
    private fun trackLeave(hWnd: Pointer) {
        val t = TrackMouseEventData().apply { cbSize = size(); dwFlags = Win.TME_LEAVE or Win.TME_NONCLIENT; hwndTrack = hWnd }
        user32.TrackMouseEvent(t)
    }

    private fun setHovered(part: CaptionPart?) {
        if (hovered == part) return
        hovered = part
        SwingUtilities.invokeLater { pointer.hovered = part }
    }

    private fun setPressed(part: CaptionPart?) {
        if (pressed == part) return
        pressed = part
        SwingUtilities.invokeLater { pointer.pressed = part }
    }

    companion object {
        /** Every procedure ever installed, so no callback is collected while a message may still reach it. */
        private val retired: MutableList<WindowProcedure> = Collections.synchronizedList(ArrayList())

        /**
         * Installs the custom frame on [window] (shown, on the UI thread): on its
         * frame and on Compose's canvas, the one heavyweight child. Null, with
         * nothing changed, when anything is missing or fails.
         */
        fun install(window: Window, geometry: TitleBarGeometryRef, pointer: CaptionPointer): WindowProcedure? = try {
            val user32 = Native.load("user32", FrameUser32::class.java)
            val shell32 = runCatching { Native.load("shell32", FrameShell32::class.java) }.getOrNull()
            val canvas = heavyweightChildren(window).singleOrNull()
            val frameHandle = Native.getComponentPointer(window)
            val canvasHandle = canvas?.let { Native.getComponentPointer(it) }
            if (frameHandle == null || canvasHandle == null) {
                null
            } else {
                // Kept even when installing fails: ours may have been in place for a moment.
                WindowProcedure(user32, shell32, frameHandle, canvasHandle, geometry, pointer).also { retired += it }.takeIf { it.install() }
            }
        } catch (_: Throwable) {
            null
        }

        private fun heavyweightChildren(c: Container): List<Component> = c.components.flatMap { child ->
            val own = if (!child.isLightweight && child.isDisplayable) listOf(child) else emptyList()
            own + if (child is Container) heavyweightChildren(child) else emptyList()
        }
    }
}
