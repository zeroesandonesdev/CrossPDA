package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.ui.draw.clip
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.draw.shadow
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.TooltipArea
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.selection.toggleable
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.disabled
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.layout.widthIn
import androidx.compose.ui.unit.Constraints
import androidx.compose.ui.layout.Layout
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.BoxWithConstraints
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole

// The window's frame (design D1): menu bar, toolbar, icon bar and status bar.
// The menus are drawn in the window, not by the system, so they take the
// skin and can be tested without a screen.

/**
 * A toolbar button tagged [tag]: icon and label; greyed when not [enabled],
 * with [reason] as its tooltip and state then. A non-null [toggled] makes it
 * an on/off switch. A [primary] button is the accent button while enabled,
 * its label bold and [detail] after it ("Sync now · X4 Pro waiting").
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
fun ToolButton(
    icon: IconId, label: String, tag: String, enabled: Boolean = true,
    reason: String? = null, toggled: Boolean? = null, primary: Boolean = false, detail: String? = null, onClick: () -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val why = reason?.takeIf { !enabled }
    val fluent = skin.fluent
    val source = remember { MutableInteractionSource() }
    val accent = primary && enabled
    val press = when {
        fluent && accent -> fluentSurface(ButtonKind.Accent, true, source)
            .clickable(source, indication = null, role = Role.Button, onClick = onClick)
        accent -> Modifier.background(accentFillFor(c)).clickable(role = Role.Button, onClick = onClick)
        // Fluent: no default indication; the subtle surface shows hover, press and an "on" toggle.
        fluent && toggled != null -> fluentSurface(ButtonKind.Subtle, enabled, source, selected = toggled)
            .toggleable(value = toggled, enabled = enabled, role = Role.Switch, interactionSource = source, indication = null) { onClick() }
        fluent -> fluentSurface(ButtonKind.Subtle, enabled, source)
            .clickable(source, indication = null, enabled = enabled, role = Role.Button, onClick = onClick)
        toggled != null -> Modifier.toggleable(value = toggled, enabled = enabled, role = Role.Switch) { onClick() }
        else -> Modifier.clickable(enabled = enabled, role = Role.Button, onClick = onClick)
    }
    val button = @Composable {
        Row(
            Modifier.focusOutline().then(press).semantics {
                when {
                    why != null -> stateDescription = why
                    toggled != null -> stateDescription = if (toggled) "On" else "Off"
                }
            }.padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.sDp).testTag(tag),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
        ) {
            val ink = when {
                accent -> c.onAccent
                enabled -> c.text
                else -> c.faint
            }
            SkinIcon(icon, if (accent) c.onAccent else if (enabled) c.secondary else c.faint)
            Label(label, TextRole.Detail, ink, bold = accent, maxLines = 1)
            // A long device name is cut with an ellipsis; the whole text stays in the semantics and the tooltip.
            if (detail != null) Label("\u00b7 $detail", TextRole.Detail, ink, maxLines = 1, modifier = Modifier.widthIn(max = TOOL_DETAIL_MAX_WIDTH.dp))
        }
    }
    val tip = why ?: detail?.let { "$label \u00b7 $it" }
    if (tip == null) button() else TooltipArea(tooltip = { Tooltip(tip) }) { button() }
}

/** The widest a toolbar button's detail ("· X4 Pro waiting") is drawn, in dp. */
private const val TOOL_DETAIL_MAX_WIDTH = 220

/** A thin upright line between groups of toolbar buttons. */
@Composable
fun ToolSeparator() {
    val skin = LocalSkin.current
    Box(Modifier.padding(horizontal = skin.metrics.sDp).width(1.dp).height(skin.metrics.iconSizeDp).background(skin.colors.divider))
}

/** One icon bar entry, tagged [tag]: icon over label, a dot when [badge]. */
@Composable
fun RailEntry(icon: IconId, label: String, tag: String, selected: Boolean, badge: Boolean = false, onClick: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    if (skin.fluent) return FluentRailEntry(icon, label, tag, selected, badge, onClick)
    Box(
        Modifier.fillMaxWidth().background(if (selected) legibleFill(c.railSelected, c.onAccent, c) else Color.Transparent).focusOutline().clickable(onClick = onClick)
            .semantics { role = Role.Tab; this.selected = selected }
            .padding(vertical = skin.metrics.mDp).testTag(tag),
        contentAlignment = Alignment.Center,
    ) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Box {
                SkinIcon(icon, if (selected) c.onAccent else c.railText, sizeDp = skin.metrics.iconSize * 1.3f)
                if (badge) {
                    Box(
                        Modifier.align(Alignment.TopEnd).offset(skin.metrics.sDp, -skin.metrics.xsDp)
                            .size(skin.metrics.mDp + skin.metrics.xsDp).background(c.badge, CircleShape).testTag("$tag-badge"),
                    )
                }
            }
            Spacer(Modifier.height(skin.metrics.xsDp))
            Label(label, TextRole.Caption, if (selected) c.onAccent else c.railText)
        }
    }
}

