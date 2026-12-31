package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.layout.RowScope
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.foundation.background
import androidx.compose.foundation.LocalIndication
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.text.style.TextDecoration
import androidx.compose.foundation.text.BasicText
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.unit.roundToIntRect
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.layout.boundsInWindow
import androidx.compose.ui.layout.Layout
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.relocation.bringIntoViewRequester
import androidx.compose.foundation.relocation.BringIntoViewRequester
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.PathEffect
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEvent
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.onPointerEvent
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.paneTitle
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.IntRect
import androidx.compose.ui.unit.IntSize
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Popup
import androidx.compose.ui.window.PopupPositionProvider
import androidx.compose.ui.window.PopupProperties
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import java.time.LocalDate
import java.time.YearMonth
import androidx.compose.runtime.compositionLocalOf
import androidx.compose.runtime.CompositionLocalProvider

// The item dialogs' form parts (design D18, task 15.3): labelled groups and
// rows, chips, a dropdown, and date and time fields. Panels call these and
// never read the style; each draws Classic or Native itself.

/** The width of a [FieldRow]'s label column, in dp. */
const val FIELD_LABEL_WIDTH = 112f
/** Under this card width a [FieldRow]'s label goes above its field, in dp. */
const val FIELD_STACK_WIDTH = 520f
/** A [DateField]'s text box width, in dp. */
const val DATE_FIELD_WIDTH = 132f
/** A [TimeField]'s text box width, in dp. */
const val TIME_FIELD_WIDTH = 72f
/** A [DateField]'s popup month width, in dp. */
const val DATE_POPUP_WIDTH = 260f
/** The tallest a dropdown's list gets before it scrolls, in dp. */
const val DROPDOWN_MAX_HEIGHT = 320f

/**
 * A group of [FieldRow]s headed [title], tagged [tag]: in Native a card
 * (the sidebar fill, a divider line, 8 dp corners, 12 dp inside), as Windows
 * Settings groups settings; in Classic a bold heading over a divider line.
 * [actions] go at the right of the title (the Sync page's section buttons).
 */
@Composable
fun FieldGroup(
    title: String, tag: String? = null, actions: (@Composable RowScope.() -> Unit)? = null,
    content: @Composable ColumnScope.() -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.mDp)
    val tagged = if (tag != null) Modifier.testTag(tag) else Modifier
    val heading = @Composable {
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
            Label(title, TextRole.Detail, c.text, bold = true, tag = tag?.let { "$it-title" }, modifier = Modifier.weight(1f))
            actions?.invoke(this)
        }
    }
    if (skin.fluent) {
        val shape = RoundedCornerShape(skin.metrics.cornerLargeDp)
        Column(
            Modifier.fillMaxWidth().clip(shape).background(c.sidebar).border(1.dp, c.divider, shape).padding(12.dp).then(tagged),
            verticalArrangement = gap,
        ) {
            heading()
            content()
        }
    } else {
        Column(Modifier.fillMaxWidth().then(tagged), verticalArrangement = gap) {
            Column {
                heading()
                Box(Modifier.padding(top = skin.metrics.xsDp).fillMaxWidth().height(1.dp).background(c.divider))
            }
            content()
        }
    }
}

/** What a [FieldGroup]'s content lies on: the card's fill in Native, the background in Classic. */
@Composable
fun fieldGroupFill(): Color {
    val skin = LocalSkin.current
    val c = skin.colors
    return if (skin.fluent) c.sidebar.compositeOver(c.background) else c.background
}

/**
 * One labelled field, tagged [tag]: [label] in a 112 dp column on the left
 * (secondary colour, level with the field's text) and [content] on the
 * right; in a dialog card under 520 dp wide, or a row under 472 dp outside
 * one, the label goes above.
 */
@Composable
fun FieldRow(label: String, tag: String? = null, content: @Composable ColumnScope.() -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val card = LocalDialogWidth.current
    val tagged = if (tag != null) Modifier.testTag(tag) else Modifier
    val labelTag = tag?.let { "$it-label" }
    val fieldGap = Arrangement.spacedBy(skin.metrics.xsDp)
    BoxWithConstraints(Modifier.fillMaxWidth().then(tagged)) {
        val stacked = if (card != null) card < FIELD_STACK_WIDTH.dp else maxWidth < (FIELD_STACK_WIDTH - 48f).dp
        if (stacked) {
            Column(verticalArrangement = fieldGap) {
                Label(label, TextRole.Detail, c.secondary, tag = labelTag)
                CompositionLocalProvider(LocalFieldName provides label) { content() }
            }
        } else {
            Row(horizontalArrangement = Arrangement.spacedBy(12.dp)) {
                // Level with the text of a field beside it (32 dp Native, 28 dp Classic).
                Label(label, TextRole.Detail, c.secondary, tag = labelTag, modifier = Modifier.width(FIELD_LABEL_WIDTH.dp).padding(top = if (skin.fluent) 6.dp else 4.dp))
                Column(Modifier.weight(1f), verticalArrangement = fieldGap) { CompositionLocalProvider(LocalFieldName provides label) { content() } }
            }
        }
    }
}

