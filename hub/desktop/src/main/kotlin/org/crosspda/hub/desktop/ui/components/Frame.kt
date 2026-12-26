package org.crosspda.hub.desktop.ui.components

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
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.layout.onSizeChanged
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.stateDescription
import androidx.compose.ui.unit.IntOffset
import androidx.compose.ui.unit.dp
import androidx.compose.ui.window.Popup
import androidx.compose.ui.window.PopupProperties
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole

// The window's frame (design D1): menu bar, toolbar, icon bar and status bar.
// The menus are drawn in the window, not by the system, so they take the
// skin and can be tested without a screen.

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

/** A menu on the bar: its title (tagged "menu-<[id]>") and entries. */
class Menu(val id: String, val title: String, val entries: List<MenuEntry>)

/** The menu bar: one menu open at a time, below its title; choosing an entry closes it. */
@Composable
fun MenuBar(menus: List<Menu>, modifier: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    var open by remember { mutableStateOf<String?>(null) }
    Row(modifier.fillMaxWidth().background(c.header).padding(horizontal = skin.metrics.sDp).testTag("menu-bar")) {
        for (menu in menus) {
            Box {
                var titleHeight by remember { mutableStateOf(0) }
                Box(
                    Modifier.onSizeChanged { titleHeight = it.height }.background(if (open == menu.id) c.selected else Color.Transparent)
                        .clickable { open = if (open == menu.id) null else menu.id }
                        .padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.sDp).testTag("menu-${menu.id}"),
                ) {
                    Label(menu.title, TextRole.Detail)
                }
                if (open == menu.id) {
                    Popup(offset = IntOffset(0, titleHeight), onDismissRequest = { open = null }, properties = PopupProperties(focusable = true)) {
                        Column(
                            Modifier.widthIn(min = 220.dp).background(c.background).border(1.dp, c.divider)
                                .padding(vertical = skin.metrics.sDp).testTag("menu-${menu.id}-open"),
                        ) {
                            for (e in menu.entries) {
                                if (e.separatorBefore) Box(Modifier.fillMaxWidth().padding(vertical = skin.metrics.xsDp).height(1.dp).background(c.divider))
                                MenuLine(e, "menu-${menu.id}-${e.id}") {
                                    open = null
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

@Composable
private fun MenuLine(e: MenuEntry, tag: String, choose: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(
        Modifier.fillMaxWidth().clickable(enabled = e.enabled, onClick = choose)
            .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp).testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (e.checked != null) {
            Box(Modifier.width(skin.metrics.lDp + skin.metrics.sDp)) { if (e.checked) Label("\u2713", TextRole.Detail, c.accent, bold = true) }
        }
        Label(e.label, TextRole.Detail, if (e.enabled) c.text else c.faint, modifier = Modifier.weight(1f, fill = false))
        Spacer(Modifier.width(skin.metrics.xlDp).weight(1f))
        val side = if (e.enabled) e.shortcut else e.reason
        if (side.isNotEmpty()) Label(side, TextRole.Small, c.faint, maxLines = 1)
    }
}

/**
 * A toolbar button tagged [tag]: icon and label; greyed when not [enabled],
 * with [reason] as its tooltip and state then. A non-null [toggled] makes it
 * an on/off switch.
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
fun ToolButton(
    icon: IconId, label: String, tag: String, enabled: Boolean = true,
    reason: String? = null, toggled: Boolean? = null, onClick: () -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val why = reason?.takeIf { !enabled }
    val press = if (toggled != null) {
        Modifier.toggleable(value = toggled, enabled = enabled, role = Role.Switch) { onClick() }
    } else {
        Modifier.clickable(enabled = enabled, role = Role.Button, onClick = onClick)
    }
    val button = @Composable {
        Row(
            press.semantics {
                when {
                    why != null -> stateDescription = why
                    toggled != null -> stateDescription = if (toggled) "On" else "Off"
                }
            }.padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.sDp).testTag(tag),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
        ) {
            SkinIcon(icon, if (enabled) c.secondary else c.faint)
            Label(label, TextRole.Detail, if (enabled) c.text else c.faint)
        }
    }
    if (why == null) button() else TooltipArea(
        tooltip = { Label(why, TextRole.Small, c.text, modifier = Modifier.background(c.header).border(1.dp, c.divider).padding(skin.metrics.sDp)) },
    ) { button() }
}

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
    Box(
        Modifier.fillMaxWidth().background(if (selected) c.railSelected else Color.Transparent).clickable(onClick = onClick)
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

/** The icon bar's column, in the rail colour. */
@Composable
fun Rail(modifier: Modifier = Modifier, content: @Composable () -> Unit) {
    val skin = LocalSkin.current
    Column(
        modifier.width(skin.metrics.railWidthDp).fillMaxHeight().background(skin.colors.rail)
            .verticalScroll(rememberScrollState()).padding(vertical = skin.metrics.sDp),
    ) { content() }
}

/** A status bar part tagged [tag]; [weight] parts share the room left. */
@Composable
fun StatusText(text: String, tag: String, modifier: Modifier = Modifier, strong: Boolean = false) {
    val c = LocalSkin.current.colors
    Label(text, TextRole.Small, if (strong) c.text else c.secondary, maxLines = 1, tag = tag, modifier = modifier)
}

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
        Modifier.clickable { onChange(!checked) }.padding(vertical = skin.metrics.xsDp).testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        CheckBox(checked, "$tag-check", onChange)
        Label(label, TextRole.Detail)
    }
}

/** A choice from a short list as a column of radio lines, tagged "[tag]-<n>". */
@Composable
fun RadioList(items: List<String>, selected: Int, tag: String, onSelect: (Int) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(Modifier.testTag(tag)) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            Row(
                Modifier.fillMaxWidth().clickable { onSelect(i) }.semantics { role = Role.RadioButton; this.selected = on }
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
                Label(item, TextRole.Detail)
            }
        }
    }
}
