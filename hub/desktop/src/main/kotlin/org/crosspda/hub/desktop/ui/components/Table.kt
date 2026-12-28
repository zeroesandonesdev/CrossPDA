package org.crosspda.hub.desktop.ui.components

import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selectableGroup
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.Role
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.itemsIndexed
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.gestures.scrollBy
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.isMetaPressed
import androidx.compose.ui.input.key.isShiftPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.key.utf16CodePoint
import androidx.compose.ui.input.pointer.PointerEvent
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.isCtrlPressed
import androidx.compose.ui.input.pointer.isMetaPressed
import androidx.compose.ui.input.pointer.isPrimaryPressed
import androidx.compose.ui.input.pointer.isSecondaryPressed
import androidx.compose.ui.input.pointer.isShiftPressed
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.layout.LayoutCoordinates
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Popup
import androidx.compose.ui.window.PopupProperties
import kotlinx.coroutines.launch
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// The shared table (design D3, D7, D8): one click selects, Ctrl and Shift add
// to the selection, a double click or Enter opens, a right click opens the
// row's menu, a header click sorts, and typing jumps to the first match.
// Arrows, Page Up/Down, Home and End move; with Shift they extend.

/** A table column. [sortable] columns sort on a header click. */
class TableColumn<T>(
    val title: String,
    val weight: Float = 1f,
    val sortable: Boolean = true,
    /** A fixed width instead of a share of the row. */
    val widthDp: Float? = null,
    val cell: @Composable RowScope.(T) -> Unit,
)

/** Which column the table is sorted by, and which way. */
data class SortState(val column: Int, val ascending: Boolean = true)

/** A header click on [column]: the same column flips, another starts ascending. */
fun nextSort(current: SortState?, column: Int): SortState =
    if (current?.column == column) current.copy(ascending = !current.ascending) else SortState(column, true)

/**
 * Dragging a row (Notes: onto a notebook, or before another note). Positions
 * are in the window. [move] follows the pointer once it has moved further
 * than the touch slop; [drop] or [cancel] ends the drag.
 */
class RowDrag<T>(val move: (T, Offset) -> Unit, val drop: (T, Offset) -> Unit, val cancel: () -> Unit = {})

/** One entry of a row's right-click menu. */
class MenuItem(val label: String, val enabled: Boolean = true, val action: () -> Unit)

/** The selection after a click on [clicked]: alone, toggled with Ctrl, or a range from [anchor] with Shift. */
fun <K> selectionAfterClick(order: List<K>, current: Set<K>, anchor: K?, clicked: K, ctrl: Boolean, shift: Boolean): Pair<Set<K>, K?> {
    if (shift && anchor != null) {
        val a = order.indexOf(anchor)
        val b = order.indexOf(clicked)
        if (a >= 0 && b >= 0) {
            val range = order.subList(minOf(a, b), maxOf(a, b) + 1).toSet()
            return (if (ctrl) current + range else range) to anchor
        }
    }
    if (ctrl) return (if (clicked in current) current - clicked else current + clicked) to clicked
    return setOf(clicked) to clicked
}

/** The first index whose text starts with [prefix], ignoring case and accents; -1 if none. */
fun jumpIndex(texts: List<String>, prefix: String): Int {
    if (prefix.isEmpty()) return -1
    val p = foldForJump(prefix)
    return texts.indexOfFirst { foldForJump(it).startsWith(p) }
}

/**
 * Where typing [prefix] jumps from row [from]: the first match, or, when one
 * letter is typed again and again ("sss"), the next row starting with it, round
 * to the top.
 */
fun nextJump(texts: List<String>, prefix: String, from: Int): Int {
    if (prefix.length > 1 && prefix.all { it == prefix[0] }) {
        val p = foldForJump(prefix.substring(0, 1))
        val n = texts.size
        for (step in 1..n) {
            val i = (from + step).mod(n)
            if (foldForJump(texts[i]).startsWith(p)) return i
        }
        return -1
    }
    return jumpIndex(texts, prefix)
}

