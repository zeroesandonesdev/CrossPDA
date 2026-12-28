package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.Row as ItemRow
import org.crosspda.hub.desktop.TaskColumn
import org.crosspda.hub.desktop.TaskHeaderSort
import org.crosspda.hub.desktop.TaskLine
import org.crosspda.hub.desktop.TaskOrder
import org.crosspda.hub.desktop.TaskRange
import org.crosspda.hub.desktop.TaskShow
import org.crosspda.hub.desktop.TaskView
import org.crosspda.hub.desktop.parentLines
import org.crosspda.hub.desktop.shortDate
import org.crosspda.hub.desktop.visibleLines
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckBox
import org.crosspda.hub.desktop.ui.components.EditWindow
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.LocalRowMuted
import org.crosspda.hub.desktop.ui.components.MenuItem
import org.crosspda.hub.desktop.ui.components.SortState
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.components.Table
import org.crosspda.hub.desktop.ui.components.TableColumn
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId

// The Tasks screen's table (design D7): done, priority, title, due,
// category and private lock; subtasks indented and collapsible; the
// Category, Show and due filters, Sort by and header sort; a right-click
// menu that acts on every selected row where that makes sense.

/** What the table shows. Rows are keyed by [TaskLine.key]; [selection] holds keys. */
class TasksData(
    val lines: List<TaskLine>,
    val view: TaskView,
    val categories: List<String>,
    val selection: Set<String>,
    val editable: Boolean,
    /** Something an edit did that the user should know, or null. */
    val notice: String?,
    /** The parent offered after its last subtask was ticked, or null. */
    val offer: ItemRow?,
)

class TasksActions(
    val select: (Set<String>) -> Unit,
    val open: (RecordId) -> Unit,
    /** The done box: a repeating row ticks its own date. */
    val tick: (TaskLine) -> Unit,
    val view: (TaskView) -> Unit,
    val cut: (List<TaskLine>) -> Unit,
    val copy: (List<TaskLine>) -> Unit,
    val paste: () -> Unit,
    val delete: (List<RecordId>) -> Unit,
    val newTask: () -> Unit,
    val newSubtask: (RecordId) -> Unit,
    /** Change category asked for these tasks (the frame shows [ChangeCategoryWindow]). */
    val changeCategory: (List<RecordId>) -> Unit,
    /** Mark done on the rows picked that can be ticked, each on its own date. */
    val markDone: (List<TaskLine>) -> Unit,
    val dismissNotice: () -> Unit,
    val offerDone: (RecordId) -> Unit,
    val offerLeave: () -> Unit,
)

/** The header columns that sort, by column index. */
private val SORT_COLUMNS = listOf(TaskColumn.Done, TaskColumn.Priority, TaskColumn.Title, TaskColumn.Due, TaskColumn.Category)

