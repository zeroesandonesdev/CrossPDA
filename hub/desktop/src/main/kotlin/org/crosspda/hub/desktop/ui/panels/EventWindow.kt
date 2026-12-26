package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.clickable
import androidx.compose.runtime.mutableStateMapOf
import org.crosspda.hub.desktop.ALARM_CHOICES
import org.crosspda.hub.desktop.LinkedRow
import org.crosspda.hub.desktop.roleLabel
import org.crosspda.hub.desktop.withStartDate
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.desktop.EventDraft
import org.crosspda.hub.desktop.RepeatChoice
import org.crosspda.hub.desktop.WEEKDAY_SHORT
import org.crosspda.hub.desktop.alarmLabel
import org.crosspda.hub.desktop.dayTitle
import org.crosspda.hub.desktop.draftProblem
import org.crosspda.hub.desktop.timedDraft
import org.crosspda.hub.desktop.parseDate
import org.crosspda.hub.desktop.seriesWideChanged
import org.crosspda.hub.desktop.toggledWeekdays
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.EditWindow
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

private const val PAGE_WIDTH = 440f
private const val PAGE_HEIGHT = 400f
private const val DATE_WIDTH = 110f
private const val TIME_WIDTH = 70f

/** The repeat choices offered as buttons (On days has its own row; Other is only shown). */
private val REPEAT_CHOICES = listOf(
    RepeatChoice.None, RepeatChoice.Daily, RepeatChoice.Weekly, RepeatChoice.Fortnightly, RepeatChoice.Monthly, RepeatChoice.Yearly,
)

/** The link search's tabs: what can be linked. */
private val LINK_TABS = listOf(Role.NOTE to "Notes", Role.TASK to "Tasks", Role.EVENT to "Events", Role.CONTACT to "Contacts")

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
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun EventWindow(
    base: EventDraft,
    occurrence: Int,
    repeatRule: String,
    timeZone: String,
    tagNames: List<String>,
    linked: List<LinkedRow>,
    hits: List<LinkedRow>,
    editable: Boolean,
    saving: Boolean,
    saveProblem: String?,
    onSearch: (String, Int) -> Unit,
    onSave: (EventDraft, Int, RecordId?) -> Unit,
    onCancel: () -> Unit,
    onOpen: (RecordId) -> Unit,
    onDeleteDate: () -> Unit,
    onDeleteAll: () -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    var d by remember { mutableStateOf(base) }
    var page by remember { mutableStateOf(0) }
    var problem by remember { mutableStateOf<String?>(null) }
    /** The end date was typed: it no longer follows the start date. */
    var endTyped by remember { mutableStateOf(false) }
    /** OK was pressed on a repeating event's date: which dates? */
    var asking by remember { mutableStateOf(false) }
    /** A linked item to open, asked about because changes are typed. */
    var openAsk by remember { mutableStateOf<RecordId?>(null) }
    /** The item to open once the draft is saved. */
    var openAfter by remember { mutableStateOf<RecordId?>(null) }
    val names = remember { mutableStateMapOf<RecordId, LinkedRow>().apply { linked.forEach { put(it.id, it) } } }
    val seriesWide = seriesWideChanged(base, d)
    fun save(only: Int) {
        asking = false
        onSave(d, only, openAfter)
    }
    fun ok() {
        if (saving) return
        problem = draftProblem(d)
        when {
            problem != null -> {
                page = 0
                openAfter = null
            }
            d == base -> {
                onCancel()
                openAfter?.let(onOpen)
            }
            occurrence != 0 -> asking = true
            else -> save(0)
        }
    }
    // A refused save opens nothing later: the next OK is for this event alone.
    LaunchedEffect(saveProblem) { if (saveProblem != null) openAfter = null }
    fun requestOpen(id: RecordId) {
        if (d == base) {
            onCancel()
            onOpen(id)
        } else {
            openAsk = id
        }
    }
    EditWindow(
        title = "Event",
        dirty = d != base,
        tag = "event-window",
        onOk = { ok() },
        onCancel = onCancel,
        okEnabled = !asking && !saving && openAsk == null,
        cancelEnabled = !saving,
        extraButtons = {
            if (occurrence != 0) {
                ActionLink("Delete this date", "delete-only", onDeleteDate, enabled = editable && !saving)
                ActionLink("Delete all dates", "delete-all", onDeleteAll, enabled = editable && !saving)
            } else {
                ActionLink("Move to Trash", "event-delete", onDeleteAll, enabled = editable && !saving)
            }
        },
    ) {
        TextBox(d.title, { d = d.copy(title = it) }, "event-title", Modifier.width(PAGE_WIDTH.dp), "Title")
        if (asking) {
            Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                Label("This event repeats. Save the changes for:", TextRole.Detail, bold = true, tag = "scope-text")
                Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    ActionLink("Only ${dayTitle(occurrence)}", "scope-only", { save(occurrence) }, enabled = !seriesWide)
                    ActionLink("All dates", "scope-all", { save(0) }, primary = true)
                    ActionLink("Back", "scope-back", { asking = false; openAfter = null })
                }
                if (seriesWide) Label("Repeat, private, tags and links belong to every date.", TextRole.Small, c.faint, tag = "scope-why")
            }
        }
        openAsk?.let { id ->
            Column(verticalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                Label("Save your changes to this event before opening ${names[id]?.title.orEmpty()}?", TextRole.Detail, bold = true, tag = "open-ask")
                Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                    ActionLink("Save", "open-ask-save", { openAsk = null; openAfter = id; ok() }, primary = true)
                    ActionLink("Discard", "open-ask-discard", { openAsk = null; onCancel(); onOpen(id) })
                    ActionLink("Keep editing", "open-ask-keep", { openAsk = null })
                }
            }
        }
        (problem ?: saveProblem)?.let { Label(it, TextRole.Small, c.today, tag = "event-problem") }
        if (saving) Label("Saving\u2026", TextRole.Small, c.faint, tag = "event-saving")
        if (!editable) Label("A sync is running: OK saves once it ends.", TextRole.Small, c.faint)
        Tabs(listOf("Event", "Note", "Links"), page, "event-page") { page = it }
        Column(
            Modifier.width(PAGE_WIDTH.dp).heightIn(max = PAGE_HEIGHT.dp).verticalScroll(rememberScrollState()),
            verticalArrangement = Arrangement.spacedBy(skin.metrics.mDp),
        ) {
            when (page) {
                0 -> EventPage(d, base, repeatRule, timeZone, tagNames, endTyped, { endTyped = true }) { d = it; problem = null }
                1 -> TextBox(d.body, { d = d.copy(body = it) }, "event-body", Modifier.width(PAGE_WIDTH.dp), "Note", lines = 12)
                else -> LinksPage(d, names, hits, onSearch, ::requestOpen) { row, add ->
                    if (add) names[row.id] = row
                    d = d.copy(links = if (add) d.links + row.id else d.links - row.id)
                }
            }
        }
    }
}

