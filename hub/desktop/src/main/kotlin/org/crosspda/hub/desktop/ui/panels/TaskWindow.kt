package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.ScrollPane
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.NotebookRow
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.Row as ItemRow
import org.crosspda.hub.desktop.SubtaskRow
import org.crosspda.hub.desktop.TaskDraft
import org.crosspda.hub.desktop.TaskHandle
import org.crosspda.hub.desktop.WEEKDAY_SHORT
import org.crosspda.hub.desktop.formatDate
import org.crosspda.hub.desktop.parseDate
import org.crosspda.hub.desktop.taskDraftProblem
import org.crosspda.hub.desktop.TASK_DUE_FIELD
import org.crosspda.hub.desktop.DraftProblem
import org.crosspda.hub.desktop.withTaskRepeat
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.Tabs
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.weekdayOf

// The task edit window (design D10): every field the record format has for
// a task, edited as a draft. OK hands the draft back; Cancel leaves the task
// as it was. A repeating task is never done itself: its date due (the missed
// one, else the next) is ticked or skipped, as on the device.

/** What the window shows about the task besides the draft: as the read that opened it saw it. */
class TaskWindowFacts(
    val repeatRule: String,
    /** A repeating task's latest missed date and next date, 0 for none. */
    val missed: Int,
    val next: Int,
    val repeats: Boolean,
    val parent: ItemRow?,
    val subtasks: List<SubtaskRow>,
    val today: Int,
    /** A new task, not yet in the store: OK makes it, and there is nothing to move to Trash. */
    val isNew: Boolean = false,
)

/**
 * The window over task [base] (its values when the window opened). As the
 * event window: [linked] names [base]'s links, [hits] is what the link
 * search found; OK during a sync saves once it ends; [onSave] gets the draft
 * and an item to open once it is saved; the window stays until the model
 * closes it. The parent and subtasks open like links (asked first when
 * changes are typed).
 */
