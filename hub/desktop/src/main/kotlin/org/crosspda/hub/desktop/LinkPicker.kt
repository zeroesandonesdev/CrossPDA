package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.ActionButton
import org.crosspda.hub.desktop.ui.components.TextInput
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
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Role

/**
 * The item's linked items and Link, as the device's record views
 * (PimRecordScreen.cpp, design D40): each linked item opens with a click,
 * and offers what the device's long press does (Edit link, Remove link);
 * Link offers New (a note, task or event made in the item's notebook,
 * linked and opened) and Existing (the link search).
 */
@Composable
fun LinksPanel(model: AppModel, item: Item, canEdit: Boolean) = key(item.id) {
    val p = LocalSkin.current.colors
    val editable = model.editable && canEdit
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Label("Linked", TextRole.Body, bold = true)
        if (model.linked.isEmpty()) Label("Nothing linked", TextRole.Detail, p.faint)
        for (row in model.linked) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
                Row(Modifier.clickable { model.openItem(row.id) }.testTag("linked-${row.title}")) {
                    Label("${roleLabel(row.role)}: ${row.title}", TextRole.Detail, p.link)
                }
                Row(Modifier.clickable(enabled = editable) { model.searchLinks(item.id, "", row.role, replacing = row.id) }.testTag("link-change-${row.title}")) {
                    Label("Edit link", TextRole.Small, if (editable) p.secondary else p.faint)
                }
                Row(Modifier.clickable(enabled = editable) { model.unlink(item.id, row.id) }.testTag("link-remove-${row.title}")) {
                    Label("Remove link", TextRole.Small, if (editable) p.secondary else p.faint)
                }
            }
        }
        var newRole by remember { mutableStateOf(0) }
        var title by remember { mutableStateOf("") }
        var start by remember { mutableStateOf(formatTime(DAY_START_MINUTES)) }
        var badStart by remember { mutableStateOf(false) }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            Label("Link", TextRole.Detail, p.secondary)
            for (role in listOf(Role.NOTE, Role.TASK, Role.EVENT)) {
                ActionButton("New ${roleLabel(role).lowercase()}", "link-new-${roleLabel(role)}", editable, selected = newRole == role) {
                    newRole = if (newRole == role) 0 else role
                }
            }
            ActionButton("Existing…", "link-existing", editable) {
                newRole = 0
                model.searchLinks(item.id, "", Role.NOTE)
            }
        }
        if (newRole != 0) {
            // As the device: nothing is made until a title is typed; a new event is today, from the start asked.
            val make = {
                val at = if (newRole == Role.EVENT) parseTime(start) else DAY_START_MINUTES
                if (at == null) {
                    badStart = true
                } else {
                    model.linkNew(item.id, newRole, title, at)
                    title = ""
                    start = formatTime(DAY_START_MINUTES)
                    newRole = 0
                }
            }
            // Wraps in a narrow editor rather than pushing the buttons out of sight.
            FlowRow(verticalArrangement = Arrangement.spacedBy(4.dp), horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                TextInput(title, { title = it }, "link-new-title", placeholder = "Title of the new ${roleLabel(newRole).lowercase()}", enabled = editable, onSubmit = {
                    if (title.isNotBlank()) make()
                })
                if (newRole == Role.EVENT) {
                    TextInput(start, { start = it; badStart = false }, "link-new-start", placeholder = "Starts at HH:MM", enabled = editable, onSubmit = {
                        if (title.isNotBlank()) make()
                    })
                }
                ActionButton("Create", "link-new-ok", editable && title.isNotBlank(), onClick = make)
                ActionButton("Cancel", "link-new-cancel") { newRole = 0 }
            }
            if (badStart) Label("Type the start as HH:MM", TextRole.Small, p.secondary)
        }
        model.linkSearch?.takeIf { it.forId == item.id }?.let { LinkSearchView(model, it, editable) }
    }
}

private val TABS = listOf(Role.NOTE to "Notes", Role.TASK to "Tasks", Role.EVENT to "Events", Role.CONTACT to "Contacts")

/**
 * The link search (LinkSearchScreen): a search field and Notes / Tasks /
 * Events / Contacts tabs. With no text it lists what can be linked, most
 * recently changed first (done tasks left out); with text, the store's
 * search hits. No recent items.
 */
@Composable
private fun LinkSearchView(model: AppModel, search: LinkSearch, editable: Boolean) {
    val p = LocalSkin.current.colors
    var query by remember(search.forId, search.replacing) { mutableStateOf(search.query) }
    Column(Modifier.border(1.dp, p.divider).padding(8.dp).testTag("link-search-panel"), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Label(if (search.replacing != null) "Edit link" else "Link existing", TextRole.Detail, bold = true)
            ActionButton("Close", "link-search-close") { model.closeLinkSearch() }
        }
        TextInput(query, {
            query = it
            model.searchLinks(search.forId, it, search.role, search.replacing)
        }, "link-search", placeholder = "Search")
        Row(horizontalArrangement = Arrangement.spacedBy(4.dp)) {
            for ((role, label) in TABS) {
                ActionButton(label, "link-tab-$label", selected = search.role == role) { model.searchLinks(search.forId, query, role, search.replacing) }
            }
        }
        if (model.linkHits.isEmpty()) Label(if (query.isBlank()) "Nothing to link" else "Nothing found", TextRole.Detail, p.faint)
        for (hit in model.linkHits) {
            Row(
                Modifier.clickable(enabled = editable) {
                    val old = search.replacing
                    if (old != null) model.replaceLink(search.forId, old, hit.id) else model.linkExisting(search.forId, hit.id)
                }.padding(vertical = 2.dp).testTag("hit-${hit.title}"),
            ) {
                Label(hit.title, TextRole.Detail, if (editable) p.text else p.faint)
            }
        }
    }
}
