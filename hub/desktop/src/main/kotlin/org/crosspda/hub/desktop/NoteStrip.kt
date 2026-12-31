package org.crosspda.hub.desktop

import androidx.compose.foundation.ContextMenuArea
import androidx.compose.foundation.ContextMenuItem
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.widthIn
import androidx.compose.foundation.layout.heightIn
import androidx.compose.ui.platform.testTag
import org.crosspda.hub.desktop.ui.components.ScrollPane
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.Flyout
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MenuButton
import org.crosspda.hub.desktop.ui.components.MenuRow
import org.crosspda.hub.desktop.ui.components.StripDivider
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.ToolButton
import org.crosspda.hub.desktop.ui.components.WrapItem
import org.crosspda.hub.desktop.ui.components.WrapRow
import org.crosspda.hub.desktop.ui.panels.ProjectAdder
import org.crosspda.hub.desktop.ui.panels.ProjectChipList
import org.crosspda.hub.desktop.ui.panels.categoryOf
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Role
import java.time.Instant
import java.time.ZoneId
import java.time.format.DateTimeFormatter

// The Notes info strip (design D9, mock-up views e and l): what the device's
// record view keeps under Details, in two compact lines above the note. Line
// one: the notebook, the tags, the links, then Private and More; line two:
// when the note was made and changed, and Saving... while typing is on its
// way. Every change here is saved at once, as notes always are; all of it is
// greyed while a sync runs.

/** The strip's chips wrap onto this many lines, then say how many more there are. */
private const val STRIP_LINES = 2

/** The widest the notebook dropdown gets; a longer name is cut at its end. */
private const val NOTEBOOK_MAX_WIDTH = 240f

/** The width of the new event's start box (HH:MM). */
private const val START_BOX_WIDTH = 80f

/** The most height the expanded strip's chips take before they scroll. */
private const val STRIP_EXPANDED_MAX = 120f

/** The most height the link search's hits take before they scroll. */
private const val HITS_MAX = 160f

/** The flyouts' box width. */
private const val FLYOUT_BOX_WIDTH = 220f

/** The widest a file's menu gets (the "not on this computer" text wraps in it). */
private const val FILE_PANEL_WIDTH = 300f

/**
 * The strip over [item] (the selected note), [saving] while the editor's
 * typing is still being saved. Below it, when open, the link search.
 */