@Composable
fun TaskWindow(
    base: TaskDraft,
    facts: TaskWindowFacts,
    tagNames: List<String>,
    notebooks: List<NotebookRow>,
    linked: List<LinkedRow>,
    hits: List<LinkedRow>,
    editable: Boolean,
    saving: Boolean,
    saveProblem: String?,
    onSearch: (String, Int) -> Unit,
    onSave: (TaskDraft, RecordId?, LinkRequest?) -> Unit,
    onCancel: () -> Unit,
    onOpen: (RecordId) -> Unit,
    onNew: (LinkRequest) -> Unit,
    onDelete: () -> Unit,
) {
    val skin = LocalSkin.current
    // The parent and subtasks are named in the open question as links are.
    val state = rememberDraft(base, linked + (listOfNotNull(facts.parent?.let { it.id to it.title }) + facts.subtasks.map { it.id to it.title })
        .map { (id, title) -> LinkedRow(id, title, Role.TASK) }, facts.isNew)
    val d = state.d
    var page by remember { mutableStateOf(0) }
    val titleFocus = remember { FocusRequester() }
    fun ok() = state.ok(saving, ::taskDraftProblem, onCancel, onOpen, onProblem = { page = 0 }) { onSave(state.d, state.openAfter, state.newAfter) }
    val open = { id: RecordId -> state.requestOpen(id, onCancel, onOpen) }
    DraftWindow(
        initialFocus = titleFocus,
        title = "Task",
        tag = "task-window",
        noun = "task",
        state = state,
        editable = editable,
        saving = saving,
        saveProblem = saveProblem,
        onOk = { ok() },
        onCancel = onCancel,
        onOpen = onOpen,
        onNew = onNew,
        footerStart = { if (!facts.isNew) ActionLink("Move to Trash", "task-delete", onDelete, enabled = editable && !saving) },
        top = { TextBox(d.title, { state.d = state.d.copy(title = it) }, "task-title", Modifier.width(EDIT_PAGE_WIDTH.dp), "Title", focusRequester = titleFocus) },
    ) {
        Tabs(listOf("Task", "Note", "Links"), page, "task-page") { page = it }
        ScrollPane(
            Modifier.width(EDIT_PAGE_WIDTH.dp).heightIn(max = EDIT_PAGE_HEIGHT.dp),
            verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
        ) {
            when (page) {
                0 -> TaskPage(d, facts, tagNames, notebooks, open, state.problem, state.focusOf(TASK_DUE_FIELD)) { state.d = it; state.problem = null }
                1 -> TextBox(d.body, { state.d = state.d.copy(body = it) }, "task-body", Modifier.width(EDIT_PAGE_WIDTH.dp), "Note", lines = 12)
                else -> LinksEditor(d.links, state.names, hits, onSearch, open, { state.requestNew(it, onCancel, onNew) }) { row, add ->
                    state.d = state.d.copy(links = changedLinks(state.d.links, state.names, row, add))
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun TaskPage(
    d: TaskDraft, facts: TaskWindowFacts, tagNames: List<String>, notebooks: List<NotebookRow>, open: (RecordId) -> Unit,
    problem: DraftProblem?, dueFocus: FocusRequester, change: (TaskDraft) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    val today = facts.today
    if (facts.repeats) {
        // As the device: Done completes the missed date if there is one, else the next; Skip passes the missed one over.
        val target = if (facts.missed != 0) facts.missed else facts.next
        if (target == 0) {
            Label("This repeat has no more dates", TextRole.Detail, c.secondary)
        } else {
            CheckLine("Done for ${formatDate(target)}", d.handle == TaskHandle.Done, "task-done") {
                change(d.copy(handle = if (it) TaskHandle.Done else TaskHandle.None))
            }
        }
        if (facts.missed != 0) {
            CheckLine("Skip ${formatDate(facts.missed)}", d.handle == TaskHandle.Skip, "task-skip") {
                change(d.copy(handle = if (it) TaskHandle.Skip else TaskHandle.None))
            }
        }
    } else {
        CheckLine("Done", d.done, "task-done") { change(d.copy(done = it)) }
    }

    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        Label(if (facts.repeats) "Counts from" else "Due", TextRole.Detail, c.secondary, modifier = Modifier.width(80.dp))
        TextBox(
            d.due, { change(d.copy(due = it)) }, "task-due", Modifier.width(EDIT_DATE_WIDTH.dp), "YYYY-MM-DD",
            problem = problem?.field == TASK_DUE_FIELD, focusRequester = dueFocus,
        )
    }
    FieldProblem(problem, TASK_DUE_FIELD, "task", indent = 80.dp + skin.metrics.sDp)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        // The device's quick choices (design D40): Week today is the same weekday next week.
        ActionLink("Today", "due-today", { change(d.copy(due = formatDate(today))) }, enabled = today != 0)
        ActionLink("Tomorrow", "due-tomorrow", { change(d.copy(due = formatDate(addDays(today, 1)))) }, enabled = today != 0)
        ActionLink("Week today", "due-week", { change(d.copy(due = formatDate(addDays(today, 7)))) }, enabled = today != 0)
        // A repeating task counts from its due date, so it can't lose it.
        ActionLink("No due date", "due-none", { change(d.copy(due = "")) }, enabled = d.repeat == RepeatChoice.None && d.due.isNotEmpty())
    }
    if (facts.repeats && facts.next != 0) Label("Next due ${formatDate(facts.next)}", TextRole.Small, c.faint, tag = "task-next")

    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        Label("Priority", TextRole.Detail, c.secondary, modifier = Modifier.width(80.dp))
        for (n in 1..5) ActionLink("$n", "priority-$n", { change(d.copy(priority = n)) }, primary = d.priority == n)
    }

    Label("Repeat", TextRole.Detail, bold = true)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        for (choice in REPEAT_CHOICES) {
            ActionLink(choice.label, "task-repeat-${choice.name}", { change(withTaskRepeat(d, choice, 0, today)) }, primary = d.repeat == choice)
        }
    }
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        Label("On days", TextRole.Detail, c.secondary)
        val from = parseDate(d.due) ?: today
        for ((i, name) in WEEKDAY_SHORT.withIndex()) {
            val on = d.repeat == RepeatChoice.Weekdays && d.weekdays and (1 shl i) != 0
            ActionLink(name, "task-weekday-$name", {
                // From another repeat, the due date's own day stays ticked and this day is added (or is it).
                val next = if (d.repeat == RepeatChoice.Weekdays) d.weekdays xor (1 shl i) else (1 shl weekdayOf(from)) or (1 shl i)
                if (next != 0) change(withTaskRepeat(d, RepeatChoice.Weekdays, next, today))
            }, enabled = from != 0, primary = on)
        }
    }
    if (d.repeat == RepeatChoice.Other) Label("Repeats: ${facts.repeatRule} (made elsewhere; pick a choice to replace it)", TextRole.Small, c.faint)

    facts.parent?.let { p ->
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
            Label("Subtask of", TextRole.Detail, c.secondary, modifier = Modifier.width(80.dp))
            Label(p.title, TextRole.Detail, if (d.leaveParent) c.faint else c.link, modifier = Modifier.clickable { open(p.id) }, tag = "parent-task")
            // As the device's Remove from parent: a top-level task once OK saves it.
            if (d.leaveParent) {
                Label("removed on OK", TextRole.Small, c.faint, tag = "parent-removed")
                ActionLink("Undo", "parent-keep", { change(d.copy(leaveParent = false)) })
            } else {
                ActionLink("Remove from parent", "parent-remove", { change(d.copy(leaveParent = true)) })
            }
        }
    }
    if (facts.subtasks.isNotEmpty()) {
        Label("Subtasks", TextRole.Detail, bold = true)
        for (s in facts.subtasks) {
            Label(
                (if (s.done) "\u2713 " else "\u25CB ") + s.title, TextRole.Detail, if (s.done) c.faint else c.link,
                modifier = Modifier.clickable { open(s.id) }, tag = "subtask-${s.title}",
            )
        }
    }

    NotebookField(d.notebook, notebooks) { change(d.copy(notebook = it)) }
    TagsEditor(d.tags, tagNames) { change(d.copy(tags = it)) }
    CheckLine("Private", d.isPrivate, "private") { change(d.copy(isPrivate = it)) }
}