/** A row's tag ("row-<title>", "-missed" for a repeating task's missed date), so tests and tools find it by title. */
fun taskRowTag(line: TaskLine): String = "row-${line.title}" + if (line.missed) "-missed" else ""

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun TasksPanel(data: TasksData, actions: TasksActions, modifier: Modifier = Modifier, filters: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    var collapsed by remember { mutableStateOf(emptySet<RecordId>()) }
    val parents = parentLines(data.lines)
    val shown = visibleLines(data.lines, collapsed)
    fun picked(): List<TaskLine> = shown.filter { it.key in data.selection }
    val view = data.view
    Column(modifier.fillMaxSize().padding(skin.metrics.mDp), verticalArrangement = gap) {
        // [filters] reports a focused filter box as typing, so the frame's keys leave it alone.
        FlowRow(filters, horizontalArrangement = gap, verticalArrangement = gap, itemVerticalAlignment = Alignment.CenterVertically) {
            Label("Category", TextRole.Detail, c.secondary)
            CategoryChooser(view.category, data.categories, "task-category") { actions.view(view.copy(category = it)) }
            Label("Show", TextRole.Detail, c.secondary)
            Switch(TaskShow.entries.map { it.label }, view.show.ordinal, "task-show") { actions.view(view.copy(show = TaskShow.entries[it])) }
            Switch(TaskRange.entries.map { it.label }, view.range.ordinal, "task-range") { actions.view(view.copy(range = TaskRange.entries[it])) }
            Label("Sort by", TextRole.Detail, c.secondary)
            SortChooser(view) { actions.view(view.copy(order = it, header = null)) }
        }
        data.offer?.let { parent ->
            FlowRow(horizontalArrangement = gap, verticalArrangement = gap, itemVerticalAlignment = Alignment.CenterVertically) {
                Label("All subtasks of \"${parent.title}\" are done. Mark it done too?", TextRole.Detail, c.secondary, tag = "parent-offer")
                ActionLink("Mark done", "parent-done", { actions.offerDone(parent.id) }, enabled = data.editable)
                ActionLink("Leave open", "parent-leave", actions.offerLeave)
            }
        }
        data.notice?.let { notice ->
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
                Label(notice, TextRole.Detail, c.secondary, tag = "edit-notice", modifier = Modifier.weight(1f, fill = false))
                ActionLink("OK", "notice-ok", actions.dismissNotice)
            }
        }
        val columns = listOf(
            TableColumn<TaskLine>("\u2713", widthDp = 32f) { line ->
                CheckBox(line.done, taskRowTag(line).replaceFirst("row-", "task-check-")) {
                    if (data.editable && line.tickable) actions.tick(line)
                }
            },
            TableColumn("P", widthDp = 32f) { line -> Cell(line.priority.toString()) },
            TableColumn("Task", weight = 1f) { line ->
                Spacer(Modifier.width(skin.metrics.lDp * line.depth))
                if (line.id in parents) {
                    val folded = line.id in collapsed
                    Box(
                        Modifier.clickable { collapsed = if (folded) collapsed - line.id else collapsed + line.id }
                            .padding(end = skin.metrics.xsDp),
                    ) {
                        Label(if (folded) "\u25B8" else "\u25BE", TextRole.Detail, c.secondary, tag = "task-fold-${line.title}")
                    }
                }
                Cell(line.title, tag = taskRowTag(line))
            },
            TableColumn("Due", widthDp = 90f) { line ->
                if (line.due != 0) Cell(shortDate(line.due) + if (line.missed) " (missed)" else "", if (line.missed) c.today else null)
            },
            TableColumn("Category", widthDp = 110f) { line -> Cell(line.category) },
            TableColumn("", widthDp = 28f, sortable = false) { line ->
                if (line.locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
            },
        )
        val sort = view.header?.let { SortState(SORT_COLUMNS.indexOf(it.column), it.ascending) }
        Table(
            rows = shown,
            key = { it.key },
            columns = columns,
            selection = data.selection,
            onSelectionChange = actions.select,
            tag = "tasks",
            modifier = Modifier.weight(1f).fillMaxWidth(),
            sort = sort,
            onSort = { s -> SORT_COLUMNS.getOrNull(s.column)?.let { actions.view(view.copy(header = TaskHeaderSort(it, s.ascending))) } },
            onOpen = { actions.open(it.id) },
            menu = { _ ->
                val rows = picked()
                val ids = rows.map { it.id }.distinct()
                val one = ids.singleOrNull()
                val edit = data.editable
                listOf(
                    MenuItem("Cut", edit && rows.isNotEmpty()) { actions.cut(rows) },
                    MenuItem("Copy", rows.isNotEmpty()) { actions.copy(rows) },
                    MenuItem("Paste", edit) { actions.paste() },
                    MenuItem("Delete", edit && rows.isNotEmpty()) { actions.delete(ids) },
                    MenuItem("New task", edit) { actions.newTask() },
                    MenuItem("New subtask", edit && one != null) { one?.let(actions.newSubtask) },
                    MenuItem("Edit", one != null) { one?.let(actions.open) },
                    MenuItem("Change category", edit && ids.isNotEmpty()) { actions.changeCategory(ids) },
                    MenuItem("Mark done", edit && rows.any { !it.done && it.tickable }) { actions.markDone(rows.filter { !it.done && it.tickable }) },
                )
            },
            jumpText = { it.title },
            muted = { it.done },
        )
        if (data.lines.isEmpty()) Label("No tasks here", TextRole.Detail, c.faint)
    }
}

/** A cell's text, tagged [tag] when given. */
@Composable
private fun Cell(text: String, color: androidx.compose.ui.graphics.Color? = null, tag: String? = null) {
    val c = LocalSkin.current.colors
    Label(text, TextRole.Detail, color ?: if (LocalRowMuted.current) c.faint else c.text, maxLines = 1, tag = tag)
}

/** Sort by: a click opens the orders ("task-sort-<order>"); a header sort shows as "Column". */
@Composable
private fun SortChooser(view: TaskView, onPick: (TaskOrder) -> Unit) {
    val skin = LocalSkin.current
    var choosing by remember { mutableStateOf(false) }
    Column {
        ActionLink((view.header?.let { "Column" } ?: view.order.label) + "  \u25BE", "task-sort", { choosing = !choosing })
        if (choosing) {
            Column(Modifier.padding(top = skin.metrics.xsDp)) {
                for (o in TaskOrder.entries) {
                    ActionLink(o.label, "task-sort-${o.name}", { onPick(o); choosing = false }, primary = view.header == null && view.order == o)
                }
            }
        }
    }
}

/**
 * Change category for the selected tasks: a click on a category, No
 * category, or a new name typed and OK ("change-category-<name>",
 * "change-category-none", "change-category-new").
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ChangeCategoryWindow(categories: List<String>, onPick: (String) -> Unit, onCancel: () -> Unit) {
    val skin = LocalSkin.current
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    var typed by remember { mutableStateOf("") }
    EditWindow(
        title = "Change category", dirty = false, tag = "change-category",
        onOk = { if (typed.isNotBlank()) onPick(typed.trim()) else onCancel() },
        onCancel = onCancel,
        okLabel = "OK",
    ) {
        Label("Subtasks follow their task's category, as on the device. Other tags go: an item has one category.", TextRole.Small, skin.colors.faint)
        FlowRow(Modifier.width(EDIT_PAGE_WIDTH.dp), horizontalArrangement = gap, verticalArrangement = gap) {
            for (name in categories) ActionLink(name, "change-category-$name", { onPick(name) })
            ActionLink("No category", "change-category-none", { onPick("") })
        }
        TextBox(typed, { typed = it }, "change-category-new", Modifier.width(EDIT_DATE_WIDTH.dp * 2), "New category", onSubmit = { if (typed.isNotBlank()) onPick(typed.trim()) })
    }
}
