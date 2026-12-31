package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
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
import org.crosspda.hub.desktop.ProjectLine
import org.crosspda.hub.desktop.DraftProblem
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.SubtaskRow
import org.crosspda.hub.desktop.TASK_DUE_FIELD
import org.crosspda.hub.desktop.TASK_TIME_FIELD
import org.crosspda.hub.desktop.TaskDraft
import org.crosspda.hub.desktop.TaskHandle
import org.crosspda.hub.desktop.WEEKDAY_SHORT
import org.crosspda.hub.desktop.formatDate
import org.crosspda.hub.desktop.parseDate
import org.crosspda.hub.desktop.taskDraftProblem
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.ChecklistRow
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import org.crosspda.hub.desktop.ui.components.DateField
import org.crosspda.hub.desktop.ui.components.DialogTabs
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.TimeField
import org.crosspda.hub.desktop.ui.components.TitleBox
import org.crosspda.hub.desktop.ui.components.checkBoxSize
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.desktop.withTaskRepeat
import org.crosspda.hub.desktop.timedTask
import org.crosspda.hub.desktop.withTaskTime
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.weekdayOf
import java.time.LocalDate
import org.crosspda.hub.desktop.Row as ItemRow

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
    /** Every project, for the Projects row (6.4). */
    projects: List<ProjectLine> = emptyList(),
) {
    // The parent and subtasks are named in the open question as links are.
    val state = rememberDraft(base, linked + (listOfNotNull(facts.parent?.let { it.id to it.title }) + facts.subtasks.map { it.id to it.title })
        .map { (id, title) -> LinkedRow(id, title, Role.TASK) }, facts.isNew)
    val d = state.d
    var page by remember { mutableStateOf(0) }
    val titleFocus = remember { FocusRequester() }
    val boxes = remember { TypedBoxes() }
    fun ok() {
        // Text left in the "+ Tag" or "Add subtask" box: Save adds it (leaving the tag box does too).
        if (boxes.tag.isNotBlank()) state.d = state.d.copy(tags = withTag(state.d.tags, boxes.tag))
        if (boxes.subtask.isNotBlank()) state.d = state.d.copy(newSubtasks = state.d.newSubtasks + boxes.subtask.trim())
        boxes.tag = ""
        boxes.subtask = ""
        state.ok(saving, ::taskDraftProblem, onCancel, onOpen, onProblem = { page = 0 }) { onSave(state.d, state.openAfter, state.newAfter) }
    }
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
        typeLine = if (facts.isNew) "New task" else "Task",
        header = { TitleBox(d.title, { state.d = state.d.copy(title = it) }, "task-title", "Title", focusRequester = titleFocus) },
        // The Note tab shows a dot when there is a note, the Links tab how many links.
        tabs = DialogTabs(
            listOf("Task", "Note", "Links"), page, "task-page",
            badges = listOf(null, if (d.body.isNotBlank()) "" else null, d.links.size.takeIf { it > 0 }?.toString()),
        ) { page = it },
        // One height for every tab, so the card doesn't jump; the note fills it.
        fillHeight = true,
        scrollBody = page != NOTE_PAGE,
        typing = boxes.tag.isNotBlank() || boxes.subtask.isNotBlank(),
    ) {
        when (page) {
            0 -> TaskPage(d, facts, tagNames, open, state.problem, state.focusOf(TASK_DUE_FIELD), state.focusOf(TASK_TIME_FIELD), boxes, {
                DraftProjects(state, d.projects, d.newProjects, projects, onCancel, onOpen) { p, n -> state.d = state.d.copy(projects = p, newProjects = n) }
            }) {
                state.d = it
                state.problem = null
            }
            NOTE_PAGE -> TextBox(d.body, { state.d = state.d.copy(body = it) }, "task-body", Modifier.fillMaxWidth().weight(1f), "Note", fillHeight = true)
            else -> LinksEditor(d.links, state.names, hits, onSearch, open, { state.requestNew(it, onCancel, onNew) }) { row, add ->
                state.d = state.d.copy(links = changedLinks(state.d.links, state.names, row, add))
            }
        }
    }
}

/** The Note tab: its box fills the dialog's body. */
private const val NOTE_PAGE = 1

/** The weekday chips' width (D18). */
private const val WEEKDAY_CHIP_WIDTH = 40f

