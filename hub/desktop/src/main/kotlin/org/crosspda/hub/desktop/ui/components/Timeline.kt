package org.crosspda.hub.desktop.ui.components

import androidx.compose.ui.draw.drawBehind
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.isPrimaryPressed
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.draw.clip
import androidx.compose.ui.state.ToggleableState
import androidx.compose.ui.semantics.toggleableState
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.disabled
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.selection.toggleable
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.semantics.testTag
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription

// A row of a timeline (design D2): time, kind icon or checkbox, title and a
// short detail. One click selects, a double click opens, the box ticks.

/** Width of the time column. */
private const val TIME_WIDTH = 56f

/**
 * One timeline row, tagged [tag]. [checked] null means no checkbox (the kind
 * [icon] shows instead); [muted] draws a past day's row softer; [divider]
 * draws a thin line in the divider colour under it, as table rows have.
 */
@Composable
fun TimelineRow(
    time: String,
    title: String,
    detail: String,
    tag: String,
    icon: IconId? = null,
    checked: Boolean? = null,
    onCheck: (Boolean) -> Unit = {},
    muted: Boolean = false,
    selected: Boolean = false,
    locked: Boolean = false,
    onSelect: () -> Unit = {},
    onOpen: () -> Unit = {},
    divider: Boolean = false,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val text = if (muted || checked == true) c.faint else c.text
    val select by rememberUpdatedState(onSelect)
    val open by rememberUpdatedState(onOpen)
    val clicks = remember { DoubleClick() }
    Row(
        Modifier.fillMaxWidth().then(rowSurface(selected))
            .then(if (divider) Modifier.drawBehind { drawRect(c.divider, Offset(0f, size.height - 1.dp.toPx()), Size(size.width, 1.dp.toPx())) } else Modifier)
            .pointerInput(Unit) {
                awaitPointerEventScope {
                    while (true) {
                        val ev = awaitPointerEvent()
                        if (ev.type != PointerEventType.Press) continue
                        val double = clicks.press(ev)
                        if (!ev.changes.first().isConsumed && ev.buttons.isPrimaryPressed) select()
                        if (double) open()
                    }
                }
            }
            .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp + skin.metrics.xsDp).testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.width(TIME_WIDTH.dp), contentAlignment = Alignment.CenterEnd) {
            Label(time, TextRole.Small, c.faint, maxLines = 1)
        }
        Spacer(Modifier.width(skin.metrics.lDp))
        Box(Modifier.size(skin.metrics.iconSizeDp), contentAlignment = Alignment.Center) {
            if (checked != null) CheckBox(checked, "$tag-check", name = title, onChange = onCheck)
            else if (icon != null) SkinIcon(icon, if (muted) c.faint else c.accent)
        }
        Spacer(Modifier.width(skin.metrics.mDp))
        Label(title, TextRole.Detail, text, maxLines = 1, modifier = Modifier.weight(1f))
        if (locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
        if (detail.isNotEmpty()) {
            Spacer(Modifier.width(skin.metrics.mDp))
            Label(detail, TextRole.Small, c.faint, maxLines = 1)
        }
    }
}

/**
 * A square checkbox, tagged [tag], a checkbox to screen readers named
 * [name] (else by the row it is in) and a Tab stop with a focus outline.
 * [inLine]: drawn only, inside a line that is the checkbox ([CheckLine]),
 * so it is no stop and says nothing of its own; a click on it still
 * toggles. With no [onChange] it only shows the state (a details pane's
 * subtasks): a disabled checkbox, drawn greyed, its tick in the background
 * colour on the secondary one so it stays readable (well over 3:1).
 */
@Composable
fun CheckBox(checked: Boolean, tag: String, name: String? = null, inLine: Boolean = false, onChange: ((Boolean) -> Unit)?) {
    val skin = LocalSkin.current
    val c = skin.colors
    if (onChange == null) {
        val size = skin.metrics.iconSizeDp * (if (skin.fluent) 1.25f else 0.8f)
        val shape = RoundedCornerShape(if (skin.fluent) skin.metrics.cornerSmallDp else skin.metrics.cornerSmallDp / 2)
        Box(
            Modifier.size(size).clip(shape).background(if (checked) c.secondary else Color.Transparent)
                .then(if (checked) Modifier else Modifier.border(1.dp, c.faint, shape))
                .semantics {
                    role = Role.Checkbox
                    toggleableState = ToggleableState(checked)
                    disabled()
                    if (name != null) contentDescription = name
                }
                .testTag(tag),
            contentAlignment = Alignment.Center,
        ) {
            if (checked) Label("\u2713", TextRole.Caption, c.background, bold = true)
        }
        return
    }
    val source = remember { MutableInteractionSource() }
    val action = if (inLine) {
        Modifier.clearAndSetSemantics { testTag = tag }.focusProperties { canFocus = false }.clickable(source, indication = null) { onChange(!checked) }
    } else {
        Modifier.focusOutline().toggleable(checked, source, indication = null, role = Role.Checkbox) { onChange(it) }
            .semantics { if (name != null) contentDescription = name }.testTag(tag)
    }
    if (skin.fluent) {
        FluentCheckMark(checked, enabled = true, source, action)
        return
    }
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp / 2)
    Box(
        Modifier.size(skin.metrics.iconSizeDp * 0.8f).border(1.dp, if (checked) accentFillFor(c) else c.secondary, shape)
            .background(if (checked) accentFillFor(c) else Color.Transparent, shape)
            .then(action),
        contentAlignment = Alignment.Center,
    ) {
        if (checked) Label("\u2713", TextRole.Caption, c.onAccent, bold = true)
    }
}

/** The day's "now" line: the time in the today colour, then a rule. */
@Composable
fun NowLine(time: String, tag: String = "now-line") {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(
        Modifier.fillMaxWidth().padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.xsDp).testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.width(TIME_WIDTH.dp), contentAlignment = Alignment.CenterEnd) { Label(time, TextRole.Small, c.today, bold = true) }
        Spacer(Modifier.width(skin.metrics.lDp))
        Box(Modifier.weight(1f).height(1.dp).background(c.today))
        Spacer(Modifier.width(skin.metrics.mDp))
        Label("now", TextRole.Small, c.today, bold = true)
    }
}