@Composable
fun ColumnScope.NoteStrip(model: AppModel, item: Item, saving: Boolean) = key(item.id) {
    val skin = LocalSkin.current
    val c = skin.colors
    val editable = model.editable
    var expanded by remember { mutableStateOf(false) }
    var copied by remember { mutableStateOf(false) }
    val clipboard = LocalClipboardManager.current
    val chooser = LocalFileChooser.current
    val parts = buildList {
        add(WrapItem(false) { NotebookPicker(model, item, editable) })
        add(WrapItem(false, divider = true) { StripDivider() })
        val category = categoryOf(model.selectedTags.map { it.name })
        for (t in model.selectedTags) {
            add(WrapItem {
                Chip(
                    t.name, "tag-${t.name}", ChipKind.Input, enabled = editable, bold = t.name == category,
                    onRemove = { model.removeTag(item.id, t.id) }, removeTag = "untag-${t.name}",
                )
            })
        }
        add(WrapItem(false) { TagAdder(model, item, editable) })
        add(WrapItem(false, divider = true) { StripDivider() })
        for (row in model.linked) add(WrapItem { LinkChip(model, item, row, editable) })
        add(WrapItem(false) { LinkAdder(model, item, editable) })
        // Its projects (pim-projects 6.4), saved at once as the rest of the strip.
        add(WrapItem(false, divider = true) { StripDivider() })
        for (p in model.selectedProjects) {
            add(WrapItem { ProjectChipList(listOf(p), model.allProjects, editable, { model.openItem(it) }, { model.removeFromProject(item.id, it) }) })
        }
        add(WrapItem(false) {
            ProjectAdder(model.selectedProjects, model.allProjects, editable, { model.joinProject(item.id, it) }, { model.newProjectFor(item.id, it) })
        })
    }
    // Private and More stay at the right of the first line; the chips wrap under them onto the full width.
    // Expanded, the chips scroll past a few lines, so the note keeps its height.
    val chips = @Composable {
        WrapRow(parts, if (expanded) Int.MAX_VALUE else STRIP_LINES, Modifier.fillMaxWidth(), trailing = {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                ToolButton(IconId.Private, "Private", "private", editable, toggled = item.isPrivate) { model.setPrivate(item.id, !item.isPrivate) }
                val more = buildList {
                    if (item.has(Role.EVENT)) add("Edit event\u2026" to "edit-event")
                    if (item.has(Role.TASK)) add("Edit task\u2026" to "edit-task")
                    if (item.has(Role.CONTACT)) add("Edit contact\u2026" to "edit-contact")
                    // A note's place in its notebook, when one notebook is shown (as the device's Move up / down).
                    if (item.has(Role.NOTE) && model.notebook != null) {
                        add("Move up" to "note-up")
                        add("Move down" to "note-down")
                    }
                    // Attach file... (pim-projects D8); the chips show under the dates once there are any.
                    if (item.has(Role.NOTE)) add("Attach file\u2026" to "file-attach")
                    add("Copy" to "copy")
                }
                // Copy reads only, so it works while a sync runs; the rest edit.
                MenuButton("More", "note-more", more.map { it.first }, more.map { it.second }, itemEnabled = { i ->
                    when (more[i].second) {
                        "copy" -> true
                        "file-attach" -> editable && chooser != null && model.fileCopy == null
                        else -> editable
                    }
                }) { i ->
                    when (more[i].second) {
                        "edit-event" -> model.openEventWindow(item.id)
                        "edit-task" -> model.openWindow(item.id, WindowKind.Task)
                        "edit-contact" -> model.openWindow(item.id, WindowKind.Contact)
                        "note-up" -> model.moveNote(item.id, up = true)
                        "note-down" -> model.moveNote(item.id, up = false)
                        "file-attach" -> chooser?.attachFile()?.let { model.attachFiles(item.id, listOf(it.path)) }
                        else -> {
                            val text = itemCopyText(item)
                            clipboard.setText(AnnotatedString(text))
                            model.copied(text, model.selectedPrivate)
                            copied = true
                        }
                    }
                }
            }
        }) { hidden ->
            Chip("+$hidden more", "strip-more") { expanded = true }
        }
    }
    if (expanded) ScrollPane(Modifier.fillMaxWidth().heightIn(max = STRIP_EXPANDED_MAX.dp).testTag("strip-chips")) { chips() } else chips()
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
        Label(madeAndChanged(item), TextRole.Small, c.secondary, tag = "note-stamps")
        if (model.selectedPrivate && !item.isPrivate) Label("\u00B7 Private with its series", TextRole.Small, c.secondary, tag = "private-series")
        if (copied) Label("\u00B7 Copied", TextRole.Small, c.secondary, tag = "copied")
        if (saving) Label("\u00B7 Saving\u2026", TextRole.Small, c.secondary, tag = "note-saving")
    }
    if (item.has(Role.NOTE) && (model.noteFiles.isNotEmpty() || model.fileCopy != null)) NoteFiles(model, item, editable)
    model.linkSearch?.takeIf { it.forId == item.id }?.let { LinkSearchPanel(model, it, editable) }
}

