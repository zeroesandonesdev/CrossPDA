package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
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
import org.crosspda.hub.desktop.ALARM_CHOICES
import org.crosspda.hub.desktop.EventDraft
import org.crosspda.hub.desktop.EventField
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.NotebookRow
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.WEEKDAY_SHORT
import org.crosspda.hub.desktop.alarmLabel
import org.crosspda.hub.desktop.draftProblem
import org.crosspda.hub.desktop.parseDate
import org.crosspda.hub.desktop.seriesWideChanged
import org.crosspda.hub.desktop.shortDay
import org.crosspda.hub.desktop.timedDraft
import org.crosspda.hub.desktop.toggledWeekdays
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import org.crosspda.hub.desktop.ui.components.DateField
import org.crosspda.hub.desktop.ui.components.DialogTabs
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.TimeField
import org.crosspda.hub.desktop.ui.components.TitleBox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.desktop.withStartDate
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.weekdayOf

// The event edit window (design D10): every field the record format has for
// an event, edited as a draft. Save hands the draft back with the dates it is
// for; Cancel leaves the event as it was. A repeating event opened on one
// date asks on Save, as the device does: Only this date or All dates (Only is
// not offered when repeat, private, tags or links changed, which belong to
// every date). Links are part of the draft too: saved on Save, gone on Cancel.

/**
 * The window over event [base] (its values when the window opened).
 * [occurrence]: the date of a repeating event it was opened on, 0 otherwise;
 * [repeatRule] is the rule shown for Other; [timeZone] the zone its times are in;
 * [today] (YYYYMMDD) the model's today, the month a date picker opens on.
 * [linked] names the items in [base]'s links; [hits] is what the link search
 * ([onSearch]: text and role) found. While a sync runs ([editable] false) Save
 * still saves: the save waits for the sync to end, as every edit does;
 * Delete waits for the sync. [onSave] gets the draft, the date it is only
 * for (0: the whole event) and an item to open once it is saved; the window
 * stays until the model closes it, showing [saveProblem] if nothing could be
 * saved. Opening a linked item with changes typed asks first ([onOpen]).
 */
