package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.ScrollPane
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
import org.crosspda.hub.desktop.ALARM_CHOICES
import org.crosspda.hub.desktop.LinkRequest
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.NotebookRow
import org.crosspda.hub.desktop.withStartDate
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.desktop.EventDraft
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.WEEKDAY_SHORT
import org.crosspda.hub.desktop.alarmLabel
import org.crosspda.hub.desktop.dayTitle
import org.crosspda.hub.desktop.draftProblem
import org.crosspda.hub.desktop.EventField
import org.crosspda.hub.desktop.timedDraft
import org.crosspda.hub.desktop.parseDate
import org.crosspda.hub.desktop.seriesWideChanged
import org.crosspda.hub.desktop.toggledWeekdays
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.Tabs
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// The event edit window (design D10): every field the record format has for
// an event, edited as a draft. OK hands the draft back with the dates it is
// for; Cancel leaves the event as it was. A repeating event opened on one
// date asks on OK, as the device does: Only this date or All dates (Only is
// not offered when repeat, private, tags or links changed, which belong to
// every date). Links are part of the draft too: saved on OK, gone on Cancel.

private const val TIME_WIDTH = 70f

/**
 * The window over event [base] (its values when the window opened).
 * [occurrence]: the date of a repeating event it was opened on, 0 otherwise;
 * [repeatRule] is the rule shown for Other; [timeZone] the zone its times are in.
 * [linked] names the items in [base]'s links; [hits] is what the link search
 * ([onSearch]: text and role) found. While a sync runs ([editable] false) OK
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
    tagNames: List<String>,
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
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val state = rememberDraft(base, linked)
    val d = state.d
    var page by remember { mutableStateOf(0) }
    val titleFocus = remember { FocusRequester() }
    /** The end date was typed: it no longer follows the start date. */
    var endTyped by remember { mutableStateOf(false) }
    /** OK was pressed on a repeating event's date: which dates? */
    var asking by remember { mutableStateOf(false) }
    val seriesWide = seriesWideChanged(base, d)
    fun save(only: Int) {
        asking = false
        onSave(state.d, only, state.openAfter, state.newAfter)
    }
    fun ok() = state.ok(saving, ::draftProblem, onCancel, onOpen, onProblem = { page = 0 }) {
        if (occurrence != 0) asking = true else save(0)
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
        top = {
            TextBox(d.title, { state.d = state.d.copy(title = it) }, "event-title", Modifier.width(EDIT_PAGE_WIDTH.dp), "Title", focusRequester = titleFocus)
            if (asking) {
                Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    Label("This event repeats. Save the changes for:", TextRole.Detail, bold = true, tag = "scope-text")
                    Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                        ActionLink("Only ${dayTitle(occurrence)}", "scope-only", { save(occurrence) }, enabled = !seriesWide)
                        ActionLink("All dates", "scope-all", { save(0) }, primary = true)
                        ActionLink("Back", "scope-back", { asking = false; state.openAfter = null; state.newAfter = null })
                    }
                    if (seriesWide) Label("Repeat, private, tags, links and notebook belong to every date.", TextRole.Small, c.faint, tag = "scope-why")
                }
            }
        },
    ) {
        Tabs(listOf("Event", "Note", "Links"), page, "event-page") { page = it }
        ScrollPane(
            Modifier.width(EDIT_PAGE_WIDTH.dp).heightIn(max = EDIT_PAGE_HEIGHT.dp),
            verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
        ) {
            when (page) {
                0 -> {
                    EventPage(d, base, repeatRule, timeZone, tagNames, endTyped, { endTyped = true }, state) { state.d = it; state.problem = null }
                    NotebookField(d.notebook, notebooks) { state.d = state.d.copy(notebook = it); state.problem = null }
                }
                1 -> TextBox(d.body, { state.d = state.d.copy(body = it) }, "event-body", Modifier.width(EDIT_PAGE_WIDTH.dp), "Note", lines = 12)
                else -> LinksEditor(d.links, state.names, hits, onSearch, { state.requestOpen(it, onCancel, onOpen) }, { state.requestNew(it, onCancel, onNew) }) { row, add ->
                    state.d = state.d.copy(links = changedLinks(state.d.links, state.names, row, add))
                }
            }
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun EventPage(
    d: EventDraft, base: EventDraft, repeatRule: String, timeZone: String, tagNames: List<String>,
    endTyped: Boolean, onEndTyped: () -> Unit, state: DraftState<EventDraft>, change: (EventDraft) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    CheckLine("All day", d.allDay, "event-allday") { on ->
        change(if (on) d.copy(allDay = true) else timedDraft(d))
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        Label("Starts", TextRole.Detail, c.secondary, modifier = Modifier.width(60.dp))
        // The end date follows the start, keeping the length, until it is typed itself.
        TextBox(
            d.date, { change(withStartDate(d, base, it, endTyped)) }, "event-date", Modifier.width(EDIT_DATE_WIDTH.dp), "YYYY-MM-DD",
            problem = state.problemAt(EventField.DATE), focusRequester = state.focusOf(EventField.DATE),
        )
        if (!d.allDay) {
            TextBox(
                d.start, { change(d.copy(start = it)) }, "event-start", Modifier.width(TIME_WIDTH.dp), "HH:MM",
                problem = state.problemAt(EventField.START), focusRequester = state.focusOf(EventField.START),
            )
        }
    }
    val indent = 60.dp + skin.metrics.sDp
    FieldProblem(state.problem, EventField.DATE, "event", indent)
    FieldProblem(state.problem, EventField.START, "event", indent)
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        Label("Ends", TextRole.Detail, c.secondary, modifier = Modifier.width(60.dp))
        TextBox(
            d.endDate, { onEndTyped(); change(d.copy(endDate = it)) }, "event-end-date", Modifier.width(EDIT_DATE_WIDTH.dp), "YYYY-MM-DD",
            problem = state.problemAt(EventField.END_DATE), focusRequester = state.focusOf(EventField.END_DATE),
        )
        if (!d.allDay) {
            TextBox(
                d.end, { change(d.copy(end = it)) }, "event-end", Modifier.width(TIME_WIDTH.dp), "HH:MM",
                problem = state.problemAt(EventField.END), focusRequester = state.focusOf(EventField.END),
            )
        }
    }
    FieldProblem(state.problem, EventField.END_DATE, "event", indent)
    FieldProblem(state.problem, EventField.END, "event", indent)
    if (timeZone.isNotEmpty() && !d.allDay) Label("Times in $timeZone", TextRole.Small, c.faint, tag = "event-zone")
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        Label("Location", TextRole.Detail, c.secondary, modifier = Modifier.width(60.dp))
        TextBox(d.location, { change(d.copy(location = it)) }, "event-location", Modifier.width(300.dp))
    }

    Label("Repeat", TextRole.Detail, bold = true)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        for (choice in REPEAT_CHOICES) {
            ActionLink(choice.label, "repeat-${choice.name}", { change(d.copy(repeat = choice, weekdays = 0)) }, primary = d.repeat == choice)
        }
    }
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        Label("On days", TextRole.Detail, c.secondary)
        val start = parseDate(d.date) ?: parseDate(base.date) ?: 0
        for ((i, name) in WEEKDAY_SHORT.withIndex()) {
            val on = d.repeat == RepeatChoice.Weekdays && d.weekdays and (1 shl i) != 0
            ActionLink(name, "weekday-$name", {
                val next = toggledWeekdays(d, i, start)
                if (next != 0) change(d.copy(repeat = RepeatChoice.Weekdays, weekdays = next))
            }, enabled = start != 0, primary = on)
        }
    }
    if (d.repeat == RepeatChoice.Other) Label("Repeats: $repeatRule (made elsewhere; pick a choice to replace it)", TextRole.Small, c.faint)

    Label("Reminders", TextRole.Detail, bold = true)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        for (m in (ALARM_CHOICES + base.alarms + d.alarms).distinct().sorted()) {
            val on = m in d.alarms
            ActionLink(alarmLabel(m), "alarm-$m", { change(d.copy(alarms = if (on) d.alarms - m else d.alarms + m)) }, primary = on)
        }
    }

    TagsEditor(d.tags, tagNames) { change(d.copy(tags = it)) }
    CheckLine("Private", d.isPrivate, "private") { change(d.copy(isPrivate = it)) }
}
