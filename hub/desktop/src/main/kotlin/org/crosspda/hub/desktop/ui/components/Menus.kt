package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.ContextMenuItem
import androidx.compose.foundation.ContextMenuRepresentation
import androidx.compose.foundation.ContextMenuState
import androidx.compose.foundation.LocalContextMenuRepresentation
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.layout.positionInWindow
import androidx.compose.ui.layout.boundsInWindow
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEvent
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.isMetaPressed
import androidx.compose.ui.input.key.isShiftPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.onPointerEvent
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.SpanStyle
import androidx.compose.ui.text.buildAnnotatedString
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.ui.text.withStyle
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Popup
import androidx.compose.ui.window.PopupProperties
import androidx.compose.ui.window.rememberPopupPositionProviderAtPosition
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// The window's menus (design D1, D17), drawn in the window so they take the
// skin and can be tested without a screen, and made to work like Windows
// menus from the keyboard (task 14.5): Alt or F10 to the bar, Alt+letter,
// arrows, Enter and Esc.

/**
 * A menu entry tagged "menu-<menu id>-<[id]>". A disabled entry shows
 * [reason] instead of its shortcut; [checked] non-null draws a tick column.
 */
class MenuEntry(
    val id: String,
    val label: String,
    val shortcut: String = "",
    val enabled: Boolean = true,
    val reason: String = "",
    val checked: Boolean? = null,
    val separatorBefore: Boolean = false,
    val action: () -> Unit = {},
)

/** A menu on the bar: its title (tagged "menu-<[id]>"), entries, and the access key (Alt+[accessKey]), underlined in the title. */
class Menu(val id: String, val title: String, val entries: List<MenuEntry>, val accessKey: Char = title.first()) {
    /** Where the access key is in [title], or -1. */
    val accessIndex: Int get() = title.indexOfFirst { it.equals(accessKey, ignoreCase = true) }
}

private val LETTERS = listOf(
    Key.A, Key.B, Key.C, Key.D, Key.E, Key.F, Key.G, Key.H, Key.I, Key.J, Key.K, Key.L, Key.M,
    Key.N, Key.O, Key.P, Key.Q, Key.R, Key.S, Key.T, Key.U, Key.V, Key.W, Key.X, Key.Y, Key.Z,
)

/** The letter [key] types, upper case, or null. */
private fun letterOf(key: Key): Char? = LETTERS.indexOf(key).takeIf { it >= 0 }?.let { 'A' + it }

/**
 * The menu bar's state: which menu is open, which title has the keyboard
 * when none is open, which entry is highlighted, and whether Alt is held.
 * [onKey] takes the window's keys first; it passes on everything while the
 * bar is idle except Alt alone, F10 and Alt+access key.
 */
class MenuBarState {
    /** The open menu's id, or null. */
    var open by mutableStateOf<String?>(null)
        private set

    /** The bar has the keyboard (after Alt or F10) with no menu open. */
    var active by mutableStateOf(false)
        private set

    /** The title the keyboard is on. */
    var current by mutableStateOf(0)
        private set

    /** The highlighted entry in the open menu, or -1. */
    var highlight by mutableStateOf(-1)
        private set

    /** The highlight came from the keyboard (Classic shows it only then). */
    var keyboard by mutableStateOf(false)
        private set

    /** Alt is down on its own: the access keys are underlined. */
    var altHeld by mutableStateOf(false)
        private set

    private var altAlone = false

    /** True while the bar or a menu takes the keys. */
    val engaged: Boolean get() = open != null || active

    /** Underline the access keys: Alt held, or the bar driven from the keyboard. */
    val underlines: Boolean get() = altHeld || (engaged && keyboard)

    fun close() {
        open = null
        active = false
        highlight = -1
        keyboard = false
    }