/** The dropdown's choices: Every week stands for On days too (its weekday chips say which days); Other only when the rule is one. */
private fun repeatItems(current: RepeatChoice): List<RepeatChoice> =
    if (current == RepeatChoice.Other) REPEAT_CHOICES + RepeatChoice.Other else REPEAT_CHOICES

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun TaskPage(
    d: TaskDraft, facts: TaskWindowFacts, tagNames: List<String>, open: (RecordId) -> Unit,
    problem: DraftProblem?, dueFocus: FocusRequester, timeFocus: FocusRequester, boxes: TypedBoxes, projectsRow: @Composable () -> Unit, change: (TaskDraft) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    val today = facts.today
    FieldGroup("Status", "task-status") {
        FieldRow("Done") {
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
        }
        FieldRow("Priority") {
            // One Tab stop: Left and Right change it. The segments keep the tags "priority-1" to "priority-5".
            // A priority outside 1-5 (made elsewhere) shows as the nearest and is kept until one is picked.
            Switch((1..5).map { "$it" }, (d.priority - 1).coerceIn(0, 4), "priority", firstTag = 1, oneStop = true, name = "Priority") {
                change(d.copy(priority = it + 1))
            }
        }
    }

    FieldGroup("When", "task-when") {
        FieldRow(if (facts.repeats && !d.timed) "Counts from" else "Due", "due-row") {
            DateField(
                d.due, { change(d.copy(due = it)) }, "task-due", localDate(today),
                problem = problem?.takeIf { it.field == TASK_DUE_FIELD }?.text, focusRequester = dueFocus, problemTag = "task-problem",
            )
            FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
                // The device's quick choices (design D40): Week today is the same weekday next week.
                Chip("Today", "due-today", enabled = today != 0) { change(d.copy(due = formatDate(today))) }
                Chip("Tomorrow", "due-tomorrow", enabled = today != 0) { change(d.copy(due = formatDate(addDays(today, 1)))) }
                Chip("Week today", "due-week", enabled = today != 0) { change(d.copy(due = formatDate(addDays(today, 7)))) }
                // A repeating task counts from its due date, so it can't lose it.
                // With a time it repeats from the start, so it can.
                Chip("No date", "due-none", enabled = (d.repeat == RepeatChoice.None || d.timed) && d.due.isNotEmpty()) { change(d.copy(due = "")) }
            }
        }
        val items = repeatItems(d.repeat)
        // On days is shown as Every week, with its days ticked below.
        val shownChoice = if (d.repeat == RepeatChoice.Weekdays) RepeatChoice.Weekly else d.repeat
        FieldRow("Repeat") {
            DropDown(
                items.map { it.label }, items.indexOf(shownChoice), "task-repeat",
                itemTags = items.map { "task-repeat-${it.name}" },
                // Only a different choice reaches here: the one shown picked again changes nothing (On days stays as ticked).
                onSelect = { i -> items[i].takeIf { it != RepeatChoice.Other }?.let { change(withTaskRepeat(d, it, 0, today)) } },
            )
            if (d.repeat == RepeatChoice.Other) Label("Repeats: ${facts.repeatRule} (made elsewhere; pick a choice to replace it)", TextRole.Small, c.secondary, tag = "task-rule")
        }
        if (d.repeat == RepeatChoice.Weekly || d.repeat == RepeatChoice.Weekdays) {
            FieldRow("On", "task-weekdays") {
                val from = parseDate(if (d.timed) d.timeDate else d.due) ?: today
                FlowRow(horizontalArrangement = Arrangement.spacedBy(skin.metrics.xsDp), verticalArrangement = gap) {
                    for ((i, name) in WEEKDAY_SHORT.withIndex()) {
                        val bit = 1 shl i
                        val on = if (d.repeat == RepeatChoice.Weekdays) d.weekdays and bit != 0 else from != 0 && weekdayOf(from) == i
                        Chip(name, "task-weekday-$name", ChipKind.Toggle, selected = on, enabled = from != 0, width = WEEKDAY_CHIP_WIDTH.dp) {
                            // From every week, the due date's own day stays ticked and this day is added (or is it).
                            val next = if (d.repeat == RepeatChoice.Weekdays) d.weekdays xor bit else (1 shl weekdayOf(from)) or bit
                            if (next != 0) change(withTaskRepeat(d, RepeatChoice.Weekdays, next, today))
                        }
                    }
                }
            }
        }
        if (facts.repeats && facts.next != 0 && !d.timed) {
            FieldRow("") {
                Label("Next due ${formatDate(facts.next)}. A repeating task keeps its date, so No date is off.", TextRole.Small, c.secondary, tag = "task-next")
            }
        }
        // A time makes the task also an event, one item on the calendar (tasks-without-notebooks D3).
        val timeProblem = problem?.takeIf { it.field == TASK_TIME_FIELD }?.text
        FieldRow("Time", "time-row") {
            if (!d.timed) {
                ActionLink("Add time", "task-time-add", { change(withTaskTime(d, today)) })
            } else {
                FlowRow(horizontalArrangement = gap, verticalArrangement = gap, itemVerticalAlignment = Alignment.Top) {
                    DateField(
                        d.timeDate, { change(d.copy(timeDate = it)) }, "task-time-date", localDate(parseDate(d.timeDate) ?: today),
                        problem = timeProblem, focusRequester = timeFocus, problemTag = "task-problem",
                    )
                    if (!d.timeAllDay) {
                        TimeField(d.timeStart, { change(d.copy(timeStart = it)) }, "task-time-start", name = "Start time")
                        TimeField(d.timeEnd, { change(d.copy(timeEnd = it)) }, "task-time-end", name = "End time")
                    }
                }
                Row(horizontalArrangement = gap, verticalAlignment = Alignment.CenterVertically) {
                    CheckLine("All day", d.timeAllDay, "task-time-allday") { on ->
                        change(if (on) d.copy(timeAllDay = true) else timedTask(d))
                    }
                    ActionLink("Remove time", "task-time-remove", { change(d.copy(timed = false)) })
                }
            }
        }
    }

    // Once the task exists or has a parent (a new task has no subtasks to show yet).
    if (!facts.isNew || facts.parent != null) {
        FieldGroup("Subtasks", "task-subtasks") {
            facts.parent?.let { p ->
                FieldRow("Subtask of") {
                    FlowRow(horizontalArrangement = gap, verticalArrangement = gap, itemVerticalAlignment = Alignment.CenterVertically) {
                        Label(p.title, TextRole.Detail, if (d.leaveParent) c.secondary else c.link, modifier = Modifier.clickable { open(p.id) }, tag = "parent-task")
                        // As the device's Remove from parent: a top-level task once Save saves it.
                        if (d.leaveParent) {
                            Label("removed on Save", TextRole.Small, c.secondary, tag = "parent-removed")
                            ActionLink("Undo", "parent-keep", { change(d.copy(leaveParent = false)) })
                        } else {
                            ActionLink("Remove from parent", "parent-remove", { change(d.copy(leaveParent = true)) })
                        }
                    }
                }
            }
            SubtaskList(d, facts.subtasks, open, boxes, change)
        }
    }

    FieldGroup("Organise", "task-organise") {
        FieldRow("Category and tags") { TagChips(d.tags, tagNames, boxes.tag, { boxes.tag = it }) { change(d.copy(tags = it)) } }
        projectsRow()
        FieldRow("Private") { CheckLine("Private item", d.isPrivate, "private") { change(d.copy(isPrivate = it)) } }
    }
}

