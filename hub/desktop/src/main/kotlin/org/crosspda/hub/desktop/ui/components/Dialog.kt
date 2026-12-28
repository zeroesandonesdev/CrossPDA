package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEvent
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.isShiftPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.type
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.Layout
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinColors
import org.crosspda.hub.desktop.ui.skin.TextRole

// The item dialog's card (design D18, task 15.1): header, tabs, a message
// bar, a body that alone scrolls, and a footer. Both styles share the
// structure and the sizes; only spacing, corners and fills differ.

/** The card's width, in dp. */
const val DIALOG_WIDTH = 640f
/** The nested question's width ("Save your changes?"), in dp. */
const val QUESTION_WIDTH = 400f
/** Room kept on each side of the card in a narrow window, in dp. */
const val DIALOG_SIDE_MARGIN = 24f
/** The card is never narrower than this, unless the window itself is: then it is squeezed to the window. */
const val DIALOG_MIN_WIDTH = 360f
/** Below this much body the card gives up its top and bottom margins. */
const val DIALOG_MIN_BODY = 120f
/** The body's height limit when the card is given no height limit (a scrolling parent), in dp. */
const val UNBOUNDED_BODY = 600f

/** The most a filled body ([DialogCard]'s `fillHeight`) is high, in dp: the mock-up's Task dialog on a tall window. */
const val DIALOG_FILL_BODY = 600f
/** Footer buttons are at least this wide, in dp. */
const val DIALOG_BUTTON_MIN_WIDTH = 96f

/** The width of the dialog card around (null outside one): a [FieldRow] puts its label above the field under 520 dp. */
internal val LocalDialogWidth = androidx.compose.runtime.compositionLocalOf<Dp?> { null }

/** The space a dialog keeps above and below it: 48 dp in Native, 24 dp in Classic. */
@Composable
fun dialogVerticalMargin(): Dp = if (LocalSkin.current.fluent) 48.dp else 24.dp

/** Padding at the card's sides: 24 dp in Native, 16 dp in Classic. */
@Composable
private fun dialogPadding(): Dp = if (LocalSkin.current.fluent) 24.dp else 16.dp

/**
 * The card's width in a window [windowWidth] wide: [width], or the window
 * less [DIALOG_SIDE_MARGIN] on each side when that is narrower, but never
 * under [DIALOG_MIN_WIDTH].
 */
fun dialogWidth(width: Dp, windowWidth: Dp): Dp =
    minOf(width, windowWidth - (DIALOG_SIDE_MARGIN * 2).dp).coerceAtLeast(minOf(width, DIALOG_MIN_WIDTH.dp))

/**
 * How tall the body may be, in pixels: the window less [margin] above and
 * below, less the [fixed] parts (header, tabs, message, footer). When that
 * leaves less than [minBody], the card takes the whole window height.
 */
fun dialogBodyLimit(windowHeight: Int, margin: Int, fixed: Int, minBody: Int): Int {
    val withMargins = windowHeight - 2 * margin - fixed
    return if (withMargins >= minBody) withMargins else (windowHeight - fixed).coerceAtLeast(0)
}

/**
 * A dialog card tagged [tag], centred in the space it is given (the
 * window, under a `ModalScrim`). From the top: [typeLine] (small, as
 * "Task" or "New task") and [header] with the close mark at the end, the
 * [tabs] with a line under them, the [message] bars, the [body] (the only
 * part that scrolls, tagged "[tag]-body"), and the footer: [footerStart]
 * on the left, [footerEnd] on the right (Cancel and Save, at least
 * [DIALOG_BUTTON_MIN_WIDTH] wide). [width] dp wide where the window
 * allows; as tall as the content up to the window less
 * [dialogVerticalMargin] above and below.
 */