    /** Opens [menus][i]; from the keyboard the first (or [last]) usable entry is highlighted. */
    fun openMenu(menus: List<Menu>, i: Int, fromKeyboard: Boolean, last: Boolean = false) {
        if (i !in menus.indices) return
        current = i
        open = menus[i].id
        active = false
        keyboard = fromKeyboard
        highlight = if (fromKeyboard) step(menus[i], if (last) 0 else -1, if (last) -1 else 1) else -1
    }

    /** A mouse click on title [i]: opens it, or closes it when it is open. */
    fun click(menus: List<Menu>, i: Int) {
        val id = menus.getOrNull(i)?.id ?: return
        if (open == id) close() else openMenu(menus, i, fromKeyboard = false)
    }

    /** Where the titles are in the window, for [pointerPressed]; set by [MenuBar]. The bar's empty part is outside. */
    internal var titleBounds: Rect? = null

    /**
     * A press anywhere in the window ([inBar]: on a menu title). Alt held through a
     * click is not Alt on its own; a press outside the bar ends menu mode, as
     * on Windows. Presses inside an open menu never get here (it is a popup).
     */
    fun pointerPressed(inBar: Boolean) {
        altAlone = false
        altHeld = false
        if (!inBar && engaged) close()
    }

    /** The window lost the focus (Alt+Tab, another window): menu mode ends and a held Alt is forgotten. */
    fun focusLost() {
        altAlone = false
        altHeld = false
        if (engaged) close()
    }

    /** The pointer moved onto title [i]: switches to it while another menu is open. */
    fun hoverTitle(menus: List<Menu>, i: Int) {
        if (open != null && open != menus.getOrNull(i)?.id) openMenu(menus, i, fromKeyboard = false)
    }

    /** The pointer moved onto entry [i] of the open menu. */
    fun hoverEntry(i: Int) {
        highlight = i
        keyboard = false
    }

    /** The next usable entry of [menu] from [from] in [dir], wrapping; -1 when none. */
    private fun step(menu: Menu, from: Int, dir: Int): Int {
        val n = menu.entries.size
        if (n == 0) return -1
        var i = from
        repeat(n) {
            i = ((i + dir) % n + n) % n
            if (menu.entries[i].enabled) return i
        }
        return -1
    }

    private fun activate() {
        active = true
        open = null
        current = 0
        highlight = -1
        keyboard = true
    }