/** Lower case without accents, for jumping and the alphabet strip. */
fun foldForJump(s: String): String =
    java.text.Normalizer.normalize(s, java.text.Normalizer.Form.NFD).replace(Regex("\\p{Mn}+"), "").lowercase()

/** Letters typed within [timeoutMs] of each other make one prefix. */
class TypeAhead(private val timeoutMs: Long = 1000) {
    private var typed = ""
    private var last = 0L

    fun type(c: Char, nowMs: Long): String {
        typed = if (nowMs - last > timeoutMs) c.toString() else typed + c
        last = nowMs
        return typed
    }
}

/** The character a key event types, for jumping: the typed character, else the letter, digit or space key's. */
fun typedChar(codePoint: Int, key: Key): Char? {
    if (codePoint in 0x20 until 0xFFFF && codePoint != 0x7F && !Character.isISOControl(codePoint) && !Character.isSurrogate(codePoint.toChar())) {
        return codePoint.toChar()
    }
    return keyChar(key)
}

/** The character a letter, digit or space key types; null for others. */
fun keyChar(key: Key): Char? {
    val letters = listOf(
        Key.A, Key.B, Key.C, Key.D, Key.E, Key.F, Key.G, Key.H, Key.I, Key.J, Key.K, Key.L, Key.M,
        Key.N, Key.O, Key.P, Key.Q, Key.R, Key.S, Key.T, Key.U, Key.V, Key.W, Key.X, Key.Y, Key.Z,
    )
    val digits = listOf(Key.Zero, Key.One, Key.Two, Key.Three, Key.Four, Key.Five, Key.Six, Key.Seven, Key.Eight, Key.Nine)
    letters.indexOf(key).takeIf { it >= 0 }?.let { return 'a' + it }
    digits.indexOf(key).takeIf { it >= 0 }?.let { return '0' + it }
    return if (key == Key.Spacebar) ' ' else null
}

/** Milliseconds between two clicks that make a double click. */
const val DOUBLE_CLICK_MS = 450L

/**
 * Counts presses toward a double click. Only primary-button presses that no
 * child took (a checkbox, a link) and without Ctrl, Shift or Meta count; any
 * other press starts over.
 */
class DoubleClick {
    private var last = -DOUBLE_CLICK_MS

    /** True if [ev], a press, completes a double click. */
    fun press(ev: PointerEvent): Boolean {
        val change = ev.changes.first()
        val m = ev.keyboardModifiers
        if (change.isConsumed || !ev.buttons.isPrimaryPressed || m.isCtrlPressed || m.isShiftPressed || m.isMetaPressed) {
            last = -DOUBLE_CLICK_MS
            return false
        }
        val now = change.uptimeMillis
        val double = now - last < DOUBLE_CLICK_MS
        last = if (double) -DOUBLE_CLICK_MS else now
        return double
    }
}

/** The selection with keys no longer in [keys] removed. */
fun <K> prunedSelection(selection: Set<K>, keys: Collection<K>): Set<K> {
    val present = keys as? Set<K> ?: keys.toHashSet()
    return if (selection.all { it in present }) selection else selection.filterTo(LinkedHashSet()) { it in present }
}

/** The screen's main list: a table inside gets this requester too, so the frame can give it the focus. */
val LocalListFocus = androidx.compose.runtime.staticCompositionLocalOf<FocusRequester?> { null }

/**
 * A table of [rows]. Selection and sort are held by the caller, so a screen
 * can keep them across reloads. Rows are tagged "[tag]-row-<key>", headers
 * "[tag]-head-<n>", menu entries "[tag]-menu-<label>".
 */