/**
 * The note's attachments (pim-projects 6.5, D8): a chip per file (name and
 * size), each opening a menu of Open, Save a copy..., Rename..., Replace...
 * and Remove, or, for one not on this computer, the reason with Locate
 * file... and Remove; then the copy's progress line. Attach file... is in
 * the strip's More menu, so a note without files keeps its height.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun NoteFiles(model: AppModel, item: Item, editable: Boolean) {
    val skin = LocalSkin.current
    val c = skin.colors
    val chooser = LocalFileChooser.current
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    FlowRow(Modifier.fillMaxWidth().testTag("note-files"), horizontalArrangement = gap, verticalArrangement = gap, itemVerticalAlignment = Alignment.CenterVertically) {
        // Keyed by the file, so a file added meanwhile can't move an open menu or question onto another chip.
        for (line in model.noteFiles) key(line.id) { FileChip(model, line, editable, chooser) }
    }
    model.fileCopy?.let { copy ->
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
            val done = sizeText(copy.done)
            Label("Copying \"${copy.name}\": " + (copy.total?.let { "$done of ${sizeText(it)}" } ?: done), TextRole.Small, c.secondary, tag = "file-copy")
            ActionLink("Cancel", "file-copy-cancel", { model.cancelFileCopy() })
        }
    }
}

/** One attachment's chip and its menu; [chooser] null: the file dialogs are missing (tests without one). */
@Composable
private fun FileChip(model: AppModel, line: AttachmentLine, editable: Boolean, chooser: FileChooser?) {
    val skin = LocalSkin.current
    val c = skin.colors
    var open by remember { mutableStateOf(false) }
    var renaming by remember { mutableStateOf(false) }
    var removing by remember { mutableStateOf(false) }
    var typed by remember { mutableStateOf(line.title) }
    val tag = "file-${line.id}"
    Box {
        val text = if (line.here) line.chipText else "${line.chipText} \u00B7 not on this computer"
        Chip(text, tag, ChipKind.Input, icon = IconId.File) {
            open = true
            renaming = false
            removing = false
            typed = line.title
        }
        if (open) {
            val close = { open = false }
            Flyout("$tag-menu", close, name = line.name) {
                Column(Modifier.padding(skin.metrics.sDp).widthIn(max = FILE_PANEL_WIDTH.dp), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
                    when {
                        renaming -> {
                            val save = {
                                if (typed.isNotBlank()) {
                                    model.renameAttachment(line.id, typed)
                                    open = false
                                }
                            }
                            TextBox(typed, { typed = it }, "file-rename-box", Modifier.width(FLYOUT_BOX_WIDTH.dp), "Name", enabled = editable, onSubmit = save)
                            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                                ActionLink("Rename", "file-rename-ok", save, enabled = editable && typed.isNotBlank(), primary = true)
                                ActionLink("Cancel", "file-rename-cancel", close)
                            }
                        }
                        removing -> {
                            Label("Remove \"${line.name}\"? It is deleted for good.", TextRole.Detail, c.text, tag = "file-remove-ask")
                            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                                ActionLink("Remove", "file-remove-yes", { model.removeAttachment(line.id); open = false }, enabled = editable, primary = true)
                                ActionLink("Keep it", "file-remove-no", close)
                            }
                        }
                        line.here -> {
                            // Reads wait while a copy runs (the file thread does one thing at a time).
                            val idle = model.fileCopy == null
                            MenuRow("Open", "file-open", idle) { model.openAttachment(line.id); open = false }
                            MenuRow("Save a copy\u2026", "file-save", chooser != null && idle) {
                                open = false
                                chooser?.saveCopy(line.name)?.let { model.saveAttachmentCopy(line.id, it.path) }
                            }
                            MenuRow("Rename\u2026", "file-rename", editable) { renaming = true }
                            MenuRow("Replace\u2026", "file-replace", editable && chooser != null && model.fileCopy == null) {
                                open = false
                                chooser?.attachFile(replacing = line.name)?.let { model.replaceAttachment(line.id, it.path) }
                            }
                            MenuRow("Remove", "file-remove", editable) { removing = true }
                        }
                        else -> {
                            val from = line.addedOn.takeIf { it.isNotBlank() }?.let { " It was added on $it." }.orEmpty()
                            Label("This file isn't on this computer.$from Files don't move between computers yet.", TextRole.Detail, c.text, tag = "file-missing")
                            MenuRow("Locate file\u2026", "file-locate", editable && chooser != null && model.fileCopy == null) {
                                open = false
                                chooser?.locateFile(line.name)?.let { model.locateAttachment(line.id, it.path) }
                            }
                            MenuRow("Remove", "file-remove", editable) { removing = true }
                        }
                    }
                }
            }
        }
    }
}