/**
 * The icon bar's column, in the rail colour: [content] from the top and
 * [foot] at the bottom, with a flexible gap between (design D1); when the
 * window is too short for both, [foot] follows straight after and the bar
 * scrolls.
 */
@Composable
fun Rail(modifier: Modifier = Modifier, foot: @Composable () -> Unit = {}, content: @Composable () -> Unit) {
    val skin = LocalSkin.current
    val pad = skin.metrics.sDp
    BoxWithConstraints(modifier.width(skin.metrics.railWidthDp).fillMaxHeight().background(skin.colors.rail)) {
        val least = if (constraints.hasBoundedHeight) (maxHeight - pad * 2).coerceAtLeast(0.dp) else 0.dp
        ScrollPane(Modifier.fillMaxSize(), contentModifier = Modifier.padding(vertical = pad)) {
            Layout(
                content = {
                    Column(Modifier.fillMaxWidth()) { content() }
                    Column(Modifier.fillMaxWidth()) { foot() }
                },
                modifier = Modifier.fillMaxWidth().heightIn(min = least),
            ) { (top, bottom), c ->
                val loose = c.copy(minHeight = 0, maxHeight = Constraints.Infinity)
                val t = top.measure(loose)
                val b = bottom.measure(loose)
                val h = maxOf(c.minHeight, t.height + b.height)
                layout(c.maxWidth, h) {
                    t.place(0, 0)
                    b.place(0, h - b.height)
                }
            }
        }
    }
}

/**
 * A status bar part tagged [tag]; [weight] parts share the room left. With
 * [dot], a small dot in the badge colour ("[tag]-dot") stands before it.
 */
@Composable
fun StatusText(text: String, tag: String, modifier: Modifier = Modifier, strong: Boolean = false, dot: Boolean = false) {
    val skin = LocalSkin.current
    val c = skin.colors
    val color = if (strong) c.text else c.secondary
    if (!dot) return Label(text, TextRole.Small, color, maxLines = 1, tag = tag, modifier = modifier)
    Row(modifier, verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        Box(Modifier.size(skin.metrics.mDp).background(statusDotColor(c), CircleShape).testTag("$tag-dot"))
        Label(text, TextRole.Small, color, maxLines = 1, tag = tag)
    }
}

/** The status bar's dot: the badge colour, moved towards the text colour where it wouldn't stand out on the bar. */
fun statusDotColor(c: org.crosspda.hub.desktop.ui.skin.SkinColors): Color = legibleText(c.badge, c.header, c)

/** The status bar's strip. */
@Composable
fun StatusStrip(content: @Composable androidx.compose.foundation.layout.RowScope.() -> Unit) {
    val skin = LocalSkin.current
    Row(
        Modifier.fillMaxWidth().background(skin.colors.header).padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.xsDp + 1.dp).testTag("status-bar"),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.lDp),
        content = content,
    )
}

/** A thin line between status bar parts. */
@Composable
fun StatusSeparator() {
    val skin = LocalSkin.current
    Box(Modifier.width(1.dp).height(skin.metrics.lDp).background(skin.colors.divider))
}

/** A − value + stepper tagged [tag] ("[tag]-down", "[tag]-up", "[tag]-value") within [range]. */
@Composable
fun Stepper(value: Int, range: IntRange, tag: String, onChange: (Int) -> Unit) {
    val skin = LocalSkin.current
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        ActionLink("\u2212", "$tag-down", { onChange(value - 1) }, enabled = value > range.first)
        Box(Modifier.width(skin.metrics.xlDp * 2), contentAlignment = Alignment.Center) { Label("$value", TextRole.Detail, tag = "$tag-value") }
        ActionLink("+", "$tag-up", { onChange(value + 1) }, enabled = value < range.last)
    }
}

/** A checkbox with its label; the whole line toggles. Tagged [tag] (the box "[tag]-check"). */
@Composable
fun CheckLine(label: String, checked: Boolean, tag: String, onChange: (Boolean) -> Unit) {
    val skin = LocalSkin.current
    Row(
        // One stop for the line: a checkbox named by its label (the box itself is drawn only).
        Modifier.focusOutline().toggleable(checked, role = Role.Checkbox) { onChange(it) }.padding(vertical = skin.metrics.xsDp).testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        CheckBox(checked, "$tag-check", inLine = true, onChange = onChange)
        Label(label, TextRole.Detail)
    }
}