@Composable
fun EventWindow(
    base: EventDraft,
    occurrence: Int,
    repeatRule: String,
    timeZone: String,
    today: Int,
    tagNames: List<String>,
    /** The notebooks for its Notebook row; empty for a task with a time, which shows none. */
    notebooks: List<NotebookRow>,
    linked: List<LinkedRow>,
    hits: List<LinkedRow>,
    editable: Boolean,
    saving: Boolean,
    saveProblem: String?,
    onSearch: (String, Int) -> Unit,
    onSave: (EventDraft, Int, RecordId?, LinkRequest?) -> Unit,
    onCancel: () -> Unit,
    onOpen: (RecordId) -> Unit,
    onNew: (LinkRequest) -> Unit,
    onDeleteDate: () -> Unit,
    onDeleteAll: () -> Unit,
    /** Every project, for the Projects row (6.4). */
    projects: List<ProjectLine> = emptyList(),
) {
    val state = rememberDraft(base, linked)
    val d = state.d
    var page by remember { mutableStateOf(0) }
    val titleFocus = remember { FocusRequester() }
    val boxes = remember { TypedBoxes() }
    /** The end date was typed: it no longer follows the start date. */
    var endTyped by remember { mutableStateOf(false) }
    /** Save was pressed on a repeating event's date: which dates? */
    var asking by remember { mutableStateOf(false) }
    val seriesWide = seriesWideChanged(base, d)
    fun save(only: Int) {
        asking = false
        onSave(state.d, only, state.openAfter, state.newAfter)
    }
    fun ok() {
        // Text left in the "+ Tag" box: Save adds it (leaving the box does too).
        if (boxes.tag.isNotBlank()) state.d = state.d.copy(tags = withTag(state.d.tags, boxes.tag))
        boxes.tag = ""
        state.ok(saving, ::draftProblem, onCancel, onOpen, onProblem = { page = 0 }) {
            if (occurrence != 0) asking = true else save(0)
        }
    }
    DraftWindow(
        initialFocus = titleFocus,
        title = "Event",
        tag = "event-window",
        noun = "event",
        state = state,
        editable = editable,
        saving = saving,
        saveProblem = saveProblem,
        onOk = { ok() },
        onCancel = onCancel,
        onOpen = onOpen,
        onNew = onNew,
        okEnabled = !asking,
        footerStart = {
            if (occurrence != 0) {
                ActionLink("Delete this date", "delete-only", onDeleteDate, enabled = editable && !saving)
                ActionLink("Delete all dates", "delete-all", onDeleteAll, enabled = editable && !saving)
            } else {
                ActionLink("Move to Trash", "event-delete", onDeleteAll, enabled = editable && !saving)
            }
        },
        typeLine = if (occurrence != 0) "Event \u00B7 repeats" else "Event",
        header = { TitleBox(d.title, { state.d = state.d.copy(title = it) }, "event-title", "Title", focusRequester = titleFocus) },
        // The Note tab shows a dot when there is a note, the Links tab how many links.
        tabs = DialogTabs(
            listOf("Event", "Note", "Links"), page, "event-page",
            badges = listOf(null, if (d.body.isNotBlank()) "" else null, d.links.size.takeIf { it > 0 }?.toString()),
        ) { page = it },
        // One height for every tab, so the card doesn't jump; the note fills it.
        fillHeight = true,
        scrollBody = page != NOTE_PAGE,
        typing = boxes.tag.isNotBlank(),
        question = {
            if (asking) {
                MessageBar(
                    "This event repeats. Save the changes for:", "scope-text", MessageKind.Question,
                    note = if (seriesWide) "Repeat, private, tags, links, notebook and projects belong to every date." else null, noteTag = "scope-why",
                ) {
                    ActionLink("Only ${shortDay(occurrence)}", "scope-only", { save(occurrence) }, enabled = !seriesWide)
                    ActionLink("All dates", "scope-all", { save(0) }, primary = true)
                    ActionLink("Back", "scope-back", { asking = false; state.openAfter = null; state.newAfter = null })
                }
            }
        },
    ) {
        when (page) {
            0 -> EventPage(d, base, repeatRule, timeZone, today, tagNames, notebooks, endTyped, { endTyped = true }, state, boxes, {
                DraftProjects(state, d.projects, d.newProjects, projects, onCancel, onOpen) { p, n -> state.d = state.d.copy(projects = p, newProjects = n) }
            }) {
                state.d = it
                state.problem = null
            }
            NOTE_PAGE -> TextBox(d.body, { state.d = state.d.copy(body = it) }, "event-body", Modifier.fillMaxWidth().weight(1f), "Note", fillHeight = true)
            else -> LinksEditor(d.links, state.names, hits, onSearch, { state.requestOpen(it, onCancel, onOpen) }, { state.requestNew(it, onCancel, onNew) }) { row, add ->
                state.d = state.d.copy(links = changedLinks(state.d.links, state.names, row, add))
            }
        }
    }
}

/** The Note tab: its box fills the dialog's body. */
private const val NOTE_PAGE = 1

/** The weekday chips' width (D18), as the Task dialog's. */
private const val WEEKDAY_CHIP_WIDTH = 40f