    /** Handles [e] for the bar; true when it was used. [enabled] false (a dialog is open) turns the bar off. */
    fun onKey(e: KeyEvent, menus: List<Menu>, enabled: Boolean = true): Boolean {
        val isAlt = e.key == Key.AltLeft || e.key == Key.AltRight
        if (!enabled || menus.isEmpty()) {
            if (engaged) close()
            altHeld = false
            altAlone = false
            return false
        }
        // Ctrl+Alt is AltGr on many keyboards: it types characters, so it never reaches the menus.
        val chord = e.isCtrlPressed || e.isMetaPressed
        when (e.type) {
            KeyEventType.KeyUp -> {
                if (!isAlt) return engaged
                altHeld = false
                if (!altAlone) return false
                altAlone = false
                if (engaged) close() else activate()
                return true
            }
            KeyEventType.KeyDown -> Unit
            // Typed characters: swallowed while the bar has the keys.
            else -> return engaged
        }
        if (isAlt) {
            if (!chord) {
                altHeld = true
                altAlone = true
            }
            return false
        }
        altAlone = false
        if (!e.isAltPressed) altHeld = false
        if (e.key == Key.F10 && !chord && !e.isShiftPressed && !e.isAltPressed) {
            if (engaged) close() else activate()
            return true
        }
        val letter = letterOf(e.key)
        if (e.isAltPressed && !chord) {
            val i = if (letter == null) -1 else menus.indexOfFirst { it.accessKey.uppercaseChar() == letter }
            if (i >= 0) {
                openMenu(menus, i, fromKeyboard = true)
                return true
            }
            if (engaged) close()
            return false
        }
        if (!engaged) return false
        val i = menus.indexOfFirst { it.id == open }.takeIf { it >= 0 }
        val menu = i?.let { menus[it] }
        when (e.key) {
            Key.Escape -> if (menu != null) {
                open = null
                highlight = -1
                active = true
                keyboard = true
            } else {
                close()
            }
            Key.DirectionLeft, Key.DirectionRight -> {
                val dir = if (e.key == Key.DirectionLeft) -1 else 1
                val next = (((i ?: current) + dir) % menus.size + menus.size) % menus.size
                if (menu != null) openMenu(menus, next, fromKeyboard = true) else current = next
            }
            Key.DirectionDown -> if (menu != null) {
                highlight = step(menu, highlight, 1)
                keyboard = true
            } else {
                openMenu(menus, current, fromKeyboard = true)
            }
            Key.DirectionUp -> if (menu != null) {
                highlight = step(menu, if (highlight < 0) 0 else highlight, -1)
                keyboard = true
            } else {
                openMenu(menus, current, fromKeyboard = true, last = true)
            }
            Key.Enter, Key.NumPadEnter, Key.Spacebar -> if (menu != null) {
                val entry = menu.entries.getOrNull(highlight)
                if (entry != null && entry.enabled) {
                    close()
                    entry.action()
                }
            } else {
                openMenu(menus, current, fromKeyboard = true)
            }
            else -> if (menu == null && letter != null) {
                // With the bar active, the access key alone opens its menu.
                val j = menus.indexOfFirst { it.accessKey.uppercaseChar() == letter }
                if (j >= 0) openMenu(menus, j, fromKeyboard = true)
            }
        }
        // Everything else is swallowed while the bar has the keys, so it doesn't type into a field.
        return true
    }
}

/** [text] with the character at [index] underlined when [underline]. */
private fun accessText(text: String, index: Int, underline: Boolean): AnnotatedString = buildAnnotatedString {
    if (!underline || index !in text.indices) {
        append(text)
        return@buildAnnotatedString
    }
    append(text.substring(0, index))
    withStyle(SpanStyle(textDecoration = TextDecoration.Underline)) { append(text[index]) }
    append(text.substring(index + 1))
}

/** The box of a menu: a bordered panel in Classic, WinUI's flyout (rounded, with a shadow) in Fluent. */
@Composable
fun menuPanel(): Modifier {
    val skin = LocalSkin.current
    val c = skin.colors
    if (!skin.fluent) return Modifier.background(c.background).border(1.dp, c.divider).padding(vertical = skin.metrics.sDp)
    val shape = RoundedCornerShape(skin.metrics.cornerLargeDp)
    return Modifier.shadow(skin.metrics.mDp, shape).clip(shape).background(c.background).border(1.dp, c.divider, shape)
        .padding(skin.metrics.xsDp + skin.metrics.xsDp)
}

/**
 * One line of a menu: Classic draws the default press indication and, when
 * the keyboard is on it, the selection colour; Fluent a rounded item tinted
 * when [highlighted] (by the pointer or the keyboard).
 */
@Composable
internal fun menuItem(enabled: Boolean, highlighted: Boolean, keyboard: Boolean, fill: Boolean = true, onClick: () -> Unit): Modifier {
    val skin = LocalSkin.current
    val c = skin.colors
    if (!skin.fluent) {
        return (if (fill) Modifier.fillMaxWidth() else Modifier).background(if (highlighted && keyboard) c.selected else Color.Transparent)
            .clickable(enabled = enabled, onClick = onClick)
            .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp)
    }
    val source = remember { MutableInteractionSource() }
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp)
    return Modifier.fillMaxWidth().heightIn(min = skin.metrics.rowHeightDp).clip(shape)
        .background(if (highlighted && enabled) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
        .clickable(source, indication = null, enabled = enabled, onClick = onClick)
        .padding(horizontal = skin.metrics.mDp + skin.metrics.xsDp, vertical = skin.metrics.sDp)
}

