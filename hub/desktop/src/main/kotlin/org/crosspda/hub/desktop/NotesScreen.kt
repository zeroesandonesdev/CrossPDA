package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.ActionButton
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.testTag
import org.crosspda.hub.desktop.ui.components.DropTargets
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.panels.NoteListActions
import org.crosspda.hub.desktop.ui.panels.NoteListData
import org.crosspda.hub.desktop.ui.panels.NoteListPanel
import org.crosspda.hub.desktop.ui.panels.NotebookTreeActions
import org.crosspda.hub.desktop.ui.panels.NotebookTreeData
import org.crosspda.hub.desktop.ui.panels.NotebookTreePanel
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role

// The Notes screen's three panels (design D9), fed from the model: the
// notebook tree, the note list and the note pane. Notes edit in place (no
// edit window): the pane is the hub-sync 9.2 editor, with a View that renders
// the Markdown.

/** The notebook tree. */
@Composable
fun NotebookColumn(model: AppModel, opts: AppOptions, drop: DropTargets<RecordId>) {
    val data = NotebookTreeData(model.notebooks, model.notebook, model.defaultNotebook, opts.settings.collapsedNotebooks, model.editable, drop)
    val actions = NotebookTreeActions(
        show = { model.show(Section.Notes, it) },
        toggle = { id ->
            val key = id.toString()
            val now = opts.settings.collapsedNotebooks
            opts.save(opts.settings.copy(collapsedNotebooks = if (key in now) now - key else now + key))
        },
        create = { name, parent -> model.createNotebook(name, parent) },
        rename = { id, name -> model.renameNotebook(id, name) },
        moveUp = { model.moveNotebookUp(it) },
        moveTo = { id, parent -> model.moveNotebookTo(id, parent) },
        delete = { model.deleteNotebook(it) },
    )
    NotebookTreePanel(data, actions)
}

/** The note list; opening a note shows it in Edit. */
@Composable
fun NoteList(model: AppModel, drop: DropTargets<RecordId>, filters: Modifier, onOpen: () -> Unit) {
    val shown = model.notebook?.let { id -> model.notebooks.firstOrNull { it.id == id }?.name }
    val data = NoteListData(model.noteLines, model.selected?.id, model.noteQuery, shown, model.editable, drop)
    val actions = NoteListActions(
        select = { model.select(it) },
        open = { model.select(it); onOpen() },
        lookUp = { model.lookUpNotes(it) },
        newNote = { model.createItem(Role.NOTE) },
        move = { id, up -> model.moveNote(id, up) },
        moveBefore = { id, before -> model.moveNoteBefore(id, before) },
        moveToNotebook = { id, nb -> model.setNotebook(id, nb) },
    )
    NoteListPanel(data, actions, filters = filters)
}

/**
 * The selected note (design D9, mock-up views e and l): the info strip
 * ([NoteStrip]) and its line of dates, any notices, the title with View |
 * Edit at its right (Edit when a note is picked; Ctrl+E switches), the
 * Markdown buttons and the body filling the rest of the height. Read-only
 * while a sync runs.
 */
@Composable
fun NotePane(model: AppModel, view: Boolean, onView: (Boolean) -> Unit, onLink: (String) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val item = model.selected
    Column(Modifier.fillMaxSize().padding(skin.metrics.lDp + skin.metrics.xsDp).testTag("editor")) {
        if (item == null) {
            Label("Select a note", TextRole.Body, c.faint)
            return@Column
        }
        TextEditor(
            model, item, true, view = view, onEditRequest = { onView(false) }, onLink = onLink,
            header = { saving ->
                NoteStrip(model, item, saving)
                Notices(model)
            },
            titleEnd = { Switch(listOf("View", "Edit"), if (view) 0 else 1, "note-mode") { onView(it == 0) } },
        )
    }
}

/** The pane's notices: a parent whose subtasks are all done, and the last edit's note. */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun Notices(model: AppModel) {
    val skin = LocalSkin.current
    val c = skin.colors
    model.parentOffer?.let { parent ->
        FlowRow(verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp), horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
            Box(Modifier.testTag("parent-offer")) { Label("All subtasks of \"${parent.title}\" are done. Mark it done too?", TextRole.Detail, c.secondary) }
            ActionButton("Mark done", "parent-done", model.editable) { model.markParentDone(parent.id) }
            ActionButton("Leave open", "parent-leave") { model.leaveParentOpen() }
        }
    }
    model.editNotice?.let { notice ->
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
            Box(Modifier.testTag("edit-notice")) { Label(notice, TextRole.Detail, c.secondary) }
            ActionButton("OK", "notice-ok") { model.dismissNotice() }
        }
    }
}
