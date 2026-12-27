package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.ActionButton
import org.crosspda.hub.desktop.ui.components.TickBox
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.unit.dp
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.weekdayOf
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter

/**
 * The Details rows of the device's record views (PimRecordSettings.cpp
 * showDetails) not shown elsewhere: Private, Copy, and when the item was
 * made and last changed (a task's Repeat is in its edit window). Move and the tags are in
 * [OrganiseFields], Link is [LinksPanel], and an item's other roles' lines
 * are its task, event and contact fields. As on the device since design
 * D40, roles are not added or removed here: Link, New makes a related item.
 */
@Composable
fun DetailsPanel(model: AppModel, item: Item, canEdit: Boolean) = key(item.id) {
    val p = LocalSkin.current.colors
    val editable = model.editable && canEdit
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Label("Details", TextRole.Body, bold = true)

        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            TickBox(item.isPrivate, "Private", "private", editable) { model.setPrivate(item.id, !item.isPrivate) }
            if (model.selectedPrivate && !item.isPrivate) Label("(private with its series)", TextRole.Small, p.faint)
        }

        val clipboard = LocalClipboardManager.current
        var copied by remember { mutableStateOf(false) }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            ActionButton("Copy", "copy") {
                val text = itemCopyText(item)
                clipboard.setText(AnnotatedString(text))
                model.copied(text, model.selectedPrivate)
                copied = true
            }
            if (copied) Label("Copied", TextRole.Small, p.faint)
        }
        Label(madeAndChanged(item), TextRole.Small, p.faint)
    }
}

private val STAMP = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm")

/** "Made ... · Changed ..." in this PC's time. */
fun madeAndChanged(item: Item, zone: ZoneId = ZoneId.systemDefault()): String {
    fun at(ms: Long) = STAMP.format(Instant.ofEpochMilli(ms).atZone(zone))
    return listOfNotNull(item.created.takeIf { it > 0 }?.let { "Made ${at(it)}" }, item.changed.takeIf { it > 0 }?.let { "Changed ${at(it)}" })
        .joinToString(" · ")
}