@Composable
fun <T, K> Table(
    rows: List<T>,
    key: (T) -> K,
    columns: List<TableColumn<T>>,
    selection: Set<K>,
    onSelectionChange: (Set<K>) -> Unit,
    tag: String,
    modifier: Modifier = Modifier,
    sort: SortState? = null,
    onSort: (SortState) -> Unit = {},
    onOpen: (T) -> Unit = {},
    menu: (T) -> List<MenuItem> = { emptyList() },
    jumpText: (T) -> String = { "" },
    state: LazyListState = rememberLazyListState(),
    muted: (T) -> Boolean = { false },
    drag: RowDrag<T>? = null,
    /** Added to each row's modifier (a drop target). */
    rowModifier: (T) -> Modifier = { Modifier },
    /** The table's name for screen readers. */
    name: String? = null,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val keys = rows.map(key)
    val keySet = keys.toHashSet()
    check(keySet.size == keys.size) { "Table \"$tag\": row keys must be unique" }
    val selectionChange by rememberUpdatedState(onSelectionChange)
    var anchor by remember { mutableStateOf<K?>(null) }
    // The row the keyboard moves from; the anchor is where a Shift range starts.
    var lead by remember { mutableStateOf<K?>(null) }
    var menuFor by remember { mutableStateOf<Pair<T, IntOffset>?>(null) }
    val focus = remember { FocusRequester() }
    val typeAhead = remember { TypeAhead() }
    val scope = rememberCoroutineScope()
    val currentRows by rememberUpdatedState(rows)
    // Rows filtered out or deleted never stay selected.
    val currentSelection by rememberUpdatedState(prunedSelection(selection, keySet))
    if (anchor != null && anchor !in keySet) anchor = null
    if (lead != null && lead !in keySet) lead = null
    LaunchedEffect(keys, selection) {
        val pruned = prunedSelection(selection, keySet)
        if (pruned != selection) selectionChange(pruned)
    }

    fun select(k: K, ctrl: Boolean, shift: Boolean) {
        val (sel, a) = selectionAfterClick(keys, currentSelection, anchor, k, ctrl, shift)
        anchor = a
        lead = k
        onSelectionChange(sel)
    }

    val press by rememberUpdatedState { k: K, ctrl: Boolean, shift: Boolean -> select(k, ctrl, shift) }
    val open by rememberUpdatedState(onOpen)

    /** Scrolls only if row [i] isn't wholly in view. */
    fun reveal(i: Int) {
        val info = state.layoutInfo
        val item = info.visibleItemsInfo.firstOrNull { it.index == i }
        val inView = item != null && item.offset >= info.viewportStartOffset && item.offset + item.size <= info.viewportEndOffset
        if (inView) return
        scope.launch {
            if (item != null && item.offset > info.viewportStartOffset) state.scrollBy((item.offset + item.size - info.viewportEndOffset).toFloat())
            else state.scrollToItem(i)
        }
    }

    /** Moves to row [i]: selects it alone, or with [extend] the range from the anchor. */
    fun moveTo(i: Int, extend: Boolean = false) {
        if (i !in keys.indices) return
        val k = keys[i]
        if (extend && anchor != null) {
            onSelectionChange(selectionAfterClick(keys, currentSelection, anchor, k, ctrl = false, shift = true).first)
        } else {
            anchor = k
            onSelectionChange(setOf(k))
        }
        lead = k
        reveal(i)
    }

    Column(
        modifier.border(1.dp, c.divider).focusRequester(focus)
            .then(LocalListFocus.current?.let { Modifier.focusRequester(it) } ?: Modifier)
            .focusable().semantics { selectableGroup(); if (name != null) contentDescription = name }.testTag(tag).onKeyEvent { e ->
            if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
            val at = lead?.let { keys.indexOf(it) }?.takeIf { it >= 0 } ?: keys.indexOfFirst { it in currentSelection }
            val page = (state.layoutInfo.visibleItemsInfo.size - 1).coerceAtLeast(1)
            val shift = e.isShiftPressed
            fun go(i: Int): Boolean {
                moveTo(i.coerceIn(0, keys.lastIndex.coerceAtLeast(0)), shift)
                return true
            }
            when {
                e.key == Key.DirectionDown -> go(if (at < 0) 0 else at + 1)
                e.key == Key.DirectionUp -> go(if (at < 0) 0 else at - 1)
                e.key == Key.PageDown -> go(if (at < 0) 0 else at + page)
                e.key == Key.PageUp -> go(if (at < 0) 0 else at - page)
                e.key == Key.MoveHome -> go(0)
                e.key == Key.MoveEnd -> go(keys.lastIndex)
                e.key == Key.Enter || e.key == Key.NumPadEnter -> {
                    if (at >= 0) onOpen(currentRows[at])
                    at >= 0
                }
                e.isCtrlPressed && e.key == Key.A -> {
                    anchor = keys.firstOrNull()
                    lead = keys.lastOrNull()
                    onSelectionChange(keys.toSet())
                    true
                }
                !e.isCtrlPressed && !e.isMetaPressed && !e.isAltPressed -> {
                    val ch = typedChar(e.utf16CodePoint, e.key) ?: return@onKeyEvent false
                    val prefix = typeAhead.type(ch, System.currentTimeMillis())
                    val i = nextJump(currentRows.map(jumpText), prefix, at)
                    if (i >= 0) moveTo(i)
                    true
                }
                else -> false
            }
        },
    ) {
        // Header
        Row(Modifier.fillMaxWidth().background(c.header).padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.sDp).then(scrollGutter(state))) {
            for ((i, col) in columns.withIndex()) {
                val cellMod = (if (col.widthDp != null) Modifier.width(col.widthDp.dp) else Modifier.weight(col.weight))
                    .then(if (col.sortable) Modifier.clickable(role = Role.Button) { onSort(nextSort(sort, i)) } else Modifier)
                    .testTag("$tag-head-$i")
                Row(cellMod, verticalAlignment = Alignment.CenterVertically) {
                    Label(col.title, TextRole.Small, c.secondary, bold = true, maxLines = 1)
                    if (sort?.column == i) Label(if (sort.ascending) " \u25B2" else " \u25BC", TextRole.Caption, c.secondary, tag = "$tag-sorted-$i")
                }
            }
        }
        LazyScrollPane(state, Modifier.fillMaxSize(), scrollbarTag = "$tag-scrollbar") { gutter ->
            LazyColumn(Modifier.fillMaxSize().then(gutter), state = state) {
                itemsIndexed(rows, key = { _, r -> key(r) as Any }) { _, row ->
                    val k = key(row)
                    val selected = k in selection
                    val currentRow by rememberUpdatedState(row)
                    val currentDrag by rememberUpdatedState(drag)
                    val clicks = remember { DoubleClick() }
                    var place by remember { mutableStateOf<LayoutCoordinates?>(null) }
                    Row(
                        Modifier.fillMaxWidth().height(skin.metrics.rowHeightDp).onGloballyPositioned { place = it }.then(rowModifier(row))
                            .then(rowSurface(selected))
                            .pointerInput(k) {
                                awaitPointerEventScope {
                                    while (true) {
                                        val ev = awaitPointerEvent()
                                        if (ev.type != PointerEventType.Press) continue
                                        val double = clicks.press(ev)
                                        // A press a cell's own control took (a checkbox) is left to it.
                                        if (ev.changes.first().isConsumed) continue
                                        val pos = ev.changes.first().position
                                        focus.requestFocus()
                                        val mods = ev.keyboardModifiers
                                        if (ev.buttons.isSecondaryPressed) {
                                            if (k !in currentSelection) press(k, false, false)
                                            menuFor = currentRow to IntOffset(pos.x.toInt(), pos.y.toInt())
                                        } else if (ev.buttons.isPrimaryPressed) {
                                            press(k, mods.isCtrlPressed || mods.isMetaPressed, mods.isShiftPressed)
                                            if (double) open(currentRow)
                                        }
                                        ev.changes.forEach { it.consume() }
                                        val d = currentDrag
                                        if (d != null && ev.buttons.isPrimaryPressed && !double) {
                                            // Follows the button until it is let go: a drag once past the slop.
                                            val slop = viewConfiguration.touchSlop
                                            var dragging = false
                                            var ended = false
                                            try {
                                                while (true) {
                                                    val next = awaitPointerEvent()
                                                    val change = next.changes.first()
                                                    val at = place?.takeIf { it.isAttached }?.localToWindow(change.position) ?: change.position
                                                    if (!change.pressed) {
                                                        ended = true
                                                        if (dragging) d.drop(currentRow, at)
                                                        break
                                                    }
                                                    if (!dragging && (change.position - pos).getDistance() > slop) dragging = true
                                                    if (dragging) {
                                                        d.move(currentRow, at)
                                                        change.consume()
                                                    }
                                                }
                                            } finally {
                                                // The row went away mid-drag (the list changed).
                                                if (dragging && !ended) d.cancel()
                                            }
                                        }
                                    }
                                }
                            }
                            .padding(horizontal = skin.metrics.mDp).testTag("$tag-row-$k"),
                        verticalAlignment = Alignment.CenterVertically,
                    ) {
                        androidx.compose.runtime.CompositionLocalProvider(
                            LocalRowMuted provides muted(row),
                            LocalRowSelected provides selected,
                        ) {
                            for (col in columns) {
                                Box(if (col.widthDp != null) Modifier.width(col.widthDp.dp) else Modifier.weight(col.weight)) {
                                    Row(verticalAlignment = Alignment.CenterVertically) { col.cell(this, row) }
                                }
                            }
                        }
                        menuFor?.takeIf { key(it.first) == k }?.let { (r, at) ->
                            PopupMenu(menu(r), at, tag) { menuFor = null }
                        }
                    }
                }
            }
        }
    }
}

