package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.LocalFind
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import org.crosspda.hub.desktop.NoteLine
import org.crosspda.hub.desktop.sortNotes
import org.crosspda.hub.desktop.ui.components.legibleText
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.Cell
import org.crosspda.hub.desktop.ui.components.DropTargets
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MenuItem
import org.crosspda.hub.desktop.ui.components.RowDrag
import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.dropTarget
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId

// The Notes list (design D9): Title, Changed and Category, sorted by a header
// click or in the notebook's own order (Move up / Move down, or dragging a
// note onto another in the same notebook). Look up searches the notebook
// shown, or every note. A note dragged onto a notebook in the tree moves
// there.

class NoteListData(
    val lines: List<NoteLine>,
    val selected: RecordId?,
    val query: String,
    /** The notebook shown, for "in <name>"; null: All notes. */
    val notebookName: String?,
    val editable: Boolean,
    /** The tree's notebooks, to drop a note on. */
    val notebooks: DropTargets<RecordId>,
)

class NoteListActions(
    val select: (RecordId) -> Unit,
    val open: (RecordId) -> Unit,
    val lookUp: (String) -> Unit,
    val newNote: () -> Unit,
    val move: (id: RecordId, up: Boolean) -> Unit,
    val moveBefore: (id: RecordId, before: RecordId) -> Unit,
    val moveToNotebook: (id: RecordId, notebook: RecordId) -> Unit,
)

@Composable
fun NoteListPanel(data: NoteListData, actions: NoteListActions, modifier: Modifier = Modifier, filters: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    var sort by remember { mutableStateOf<SortState?>(null) }
    val rows = sortNotes(data.lines, sort)
    // Rows to drop a note before, in the notebook's own order.
    val rowTargets = remember { DropTargets<RecordId>() }
    var overRow by remember { mutableStateOf<RecordId?>(null) }
    val custom = sort == null
    Column(modifier.fillMaxSize().padding(skin.metrics.mDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
        Row(filters.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
            // Starts from the model's text, so the box and the list agree when the screen comes back.
            var query by remember { mutableStateOf(data.query) }
            TextBox(query, { query = it; actions.lookUp(it) }, "note-lookup", Modifier.weight(1f), if (data.notebookName == null) "Look up in all notes" else "Look up in ${data.notebookName}", selectAllOn = LocalFind.current.asked)
        }
        Row(Modifier.weight(1f)) {
            val columns = listOf(
                TableColumn<NoteLine>("Title", weight = 1f) { line ->
                    Label(line.title, TextRole.Detail, if (overRow == line.id) legibleText(c.accent, c.selected, c) else c.text, maxLines = 1, tag = "row-${line.title}")
                },
                TableColumn("Changed", widthDp = 96f) { line -> Cell(line.changedText) },
                TableColumn("Category", widthDp = 80f) { line -> Cell(line.category) },
            )
            fun hoverAt(p: Offset) {
                data.notebooks.hover = data.notebooks.at(p)
                overRow = if (custom) rowTargets.at(p) else null
            }
            fun endDrag() {
                data.notebooks.hover = null
                overRow = null
            }
            Table(
                rows = rows,
                key = { it.id },
                columns = columns,
                selection = setOfNotNull(data.selected),
                // Never cleared from here: a note made private with a PIN stays open after it leaves the list.
                onSelectionChange = { sel -> sel.lastOrNull()?.let { actions.select(it) } },
                tag = "item-list",
                modifier = Modifier.weight(1f).fillMaxSize(),
                sort = sort,
                onSort = { sort = it },
                onOpen = { actions.open(it.id) },
                menu = { line ->
                    val same = { other: NoteLine -> other.notebook == line.notebook }
                    val inNotebook = data.lines.filter(same)
                    val at = inNotebook.indexOfFirst { it.id == line.id }
                    listOf(
                        MenuItem("Move up", data.editable && custom && at > 0) { actions.move(line.id, true) },
                        MenuItem("Move down", data.editable && custom && at in 0 until inNotebook.size - 1) { actions.move(line.id, false) },
                    )
                },
                jumpText = { it.title },
                rowModifier = { line -> Modifier.dropTarget(rowTargets, line.id) },
                drag = if (!data.editable) null else RowDrag(
                    move = { _, p -> hoverAt(p) },
                    drop = { line, p ->
                        val nb = data.notebooks.at(p)
                        val before = if (custom) rowTargets.at(p) else null
                        endDrag()
                        when {
                            nb != null && nb != line.notebook -> actions.moveToNotebook(line.id, nb)
                            // Only within its own notebook: the order is the notebook's. Dropped on a note below, it goes after it.
                            before != null && before != line.id && data.lines.any { it.id == before && it.notebook == line.notebook } -> {
                                val order = data.lines.filter { it.notebook == line.notebook }.map { it.id }
                                val to = order.indexOf(before)
                                val target = if (order.indexOf(line.id) < to) order.getOrNull(to + 1) ?: RecordId.ZERO else before
                                actions.moveBefore(line.id, target)
                            }
                        }
                    },
                    cancel = ::endDrag,
                ),
            )
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
            ActionLink("New note", "new-item", actions.newNote, enabled = data.editable)
            if (!custom) ActionLink("Notebook order", "note-order", { sort = null })
        }
        if (data.lines.isEmpty()) Label(if (data.query.isBlank()) "No notes" else "No note matches", TextRole.Detail, c.faint)
    }
}
