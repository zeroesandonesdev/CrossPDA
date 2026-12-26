package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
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
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role

/**
 * Move, as the device's (design D40): the item's notebook, a list to pick
 * another or a new notebook to move it into; for a note its place in the
 * notebook. Then the item's tags.
 */
@Composable
fun OrganiseFields(model: AppModel, item: Item, canEdit: Boolean = true) = key(item.id) {
    val p = LocalSkin.current.colors
    val editable = model.editable && canEdit
    Column(verticalArrangement = Arrangement.spacedBy(6.dp)) {
        var picking by remember { mutableStateOf(false) }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Label("Notebook", TextRole.Detail, p.secondary)
            ActionButton(model.selectedNotebook.ifEmpty { "(none)" } + "  ▾", "notebook-picker", editable) { picking = !picking }
            if (item.has(Role.NOTE) && model.notebook != null) {
                ActionButton("Move up", "note-up", editable) { model.moveNote(item.id, up = true) }
                ActionButton("Move down", "note-down", editable) { model.moveNote(item.id, up = false) }
            }
        }
        if (picking) {
            Column(Modifier.border(1.dp, p.divider).padding(4.dp)) {
                for (nb in model.notebooks) {
                    Row(
                        Modifier.clickable {
                            model.setNotebook(item.id, nb.id)
                            picking = false
                        }.padding(start = (4 + nb.depth * 12).dp, top = 3.dp, bottom = 3.dp, end = 8.dp).testTag("pick-${nb.name}"),
                    ) {
                        Label(nb.name, TextRole.Detail, if (nb.id == model.selectedNotebookId) p.link else p.text)
                    }
                }
                // New notebook: one of that name if there is one, else a new top-level notebook; the item moves into it.
                var name by remember { mutableStateOf("") }
                val move = {
                    model.moveToNewNotebook(item.id, name)
                    name = ""
                    picking = false
                }
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                    TextInput(name, { name = capBytes(it, NOTEBOOK_NAME_MAX) }, "move-new-notebook", placeholder = "New notebook", enabled = editable, onSubmit = {
                        if (name.isNotBlank()) move()
                    })
                    ActionButton("Move", "move-new-ok", editable && name.isNotBlank(), onClick = move)
                }
            }
        }
        // Every tag the item has (owner 2026-12-25, "plain tags on desktop"): an item imported
        // from Joplin can carry several, and none goes unless the user removes it here.
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Label("Tags", TextRole.Detail, p.secondary)
            for (t in model.selectedTags) {
                Row(Modifier.border(1.dp, p.divider).padding(horizontal = 6.dp, vertical = 2.dp), verticalAlignment = Alignment.CenterVertically) {
                    Label(t.name, TextRole.Detail)
                    Row(Modifier.clickable(enabled = editable) { model.removeTag(item.id, t.id) }.padding(start = 6.dp).testTag("untag-${t.name}")) {
                        Label("×", TextRole.Detail, p.faint)
                    }
                }
            }
        }
        var tag by remember { mutableStateOf("") }
        val add = {
            model.addTag(item.id, tag)
            tag = ""
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            TextInput(tag, { tag = capBytes(it, TAG_NAME_MAX) }, "tag-input", placeholder = "Add a tag", enabled = editable, onSubmit = add)
            ActionButton("Add", "tag-add", editable && tag.isNotBlank(), onClick = add)
        }
        val have = model.selectedTags.map { it.name.lowercase() }.toSet()
        val hints = if (tag.isBlank()) emptyList() else {
            model.tagNames.filter { it.lowercase().startsWith(tag.trim().lowercase()) && it.lowercase() !in have }.take(5)
        }
        if (hints.isNotEmpty()) {
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                for (h in hints) Row(Modifier.clickable(enabled = editable) { model.addTag(item.id, h); tag = "" }.testTag("hint-$h")) { Label(h, TextRole.Small, p.link) }
            }
        }
    }
}

/**
 * Notebook actions under the sidebar tree: a new notebook (inside the one
 * shown, else at the top), and for the one shown Rename, Up and Delete
 * (only an empty one that isn't the default, as on the device).
 */
@Composable
fun NotebookActions(model: AppModel) {
    val p = LocalSkin.current.colors
    val editable = model.editable
    val shown = model.notebook
    var mode by remember { mutableStateOf<String?>(null) } // "new" or "rename"
    var name by remember { mutableStateOf("") }
    Column(Modifier.padding(start = 12.dp, top = 4.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
            Row(Modifier.clickable(enabled = editable) { mode = "new"; name = "" }.testTag("notebook-new")) { Label("+ New", TextRole.Small, p.link) }
            if (shown != null) {
                Row(Modifier.clickable(enabled = editable) {
                    mode = "rename"
                    name = model.notebooks.firstOrNull { it.id == shown }?.name.orEmpty()
                }.testTag("notebook-rename")) { Label("Rename", TextRole.Small, p.link) }
                Row(Modifier.clickable(enabled = editable) { model.moveNotebookUp(shown) }.testTag("notebook-up")) { Label("Up", TextRole.Small, p.link) }
                if (shown != model.defaultNotebook) {
                    Row(Modifier.clickable(enabled = editable) { model.deleteNotebook(shown) }.testTag("notebook-delete")) { Label("Delete", TextRole.Small, p.link) }
                }
            }
        }
        mode?.let { m ->
            val done = {
                if (m == "new") model.createNotebook(name, shown ?: RecordId.ZERO) else shown?.let { model.renameNotebook(it, name) }
                mode = null
            }
            TextInput(name, { name = it }, "notebook-name", placeholder = if (m == "new") "New notebook" else "Name", enabled = editable, onSubmit = done)
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Row(Modifier.clickable(enabled = editable && name.isNotBlank(), onClick = done).testTag("notebook-ok")) { Label("OK", TextRole.Small, p.link) }
                Row(Modifier.clickable { mode = null }.testTag("notebook-cancel")) { Label("Cancel", TextRole.Small, p.faint) }
            }
        }
    }
}