/** The notebook dropdown: nested notebooks indented, then New notebook..., which moves the note into a new one. */
@Composable
private fun NotebookPicker(model: AppModel, item: Item, editable: Boolean) {
    val skin = LocalSkin.current
    var naming by remember { mutableStateOf(false) }
    val books = model.notebooks
    // As wide as the name (up to a limit), not the strip's width.
    Box(Modifier.width(IntrinsicSize.Max).widthIn(max = NOTEBOOK_MAX_WIDTH.dp)) {
        DropDown(
            books.map { it.name } + "New notebook\u2026", books.indexOfFirst { it.id == model.selectedNotebookId }, "notebook-picker",
            onSelect = { i -> if (i == books.size) naming = true else model.setNotebook(item.id, books[i].id) },
            enabled = editable, icon = IconId.Notes, shown = model.selectedNotebook.ifEmpty { "(none)" },
            indents = books.map { it.depth } + 0, minWidth = 0.dp, itemTags = books.map { "pick-${it.name}" } + "pick-new",
        )
        if (naming) {
            // One of that name if there is one, else a new top-level notebook; the note moves into it.
            var name by remember { mutableStateOf("") }
            val move = {
                if (name.isNotBlank()) {
                    model.moveToNewNotebook(item.id, name)
                    naming = false
                }
            }
            Flyout("move-new-popup", { naming = false }) {
                Column(Modifier.padding(skin.metrics.sDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    TextBox(name, { name = capBytes(it, NOTEBOOK_NAME_MAX) }, "move-new-notebook", Modifier.width(FLYOUT_BOX_WIDTH.dp), "New notebook", enabled = editable, onSubmit = move)
                    ActionLink("Move", "move-new-ok", move, enabled = editable && name.isNotBlank(), primary = true)
                }
            }
        }
    }
}

/** "+ Tag": a flyout with a box (Enter adds what is typed) and the names in use that start so. */
@Composable
private fun TagAdder(model: AppModel, item: Item, editable: Boolean) {
    val skin = LocalSkin.current
    val c = skin.colors
    var open by remember { mutableStateOf(false) }
    var typed by remember { mutableStateOf("") }
    Box {
        Chip("Tag", "tag-add", ChipKind.Add, enabled = editable) { open = true }
        if (open) {
            val close = { open = false; typed = "" }
            val add = { name: String ->
                if (name.isNotBlank()) model.addTag(item.id, name)
                close()
            }
            Flyout("tag-popup", close) {
                Column(Modifier.padding(skin.metrics.sDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
                    TextBox(typed, { typed = capBytes(it, TAG_NAME_MAX) }, "tag-input", Modifier.width(FLYOUT_BOX_WIDTH.dp), "Tag", enabled = editable, onSubmit = { add(typed) })
                    val have = model.selectedTags.map { it.name.lowercase() }.toSet()
                    val hints = if (typed.isBlank()) emptyList() else {
                        model.tagNames.filter { it.lowercase().startsWith(typed.trim().lowercase()) && it.lowercase() !in have }.take(5)
                    }
                    for (h in hints) MenuRow(h, "hint-$h", editable) { add(h) }
                    if (typed.isNotBlank()) Label("Enter adds \"${typed.trim()}\"", TextRole.Small, c.secondary, tag = "tag-hint")
                }
            }
        }
    }
}

/** A linked item: a click opens it (during a sync too), its mark removes the link; a right click also offers Edit link. */
@Composable
private fun LinkChip(model: AppModel, item: Item, row: LinkedRow, editable: Boolean) {
    val menu = {
        listOfNotNull(
            ContextMenuItem("Open") { model.openItem(row.id) },
            ContextMenuItem("Edit link\u2026") { model.searchLinks(item.id, "", row.role, replacing = row.id) }.takeIf { editable },
            ContextMenuItem("Remove link") { model.unlink(item.id, row.id) }.takeIf { editable },
        )
    }
    ContextMenuArea(items = menu) {
        Chip(
            row.title, "linked-${row.title}", ChipKind.Input, removeEnabled = editable, icon = roleIcon(row.role),
            onRemove = { model.unlink(item.id, row.id) }, removeTag = "link-remove-${row.title}",
        ) { model.openItem(row.id) }
    }
}

/** The icon a linked item's chip shows for its kind. */
private fun roleIcon(role: Int): IconId = when (role) {
    Role.TASK -> IconId.Task
    Role.EVENT -> IconId.Event
    Role.CONTACT -> IconId.Contact
    else -> IconId.Note
}

/**
 * "+ Link": New note, New task and New event ask for a title (and an
 * event's start, today) in the same flyout, then make the item in the
 * note's notebook, link and open it, as the device's Link, New; Existing...
 * opens the link search under the strip.
 */
@Composable
private fun LinkAdder(model: AppModel, item: Item, editable: Boolean) {
    val skin = LocalSkin.current
    val c = skin.colors
    var open by remember { mutableStateOf(false) }
    var newRole by remember { mutableStateOf(0) }
    Box {
        Chip("Link", "link-add", ChipKind.Add, enabled = editable) { open = true; newRole = 0 }
        if (open) {
            Flyout("link-popup", { open = false }) {
                if (newRole == 0) {
                    for (role in listOf(Role.NOTE, Role.TASK, Role.EVENT)) {
                        MenuRow("New ${roleLabel(role).lowercase()}", "link-new-${roleLabel(role)}", editable) { newRole = role }
                    }
                    MenuRow("Existing\u2026", "link-existing", editable) {
                        open = false
                        model.searchLinks(item.id, "", Role.NOTE)
                    }
                } else {
                    var title by remember(newRole) { mutableStateOf("") }
                    var start by remember(newRole) { mutableStateOf(formatTime(DAY_START_MINUTES)) }
                    var badStart by remember(newRole) { mutableStateOf(false) }
                    val make = {
                        val at = if (newRole == Role.EVENT) parseTime(start) else DAY_START_MINUTES
                        if (at == null) {
                            badStart = true
                        } else if (title.isNotBlank()) {
                            model.linkNew(item.id, newRole, title, at)
                            open = false
                        }
                    }
                    Column(Modifier.padding(skin.metrics.sDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                        TextBox(title, { title = it }, "link-new-title", Modifier.width(FLYOUT_BOX_WIDTH.dp), "Title of the new ${roleLabel(newRole).lowercase()}", enabled = editable, onSubmit = make)
                        if (newRole == Role.EVENT) {
                            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                                Label("Today at", TextRole.Detail, c.secondary)
                                TextBox(start, { start = it; badStart = false }, "link-new-start", Modifier.width(START_BOX_WIDTH.dp), "HH:MM", enabled = editable, onSubmit = make)
                            }
                        }
                        if (badStart) Label("Type the start as HH:MM", TextRole.Small, c.secondary, tag = "link-new-bad")
                        Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                            ActionLink("Create", "link-new-ok", make, enabled = editable && title.isNotBlank(), primary = true)
                            ActionLink("Cancel", "link-new-cancel", { open = false })
                        }
                    }
                }
            }
        }
    }
}

private val TABS = listOf(Role.NOTE to "Notes", Role.TASK to "Tasks", Role.EVENT to "Events", Role.CONTACT to "Contacts")

/**
 * The link search (LinkSearchScreen), under the strip: a search box and
 * Notes / Tasks / Events / Contacts. With no text it lists what can be
 * linked, most recently changed first (done tasks left out); with text,
 * the store's search hits. A hit picked links it at once (or, for Edit
 * link, replaces the link).
 */
@Composable
fun LinkSearchPanel(model: AppModel, search: LinkSearch, editable: Boolean) {
    val skin = LocalSkin.current
    val c = skin.colors
    var query by remember(search.forId, search.replacing) { mutableStateOf(search.query) }
    FieldGroup(if (search.replacing != null) "Edit link" else "Link existing", "link-search-panel") {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            TextBox(query, {
                query = it
                model.searchLinks(search.forId, it, search.role, search.replacing)
            }, "link-search", Modifier.weight(1f), "Search")
            ActionLink("Close", "link-search-close", { model.closeLinkSearch() })
        }
        Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            for ((role, label) in TABS) {
                ActionLink(label, "link-tab-$label", { model.searchLinks(search.forId, query, role, search.replacing) }, primary = search.role == role)
            }
        }
        if (model.linkHits.isEmpty()) Label(if (query.isBlank()) "Nothing to link" else "Nothing found", TextRole.Small, c.secondary)
        // The hits scroll under the box, which stays in view.
        if (model.linkHits.isNotEmpty()) ScrollPane(Modifier.fillMaxWidth().heightIn(max = HITS_MAX.dp).testTag("link-hits")) {
            for (hit in model.linkHits) {
                Label(
                    hit.title, TextRole.Detail, if (editable) c.link else c.faint, tag = "hit-${hit.title}",
                    modifier = Modifier.clickable(enabled = editable) {
                        val old = search.replacing
                        if (old != null) model.replaceLink(search.forId, old, hit.id) else model.linkExisting(search.forId, hit.id)
                    }.padding(vertical = 2.dp),
                )
            }
        }
    }
}

private val STAMP = DateTimeFormatter.ofPattern("yyyy-MM-dd HH:mm")

/** "Made ... · Changed ..." in this PC's time. */
fun madeAndChanged(item: Item, zone: ZoneId = ZoneId.systemDefault()): String {
    fun at(ms: Long) = STAMP.format(Instant.ofEpochMilli(ms).atZone(zone))
    return listOfNotNull(item.created.takeIf { it > 0 }?.let { "Made ${at(it)}" }, item.changed.takeIf { it > 0 }?.let { "Changed ${at(it)}" })
        .joinToString(" \u00B7 ")
}