/** [date] (YYYYMMDD; 0: none) as a local date, or the clock's today. */
internal fun localDate(date: Int): LocalDate =
    if (date == 0) LocalDate.now() else runCatching { LocalDate.of(date / 10000, date / 100 % 100, date % 100) }.getOrElse { LocalDate.now() }

/** What is typed in the Task tab's boxes but not yet added: Save adds it. */
class TypedBoxes {
    var tag by mutableStateOf("")
    var subtask by mutableStateOf("")
}

/**
 * The subtasks as a checklist: a tick (kept in the draft, written on Save;
 * none for a repeating subtask) and the title, which opens it; then the
 * subtasks added here, each with a remove mark; then the "Add subtask" box
 * (Enter adds a row). Ticks and new rows are changes: Esc asks first, Cancel
 * drops them.
 */
@Composable
private fun SubtaskList(d: TaskDraft, subtasks: List<SubtaskRow>, open: (RecordId) -> Unit, boxes: TypedBoxes, change: (TaskDraft) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
        for (s in subtasks) {
            val done = d.subtaskDone[s.id] ?: s.done
            ChecklistRow(
                s.title, "subtask-${s.title}", done,
                onCheck = if (s.repeats) null else { on -> change(d.copy(subtaskDone = if (on == s.done) d.subtaskDone - s.id else d.subtaskDone + (s.id to on))) },
                onOpen = { open(s.id) },
            )
        }
        for ((i, title) in d.newSubtasks.withIndex()) {
            ChecklistRow(title, "subtask-new-$i", false, onCheck = null, onOpen = null, onRemove = {
                change(d.copy(newSubtasks = d.newSubtasks.filterIndexed { n, _ -> n != i }))
            })
        }
        val add = {
            val title = boxes.subtask.trim()
            if (title.isNotEmpty()) change(d.copy(newSubtasks = d.newSubtasks + title))
            boxes.subtask = ""
        }
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
            Label("+", TextRole.Detail, c.secondary, modifier = Modifier.width(checkBoxSize()))
            TextBox(boxes.subtask, { boxes.subtask = it }, "subtask-add", Modifier.weight(1f), "Add subtask", onSubmit = add)
            Label("Enter adds", TextRole.Small, c.secondary)
        }
    }
    Label("Ticks and new subtasks are kept until Save; Cancel throws them away.", TextRole.Small, c.secondary, tag = "subtask-note")
}