@Composable
fun DialogCard(
    tag: String,
    onClose: () -> Unit,
    header: @Composable ColumnScope.() -> Unit,
    footerEnd: @Composable RowScope.() -> Unit,
    closeEnabled: Boolean = true,
    width: Dp = DIALOG_WIDTH.dp,
    typeLine: String? = null,
    tabs: DialogTabs? = null,
    message: @Composable ColumnScope.() -> Unit = {},
    footerStart: @Composable RowScope.() -> Unit = {},
    /** The body takes all the height the window leaves, up to [DIALOG_FILL_BODY], whatever it holds (the card keeps its height across tabs). */
    fillHeight: Boolean = false,
    /** False: the body doesn't scroll, so a child can fill it (`weight`, a Note tab's box). */
    scrollBody: Boolean = true,
    /** Null for a card with no body (a short question: the header says it all). */
    body: (@Composable ColumnScope.() -> Unit)? = null,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val pad = dialogPadding()
    val margin = dialogVerticalMargin()
    BoxWithConstraints(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
        val cardWidth = dialogWidth(width, maxWidth)
        // Unbounded (in a scrolling parent): no window to fit, so the body gets UNBOUNDED_BODY.
        val windowHeight = if (constraints.hasBoundedHeight) constraints.maxHeight else -1
        val unboundedBodyPx = with(androidx.compose.ui.platform.LocalDensity.current) { UNBOUNDED_BODY.dp.roundToPx() }
        val marginPx = with(androidx.compose.ui.platform.LocalDensity.current) { margin.roundToPx() }
        val minBodyPx = with(androidx.compose.ui.platform.LocalDensity.current) { DIALOG_MIN_BODY.dp.roundToPx() }
        val fillCapPx = with(androidx.compose.ui.platform.LocalDensity.current) { DIALOG_FILL_BODY.dp.roundToPx() }
        androidx.compose.runtime.CompositionLocalProvider(LocalDialogWidth provides cardWidth) {
        Layout(
            contents = listOf(
                {
                    Box(Modifier.fillMaxWidth()) {
                        Column(
                            Modifier.fillMaxWidth().padding(start = pad, end = pad + 32.dp, top = if (skin.fluent) 20.dp else 14.dp, bottom = if (skin.fluent) 4.dp else 2.dp),
                        ) {
                            if (typeLine != null) Label(typeLine, TextRole.Caption, c.secondary, tag = "$tag-type")
                            header()
                        }
                        DialogCloseMark(closeEnabled, "$tag-close", onClose, Modifier.align(Alignment.TopEnd).padding(top = 12.dp, end = 12.dp))
                    }
                },
                {
                    if (tabs != null) {
                        Column(Modifier.fillMaxWidth()) {
                            Box(Modifier.padding(horizontal = if (skin.fluent) 16.dp else 8.dp)) { Tabs(tabs.items, tabs.selected, tabs.tag, oneStop = true, badges = tabs.badges, onSelect = tabs.onSelect) }
                            Box(Modifier.fillMaxWidth().height(1.dp).background(c.divider))
                        }
                    }
                },
                { Column(Modifier.fillMaxWidth()) { message() } },
                {
                    val inside = Modifier.fillMaxWidth().padding(horizontal = pad, vertical = if (skin.fluent) 16.dp else 12.dp)
                    if (body != null && scrollBody) ScrollPane(
                        Modifier.fillMaxWidth().background(c.background).testTag("$tag-body"),
                        contentModifier = inside,
                        verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
                    ) { body() }
                    if (body != null && !scrollBody) {
                        Column(Modifier.fillMaxSize().background(c.background).testTag("$tag-body").then(inside), verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) { body() }
                    }
                },
                {
                    Column(Modifier.fillMaxWidth()) {
                        Box(Modifier.fillMaxWidth().height(1.dp).background(c.divider))
                        DialogFooter(
                            Modifier.fillMaxWidth().background(c.header)
                                .padding(horizontal = pad, vertical = if (skin.fluent) 20.dp else 12.dp)
                                .testTag("$tag-footer"),
                            footerStart, footerEnd,
                        )
                    }
                },
            ),
            modifier = dialogSurface().width(cardWidth).testTag(tag),
        ) { (headerM, tabsM, messageM, bodyM, footerM), outer ->
            val w = outer.maxWidth
            val loose = Constraints(minWidth = w, maxWidth = w)
            val head = headerM.map { it.measure(loose) }
            val tab = tabsM.map { it.measure(loose) }
            val msg = messageM.map { it.measure(loose) }
            val foot = footerM.map { it.measure(loose) }
            val fixed = (head + tab + msg + foot).sumOf { it.height }
            val limit = if (windowHeight < 0) unboundedBodyPx else dialogBodyLimit(windowHeight, marginPx, fixed, minBodyPx)
            // A filled body: one height, the window's room up to DIALOG_FILL_BODY (the mock-up's card on a tall window).
            val fill = minOf(limit, fillCapPx)
            val bodyP = bodyM.map {
                it.measure(if (fillHeight) Constraints(minWidth = w, maxWidth = w, minHeight = fill, maxHeight = fill) else Constraints(minWidth = w, maxWidth = w, minHeight = 0, maxHeight = limit))
            }
            val total = fixed + bodyP.sumOf { it.height }
            layout(w, total) {
                var y = 0
                for (p in head + tab + msg + bodyP + foot) {
                    p.placeRelative(0, y)
                    y += p.height
                }
            }
        }
        }
    }
}

