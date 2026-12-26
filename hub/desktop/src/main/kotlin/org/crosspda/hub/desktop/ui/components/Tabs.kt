package org.crosspda.hub.desktop.ui.components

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
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// Tabs along an edge (Day / Week / Month / Year, the contact window's pages)
// and a two- or three-way switch (Events | Tasks, View | Edit).

/** Tabs tagged "[tag]-<n>"; the selected one is underlined in the accent colour. */
@Composable
fun Tabs(items: List<String>, selected: Int, tag: String, onSelect: (Int) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(Modifier.testTag(tag)) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            Column(
                Modifier.width(IntrinsicSize.Max).clickable { onSelect(i) }.semantics { role = Role.Tab; this.selected = on }.testTag("$tag-$i"),
            ) {
                Box(Modifier.padding(horizontal = skin.metrics.lDp + skin.metrics.xsDp, vertical = skin.metrics.sDp + skin.metrics.xsDp)) {
                    Label(item, TextRole.Detail, if (on) c.text else c.secondary, bold = on)
                }
                Box(Modifier.fillMaxWidth().height(2.dp).background(if (on) c.accent else Color.Transparent))
            }
        }
    }
}

/** A segmented switch tagged "[tag]-<n>": the chosen segment filled with the accent colour. */
@Composable
fun Switch(items: List<String>, selected: Int, tag: String, onSelect: (Int) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Row(Modifier.border(1.dp, c.divider).testTag(tag)) {
        for ((i, item) in items.withIndex()) {
            val on = i == selected
            if (i > 0) Box(Modifier.width(1.dp).height(skin.metrics.rowHeightDp * 0.8f).background(c.divider))
            Box(
                Modifier.background(if (on) c.accent else Color.Transparent).clickable { onSelect(i) }
                    .semantics { role = Role.RadioButton; this.selected = on }
                    .padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp).testTag("$tag-$i"),
            ) {
                Label(item, TextRole.Detail, if (on) c.onAccent else c.text)
            }
        }
    }
}