/** The dropdown's choices: Every week stands for On days too (its weekday chips say which days); Other only when the rule is one. */
private fun repeatItems(current: RepeatChoice): List<RepeatChoice> =
    if (current == RepeatChoice.Other) REPEAT_CHOICES + RepeatChoice.Other else REPEAT_CHOICES

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun EventPage(
    d: EventDraft, base: EventDraft, repeatRule: String, timeZone: String, todayDate: Int, tagNames: List<String>, notebooks: List<NotebookRow>,
    endTyped: Boolean, onEndTyped: () -> Unit, state: DraftState<EventDraft>, boxes: TypedBoxes, projectsRow: @Composable () -> Unit,
    change: (EventDraft) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    val today = localDate(todayDate)
    fun problemAt(field: String) = state.problem?.takeIf { it.field == field }?.text
    FieldGroup("When", "event-when") {
        FieldRow("All day") {
            CheckLine("All day", d.allDay, "event-allday") { on -> change(if (on) d.copy(allDay = true) else timedDraft(d)) }
        }
        FieldRow("Starts") {
            Row(horizontalArrangement = gap, verticalAlignment = Alignment.Top) {
                // The end date follows the start, keeping the length, until it is typed itself.
                DateField(
                    d.date, { change(withStartDate(d, base, it, endTyped)) }, "event-date", today,
                    problem = problemAt(EventField.DATE), focusRequester = state.focusOf(EventField.DATE), problemTag = "event-problem",
                )
                if (!d.allDay) {
                    TimeField(
                        d.start, { change(d.copy(start = it)) }, "event-start", name = "Start time",
                        problem = problemAt(EventField.START), focusRequester = state.focusOf(EventField.START), problemTag = "event-problem",
                    )
                }
            }
        }
        FieldRow("Ends") {
            Row(horizontalArrangement = gap, verticalAlignment = Alignment.Top) {
                DateField(
                    d.endDate, { onEndTyped(); change(d.copy(endDate = it)) }, "event-end-date", today,
                    problem = problemAt(EventField.END_DATE), focusRequester = state.focusOf(EventField.END_DATE), problemTag = "event-problem",
                )
                if (!d.allDay) {
                    TimeField(
                        d.end, { change(d.copy(end = it)) }, "event-end", name = "End time",
                        problem = problemAt(EventField.END), focusRequester = state.focusOf(EventField.END), problemTag = "event-problem",
                    )
                }
            }
        }
        if (timeZone.isNotEmpty() && !d.allDay) FieldRow("") { Label("Times in $timeZone", TextRole.Small, c.secondary, tag = "event-zone") }
        val items = repeatItems(d.repeat)
        // On days is shown as Every week, with its days ticked below.
        val shownChoice = if (d.repeat == RepeatChoice.Weekdays) RepeatChoice.Weekly else d.repeat
        FieldRow("Repeat") {
            DropDown(
                items.map { it.label }, items.indexOf(shownChoice), "event-repeat",
                itemTags = items.map { "repeat-${it.name}" },
                // Only a different choice reaches here: the one shown picked again changes nothing (On days stays as ticked).
                onSelect = { i -> items[i].takeIf { it != RepeatChoice.Other }?.let { change(d.copy(repeat = it, weekdays = 0)) } },
            )
            if (d.repeat == RepeatChoice.Other) Label("Repeats: $repeatRule (made elsewhere; pick a choice to replace it)", TextRole.Small, c.secondary, tag = "event-rule")
        }
        if (d.repeat == RepeatChoice.Weekly || d.repeat == RepeatChoice.Weekdays) {
            FieldRow("On", "event-weekdays") {
                val start = parseDate(d.date) ?: parseDate(base.date) ?: 0
                FlowRow(horizontalArrangement = Arrangement.spacedBy(skin.metrics.xsDp), verticalArrangement = gap) {
                    for ((i, name) in WEEKDAY_SHORT.withIndex()) {
                        val on = if (d.repeat == RepeatChoice.Weekdays) d.weekdays and (1 shl i) != 0 else start != 0 && weekdayOf(start) == i
                        Chip(name, "weekday-$name", ChipKind.Toggle, selected = on, enabled = start != 0, width = WEEKDAY_CHIP_WIDTH.dp) {
                            // From every week, the start's own day stays ticked and this day is added.
                            val next = toggledWeekdays(d, i, start)
                            if (next != 0) change(d.copy(repeat = RepeatChoice.Weekdays, weekdays = next))
                        }
                    }
                }
            }
        }
    }

    FieldGroup("Reminders", "event-reminders") {
        FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
            for (m in (ALARM_CHOICES + base.alarms + d.alarms).distinct().sorted()) {
                val on = m in d.alarms
                Chip(alarmLabel(m), "alarm-$m", ChipKind.Toggle, selected = on, tick = true) {
                    change(d.copy(alarms = if (on) d.alarms - m else d.alarms + m))
                }
            }
        }
    }

    FieldGroup("Where", "event-where") {
        FieldRow("Location") { TextBox(d.location, { change(d.copy(location = it)) }, "event-location", Modifier.fillMaxWidth()) }
    }

    FieldGroup("Organise", "event-organise") {
        // A task with a time is in no notebook (tasks-without-notebooks D1): [notebooks] is empty for it.
        if (notebooks.isNotEmpty()) FieldRow("Notebook") { NotebookDropDown(d.notebook, notebooks) { change(d.copy(notebook = it)) } }
        FieldRow("Category and tags") { TagChips(d.tags, tagNames, boxes.tag, { boxes.tag = it }) { change(d.copy(tags = it)) } }
        projectsRow()
        FieldRow("Private") { CheckLine("Private item", d.isPrivate, "private") { change(d.copy(isPrivate = it)) } }
    }
}