/** A choice from a short list as a column of radio lines, tagged "[tag]-<n>"; greyed and fixed when not [enabled]. */
@Composable
fun RadioList(items: List<String>, selected: Int, tag: String, enabled: Boolean = true, onSelect: (Int) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(Modifier.testTag(tag)) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            if (skin.fluent) {
                val source = remember { MutableInteractionSource() }
                Row(
                    Modifier.fillMaxWidth().focusOutline().clickable(source, indication = null, enabled = enabled) { onSelect(i) }
                        .semantics { role = Role.RadioButton; this.selected = on; if (!enabled) disabled() }
                        .padding(vertical = skin.metrics.xsDp).testTag("$tag-$i"),
                    verticalAlignment = Alignment.CenterVertically,
                    horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
                ) {
                    FluentRadioMark(on, source)
                    Label(item, TextRole.Detail, if (enabled) c.text else c.faint)
                }
                continue
            }
            Row(
                Modifier.fillMaxWidth().focusOutline().clickable(enabled = enabled) { onSelect(i) }.semantics { role = Role.RadioButton; this.selected = on; if (!enabled) disabled() }
                    .padding(vertical = skin.metrics.xsDp).testTag("$tag-$i"),
                verticalAlignment = Alignment.CenterVertically,
                horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
            ) {
                Box(
                    Modifier.size(skin.metrics.lDp).border(1.dp, if (on) c.accent else c.secondary, CircleShape),
                    contentAlignment = Alignment.Center,
                ) {
                    if (on) Box(Modifier.size(skin.metrics.sDp * 1.5f).background(c.accent, CircleShape))
                }
                Label(item, TextRole.Detail, if (enabled) c.text else c.faint)
            }
        }
    }
}

/** A tooltip's box: the header colour in Classic, a rounded card in Fluent. */
@Composable
fun Tooltip(text: String) {
    val skin = LocalSkin.current
    val c = skin.colors
    if (!skin.fluent) return Label(text, TextRole.Small, c.text, modifier = Modifier.background(c.header).border(1.dp, c.divider).padding(skin.metrics.sDp))
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp)
    Label(
        text, TextRole.Small, c.text,
        modifier = Modifier.padding(skin.metrics.sDp).shadow(skin.metrics.sDp, shape).clip(shape).background(c.sidebar).border(1.dp, c.divider, shape)
            .padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.sDp + skin.metrics.xsDp),
    )
}

/**
 * The Fluent icon bar entry: a rounded item inset from the edges, tinted on
 * hover and when selected, with a short accent bar at its start; the icon
 * and label keep the rail's text colour.
 */
@Composable
private fun FluentRailEntry(icon: IconId, label: String, tag: String, selected: Boolean, badge: Boolean, onClick: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val source = remember { MutableInteractionSource() }
    val hovered by source.collectIsHoveredAsState()
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp)
    val tint = when {
        selected -> c.railText.copy(alpha = PRESSED_TINT)
        hovered -> c.railText.copy(alpha = HOVER_TINT)
        else -> Color.Transparent
    }
    val bar = c.accent
    val barHeight = skin.metrics.xlDp
    Box(
        Modifier.fillMaxWidth().padding(horizontal = skin.metrics.sDp, vertical = skin.metrics.xsDp).clip(shape).background(tint)
            .drawWithContent {
                drawContent()
                if (selected) {
                    val w = 3.dp.toPx()
                    val h = barHeight.toPx()
                    drawRoundRect(bar, Offset(0f, (size.height - h) / 2), Size(w, h), CornerRadius(w / 2))
                }
            }
            .focusOutline(shape).clickable(source, indication = null, onClick = onClick)
            .semantics { role = Role.Tab; this.selected = selected }
            .padding(vertical = skin.metrics.sDp + skin.metrics.xsDp).testTag(tag),
        contentAlignment = Alignment.Center,
    ) {
        Column(horizontalAlignment = Alignment.CenterHorizontally) {
            Box {
                SkinIcon(icon, c.railText, sizeDp = skin.metrics.iconSize * 1.3f)
                if (badge) {
                    Box(
                        Modifier.align(Alignment.TopEnd).offset(skin.metrics.sDp, -skin.metrics.xsDp)
                            .size(skin.metrics.mDp + skin.metrics.xsDp).background(c.badge, CircleShape).testTag("$tag-badge"),
                    )
                }
            }
            Spacer(Modifier.height(skin.metrics.xsDp))
            Label(label, TextRole.Caption, c.railText, bold = selected)
        }
    }
}