/**
 * A dialog's footer: [start] on the left and [end] on the right. [end] is
 * measured first and always gets its full width; when both don't fit on
 * one line, [start] (wrapping its own buttons) goes on a line above [end].
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun DialogFooter(modifier: Modifier, start: @Composable RowScope.() -> Unit, end: @Composable RowScope.() -> Unit) {
    val skin = LocalSkin.current
    val gap = skin.metrics.mDp
    Layout(
        contents = listOf(
            {
                FlowRow(
                    horizontalArrangement = Arrangement.spacedBy(gap),
                    verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
                    itemVerticalAlignment = Alignment.CenterVertically,
                ) { start() }
            },
            { Row(horizontalArrangement = Arrangement.spacedBy(gap), verticalAlignment = Alignment.CenterVertically, content = end) },
        ),
        modifier = modifier,
    ) { (startM, endM), constraints ->
        val w = constraints.maxWidth
        val gapPx = gap.roundToPx()
        val endP = endM.map { it.measure(Constraints(maxWidth = w)) }
        val endW = endP.maxOfOrNull { it.width } ?: 0
        val endH = endP.maxOfOrNull { it.height } ?: 0
        val oneLine = startM.map { it.maxIntrinsicWidth(Int.MAX_VALUE) }.maxOrNull().let { it == null || it == 0 || it + gapPx + endW <= w }
        val startP = startM.map { it.measure(Constraints(maxWidth = if (oneLine) (w - endW - gapPx).coerceAtLeast(0) else w)) }
        val startW = startP.maxOfOrNull { it.width } ?: 0
        val startH = startP.maxOfOrNull { it.height } ?: 0
        val height = if (oneLine) maxOf(startH, endH) else startH + (if (startW > 0) skin.metrics.sDp.roundToPx() else 0) + endH
        layout(w, height) {
            if (oneLine) {
                startP.forEach { it.placeRelative(0, (height - it.height) / 2) }
                endP.forEach { it.placeRelative(w - it.width, (height - it.height) / 2) }
            } else {
                startP.forEach { it.placeRelative(0, 0) }
                endP.forEach { it.placeRelative(w - it.width, height - it.height) }
            }
        }
    }
}

/** A dialog's tabs: [items] tagged "[tag]-<n>", [selected] shown; Ctrl+Tab and Ctrl+Shift+Tab move through them. */
data class DialogTabs(
    val items: List<String>, val selected: Int, val tag: String,
    /** A badge after each label (null: none; "": a dot; else a count). */
    val badges: List<String?> = emptyList(),
    val onSelect: (Int) -> Unit,
)

/** What [dialogKey] remembers between key events: Ctrl+Enter held down (its repeats don't save again). */
class DialogKeyState {
    var saveHeld = false
}

/**
 * The keys every dialog handles wherever its focus is (seen before the
 * focused control): Ctrl+Enter calls [onSave] once per press (also in a
 * multi-line box, which gets no new line), Ctrl+Tab and Ctrl+Shift+Tab move
 * through [tabs] (wrapping). True when [e] was used. Escape is the caller's.
 */
