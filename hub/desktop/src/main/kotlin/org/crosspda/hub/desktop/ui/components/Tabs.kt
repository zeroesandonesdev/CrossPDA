package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.ui.draw.clip
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Modifier
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.graphics.Shape
import androidx.compose.foundation.focusable
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// Tabs along an edge (Day / Week / Month / Year, the contact window's pages)
// and a two- or three-way switch (Events | Tasks, View | Edit).

/**
 * Tabs tagged "[tag]-<n>"; the selected one is underlined in the accent
 * colour. [oneStop]: the row is one Tab stop and Left and Right change tab
 * (a dialog's tabs); otherwise each tab is a stop of its own. [badges]
 * follow the labels ([TabBadge]).
 */
@Composable
fun Tabs(items: List<String>, selected: Int, tag: String, oneStop: Boolean = false, badges: List<String?> = emptyList(), onSelect: (Int) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    if (skin.fluent) return FluentTabs(items, selected, tag, oneStop, badges, onSelect)
    var focused by remember { mutableStateOf(false) }
    Row(tabsRow(items.size, selected, oneStop, onSelect) { focused = it }.named(tabsName(items, selected, oneStop)).testTag(tag)) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            Column(
                Modifier.width(IntrinsicSize.Max).focusRing(focused && on, RectangleShape).tabStop(oneStop).clickable { onSelect(i) }.semantics { role = Role.Tab; this.selected = on }.testTag("$tag-$i"),
            ) {
                TabLabel(item, on, badges.getOrNull(i), "$tag-$i")
                Box(Modifier.fillMaxWidth().height(2.dp).background(if (on) c.accent else Color.Transparent))
            }
        }
    }
}

/**
 * A tab's label and its badge, tagged "[tag]-badge": an empty badge is a
 * 6 dp accent dot (there is something on the tab: a note), any other text
 * a count in the secondary colour (links).
 */
@Composable
private fun TabLabel(item: String, on: Boolean, badge: String?, tag: String) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(
        Modifier.padding(horizontal = skin.metrics.lDp + skin.metrics.xsDp, vertical = skin.metrics.sDp + skin.metrics.xsDp),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(5.dp),
    ) {
        Label(item, TextRole.Detail, if (on) c.text else c.secondary, bold = on)
        when {
            badge == null -> {}
            badge.isEmpty() -> Box(Modifier.size(6.dp).background(c.accent, CircleShape).testTag("$tag-badge"))
            else -> Label(badge, TextRole.Small, c.secondary, bold = true, tag = "$tag-badge")
        }
    }
}

/**
 * With [oneStop], the tabs' row: one focus stop (a selectable group) where
 * Left and Right pick the tab before or after; [onFocus] hears it gain and
 * lose the focus.
 */
private fun tabsRow(count: Int, selected: Int, oneStop: Boolean, onSelect: (Int) -> Unit, onFocus: (Boolean) -> Unit): Modifier {
    if (!oneStop) return Modifier
    return Modifier.selectableGroup().onFocusChanged { onFocus(it.isFocused) }.onKeyEvent {
        if (it.type != KeyEventType.KeyDown) return@onKeyEvent false
        // Nothing chosen (a value outside the items): an arrow picks the nearest end.
        val at = selected.coerceIn(0, (count - 1).coerceAtLeast(0))
        val chosen = selected in 0 until count
        when (it.key) {
            Key.DirectionLeft -> { if (!chosen) onSelect(at) else if (at > 0) onSelect(at - 1); true }
            Key.DirectionRight -> { if (!chosen) onSelect(at) else if (at < count - 1) onSelect(at + 1); true }
            else -> false
        }
    }.focusable()
}

/** A one-stop tab row's name to screen readers: which tab is shown, as the tabs themselves never take the focus. */
private fun tabsName(items: List<String>, selected: Int, oneStop: Boolean): String? =
    if (!oneStop) null else "Tabs, ${items.getOrNull(selected) ?: "none"} shown"

/** A group's [name] to screen readers, when given. */
private fun Modifier.named(name: String?): Modifier = if (name == null) this else semantics { contentDescription = name }

/** The keyboard focus mark on the selected tab while its row has the focus: a 2 dp line in the text colour. */
@Composable
private fun Modifier.focusRing(shown: Boolean, shape: Shape): Modifier =
    if (shown) border(2.dp, LocalSkin.current.colors.text, shape) else this

/** With [oneStop], a tab is clicked but never focused (the row is the stop). */
private fun Modifier.tabStop(oneStop: Boolean): Modifier = if (oneStop) this.focusProperties { canFocus = false } else this

/**
 * A segmented switch tagged "[tag]-<n>" (n from [firstTag]: priority 1 to
 * 5 are "priority-1" to "priority-5"): the chosen segment filled with the
 * accent colour. Not [enabled]: greyed (the chosen segment in the divider
 * colour) and nothing can be picked. [oneStop]: the switch is one Tab stop
 * where Left and Right pick the segment before or after (a radio group);
 * otherwise each segment is a stop of its own.
 */