/** True inside a muted row (past or done), so cells can draw softer text. */
val LocalRowMuted = androidx.compose.runtime.staticCompositionLocalOf { false }

/** True inside a selected row, which is filled with the selected colour. */
val LocalRowSelected = androidx.compose.runtime.compositionLocalOf { false }

/** [color] made legible (4.5:1) on this row's fill: the selected colour, else [background], what the table lies on. */
@Composable
fun rowLegible(color: Color, background: Color): Color {
    val c = LocalSkin.current.colors
    val fill = if (LocalRowSelected.current) c.selected.compositeOver(background) else background
    return legibleText(color, fill, c)
}

/** A cell's text in the table's style. */
@Composable
fun Cell(text: String, color: Color? = null, bold: Boolean = false) {
    val c = LocalSkin.current.colors
    Label(text, TextRole.Detail, color ?: if (LocalRowMuted.current) c.faint else c.text, bold = bold, maxLines = 1)
}

/** A right-click menu at [at], tagged "[tag]-menu"; each entry "[tag]-menu-<label>". */
@Composable
fun PopupMenu(items: List<MenuItem>, at: IntOffset, tag: String, onDismiss: () -> Unit) {
    if (items.isEmpty()) {
        LaunchedEffect(Unit) { onDismiss() }
        return
    }
    val skin = LocalSkin.current
    val c = skin.colors
    Popup(offset = at, onDismissRequest = onDismiss, properties = PopupProperties(focusable = true)) {
        Column((if (skin.fluent) Modifier.width(IntrinsicSize.Max) else Modifier).then(menuPanel()).trackInputMode(LocalInputMode.current).testTag("$tag-menu")) {
            for (item in items) ContextLine(item.label, item.enabled, "$tag-menu-${item.label}") { onDismiss(); item.action() }
        }
    }
}
