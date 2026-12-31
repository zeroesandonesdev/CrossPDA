package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.NoticeBar
import java.net.URI
import java.nio.file.Paths
import androidx.compose.runtime.remember
import androidx.compose.foundation.draganddrop.dragAndDropTarget
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.draganddrop.DragAndDropEvent
import androidx.compose.ui.draganddrop.DragAndDropTarget
import androidx.compose.ui.draganddrop.DragData
import androidx.compose.ui.draganddrop.dragData
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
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
@OptIn(ExperimentalComposeUiApi::class)
@Composable
fun NotePane(model: AppModel, view: Boolean, onView: (Boolean) -> Unit, onLink: (String) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val item = model.selected
    // Files dropped on a note are attached to it (pim-projects D8), saved at once as the strip is.
    val dropTarget = remember(model) { FileDrop(model) }
    dropTarget.note = item?.takeIf { it.has(Role.NOTE) && model.editable }?.id
    Column(
        Modifier.fillMaxSize()
            .dragAndDropTarget(shouldStartDragAndDrop = { e -> dropTarget.note != null && e.dragData() is DragData.FilesList }, target = dropTarget)
            .padding(skin.metrics.lDp + skin.metrics.xsDp).testTag("editor"),
    ) {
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

/** The pane's notices: a parent whose subtasks are all done, and the last edit's note, as the other screens show them. */
@Composable
private fun Notices(model: AppModel) {
    model.parentOffer?.let { parent ->
        MessageBar("All subtasks of \"${parent.title}\" are done. Mark it done too?", "parent-offer", MessageKind.Question) {
            ActionLink("Mark done", "parent-done", { model.markParentDone(parent.id) }, enabled = model.editable)
            ActionLink("Leave open", "parent-leave", { model.leaveParentOpen() })
        }
    }
    model.editNotice?.let { NoticeBar(it) { model.dismissNotice() } }
}

/** The note pane's drop target: dropped files are attached to [note] (null: not a note, or read-only). */
@OptIn(ExperimentalComposeUiApi::class)
private class FileDrop(private val model: AppModel) : DragAndDropTarget {
    var note: RecordId? = null

    override fun onDrop(event: DragAndDropEvent): Boolean {
        val id = note ?: return false
        val files = event.dragData() as? DragData.FilesList ?: return false
        val paths = dropPaths(files.readFiles())
        if (paths.isEmpty()) return false
        model.attachFiles(id, paths)
        return true
    }
}

/**
 * The paths of dropped files' URIs. Paths.get reads every form the system
 * gives, a Windows share's (file://server/share/a.pdf) included; where it
 * can't (a share's URI on Linux), the share keeps its server: //server/share/a.pdf.
 * A "localhost" server is this computer.
 * URIs that aren't files are left out. Folders stay in: attaching says they can't be attached.
 */
fun dropPaths(uris: List<String>): List<String> = uris.mapNotNull { text ->
    var uri = runCatching { URI(text) }.getOrNull() ?: return@mapNotNull null
    if (uri.scheme?.lowercase() != "file") return@mapNotNull null
    // file://localhost/a.pdf is this computer's /a.pdf.
    if (uri.authority.equals("localhost", ignoreCase = true)) uri = runCatching { URI("file", null, uri.path, null) }.getOrNull() ?: return@mapNotNull null
    runCatching { Paths.get(uri).toString() }.getOrNull()
        ?: uri.path?.let { path -> uri.authority?.takeIf { it.isNotEmpty() }?.let { "//$it$path" } ?: path }
}
