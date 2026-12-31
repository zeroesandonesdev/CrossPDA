package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.LocalFind
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.rowLegible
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
import org.crosspda.hub.desktop.ProjectFilter
import org.crosspda.hub.desktop.ProjectLine
import org.crosspda.hub.desktop.parentLines
import org.crosspda.hub.desktop.shortDate
import org.crosspda.hub.desktop.visibleLines
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.NoticeBar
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
    /** Every project, for the Project filter (pim-projects 6.8). */
    val projects: List<ProjectLine> = emptyList(),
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

/** The Look up box's width, in dp (as Contacts'). */
private const val TASK_LOOKUP_WIDTH = 200f

/** The header columns that sort, by column index. */
private val SORT_COLUMNS = listOf(TaskColumn.Done, TaskColumn.Priority, TaskColumn.Title, TaskColumn.Due, TaskColumn.Category)

/** The Project filter's drop-down: All projects, No project, then every project by name ("task-project-<id>"). */
@Composable
private fun ProjectChooser(current: ProjectFilter, projects: List<ProjectLine>, onPick: (ProjectFilter) -> Unit) {
    val choices = listOf(ProjectFilter.All, ProjectFilter.None) + projects.map { ProjectFilter.One(it.id) }
    fun label(f: ProjectFilter) = when (f) {
        ProjectFilter.All -> "All projects"
        ProjectFilter.None -> "No project"
        is ProjectFilter.One -> projects.firstOrNull { it.id == f.id }?.title ?: "All projects"
    }
    val tags = choices.map { f ->
        when (f) {
            ProjectFilter.All -> "task-project-all"
            ProjectFilter.None -> "task-project-none"
            is ProjectFilter.One -> "task-project-${f.id}"
        }
    }
    DropDown(choices.map(::label), choices.indexOf(current), "task-project", { onPick(choices[it]) }, shown = label(current), itemTags = tags)
}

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
            // Each label wraps with its control, never apart from it.
            Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
                Label("Category", TextRole.Detail, c.secondary)
                CategoryChooser(view.category, data.categories, "task-category") { actions.view(view.copy(category = it)) }
            }
            Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
                Label("Show", TextRole.Detail, c.secondary)
                Switch(TaskShow.entries.map { it.label }, view.show.ordinal, "task-show") { actions.view(view.copy(show = TaskShow.entries[it])) }
            }
            Switch(TaskRange.entries.map { it.label }, view.range.ordinal, "task-range") { actions.view(view.copy(range = TaskRange.entries[it])) }
            Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
                Label("Sort by", TextRole.Detail, c.secondary)
                SortChooser(view) { actions.view(view.copy(order = it, header = null)) }
            }
            // After Sort by, so the filters already there keep their places (D17: a filter beside Category on the device).
            Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
                Label("Project", TextRole.Detail, c.secondary)
                ProjectChooser(view.project, data.projects) { actions.view(view.copy(project = it)) }
            }
            // Starts from the model's text, so the box and the table agree when the screen comes back.
            var query by remember { mutableStateOf(view.query) }
            TextBox(
                query, { query = it; actions.view(view.copy(query = it)) }, "task-lookup", Modifier.width(TASK_LOOKUP_WIDTH.dp), "Look up",
                selectAllOn = LocalFind.current.asked,
            )
        }
        data.offer?.let { parent ->
            MessageBar("All subtasks of \"${parent.title}\" are done. Mark it done too?", "parent-offer", MessageKind.Question) {
                ActionLink("Mark done", "parent-done", { actions.offerDone(parent.id) }, enabled = data.editable)
                ActionLink("Leave open", "parent-leave", actions.offerLeave)
            }
        }
        data.notice?.let { NoticeBar(it, actions.dismissNotice) }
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
                if (line.due != 0) Cell(shortDate(line.due) + if (line.missed) " (missed)" else "", if (line.missed) rowLegible(c.today, c.background) else null)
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

/** Sort by: a dropdown of the orders ("task-sort-<order>"); a header sort shows as "Column", with no order chosen. */
@Composable
private fun SortChooser(view: TaskView, onPick: (TaskOrder) -> Unit) {
    DropDown(
        TaskOrder.entries.map { it.label }, if (view.header == null) view.order.ordinal else -1, "task-sort",
        { onPick(TaskOrder.entries[it]) },
        shown = view.header?.let { "Column" }, itemTags = TaskOrder.entries.map { "task-sort-${it.name}" },
    )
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
        FieldGroup("Category", "change-category-chips") {
            FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
                for (name in categories) Chip(name, "change-category-$name", onClick = { onPick(name) })
                Chip("No category", "change-category-none", onClick = { onPick("") })
            }
            Label("Subtasks follow their task's category, as on the device. Other tags go: an item has one category.", TextRole.Small, skin.colors.secondary)
        }
        FieldGroup("New category", "change-category-new-group") {
            FieldRow("Name") {
                TextBox(typed, { typed = it }, "change-category-new", Modifier.width(EDIT_DATE_WIDTH.dp * 2), "New category", onSubmit = { if (typed.isNotBlank()) onPick(typed.trim()) })
            }
        }
    }
}
