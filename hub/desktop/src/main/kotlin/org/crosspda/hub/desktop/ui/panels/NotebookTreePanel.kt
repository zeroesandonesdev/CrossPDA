package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.ScrollPane
import org.crosspda.hub.desktop.ui.components.rowSurface
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.isSecondaryPressed
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.IntOffset
import org.crosspda.hub.desktop.NotebookRow
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.DropTargets
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MenuItem
import org.crosspda.hub.desktop.ui.components.PopupMenu
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.dropTarget
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId

// The Notes screen's notebook tree (design D9): All notes, then the store's
// notebooks nested as on the device. A notebook with notebooks inside opens
// and closes (remembered in the options). Right-click: New notebook, New
// notebook inside, Rename, Move, Move up, Delete; only an empty notebook that
// isn't the default can be deleted, as on the device. Notes dragged from the
// list drop onto a notebook ([drop]).

class NotebookTreeData(
    val notebooks: List<NotebookRow>,
    /** The notebook shown; null: All notes. */
    val shown: RecordId?,
    val defaultNotebook: RecordId,
    /** Collapsed notebooks, as record IDs in hex. */
    val collapsed: Set<String>,
    val editable: Boolean,
    val drop: DropTargets<RecordId>,
)

class NotebookTreeActions(
    val show: (RecordId?) -> Unit,
    val toggle: (RecordId) -> Unit,
    val create: (name: String, parent: RecordId) -> Unit,
    val rename: (RecordId, String) -> Unit,
    val moveUp: (RecordId) -> Unit,
    val moveTo: (id: RecordId, parent: RecordId) -> Unit,
    val delete: (RecordId) -> Unit,
)

/** What the box under the tree is doing. */
private sealed interface TreeEdit {
    data class New(val parent: RecordId) : TreeEdit
    data class Rename(val id: RecordId) : TreeEdit
    data class Move(val id: RecordId) : TreeEdit
    data class Refused(val name: String) : TreeEdit
}

/** The notebooks [id] can move under: not itself or one inside it. */
fun moveTargets(notebooks: List<NotebookRow>, id: RecordId): List<NotebookRow> {
    val below = HashSet<RecordId>().apply { add(id) }
    for (nb in notebooks) if (nb.parent in below) below += nb.id // tree order: parents come first
    return notebooks.filter { it.id !in below }
}