/**
 * The links in the draft: each opens with a click and goes with Remove; Link
 * existing searches for more. Nothing is saved before OK.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun LinksPage(
    d: EventDraft, names: Map<RecordId, LinkedRow>, hits: List<LinkedRow>, onSearch: (String, Int) -> Unit,
    open: (RecordId) -> Unit, change: (LinkedRow, Boolean) -> Unit,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    Label("Linked", TextRole.Detail, bold = true)
    if (d.links.isEmpty()) Label("Nothing linked", TextRole.Small, c.faint)
    for (id in d.links) {
        val row = names[id] ?: continue
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
            Label(
                "${roleLabel(row.role)}: ${row.title}", TextRole.Detail, c.link,
                modifier = Modifier.clickable { open(id) }, tag = "linked-${row.title}",
            )
            ActionLink("Remove", "link-remove-${row.title}", { change(row, false) })
        }
    }
    var searching by remember { mutableStateOf(false) }
    var query by remember { mutableStateOf("") }
    var role by remember { mutableStateOf(Role.NOTE) }
    ActionLink("Link existing\u2026", "link-existing", {
        searching = !searching
        if (searching) onSearch(query, role)
    })
    if (searching) {
        TextBox(query, { query = it; onSearch(it, role) }, "link-search", Modifier.width(PAGE_WIDTH.dp), "Search")
        FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
            for ((r, label) in LINK_TABS) ActionLink(label, "link-tab-$label", { role = r; onSearch(query, r) }, primary = role == r)
        }
        val shown = hits.filter { it.id !in d.links }
        if (shown.isEmpty()) Label(if (query.isBlank()) "Nothing to link" else "Nothing found", TextRole.Small, c.faint)
        for (hit in shown) {
            Label(hit.title, TextRole.Detail, modifier = Modifier.clickable { change(hit, true) }, tag = "hit-${hit.title}")
        }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun EventPage(
    d: EventDraft, base: EventDraft, repeatRule: String, timeZone: String, tagNames: List<String>,
    endTyped: Boolean, onEndTyped: () -> Unit, change: (EventDraft) -> Unit,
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
        TextBox(d.date, { change(withStartDate(d, base, it, endTyped)) }, "event-date", Modifier.width(DATE_WIDTH.dp), "YYYY-MM-DD")
        if (!d.allDay) TextBox(d.start, { change(d.copy(start = it)) }, "event-start", Modifier.width(TIME_WIDTH.dp), "HH:MM")
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        Label("Ends", TextRole.Detail, c.secondary, modifier = Modifier.width(60.dp))
        TextBox(d.endDate, { onEndTyped(); change(d.copy(endDate = it)) }, "event-end-date", Modifier.width(DATE_WIDTH.dp), "YYYY-MM-DD")
        if (!d.allDay) TextBox(d.end, { change(d.copy(end = it)) }, "event-end", Modifier.width(TIME_WIDTH.dp), "HH:MM")
    }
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

    Label("Category and tags", TextRole.Detail, bold = true)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
        if (d.tags.isEmpty()) Label("No tags", TextRole.Small, c.faint)
        for (t in d.tags) ActionLink("$t  \u2715", "tag-remove-$t", { change(d.copy(tags = d.tags - t)) })
    }
    var typed by remember { mutableStateOf("") }
    val add = {
        val name = typed.trim()
        if (name.isNotEmpty() && d.tags.none { it.equals(name, ignoreCase = true) }) change(d.copy(tags = d.tags + name))
        typed = ""
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = gap) {
        TextBox(typed, { typed = it }, "tag-input", Modifier.width(200.dp), "New tag", onSubmit = add)
        ActionLink("Add", "tag-add", add, enabled = typed.isNotBlank())
    }
    val suggestions = if (typed.isBlank()) emptyList() else tagNames.filter { n ->
        n.startsWith(typed.trim(), ignoreCase = true) && d.tags.none { it.equals(n, ignoreCase = true) }
    }.take(6)
    if (suggestions.isNotEmpty()) {
        FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
            for (n in suggestions) ActionLink(n, "tag-suggest-$n", { change(d.copy(tags = d.tags + n)); typed = "" })
        }
    }
    CheckLine("Private", d.isPrivate, "private") { change(d.copy(isPrivate = it)) }
}
