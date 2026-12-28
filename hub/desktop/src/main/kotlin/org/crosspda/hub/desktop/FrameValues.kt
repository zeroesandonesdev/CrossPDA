package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.CaptionPart
import org.crosspda.hub.desktop.ui.components.TitleBarGeometry

// The custom frame's window procedure (WindowProcedure, task 14.9): its values
// and the decisions it makes, kept free of JNA so they are tested on Linux.
// Checked against Windows SDK 10.0.26100.0: um/WinUser.h (line numbers given),
// um/shellapi.h and um/windowsx.h.

/** Messages (WinUser.h 1986-2468). */
object Wm {
    const val SIZE = 0x0005 // WM_SIZE, 1986
    const val NCDESTROY = 0x0082 // 2139
    const val NCCALCSIZE = 0x0083 // 2140
    const val NCHITTEST = 0x0084 // 2141
    const val NCMOUSEMOVE = 0x00A0 // 2148
    const val NCLBUTTONDOWN = 0x00A1 // 2149
    const val NCLBUTTONUP = 0x00A2 // 2150
    const val NCLBUTTONDBLCLK = 0x00A3 // 2151
    const val NCRBUTTONUP = 0x00A5 // 2153
    const val SYSCOMMAND = 0x0112 // 2202
    const val NCMOUSELEAVE = 0x02A2 // 2457
    const val DPICHANGED = 0x02E0 // 2468
}

/** WM_NCHITTEST answers (WinUser.h 2578-2605). */
object Ht {
    const val TRANSPARENT = -1 // 2578
    const val NOWHERE = 0 // 2579
    const val CLIENT = 1 // 2580
    const val CAPTION = 2 // 2581
    const val SYSMENU = 3 // 2582
    const val MINBUTTON = 8 // 2588
    const val MAXBUTTON = 9 // 2589
    const val TOP = 12 // 2592
    const val TOPLEFT = 13 // 2593
    const val TOPRIGHT = 14 // 2594
    const val CLOSE = 20 // 2605
}

/** WM_SYSCOMMAND values (WinUser.h 10646-10658); the low four bits are the system's own. */
object Sc {
    const val SIZE = 0xF000 // 10646
    const val MOVE = 0xF010 // 10647
    const val MINIMIZE = 0xF020 // 10648
    const val MAXIMIZE = 0xF030 // 10649
    const val CLOSE = 0xF060 // 10652
    const val KEYMENU = 0xF100 // 10656
    const val RESTORE = 0xF120 // 10658
    const val MASK = 0xFFF0
}

/** Other values the procedure passes to user32 and shell32. */
object Win {
    const val GWLP_WNDPROC = -4 // WinUser.h 1925
    const val SIZE_MAXIMIZED = 2 // WinUser.h 2673
    const val SM_CYFRAME = 33 // WinUser.h 7385
    const val SM_CXPADDEDBORDER = 92 // WinUser.h 7463
    const val SWP_NOSIZE = 0x0001 // WinUser.h 4889
    const val SWP_NOMOVE = 0x0002 // 4890
    const val SWP_NOZORDER = 0x0004 // 4891
    const val SWP_NOACTIVATE = 0x0010 // 4893
    const val SWP_FRAMECHANGED = 0x0020 // 4894
    const val SWP_NOOWNERZORDER = 0x0200 // 4898
    const val SWP_ASYNCWINDOWPOS = 0x4000 // 4906
    /** Recalculates the frame without moving, sizing or activating, and without waiting for AWT's thread. */
    const val SWP_REFRAME = SWP_FRAMECHANGED or SWP_NOMOVE or SWP_NOSIZE or SWP_NOZORDER or SWP_NOOWNERZORDER or SWP_NOACTIVATE or SWP_ASYNCWINDOWPOS
    const val TPM_LEFTALIGN = 0x0000 // WinUser.h 8174
    const val TPM_TOPALIGN = 0x0000 // 8178
    const val TPM_RIGHTBUTTON = 0x0002 // 8173
    const val TPM_RETURNCMD = 0x0100 // 8185
    const val MF_BYCOMMAND = 0x0000 // WinUser.h 10543
    const val MF_ENABLED = 0x0000 // 10548
    const val MF_GRAYED = 0x0001 // 10549
    const val MF_DISABLED = 0x0002 // 10550
    const val TME_LEAVE = 0x0002 // WinUser.h 2750
    const val TME_NONCLIENT = 0x0010 // 2752
    const val MONITOR_DEFAULTTONEAREST = 0x0002 // WinUser.h 13709
    const val ABM_GETSTATE = 0x0004 // shellapi.h 175
    const val ABM_GETAUTOHIDEBAREX = 0x000B // shellapi.h 187
    const val ABS_AUTOHIDE = 0x0001 // shellapi.h 200
    const val ABE_LEFT = 0 // shellapi.h 203
    const val ABE_TOP = 1 // 204
    const val ABE_RIGHT = 2 // 205
    const val ABE_BOTTOM = 3 // 206
}

/** `GET_X_LPARAM` / `GET_Y_LPARAM` (windowsx.h 1233-1234): signed, so screens left of or above the main one work. */
fun lParamX(lParam: Long): Int = (lParam and 0xFFFF).toShort().toInt()
fun lParamY(lParam: Long): Int = ((lParam shr 16) and 0xFFFF).toShort().toInt()