fun dialogKey(e: KeyEvent, state: DialogKeyState, onSave: () -> Unit, tabs: DialogTabs? = null): Boolean {
    val enter = e.key == Key.Enter || e.key == Key.NumPadEnter
    val tab = e.key == Key.Tab
    // Enter let go, with or without Ctrl: the next Ctrl+Enter saves again.
    if (enter && e.type == KeyEventType.KeyUp) state.saveHeld = false
    if (!e.isCtrlPressed || e.isAltPressed || !(enter || tab)) return false
    // The key-up and typed events of a used chord go too, so nothing types or moves.
    if (e.type != KeyEventType.KeyDown) return true
    if (enter) {
        if (!state.saveHeld) {
            state.saveHeld = true
            onSave()
        }
    } else if (tabs != null && tabs.items.isNotEmpty()) {
        val n = tabs.items.size
        tabs.onSelect(((tabs.selected + if (e.isShiftPressed) -1 else 1) % n + n) % n)
    }
    return true
}

/** The close mark at a dialog's top right: 32 x 32 dp, the secondary colour. */
@Composable
private fun DialogCloseMark(enabled: Boolean, tag: String, onClose: () -> Unit, modifier: Modifier) {
    val c = LocalSkin.current.colors
    // Not a Tab stop: Esc does the same.
    Box(modifier.focusProperties { canFocus = false }.then(closeMark(enabled, onClose)).size(32.dp).testTag(tag), contentAlignment = Alignment.Center) {
        Label("\u2715", TextRole.Body, if (enabled) c.secondary else c.faint)
    }
}

/** What a [MessageBar] says: information or a question (the accent), or a problem (the today colour). */
enum class MessageKind { Info, Question, Problem }

/** The band behind a [MessageBar] of [kind]: the soft accent, or a light wash of the today colour. */
internal fun messageFill(kind: MessageKind, c: SkinColors): Color =
    if (kind == MessageKind.Problem) problemWash(c) else c.accentSoft

/** The today colour at 12 % over the background, opaque. */
internal fun problemWash(c: SkinColors): Color {
    val a = 0.12f
    val t = c.today
    val b = c.background
    return Color(t.red * a + b.red * (1 - a), t.green * a + b.green * (1 - a), t.blue * a + b.blue * (1 - a))
}

/**
 * A band across a dialog under its tabs: a 3 dp bar at the start (the
 * accent, or the today colour for a problem), [text] in the text colour,
 * and [actions] (buttons) after it, wrapping under it when the card is
 * narrow; [note], if given, is a small line under them ("[tag]-note"
 * unless [noteTag]). The text is tagged [tag], the band "[tag]-bar".
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun MessageBar(
    text: String, tag: String, kind: MessageKind = MessageKind.Info, note: String? = null, noteTag: String? = null,
    actions: @Composable RowScope.() -> Unit = {},
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val bar = if (kind == MessageKind.Problem) c.today else c.accent
    val pad = dialogPadding()
    Column(Modifier.fillMaxWidth().testTag("$tag-bar")) {
        Column(
            Modifier.fillMaxWidth().background(messageFill(kind, c))
                .drawBehind { drawRect(bar, Offset.Zero, Size(3.dp.toPx(), size.height)) }
                .padding(horizontal = pad, vertical = 10.dp),
            verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
        ) {
            FlowRow(
                Modifier.fillMaxWidth(),
                horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
                verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
                itemVerticalAlignment = Alignment.CenterVertically,
            ) {
                Label(text, TextRole.Detail, c.text, bold = kind != MessageKind.Info, tag = tag, modifier = Modifier.widthIn(max = 520.dp))
                Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp), verticalAlignment = Alignment.CenterVertically, content = actions)
            }
            // The text colour: the soft accent band is too light behind the secondary one.
            if (note != null) Label(note, TextRole.Small, c.text, tag = noteTag ?: "$tag-note")
        }
        Box(Modifier.fillMaxWidth().height(1.dp).background(c.divider))
    }
}

/**
 * A screen's notice (the last edit's note, a refused change): [text]
 * ("edit-notice") in an information [MessageBar] with OK ("notice-ok"),
 * which calls [onOk].
 */
@Composable
fun NoticeBar(text: String, onOk: () -> Unit) {
    MessageBar(text, "edit-notice", MessageKind.Info) { ActionLink("OK", "notice-ok", onOk) }
}