/** The rows shown: none inside a collapsed notebook. */
fun visibleNotebooks(notebooks: List<NotebookRow>, collapsed: Set<String>): List<NotebookRow> {
    val hidden = HashSet<RecordId>()
    return notebooks.filter { nb ->
        val inside = nb.parent in hidden
        if (inside || nb.id.toString() in collapsed) hidden += nb.id
        !inside
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun NotebookTreePanel(data: NotebookTreeData, actions: NotebookTreeActions, modifier: Modifier = Modifier, foot: @Composable ColumnScope.() -> Unit = {}) {
    val skin = LocalSkin.current
    val c = skin.colors
    var edit by remember { mutableStateOf<TreeEdit?>(null) }
    var name by remember { mutableStateOf("") }
    var menu by remember { mutableStateOf<Pair<NotebookRow, IntOffset>?>(null) }
    val byId = data.notebooks.associateBy { it.id }

    fun startNew(parent: RecordId) {
        edit = TreeEdit.New(parent)
        name = ""
    }

    fun startRename(id: RecordId) {
        edit = TreeEdit.Rename(id)
        name = byId[id]?.name.orEmpty()
    }

    fun delete(nb: NotebookRow) {
        if (nb.empty && nb.id != data.defaultNotebook) actions.delete(nb.id) else edit = TreeEdit.Refused(nb.name)
    }

    Column(modifier.fillMaxSize().background(c.sidebar)) {
        ScrollPane(Modifier.weight(1f), contentModifier = Modifier.padding(vertical = skin.metrics.sDp)) {
            Box(Modifier.padding(horizontal = skin.metrics.mDp, vertical = skin.metrics.sDp)) {
                Label("Notebooks", TextRole.Small, c.secondary, bold = true)
            }
            TreeLine("All notes", data.shown == null, 0, null, "notebook-all", hover = false, onClick = { actions.show(null) })
            for (nb in visibleNotebooks(data.notebooks, data.collapsed)) {
                val open = nb.id.toString() !in data.collapsed
                TreeLine(
                    nb.name, data.shown == nb.id, nb.depth, if (nb.leaf) null else open, "notebook-${nb.name}",
                    hover = data.drop.hover == nb.id,
                    modifier = Modifier.dropTarget(data.drop, nb.id),
                    onToggle = { actions.toggle(nb.id) },
                    onMenu = { at -> menu = nb to at },
                    onClick = { actions.show(nb.id) },
                ) {
                    // In the line, so the menu opens where it was clicked.
                    menu?.takeIf { it.first.id == nb.id }?.let { (_, at) ->
                        val e = data.editable
                        PopupMenu(
                            listOf(
                                MenuItem("New notebook", e) { startNew(RecordId.ZERO) },
                                MenuItem("New notebook inside", e) { startNew(nb.id) },
                                MenuItem("Rename", e) { startRename(nb.id) },
                                MenuItem("Move", e) { edit = TreeEdit.Move(nb.id) },
                                MenuItem("Move up", e) { actions.moveUp(nb.id) },
                                MenuItem("Delete", e && nb.id != data.defaultNotebook) { delete(nb) },
                            ),
                            at, "notebook",
                        ) { menu = null }
                    }
                }
            }
        }
        Column(Modifier.fillMaxWidth().padding(skin.metrics.mDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            val shown = data.shown?.let { byId[it] }
            FlowRow(horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
                ActionLink("+ Notebook", "notebook-new", { startNew(data.shown ?: RecordId.ZERO) }, enabled = data.editable)
                if (shown != null) {
                    ActionLink("Rename", "notebook-rename", { startRename(shown.id) }, enabled = data.editable)
                    ActionLink("Up", "notebook-up", { actions.moveUp(shown.id) }, enabled = data.editable)
                    if (shown.id != data.defaultNotebook) ActionLink("Delete", "notebook-delete", { delete(shown) }, enabled = data.editable)
                }
            }
            when (val e = edit) {
                is TreeEdit.New, is TreeEdit.Rename -> {
                    val done = {
                        if (name.isNotBlank()) {
                            if (e is TreeEdit.New) actions.create(name, e.parent) else actions.rename((e as TreeEdit.Rename).id, name)
                            edit = null
                        }
                    }
                    val inside = (e as? TreeEdit.New)?.parent?.let { byId[it] }
                    if (inside != null) Label("Inside ${inside.name}", TextRole.Caption, c.secondary)
                    TextBox(name, { name = it }, "notebook-name", Modifier.fillMaxWidth(), if (e is TreeEdit.New) "New notebook" else "Name", enabled = data.editable, onSubmit = done)
                    Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
                        ActionLink("OK", "notebook-ok", done, enabled = data.editable && name.isNotBlank(), primary = true)
                        ActionLink("Cancel", "notebook-cancel", { edit = null })
                    }
                }
                is TreeEdit.Move -> {
                    Label("Move ${byId[e.id]?.name.orEmpty()} to", TextRole.Caption, c.secondary)
                    TreeLine("Top level", false, 0, null, "move-to-top", hover = false, onClick = { actions.moveTo(e.id, RecordId.ZERO); edit = null })
                    for (t in moveTargets(data.notebooks, e.id)) {
                        TreeLine(t.name, false, t.depth, null, "move-to-${t.name}", hover = false, onClick = { actions.moveTo(e.id, t.id); edit = null })
                    }
                    ActionLink("Cancel", "notebook-cancel", { edit = null })
                }
                is TreeEdit.Refused -> {
                    Label("Only an empty notebook can be deleted: move or delete what is in ${e.name} first.", TextRole.Caption, c.secondary, tag = "notebook-delete-refused")
                    ActionLink("OK", "notebook-cancel", { edit = null })
                }
                null -> {}
            }
            foot()
        }
    }
}

/** One line of the tree. [open]: null for a notebook with nothing inside, else whether it is open. */
@Composable
private fun TreeLine(
    text: String, selected: Boolean, depth: Int, open: Boolean?, tag: String, hover: Boolean,
    modifier: Modifier = Modifier, onToggle: () -> Unit = {}, onMenu: ((IntOffset) -> Unit)? = null, onClick: () -> Unit,
    menu: @Composable () -> Unit = {},
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val menuAt by rememberUpdatedState(onMenu)
    // A drag over the line (hover) shows the drop colour; otherwise the list row look.
    val back = if (hover) Modifier.background(c.accentSoft) else rowSurface(selected)
    Row(
        modifier.fillMaxWidth().then(back)
            .pointerInput(Unit) {
                awaitPointerEventScope {
                    while (true) {
                        val ev = awaitPointerEvent()
                        val open = menuAt ?: continue
                        if (ev.type == PointerEventType.Press && ev.buttons.isSecondaryPressed) {
                            val p = ev.changes.first().position
                            open(IntOffset(p.x.toInt(), p.y.toInt()))
                            ev.changes.forEach { it.consume() }
                        }
                    }
                }
            }
            .clickable(onClick = onClick)
            .padding(start = skin.metrics.sDp + (skin.metrics.lDp + skin.metrics.xsDp) * depth, top = skin.metrics.sDp, bottom = skin.metrics.sDp, end = skin.metrics.sDp)
            .testTag(tag),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Box(Modifier.width(skin.metrics.lDp + skin.metrics.xsDp)) {
            if (open != null) {
                Box(Modifier.clickable(onClick = onToggle).testTag("$tag-toggle")) {
                    Label(if (open) "\u25BE" else "\u25B8", TextRole.Small, c.secondary)
                }
            }
        }
        Label(text, TextRole.Body, bold = selected, maxLines = 1)
        menu()
    }
}