/**
 * What a point in the title bar is, for WM_NCHITTEST. [x] and [y] are
 * client pixels (from `ScreenToClient` on Compose's canvas, the space the
 * geometry is in). In order: the resize band along the top (with the top
 * corners, a quarter of the caption wide each, and none when [maximised]),
 * the icon strip (system menu), the three buttons (maximise is Windows'
 * own `HTMAXBUTTON`, so it offers Snap Layouts), the drag area, and
 * everything else is the client (Compose: the menus, the content).
 */
fun hitTest(g: TitleBarGeometry, x: Int, y: Int, maximised: Boolean): Int {
    if (y < 0 || y >= g.captionHeight) return Ht.CLIENT
    val band = if (maximised) 0 else g.resizeBand
    if (y < band) {
        val corner = g.captionHeight / 4
        return when {
            x < corner -> Ht.TOPLEFT
            x >= g.close.right - corner -> Ht.TOPRIGHT
            else -> Ht.TOP
        }
    }
    fun inside(r: androidx.compose.ui.unit.IntRect) = x >= r.left && x < r.right && y >= r.top && y < r.bottom
    return when {
        inside(g.icon) -> Ht.SYSMENU
        inside(g.minimise) -> Ht.MINBUTTON
        inside(g.maximise) -> Ht.MAXBUTTON
        inside(g.close) -> Ht.CLOSE
        g.drag.any { inside(it) } -> Ht.CAPTION
        else -> Ht.CLIENT
    }
}

/** The caption button a hit-test code names, or null. */
fun captionPart(hit: Int): CaptionPart? = when (hit) {
    Ht.MINBUTTON -> CaptionPart.Minimise
    Ht.MAXBUTTON -> CaptionPart.Maximise
    Ht.CLOSE -> CaptionPart.Close
    else -> null
}

/** What releasing the pointer on [part] asks the window for. */
fun systemCommandFor(part: CaptionPart, maximised: Boolean): Int = when (part) {
    CaptionPart.Minimise -> Sc.MINIMIZE
    CaptionPart.Maximise -> if (maximised) Sc.RESTORE else Sc.MAXIMIZE
    CaptionPart.Close -> Sc.CLOSE
}

/** The system menu's entries, enabled or not, as Windows' own caption shows them. */
fun systemMenuStates(maximised: Boolean): Map<Int, Boolean> = mapOf(
    Sc.RESTORE to maximised,
    Sc.MOVE to !maximised,
    Sc.SIZE to !maximised,
    Sc.MINIMIZE to true,
    Sc.MAXIMIZE to !maximised,
    Sc.CLOSE to true,
)

/** A client rectangle in screen pixels, as WM_NCCALCSIZE passes it. */
data class ClientRect(val left: Int, val top: Int, val right: Int, val bottom: Int)

/**
 * The client rectangle without the caption. [proposedTop] is the window's
 * top before the default procedure ran, [afterDefault] what it left (sides
 * and bottom frames kept). Maximised, Windows puts the frame off the
 * screen, so the top moves down by its thickness ([frame]: SM_CYFRAME +
 * SM_CXPADDEDBORDER at the window's DPI), and each edge with an
 * auto-hiding taskbar ([autoHide], ABE_* values) keeps a 1 px gap so the
 * taskbar can still be revealed.
 */
fun captionlessClient(proposedTop: Int, afterDefault: ClientRect, maximised: Boolean, frame: Int, autoHide: Set<Int>): ClientRect {
    if (!maximised) return afterDefault.copy(top = proposedTop)
    val r = afterDefault.copy(top = proposedTop + frame)
    return r.copy(
        left = if (Win.ABE_LEFT in autoHide) r.left + 1 else r.left,
        top = if (Win.ABE_TOP in autoHide) r.top + 1 else r.top,
        right = if (Win.ABE_RIGHT in autoHide) r.right - 1 else r.right,
        bottom = if (Win.ABE_BOTTOM in autoHide) r.bottom - 1 else r.bottom,
    )
}

/**
 * Passes one message on to the old procedure at most once. A handler may
 * need the old procedure's answer first (WM_NCCALCSIZE, WM_NCHITTEST,
 * WM_DPICHANGED); if it then fails, the fall-back returns that same answer
 * instead of passing the message again (twice would shrink the client twice).
 */
class PassOnce<T : Any>(private val passOn: () -> T) {
    private var result: T? = null

    fun get(): T = result ?: passOn().also { result = it }
}

/**
 * The EnableMenuItem flags that put an entry back as GetMenuState found it,
 * or null when the menu has no such entry (GetMenuState returns -1).
 */
fun restoreFlags(state: Int): Int? =
    if (state == -1) null else Win.MF_BYCOMMAND or (state and (Win.MF_GRAYED or Win.MF_DISABLED))

/** `MAKELPARAM(width, height)` for WM_SIZE. */
fun sizeLParam(width: Int, height: Int): Long = ((height.toLong() and 0xFFFF) shl 16) or (width.toLong() and 0xFFFF)
