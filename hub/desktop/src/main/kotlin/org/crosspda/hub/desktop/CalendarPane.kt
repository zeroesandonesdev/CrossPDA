package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.foundation.text.BasicText
import androidx.compose.runtime.Composable
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp

/** Lines a Month box shows before "N more". */
private const val MONTH_LINES = 3

/**
 * The Calendar (spec pim-item-screens): a Month grid or a Day list, Previous,
 * Today and Next, and the device's Events / Tasks switch. Events mode shows
 * events (every day they cover, repeats expanded) with birthdays and
 * anniversaries; Tasks mode shows tasks by due day, undone ones due earlier
 * carried to today. New makes an event, or a to-do in Tasks mode, on the day shown.
 */
@Composable
fun CalendarPane(model: AppModel, modifier: Modifier) {
    val p = LocalSkin.current.colors
    val date = model.calendarDate
    Column(modifier.padding(8.dp), verticalArrangement = Arrangement.spacedBy(6.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Box(Modifier.testTag("cal-title").semantics(mergeDescendants = true) {}) {
                Label(if (date == 0) "" else if (model.calendarView == CalendarView.Month) monthTitle(date) else dayTitle(date), TextRole.Title, bold = true)
            }
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            ActionButton("◀", "cal-prev") { model.stepCalendar(-1) }
            ActionButton("Today", "cal-today") { model.showCalendar(date = model.today()) }
            ActionButton("▶", "cal-next") { model.stepCalendar(1) }
            Spacer(Modifier.padding(4.dp))
            for (v in CalendarView.entries) ActionButton(v.name, "cal-view-${v.name}", selected = model.calendarView == v) { model.showCalendar(view = v) }
            Spacer(Modifier.padding(4.dp))
            for (m in CalendarMode.entries) ActionButton(m.name, "cal-mode-${m.name}", selected = model.calendarMode == m) { model.showCalendar(mode = m) }
            Spacer(Modifier.padding(4.dp))
            // The day and mode as the worker has them: a click right after Today or ▶ uses the new day.
            ActionButton("+ New", "new-item", model.editable && date != 0) { model.createOnCalendarDay() }
        }
        if (model.calendarView == CalendarView.Month) MonthGrid(model) else DayList(model)
    }
}

@Composable
private fun MonthGrid(model: AppModel) {
    val p = LocalSkin.current.colors
    val days = model.calendarDays
    val month = model.calendarDate / 100
    val today = model.today()
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth()) {
            for (d in days.take(7)) Box(Modifier.weight(1f).padding(2.dp)) { Label(weekdayName(d.date), TextRole.Small, p.secondary) }
        }
        for (week in days.chunked(7)) {
            Row(Modifier.fillMaxWidth().weight(1f)) {
                for (day in week) DayBox(model, day, inMonth = day.date / 100 == month, isToday = day.date == today)
            }
        }
    }
}

@Composable
private fun RowScope.DayBox(model: AppModel, day: CalDay, inMonth: Boolean, isToday: Boolean) {
    val p = LocalSkin.current.colors
    val chosen = day.date == model.calendarDate
    Column(
        Modifier.weight(1f).fillMaxSize().border(0.5.dp, p.divider).background(if (chosen) p.selected else Color.Transparent)
            .clickable { model.showCalendar(view = CalendarView.Day, date = day.date) }.padding(3.dp).testTag("day-${day.date}"),
    ) {
        Label("${day.date % 100}", TextRole.Small, if (inMonth) p.text else p.faint, bold = isToday)
        for ((i, e) in day.entries.take(MONTH_LINES).withIndex()) EntryLine(model, day, i, e, TextRole.Caption)
        if (day.entries.size > MONTH_LINES) Label("${day.entries.size - MONTH_LINES} more", TextRole.Caption, p.faint)
    }
}

@Composable
private fun DayList(model: AppModel) {
    val p = LocalSkin.current.colors
    val day = model.calendarDays.firstOrNull()
    Column(Modifier.fillMaxWidth().verticalScroll(rememberScrollState()).testTag("day-list"), verticalArrangement = Arrangement.spacedBy(2.dp)) {
        if (day == null || day.entries.isEmpty()) {
            Label(if (model.calendarMode == CalendarMode.Tasks) "No tasks on this day" else "Nothing on this day", TextRole.Detail, p.faint)
            return@Column
        }
        for ((i, e) in day.entries.withIndex()) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Box(Modifier.padding(end = 8.dp)) { Label(spanText(e, day.date), TextRole.Small, p.secondary) }
                EntryLine(model, day, i, e, TextRole.Body)
            }
        }
        Spacer(Modifier.height(4.dp))
    }
}

/**
 * The [index]th entry of [day]; clicking it opens the item (a repeating
 * event's occurrence, named by its date in the event's own zone). Tagged
 * "entry-<day>-<text>", with "#n" for the nth repeat of a text on the day.
 */
@Composable
private fun EntryLine(model: AppModel, day: CalDay, index: Int, e: CalEntry, role: TextRole) {
    val p = LocalSkin.current.colors
    val occurrence = if (e.kind == CalEntry.Kind.Event && e.repeating) e.eventDate else 0
    val selected = model.selected?.id == e.item && model.selectedOccurrence == occurrence
    val repeat = day.entries.take(index).count { it.text == e.text }
    Box(
        Modifier.fillMaxWidth().background(if (selected) p.selected else Color.Transparent)
            .clickable { model.selectEntry(e.item, occurrence) }
            .padding(horizontal = 2.dp, vertical = 1.dp).testTag("entry-${day.date}-${e.text}" + if (repeat > 0) "#$repeat" else ""),
    ) {
        BasicText(
            e.text, maxLines = 1, overflow = TextOverflow.Ellipsis,
            style = LocalSkin.current.style(role, if (e.done) p.faint else p.text),
        )
    }
}

/** The Day list's left column: the time span, All day, or the days of a longer event. */
private fun spanText(e: CalEntry, day: Int): String = when {
    e.kind != CalEntry.Kind.Event -> ""
    e.timed -> formatTime(e.startTime!!) + (e.endTime?.takeIf { it != e.startTime }?.let { "-" + formatTime(it) } ?: "")
    e.date != e.endDate -> "${formatDate(e.date)} to ${formatDate(e.endDate)}"
    else -> "All day"
}