@Composable
fun Switch(
    items: List<String>, selected: Int, tag: String, enabled: Boolean = true, firstTag: Int = 0, oneStop: Boolean = false,
    /** The group's name to screen readers ("Priority"). */
    name: String? = null,
    onSelect: (Int) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    if (skin.fluent) return FluentSwitch(items, selected, tag, enabled, firstTag, oneStop, name, onSelect)
    var focused by remember { mutableStateOf(false) }
    Row(Modifier.border(1.dp, c.divider).then(tabsRow(items.size, selected, oneStop && enabled, onSelect) { focused = it }).named(name).testTag(tag)) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            if (i > 0) Box(Modifier.width(1.dp).height(skin.metrics.rowHeightDp * 0.8f).background(c.divider))
            Box(
                Modifier.focusRing(focused && on, RectangleShape).background(switchFill(on, enabled)).tabStop(oneStop).clickable(enabled = enabled) { onSelect(i) }
                    .semantics { role = Role.RadioButton; this.selected = on }
                    .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp).testTag("$tag-${i + firstTag}"),
            ) {
                Label(item, TextRole.Detail, switchText(on, enabled))
            }
        }
    }
}

/** Fluent tabs: rounded hover tint, a short rounded accent bar under the chosen tab. */
@Composable
private fun FluentTabs(items: List<String>, selected: Int, tag: String, oneStop: Boolean, badges: List<String?>, onSelect: (Int) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val shape = RoundedCornerShape(skin.metrics.cornerSmallDp)
    var focused by remember { mutableStateOf(false) }
    Row(tabsRow(items.size, selected, oneStop, onSelect) { focused = it }.named(tabsName(items, selected, oneStop)).testTag(tag)) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            val source = remember { MutableInteractionSource() }
            val hovered by source.collectIsHoveredAsState()
            Column(
                Modifier.width(IntrinsicSize.Max).focusRing(focused && on, shape).clip(shape)
                    .background(if (hovered) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
                    .tabStop(oneStop).clickable(source, indication = null) { onSelect(i) }
                    .semantics { role = Role.Tab; this.selected = on }.testTag("$tag-$i"),
            ) {
                TabLabel(item, on, badges.getOrNull(i), "$tag-$i")
                Box(
                    Modifier.fillMaxWidth().padding(horizontal = skin.metrics.lDp + skin.metrics.xsDp).height(3.dp)
                        .background(if (on) c.accent else Color.Transparent, RoundedCornerShape(50)),
                )
            }
        }
    }
}

/** A Fluent segmented switch: a rounded outline, the chosen segment a rounded accent fill. */
@Composable
private fun FluentSwitch(
    items: List<String>, selected: Int, tag: String, enabled: Boolean, firstTag: Int, oneStop: Boolean, name: String?, onSelect: (Int) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val outer = RoundedCornerShape(skin.metrics.cornerSmallDp)
    val inner = RoundedCornerShape(skin.metrics.cornerSmallDp - skin.metrics.xsDp / 2)
    var focused by remember { mutableStateOf(false) }
    Row(
        Modifier.clip(outer).background(c.background).border(1.dp, c.divider, outer)
            .then(tabsRow(items.size, selected, oneStop && enabled, onSelect) { focused = it }).named(name).padding(skin.metrics.xsDp).testTag(tag),
    ) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            val source = remember { MutableInteractionSource() }
            val hovered by source.collectIsHoveredAsState()
            Box(
                Modifier.focusRing(focused && on, inner).clip(inner).background(switchFill(on, enabled))
                    .background(if (hovered && !on && enabled) c.text.copy(alpha = HOVER_TINT) else Color.Transparent)
                    .tabStop(oneStop).clickable(source, indication = null, enabled = enabled) { onSelect(i) }
                    .semantics { role = Role.RadioButton; this.selected = on }
                    .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp - skin.metrics.xsDp / 2).testTag("$tag-${i + firstTag}"),
            ) {
                Label(item, TextRole.Detail, switchText(on, enabled))
            }
        }
    }
}

/** A switch segment's fill: the accent when chosen, the divider colour when chosen but greyed. */
@Composable
private fun switchFill(on: Boolean, enabled: Boolean): Color {
    val c = LocalSkin.current.colors
    return when {
        !on -> Color.Transparent
        // The accent, darkened in Classic until its white text reads (4.5:1), as on chips.
        enabled -> accentFillFor(c)
        else -> c.divider
    }
}

/** A switch segment's text colour. */
@Composable
private fun switchText(on: Boolean, enabled: Boolean): Color {
    val c = LocalSkin.current.colors
    return when {
        !enabled -> if (on) c.secondary else c.faint
        on -> c.onAccent
        else -> c.text
    }
}