/** The label of the [FieldRow] a text box is in: its name to screen readers when it has none of its own. */
val LocalFieldName = compositionLocalOf<String?> { null }

/** What a [Chip] does. */
enum class ChipKind {
    /** On or off (weekdays, reminders): filled with the accent when on. */
    Toggle,
    /** A quick action (Today, Tomorrow). */
    Action,
    /** A value with a remove mark (a tag, a link). */
    Input,
    /** Adds a value ("+ Tag"): a dashed outline. */
    Add,
}

/**
 * A small chip tagged [tag]: 28 dp high with 4 dp corners in Native, 24 dp
 * and square in Classic. A [ChipKind.Toggle] chip is [selected] or not (a
 * checkbox to screen readers); an [ChipKind.Input] chip shows a remove mark
 * ("[tag]-remove") when [onRemove] is given, and its body is clickable only
 * with [onClick]. [width] fixes the width (weekday chips).
 */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
fun Chip(
    label: String,
    tag: String,
    kind: ChipKind = ChipKind.Action,
    selected: Boolean = false,
    enabled: Boolean = true,
    icon: IconId? = null,
    bold: Boolean = false,
    width: Dp = Dp.Unspecified,
    onRemove: (() -> Unit)? = null,
    /** The remove mark's tag, if not "[tag]-remove". */
    removeTag: String? = null,
    /** A toggle chip that is on shows a tick before its label, so colour is not the only sign. */
    tick: Boolean = false,
    /** Whether the remove mark works, when the chip itself does ([enabled]): a link opens while it can't be removed. */
    removeEnabled: Boolean = enabled,
    onClick: (() -> Unit)? = null,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val fluent = skin.fluent
    val on = kind == ChipKind.Toggle && selected
    val shape = if (fluent) RoundedCornerShape(skin.metrics.cornerSmallDp) else RectangleShape
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    val pressed by source.collectIsPressedAsState()
    val clickable = onClick != null && enabled
    val accent = accentFillFor(c)
    val fill = when {
        on && enabled -> accent
        on -> c.divider
        else -> c.background
    }
    val tint = when {
        clickable && fluent && pressed -> c.text.copy(alpha = PRESSED_TINT)
        clickable && fluent && hovered -> c.text.copy(alpha = HOVER_TINT)
        else -> Color.Transparent
    }
    val text = when {
        !enabled -> c.faint
        on -> c.onAccent
        kind == ChipKind.Add -> c.secondary
        else -> c.text
    }
    val outline = when {
        kind == ChipKind.Add -> Modifier.drawBehind {
            val w = 1.dp.toPx()
            val r = if (fluent) skin.metrics.cornerSmallDp.toPx() else 0f
            drawRoundRect(
                c.divider, Offset(w / 2, w / 2), androidx.compose.ui.geometry.Size(size.width - w, size.height - w), CornerRadius(r, r),
                style = Stroke(w, pathEffect = PathEffect.dashPathEffect(floatArrayOf(4.dp.toPx(), 3.dp.toPx()))),
            )
        }
        else -> Modifier.border(1.dp, if (on && enabled) accent else c.divider, shape)
    }
    val action = when {
        onClick == null -> Modifier
        kind == ChipKind.Toggle -> Modifier.toggleable(selected, source, indication = null, enabled = enabled, role = Role.Checkbox) { onClick() }
            .semantics { this.selected = selected }
        else -> Modifier.clickable(source, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
    }
    Row(
        Modifier.focusOutline(shape).height(if (fluent) 28.dp else 24.dp).then(if (width != Dp.Unspecified) Modifier.width(width) else Modifier)
            .clip(shape).background(fill).background(tint).then(outline).then(action)
            .padding(start = if (width != Dp.Unspecified) 0.dp else 10.dp, end = if (onRemove != null) 4.dp else if (width != Dp.Unspecified) 0.dp else 10.dp)
            .testTag(tag),
        horizontalArrangement = if (width != Dp.Unspecified) Arrangement.Center else Arrangement.spacedBy(5.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (kind == ChipKind.Add) Label("+", TextRole.Detail, text)
        if (icon != null) SkinIcon(icon, if (on) c.onAccent else c.secondary, sizeDp = 14f)
        if (tick && on) Label("\u2713", TextRole.Detail, text)
        Label(label, TextRole.Detail, text, bold = bold, maxLines = 1)
        if (onRemove != null) {
            Box(
                Modifier.focusOutline(shape).size(20.dp).clip(shape).clickable(enabled = removeEnabled, role = Role.Button, onClick = onRemove)
                    .semantics { contentDescription = "Remove $label" }.testTag(removeTag ?: "$tag-remove"),
                contentAlignment = Alignment.Center,
            ) {
                Label("\u2715", TextRole.Caption, if (removeEnabled) c.secondary else c.faint)
            }
        }
    }
}

/**
 * One line of a checklist (a task's subtasks), its title tagged [tag]: a
 * tick box ("[tag]-tick") when [onCheck] is given, else a gap as wide; the
 * title in the link colour when [onOpen] opens it, in the secondary colour
 * and struck through when [checked]; a remove mark ("[tag]-remove") when
 * [onRemove] is given. With [shownTick] and no [onCheck] the tick box only
 * shows the state (a details pane's read-only checklist).
 */
@Composable
fun ChecklistRow(
    title: String, tag: String, checked: Boolean, onCheck: ((Boolean) -> Unit)?, onOpen: (() -> Unit)?, onRemove: (() -> Unit)? = null,
    shownTick: Boolean = false,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(
        Modifier.fillMaxWidth().heightIn(min = 28.dp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
    ) {
        if (onCheck != null || shownTick) CheckBox(checked, "$tag-tick", name = title, onChange = onCheck) else Spacer(Modifier.width(checkBoxSize()))
        val color = when {
            checked -> c.secondary
            onOpen != null -> c.link
            else -> c.text
        }
        val style = skin.style(TextRole.Detail, color).let { if (checked) it.copy(textDecoration = TextDecoration.LineThrough) else it }
        BasicText(
            title, Modifier.weight(1f).then(if (onOpen != null) Modifier.focusOutline().clickable(role = Role.Button, onClick = onOpen) else Modifier).testTag(tag),
            style = style, maxLines = 1, overflow = TextOverflow.Ellipsis,
        )
        if (onRemove != null) RemoveMark(title, "$tag-remove", onClick = onRemove)
    }
}

/** A [CheckBox]'s width in this skin: what a [ChecklistRow] with no tick box leaves for it, and what lines a row up with the titles. */
@Composable
fun checkBoxSize(): Dp {
    val skin = LocalSkin.current
    return skin.metrics.iconSizeDp * (if (skin.fluent) 1.25f else 0.8f)
}

/**
 * A 26 dp remove mark ("\u2715") tagged [tag], read as "Remove [what]":
 * rounded with a hover tint in Native, square in Classic (a linked item's row).
 */
@Composable
fun RemoveMark(what: String, tag: String, enabled: Boolean = true, onClick: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val shape = if (skin.fluent) RoundedCornerShape(skin.metrics.cornerSmallDp) else RectangleShape
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    Box(
        Modifier.focusOutline(shape).size(26.dp).clip(shape).background(if (hovered && enabled && skin.fluent) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
            .clickable(source, indication = if (skin.fluent) null else LocalIndication.current, enabled = enabled, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = "Remove $what" }.testTag(tag),
        contentAlignment = Alignment.Center,
    ) {
        Label("\u2715", TextRole.Detail, if (enabled) c.secondary else c.faint)
    }
}

/**
 * A phone or email row's Primary radio, tagged [tag]: the mark, and
 * "Primary" beside it when [on]; a click on one that is off makes its row
 * primary ([onClick]). One width either way, so the rows' marks line up.
 */
@Composable
fun PrimaryMark(on: Boolean, tag: String, enabled: Boolean = true, onClick: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    Row(
        Modifier.widthIn(min = PRIMARY_MARK_WIDTH.dp).focusOutline()
            .clickable(source, indication = if (skin.fluent) null else LocalIndication.current, enabled = enabled && !on, onClick = onClick)
            .semantics(mergeDescendants = true) { role = Role.RadioButton; selected = on; if (!on) contentDescription = "Primary" }
            .testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        if (skin.fluent) {
            FluentRadioMark(on, source)
        } else {
            Box(Modifier.size(skin.metrics.lDp).border(1.dp, if (on) c.accent else c.secondary, CircleShape), contentAlignment = Alignment.Center) {
                if (on) Box(Modifier.size(skin.metrics.sDp * 1.5f).background(c.accent, CircleShape))
            }
        }
        if (on) Label("Primary", TextRole.Small, c.secondary)
    }
}

/** A [PrimaryMark]'s width: the mark and "Primary". */
private const val PRIMARY_MARK_WIDTH = 84f

/**
 * Where a popup under [anchor] goes in a [window]-sized window: below it
 * with a [gap], or above it when it doesn't fit below, or as low as it fits
 * when it fits neither way; never past the window's sides.
 */
fun dropDownOffset(anchor: IntRect, window: IntSize, popup: IntSize, gap: Int): IntOffset {
    val x = anchor.left.coerceAtMost(window.width - popup.width).coerceAtLeast(0)
    val below = anchor.bottom + gap
    val above = anchor.top - gap - popup.height
    val y = when {
        below + popup.height <= window.height -> below
        above >= 0 -> above
        else -> (window.height - popup.height).coerceAtLeast(0)
    }
    return IntOffset(x, y)
}

/** A popup layer over the whole window: [FieldPopup] places its panel itself. */
private object WholeWindow : PopupPositionProvider {
    override fun calculatePosition(anchorBounds: IntRect, windowSize: IntSize, layoutDirection: LayoutDirection, popupContentSize: IntSize): IntOffset =
        IntOffset.Zero
}

/**
 * A popup panel under the box it is called in (or above it near the
 * window's bottom, by [dropDownOffset]). It takes the focus, so the
 * dialog's keys don't reach it: Escape closes it ([onClose]) and only it;
 * [onKey] sees the other keys first. It lies on a clear layer over the whole
 * window: a press or a wheel turn outside the panel closes it and goes no
 * further, so it never also presses what is under it (as the menus, 14.5).
 * [name], if given, is what a screen reader says on reaching the panel.
 */
@Composable
internal fun BoxScope.FieldPopup(
    tag: String, onClose: () -> Unit, onKey: (KeyEvent) -> Boolean = { false }, name: String? = null, content: @Composable ColumnScope.() -> Unit,
) {
    val gap = with(LocalDensity.current) { 4.dp.roundToPx() }
    // The box's place in the window, measured where the popup is called.
    var anchor by remember { mutableStateOf(IntRect.Zero) }
    Box(Modifier.matchParentSize().onGloballyPositioned { anchor = it.boundsInWindow().roundToIntRect() })
    val mode = LocalInputMode.current
    Popup(popupPositionProvider = WholeWindow, onDismissRequest = onClose, properties = PopupProperties(focusable = true, dismissOnClickOutside = false)) {
        val focus = remember { FocusRequester() }
        LaunchedEffect(Unit) { focus.requestFocus() }
        Layout(
            content = {
                Box(
                    Modifier.pointerInput(Unit) {
                        awaitPointerEventScope {
                            while (true) {
                                val e = awaitPointerEvent()
                                if (e.type == PointerEventType.Press || e.type == PointerEventType.Scroll) {
                                    e.changes.forEach { it.consume() }
                                    onClose()
                                }
                            }
                        }
                    }.testTag("$tag-outside"),
                )
                Column(
                    menuPanel().focusRequester(focus)
                        .onPreviewKeyEvent { e ->
                            when {
                                e.key == Key.Escape -> { if (e.type == KeyEventType.KeyDown) onClose(); true }
                                else -> onKey(e)
                            }
                        }
                        .focusable().then(if (name != null) Modifier.semantics { paneTitle = name } else Modifier).testTag(tag),
                ) {
                    // A popup's boxes are named by themselves, not by the field row it opened from.
                    val scope = this
                    CompositionLocalProvider(LocalFieldName provides null) { scope.content() }
                }
            },
            // The popup gets its own events: keys and presses here (outside the panel too) count for the window.
            modifier = Modifier.trackInputMode(mode),
        ) { (outside, panel), c ->
            val w = if (c.hasBoundedWidth) c.maxWidth else 0
            val h = if (c.hasBoundedHeight) c.maxHeight else 0
            val layer = outside.measure(Constraints.fixed(w, h))
            val p = panel.measure(Constraints(maxWidth = w, maxHeight = h))
            val at = dropDownOffset(anchor, IntSize(w, h), IntSize(p.width, p.height), gap)
            layout(w, h) {
                layer.place(0, 0)
                p.place(at)
            }
        }
    }
}

/**
 * Gives the focus back to [focus] once a popup that was open closes.
 * [open] is the popup's state.
 */
@Composable
private fun RefocusAfter(open: Boolean, focus: FocusRequester) {
    var wasOpen by remember { mutableStateOf(false) }
    LaunchedEffect(open) {
        if (!open && wasOpen) runCatching { focus.requestFocus() }
        wasOpen = open
    }
}

/**
 * A dropdown tagged [tag]: a button showing [items]' [selected] entry (or
 * [shown]) and a chevron. A click, Enter, Space or Alt+Down opens the list
 * ("[tag]-list", rows "[tag]-item-<n>") in the menu look under it, or above
 * it near the window's bottom; Up, Down, Home, End and Enter work in it, the
 * chosen row is marked, and Escape closes it alone. [indents] (in steps)
 * indent rows (notebooks by depth). [itemTags] replace the rows' tags.
 * Picking the chosen row again only closes the list: [onSelect] hears changes.
 */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
fun DropDown(
    items: List<String>,
    selected: Int,
    tag: String,
    onSelect: (Int) -> Unit,
    enabled: Boolean = true,
    icon: IconId? = null,
    shown: String? = null,
    indents: List<Int> = emptyList(),
    minWidth: Dp = 180.dp,
    itemTags: List<String>? = null,
    /** A fixed width in place of [minWidth] (a contact row's label), the text cut at its end. */
    width: Dp = Dp.Unspecified,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    var open by remember { mutableStateOf(false) }
    var buttonWidth by remember { mutableStateOf(0) }
    val buttonFocus = remember { FocusRequester() }
    RefocusAfter(open, buttonFocus)
    fun show() {
        if (!enabled || items.isEmpty()) return
        open = true
    }
    fun close() {
        open = false
    }
    fun pick(i: Int) {
        close()
        if (i != selected) onSelect(i)
    }
    val keys = Modifier.onPreviewKeyEvent { e ->
        val opens = (e.key == Key.DirectionDown && e.isAltPressed) || e.key == Key.Enter || e.key == Key.NumPadEnter || e.key == Key.Spacebar
        if (!opens) return@onPreviewKeyEvent false
        if (e.type == KeyEventType.KeyDown) show()
        true
    }
    val surface = if (skin.fluent) {
        fluentButton(ButtonKind.Standard, enabled, { show() }, role = Role.DropdownList)
            .then(if (open) Modifier.border(1.dp, c.accent, RoundedCornerShape(skin.metrics.cornerSmallDp)) else Modifier)
    } else {
        // Enabled, the border is the secondary colour as a plain button's, at 3:1 on its surroundings.
        Modifier.heightIn(min = 28.dp).border(1.dp, when { open -> c.accent; enabled -> c.secondary; else -> c.divider }).background(c.background)
            .clickable(enabled = enabled, role = Role.DropdownList) { show() }
    }
    val text = if (enabled) c.text else c.faint
    Box {
        Row(
            Modifier.focusOutline()
                // Fixed, or as wide as its text and chevron (at least [minWidth], at most the room): it never stretches to fill a row.
                .then(if (width != Dp.Unspecified) Modifier.width(width) else Modifier.widthIn(min = minWidth).width(IntrinsicSize.Max)).onSizeChanged { buttonWidth = it.width }
                .focusRequester(buttonFocus).then(keys).then(surface)
                .padding(horizontal = 10.dp).testTag(tag),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
        ) {
            if (icon != null) SkinIcon(icon, if (enabled) c.secondary else c.faint, sizeDp = 16f)
            // The text takes the room before the chevron (one weight only: the row's intrinsic width is then the text's).
            Label(shown ?: items.getOrElse(selected) { "" }, TextRole.Detail, text, maxLines = 1, modifier = Modifier.weight(1f))
            Chevron(if (enabled) c.secondary else c.faint)
        }
        if (open) {
            val minList = with(LocalDensity.current) { buttonWidth.toDp() }
            ListPopup("$tag-list", items, selected, { i -> itemTags?.getOrNull(i) ?: "$tag-item-$i" }, indents, minList, ::pick, ::close)
        }
    }
}

/**
 * The list a [DropDown] or [MenuButton] opens ([tag]): [items], rows tagged
 * [itemTag], the [chosen] one (-1: none, a menu) marked with an accent bar
 * and bold text; Up, Down, Home, End move the highlight (scrolled into
 * view), Enter or Space picks it ([onPick]), Tab and Escape close it.
 */
@OptIn(ExperimentalComposeUiApi::class)
@Composable
private fun BoxScope.ListPopup(
    tag: String, items: List<String>, chosen: Int, itemTag: (Int) -> String, indents: List<Int>, minList: Dp,
    onPick: (Int) -> Unit, onClose: () -> Unit, rowEnabled: (Int) -> Boolean = { true },
) {
    val skin = LocalSkin.current
    val c = skin.colors
    var highlight by remember { mutableStateOf(chosen.coerceIn(0, (items.size - 1).coerceAtLeast(0))) }
    FieldPopup(tag, onClose, onKey = { e ->
        if (e.type != KeyEventType.KeyDown) {
            e.key == Key.Enter || e.key == Key.NumPadEnter || e.key == Key.Spacebar
        } else {
            when (e.key) {
                Key.DirectionDown -> { highlight = (highlight + 1).coerceAtMost(items.size - 1); true }
                Key.DirectionUp -> { highlight = (highlight - 1).coerceAtLeast(0); true }
                Key.MoveHome -> { highlight = 0; true }
                Key.MoveEnd -> { highlight = items.size - 1; true }
                Key.Enter, Key.NumPadEnter, Key.Spacebar -> { if (rowEnabled(highlight)) onPick(highlight); true }
                Key.Tab -> { onClose(); true }
                else -> false
            }
        }
    }) {
        // The keyboard's row is scrolled into view in a long list.
        val reveal = remember(items.size) { List(items.size) { BringIntoViewRequester() } }
        LaunchedEffect(highlight) { reveal.getOrNull(highlight)?.bringIntoView() }
        Column(
            Modifier.widthIn(min = minList).width(IntrinsicSize.Max).heightIn(max = DROPDOWN_MAX_HEIGHT.dp)
                .verticalScroll(rememberScrollState()).selectableGroup(),
        ) {
            for ((i, item) in items.withIndex()) {
                val isChosen = i == chosen
                Row(
                    menuItem(enabled = rowEnabled(i), highlighted = i == highlight, keyboard = true) { onPick(i) }
                        .bringIntoViewRequester(reveal[i])
                        .onPointerEvent(PointerEventType.Enter) { highlight = i }
                        // One choice of several: a radio button to screen readers (Compose has no list-option role); a menu's rows are buttons.
                        .semantics { if (chosen >= 0) { role = Role.RadioButton; this.selected = isChosen } else role = Role.Button }
                        .testTag(itemTag(i)),
                    verticalAlignment = Alignment.CenterVertically,
                ) {
                    // The chosen row: a short accent bar at its start, as WinUI's lists.
                    Box(Modifier.width(3.dp).height(16.dp).background(if (isChosen) c.accent else Color.Transparent, RoundedCornerShape(50)))
                    Spacer(Modifier.width(skin.metrics.mDp + (indents.getOrElse(i) { 0 } * 12).dp))
                    Label(item, TextRole.Detail, if (rowEnabled(i)) c.text else c.faint, bold = isChosen, maxLines = 1)
                }
            }
        }
    }
}

/**
 * A button tagged [tag] showing [label] and a chevron that opens a menu of
 * [items] (rows tagged [itemTags]) in the [DropDown] look; a row picked calls
 * [onPick]. Keys as the dropdown's. A row [itemEnabled] says no to is
 * greyed and can't be picked.
 */
@Composable
fun MenuButton(
    label: String, tag: String, items: List<String>, itemTags: List<String>, enabled: Boolean = true,
    itemEnabled: (Int) -> Boolean = { true }, onPick: (Int) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    var open by remember { mutableStateOf(false) }
    var buttonWidth by remember { mutableStateOf(0) }
    val buttonFocus = remember { FocusRequester() }
    RefocusAfter(open, buttonFocus)
    fun show() {
        if (enabled && items.isNotEmpty()) open = true
    }
    val keys = Modifier.onPreviewKeyEvent { e ->
        val opens = (e.key == Key.DirectionDown && e.isAltPressed) || e.key == Key.Enter || e.key == Key.NumPadEnter || e.key == Key.Spacebar
        if (!opens) return@onPreviewKeyEvent false
        if (e.type == KeyEventType.KeyDown) show()
        true
    }
    val surface = if (skin.fluent) {
        fluentButton(ButtonKind.Standard, enabled, { show() }, role = Role.Button)
    } else {
        // Enabled, the border is the secondary colour as a plain button's, at 3:1 on its surroundings.
        Modifier.heightIn(min = 28.dp).border(1.dp, when { open -> c.accent; enabled -> c.secondary; else -> c.divider }).background(c.background)
            .clickable(enabled = enabled, role = Role.Button) { show() }
    }
    Box {
        Row(
            Modifier.focusOutline().onSizeChanged { buttonWidth = it.width }.focusRequester(buttonFocus).then(keys).then(surface)
                .padding(horizontal = 10.dp).testTag(tag),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
        ) {
            Label(label, TextRole.Detail, if (enabled) c.text else c.faint, maxLines = 1)
            Chevron(if (enabled) c.secondary else c.faint)
        }
        if (open) {
            val minList = with(LocalDensity.current) { buttonWidth.toDp() }
            ListPopup("$tag-list", items, -1, { i -> itemTags.getOrElse(i) { "$tag-item-$i" } }, emptyList(), minList, { i -> open = false; onPick(i) }, { open = false }, itemEnabled)
        }
    }
}

/** A small downward chevron, drawn as two 1 dp lines. */
@Composable
private fun Chevron(color: Color) {
    Box(
        Modifier.size(12.dp).drawBehind {
            val w = 1.dp.toPx()
            val cx = size.width / 2
            val cy = size.height / 2
            val h = size.width * 0.3f
            drawLine(color, Offset(cx - h, cy - h / 2), Offset(cx, cy + h / 2), w, StrokeCap.Round)
            drawLine(color, Offset(cx, cy + h / 2), Offset(cx + h, cy - h / 2), w, StrokeCap.Round)
        },
    )
}

private val WEEKDAYS = listOf("Monday", "Tuesday", "Wednesday", "Thursday", "Friday", "Saturday", "Sunday")
private val MONTHS = listOf("January", "February", "March", "April", "May", "June", "July", "August", "September", "October", "November", "December")

/**
 * YYYY-MM-DD (or YYYY-M-D) as YYYYMMDD, or null if it isn't a real date:
 * the app's one date reader (`parseDate` in AppModel.kt is this).
 */
fun parseDateText(text: String): Int? {
    val parts = text.trim().split('-')
    if (parts.size != 3 || parts[0].length != 4) return null
    val (y, m, d) = parts.map { it.toIntOrNull() ?: return null }
    val date = y * 10000 + m * 100 + d
    return date.takeIf { org.crosspda.hub.store.isValidDate(it) }
}

/** "YYYY-MM-DD" as a date ([parseDateText]), or null when it isn't a real one. */
fun readDate(text: String): LocalDate? = parseDateText(text)?.let { LocalDate.of(it / 10000, it / 100 % 100, it % 100) }

/** [date] in words, as a [DateField] shows it: "Saturday 12 December". */
fun dateInWords(date: LocalDate): String = "${WEEKDAYS[date.dayOfWeek.value - 1]} ${date.dayOfMonth} ${MONTHS[date.monthValue - 1]}"

/**
 * A date box tagged [tag] (YYYY-MM-DD, 132 dp) with a calendar button at
 * its end ("[tag]-pick") that opens a small month in a popup
 * ("[tag]-popup", days "[tag]-month-<yyyy-mm-dd>"); a picked day fills the
 * box and closes it, and Escape closes it alone. Alt+Down in the box opens
 * it too. Under the box: [problem] in the today colour ("[tag]-problem"),
 * else the day in words when the text is a date ("[tag]-words"; for a
 * [yearless] MM-DD, "14 March, every year"). [today]
 * is the local date (the month the popup opens on with no date typed, and
 * the day marked in it).
 */
@Composable
fun DateField(
    value: String,
    onChange: (String) -> Unit,
    tag: String,
    today: LocalDate,
    problem: String? = null,
    enabled: Boolean = true,
    placeholder: String = "YYYY-MM-DD",
    focusRequester: FocusRequester? = null,
    /** The problem text's tag, if not "[tag]-problem". */
    problemTag: String? = null,
    /**
     * A date that may have no year (a contact's birthday): empty or MM-DD,
     * a picked day is written as MM-DD (the popup shows this year's); a
     * YYYY-MM-DD date stays one.
     */
    yearless: Boolean = false,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val date = readDate(value)
    val monthDay = if (yearless && date == null) readMonthDay(value, today.year) else null
    var open by remember { mutableStateOf(false) }
    var month by remember { mutableStateOf(YearMonth.from(date ?: monthDay ?: today)) }
    val buttonFocus = remember { FocusRequester() }
    RefocusAfter(open, buttonFocus)
    fun show() {
        if (!enabled) return
        month = YearMonth.from(readDate(value) ?: monthDay ?: today)
        open = true
    }
    Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
        Box(
            Modifier.width(DATE_FIELD_WIDTH.dp).onPreviewKeyEvent { e ->
                val opens = e.key == Key.DirectionDown && e.isAltPressed
                if (opens && e.type == KeyEventType.KeyDown) show()
                opens
            },
        ) {
            TextBox(
                value, onChange, tag, Modifier.width(DATE_FIELD_WIDTH.dp), placeholder, enabled = enabled,
                problem = problem != null, focusRequester = focusRequester,
            )
            CalendarButton(enabled, "$tag-pick", buttonFocus, Modifier.align(Alignment.CenterEnd).padding(end = 3.dp), ::show)
            if (open) {
                FieldPopup("$tag-popup", { open = false }) {
                    // The month fills its width: a fixed one keeps the popup small.
                    Box(Modifier.width(DATE_POPUP_WIDTH.dp)) {
                    SmallMonth(
                        month, today, date ?: monthDay, emptySet(), "$tag-month",
                        onPick = { picked ->
                            open = false
                            onChange(if (yearless && date == null) monthDayText(picked) else picked.toString())
                        },
                        onMonth = { month = month.plusMonths(it.toLong()) },
                    )
                    }
                }
            }
        }
        when {
            problem != null -> ProblemText(problem, problemTag ?: "$tag-problem")
            date != null -> Label(dateInWords(date), TextRole.Small, c.secondary, tag = "$tag-words")
            monthDay != null -> Label("${monthDay.dayOfMonth} ${MONTHS[monthDay.monthValue - 1]}, every year", TextRole.Small, c.secondary, tag = "$tag-words")
        }
    }
}

/**
 * A button tagged [tag] showing [label] that opens the [DateField] popup
 * ("[tag]-popup"): a date box ("[tag]-date", YYYY-MM-DD, focused) where
 * Enter on a real date goes there and anything else shows why
 * ("[tag]-problem"), and a small month ("[tag]-month", days
 * "[tag]-month-<yyyy-mm-dd>", the [shown] day picked) where a click goes to
 * that day. Going calls [onGo] and closes it; Escape closes it alone.
 */
@Composable
fun GoToDate(label: String, tag: String, today: LocalDate, shown: LocalDate, onGo: (LocalDate) -> Unit) {
    var open by remember { mutableStateOf(false) }
    var month by remember { mutableStateOf(YearMonth.from(shown)) }
    var typed by remember { mutableStateOf("") }
    var bad by remember { mutableStateOf(false) }
    val buttonFocus = remember { FocusRequester() }
    RefocusAfter(open, buttonFocus)
    fun go(date: LocalDate) {
        open = false
        onGo(date)
    }
    Box(Modifier.focusRequester(buttonFocus)) {
        ActionLink(label, tag, {
            month = YearMonth.from(shown)
            typed = ""
            bad = false
            open = true
        })
        if (open) {
            val boxFocus = remember { FocusRequester() }
            FieldPopup("$tag-popup", { open = false }) {
                LaunchedEffect(Unit) { runCatching { boxFocus.requestFocus() } }
                Column(Modifier.width(DATE_POPUP_WIDTH.dp), verticalArrangement = Arrangement.spacedBy(LocalSkin.current.metrics.sDp)) {
                    TextBox(
                        typed, { typed = it; bad = false }, "$tag-date", Modifier.fillMaxWidth(), "YYYY-MM-DD", problem = bad,
                        focusRequester = boxFocus, name = "Date",
                        onSubmit = { readDate(typed)?.let(::go) ?: run { bad = true } },
                    )
                    if (bad) ProblemText("Type a date as YYYY-MM-DD", "$tag-problem")
                    SmallMonth(month, today, shown, emptySet(), "$tag-month", onPick = ::go, onMonth = { month = month.plusMonths(it.toLong()) })
                }
            }
        }
    }
}

/** "MM-DD" as that day in [year] (29 February: the next leap year), or null when it isn't MM-DD. */
private fun readMonthDay(text: String, year: Int): LocalDate? {
    val parts = text.trim().split('-')
    if (parts.size != 2 || parts.any { it.length != 2 }) return null
    val (m, d) = parts.map { it.toIntOrNull() ?: return null }
    return (year until year + 8).firstNotNullOfOrNull { y -> runCatching { LocalDate.of(y, m, d) }.getOrNull() }
}

/** [date] without its year: "MM-DD". */
private fun monthDayText(date: LocalDate): String = String.format(java.util.Locale.ROOT, "%02d-%02d", date.monthValue, date.dayOfMonth)

/** The calendar button inside a [DateField]'s end: 28 x 26 dp, the calendar icon. */
@Composable
private fun CalendarButton(enabled: Boolean, tag: String, focus: FocusRequester, modifier: Modifier, onClick: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    val shape = if (skin.fluent) RoundedCornerShape(skin.metrics.cornerSmallDp) else RectangleShape
    Box(
        modifier.size(28.dp, 26.dp).clip(shape).background(if (hovered && enabled) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
            .focusRequester(focus)
            .clickable(source, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = "Pick a date" }.testTag(tag),
        contentAlignment = Alignment.Center,
    ) {
        SkinIcon(IconId.Calendar, if (enabled) c.secondary else c.faint, sizeDp = 16f)
    }
}

/**
 * A time box tagged [tag] (HH:MM, 72 dp, no picker), with [problem] under
 * it in the today colour ("[tag]-problem").
 */
@Composable
fun TimeField(
    value: String, onChange: (String) -> Unit, tag: String, problem: String? = null, enabled: Boolean = true, placeholder: String = "HH:MM",
    focusRequester: FocusRequester? = null, problemTag: String? = null,
    /** Its name to screen readers ("Start time"), as its row's label names the date beside it. */
    name: String? = null,
) {
    val skin = LocalSkin.current
    Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
        TextBox(value, onChange, tag, Modifier.width(TIME_FIELD_WIDTH.dp), placeholder, enabled = enabled, problem = problem != null, focusRequester = focusRequester, name = name)
        if (problem != null) ProblemText(problem, problemTag ?: "$tag-problem")
    }
}

/**
 * Why a field can't be saved, in small bold type under it, tagged [tag]:
 * the today colour, moved towards the text colour where it wouldn't read.
 */
@Composable
fun ProblemText(text: String, tag: String, modifier: Modifier = Modifier) {
    val c = LocalSkin.current.colors
    Label(text, TextRole.Small, legibleText(c.today, c.background, c), bold = true, tag = tag, modifier = modifier)
}