/**
 * The menu bar: one menu open at a time, below its title; choosing an entry
 * closes it. [state] also gets the window's keys (see [MenuBarState.onKey]).
 */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
fun MenuBar(
    menus: List<Menu>, modifier: Modifier = Modifier, state: MenuBarState = remember { MenuBarState() },
    /** In the custom frame's title bar: only as wide as the titles, on the bar's own background. */
    inTitleBar: Boolean = false,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(
        if (inTitleBar) modifier.testTag("menu-bar")
        else modifier.fillMaxWidth().background(c.header).padding(horizontal = skin.metrics.sDp).testTag("menu-bar"),
    ) {
        Row(Modifier.onGloballyPositioned { state.titleBounds = it.boundsInWindow() }) {
            for ((i, menu) in menus.withIndex()) {
                Box {
                    var titleHeight by remember { mutableStateOf(0) }
                    val isOpen = state.open == menu.id
                    val onTitle = state.active && state.current == i
                    val titleBack = when {
                        isOpen || onTitle -> c.selected
                        else -> Color.Transparent
                    }
                    val shape = if (skin.fluent) RoundedCornerShape(skin.metrics.cornerSmallDp) else null
                    Box(
                        Modifier.onSizeChanged { titleHeight = it.height }
                            .then(if (shape != null) Modifier.clip(shape) else Modifier)
                            .background(titleBack)
                            .onPointerEvent(PointerEventType.Enter) { state.hoverTitle(menus, i) }
                            .clickable { state.click(menus, i) }
                            .padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.sDp).testTag("menu-${menu.id}"),
                    ) {
                        BasicText(accessText(menu.title, menu.accessIndex, state.underlines), style = skin.style(TextRole.Detail))
                    }
                    if (isOpen) {
                        // Not focusable: the keys stay with the window, which passes them to [state] first,
                        // and the pointer still reaches the other titles to switch menus. Presses outside
                        // are seen by menuBarWatch on the window, so a title click simply toggles.
                        Popup(
                            offset = IntOffset(0, titleHeight), onDismissRequest = { state.close() },
                            properties = PopupProperties(focusable = false, dismissOnClickOutside = false),
                        ) {
                            // As wide as the widest line (the lines fill it), at least 220 dp; not the whole window.
                            Column(Modifier.widthIn(min = 220.dp).width(IntrinsicSize.Max).then(menuPanel()).trackInputMode(LocalInputMode.current).testTag("menu-${menu.id}-open")) {
                                for ((j, e) in menu.entries.withIndex()) {
                                    if (e.separatorBefore) Box(Modifier.fillMaxWidth().padding(vertical = skin.metrics.xsDp).height(1.dp).background(c.divider))
                                    MenuLine(e, "menu-${menu.id}-${e.id}", state.highlight == j, state.keyboard, onHover = { state.hoverEntry(j) }) {
                                        state.close()
                                        e.action()
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }
}

@OptIn(ExperimentalComposeUiApi::class)
@Composable
private fun MenuLine(e: MenuEntry, tag: String, highlighted: Boolean, keyboard: Boolean, onHover: () -> Unit, choose: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(
        menuItem(e.enabled, highlighted, keyboard, onClick = choose).onPointerEvent(PointerEventType.Enter) { onHover() }.testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (e.checked != null) {
            Box(Modifier.width(skin.metrics.lDp + skin.metrics.sDp)) { if (e.checked) Label("\u2713", TextRole.Detail, legibleText(c.accent, if (highlighted) c.selected else c.background, c), bold = true) }
        }
        // The menu is as wide as its widest line, so the label needs no room to shrink; the shortcut sits at the right.
        Label(e.label, TextRole.Detail, if (e.enabled) c.text else c.faint)
        Spacer(Modifier.width(skin.metrics.xlDp).weight(1f))
        val side = if (e.enabled) e.shortcut else e.reason
        if (side.isNotEmpty()) Label(side, TextRole.Small, c.faint, maxLines = 1)
    }
}

/** A right-click menu line: label only. */
@Composable
internal fun ContextLine(label: String, enabled: Boolean, tag: String?, onClick: () -> Unit) {
    val c = LocalSkin.current.colors
    var hover by remember { mutableStateOf(false) }
    @OptIn(ExperimentalComposeUiApi::class)
    // Classic right-click lines are as wide as their text, as before; Fluent lines fill the panel.
    Box(
        menuItem(enabled, hover, keyboard = false, fill = LocalSkin.current.fluent, onClick = onClick)
            .onPointerEvent(PointerEventType.Enter) { hover = true }
            .onPointerEvent(PointerEventType.Exit) { hover = false }
            .then(if (tag != null) Modifier.testTag(tag) else Modifier),
    ) {
        Label(label, TextRole.Detail, if (enabled) c.text else c.faint)
    }
}

/**
 * The right-click menu of text fields and other system menus in the skin's
 * look (provided as `LocalContextMenuRepresentation` in the Fluent style).
 */
class SkinContextMenu : ContextMenuRepresentation {
    @OptIn(ExperimentalComposeUiApi::class)
    @Composable
    override fun Representation(state: ContextMenuState, items: () -> List<ContextMenuItem>) {
        val status = state.status
        if (status !is ContextMenuState.Status.Open) return
        Popup(
            popupPositionProvider = rememberPopupPositionProviderAtPosition(status.rect.center),
            onDismissRequest = { state.status = ContextMenuState.Status.Closed },
            properties = PopupProperties(focusable = true),
        ) {
            // It takes the focus, so Esc closes it.
            val focus = remember { FocusRequester() }
            LaunchedEffect(Unit) { focus.requestFocus() }
            Column(
                Modifier.widthIn(min = 160.dp).width(IntrinsicSize.Max).then(menuPanel()).trackInputMode(LocalInputMode.current)
                    .focusRequester(focus)
                    .onPreviewKeyEvent {
                        val esc = it.key == Key.Escape
                        if (esc && it.type == KeyEventType.KeyDown) state.status = ContextMenuState.Status.Closed
                        esc
                    }
                    .focusable().testTag("context-menu"),
            ) {
                for (item in items()) {
                    ContextLine(item.label, enabled = true, tag = "context-menu-${item.label}") {
                        state.status = ContextMenuState.Status.Closed
                        item.onClick()
                    }
                }
            }
        }
    }
}

/** Gives [content] the skin's right-click menu in the Fluent style; Classic keeps the toolkit's own. */
@Composable
fun SkinMenus(content: @Composable () -> Unit) {
    if (!LocalSkin.current.fluent) return content()
    val menu = remember { SkinContextMenu() }
    CompositionLocalProvider(LocalContextMenuRepresentation provides menu, content = content)
}

/**
 * Goes on the window's root, around everything the menus affect: every
 * press goes to [state] (without being used), and so does losing the window
 * focus ([windowFocused] false).
 */
@Composable
fun Modifier.menuBarWatch(state: MenuBarState, windowFocused: Boolean = LocalWindowInfo.current.isWindowFocused): Modifier {
    LaunchedEffect(windowFocused) { if (!windowFocused) state.focusLost() }
    var origin by remember { mutableStateOf(Offset.Zero) }
    return onGloballyPositioned { origin = it.positionInWindow() }
        .pointerInput(state) {
            awaitPointerEventScope {
                while (true) {
                    val e = awaitPointerEvent(PointerEventPass.Initial)
                    if (e.type != PointerEventType.Press) continue
                    val at = (e.changes.firstOrNull()?.position ?: continue) + origin
                    state.pointerPressed(state.titleBounds?.contains(at) == true)
                }
            }
        }
}
