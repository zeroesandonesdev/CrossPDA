package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.LINE_WIDTH
import org.crosspda.hub.desktop.ui.components.GoToDate
import org.crosspda.hub.desktop.ui.components.ScrollPane
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.offset
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.compositeOver
import androidx.compose.ui.semantics.clearAndSetSemantics
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import org.crosspda.hub.desktop.ui.components.legibleText
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.CalDay
import org.crosspda.hub.desktop.CalEntry
import org.crosspda.hub.desktop.CalendarMode
import org.crosspda.hub.desktop.CalendarView
import org.crosspda.hub.desktop.calendarRange
import org.crosspda.hub.desktop.calendarTitle
import org.crosspda.hub.desktop.entryTag
import org.crosspda.hub.desktop.formatTime
import org.crosspda.hub.desktop.placeTimed
import org.crosspda.hub.desktop.weekdayName
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.NoticeBar
import org.crosspda.hub.desktop.ui.components.CheckBox
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.SmallMonth
import org.crosspda.hub.desktop.ui.components.Switch
import org.crosspda.hub.desktop.ui.components.Tabs
import org.crosspda.hub.desktop.ui.components.clicks
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinIcon
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId
import java.time.LocalDate
import java.time.YearMonth

// The Calendar (design D6): Day and Week as an all-day row over an hour grid,
// Month as a grid of days with titles, Year as twelve small months. In Week,
// Month and Year a click picks a day and a double click opens it in Day; an
// entry is selected with a click and opened with a double click. The Events
// / Tasks switch is the device's: in Tasks the days list tasks by due day
// (tasks have no time in the record format, so they all go in the day's list).

/** Lines a Month day shows before "+N more". */
private const val MONTH_LINES = 3
/** The hour grid's time column. */
private const val GUTTER_WIDTH = 48f
/** The day frames' and hour grid's lines: thinner than a divider. */
private const val GRID_LINE_WIDTH = 0.5f
/** Space around an event block in the grids. */
private const val EVENT_GAP = 1f
/** The coloured stripe at an event block's start. */
private const val EVENT_STRIPE_WIDTH = 3f
/** The hour the Day and Week grids open scrolled to. */
private const val FIRST_HOUR = 7

/** What the Calendar shows. [selected] and [occurrence] name the selected entry. */
class CalendarData(
    val view: CalendarView,
    val mode: CalendarMode,
    val date: Int,
    val today: Int,
    val days: List<CalDay>,
    val marks: Set<Int>,
    val selected: RecordId?,
    val occurrence: Int,
    val notice: String?,
    val canNew: Boolean,
)

/** What the Calendar's controls do. */
class CalendarActions(
    val step: (Int) -> Unit,
    val today: () -> Unit,
    val goTo: (Int) -> Unit,
    val view: (CalendarView) -> Unit,
    val mode: (CalendarMode) -> Unit,
    val select: (CalEntry) -> Unit,
    val open: (CalEntry) -> Unit,
    val tick: (CalEntry) -> Unit,
    val pickDay: (Int) -> Unit,
    val openDay: (Int) -> Unit,
    val new: () -> Unit,
    val edit: () -> Unit,
    val dismissNotice: () -> Unit,
)

fun Int.toLocalDate(): LocalDate = LocalDate.of(this / 10000, this / 100 % 100, this % 100)

fun LocalDate.toDateInt(): Int = year * 10000 + monthValue * 100 + dayOfMonth

/** The Calendar's main panel, tagged "calendar". [editEnabled]: an event is selected for Edit event. */
@Composable
fun CalendarPanel(data: CalendarData, actions: CalendarActions, editEnabled: Boolean, modifier: Modifier = Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(modifier.fillMaxSize().testTag("calendar")) {
        Header(data, actions)
        Box(Modifier.fillMaxWidth().height(LINE_WIDTH.dp).background(c.divider))
        data.notice?.let { NoticeBar(it, actions.dismissNotice) }
        Box(Modifier.weight(1f).fillMaxWidth()) {
            when (data.view) {
                CalendarView.Day, CalendarView.Week -> HourView(data, actions)
                CalendarView.Month -> MonthView(data, actions)
                CalendarView.Year -> YearView(data, actions)
            }
        }
        Box(Modifier.fillMaxWidth().height(LINE_WIDTH.dp).background(c.divider))
        Row(Modifier.fillMaxWidth().padding(horizontal = skin.metrics.sDp), verticalAlignment = Alignment.CenterVertically) {
            Tabs(CalendarView.entries.map { it.label }, data.view.ordinal, "cal-view") { actions.view(CalendarView.entries[it]) }
            Spacer(Modifier.weight(1f))
            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                ActionLink(if (data.mode == CalendarMode.Tasks) "New to-do" else "New event", "new-item", actions.new, enabled = data.canNew)
                ActionLink("Edit event", "cal-edit", actions.edit, enabled = editEnabled)
            }
        }
    }
}

@Composable
private fun Header(data: CalendarData, actions: CalendarActions) {
    val skin = LocalSkin.current
    val c = skin.colors
    // As the mock-up: "Go to... Today ◀ <title> ▶" on the left, Events | Tasks on the right.
    Row(
        Modifier.fillMaxWidth().background(c.header).padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp),
        verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        val today = data.today.takeIf { it != 0 }?.toLocalDate() ?: LocalDate.now()
        val shown = data.date.takeIf { it != 0 }?.toLocalDate() ?: today
        GoToDate("Go to\u2026", "cal-goto", today, shown) { actions.goTo(it.toDateInt()) }
        ActionLink("Today", "cal-today", actions.today)
        val unit = data.view.label.lowercase()
        ActionLink("\u25C0", "cal-prev", { actions.step(-1) }, description = "Previous $unit")
        Label(calendarTitle(data.view, data.date), TextRole.Body, bold = true, tag = "cal-title", maxLines = 1, modifier = Modifier.weight(1f, fill = false))
        ActionLink("\u25B6", "cal-next", { actions.step(1) }, description = "Next $unit")
        Spacer(Modifier.weight(1f))
        Switch(CalendarMode.entries.map { it.name }, data.mode.ordinal, "cal-mode") { actions.mode(CalendarMode.entries[it]) }
    }
}

/** An entry's click: it is selected, and its day picked (Week and Month). */
private fun pickWith(data: CalendarData, actions: CalendarActions, day: CalDay, e: CalEntry) {
    if (day.date != data.date) actions.pickDay(day.date)
    actions.select(e)
}

/** One untimed entry, a task (with its box) or a line in a Month day. */
@Composable
private fun EntryChip(
    data: CalendarData, actions: CalendarActions, day: CalDay, index: Int, role: TextRole = TextRole.Small, narrow: Boolean = false,
    box: Color? = null,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val e = day.entries[index]
    val on = data.selected == e.item && data.occurrence == e.occurrence
    Row(
        Modifier.fillMaxWidth().background(if (on) c.selected else if (e.kind == CalEntry.Kind.Event) c.event else Color.Transparent)
            .clicks({ pickWith(data, actions, day, e) }, { actions.open(e) })
            .padding(horizontal = skin.metrics.xsDp, vertical = skin.metrics.xsDp / 2).testTag(entryTag(day, index))
            // A narrow target shows its flag and name; a screen reader says "Target: <name>" (6.7).
            .then(if (narrow && e.kind == CalEntry.Kind.Target) Modifier.semantics { contentDescription = e.text } else Modifier),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.xsDp),
    ) {
        if (e.kind == CalEntry.Kind.Task) CheckBox(e.done, entryTag(day, index) + "-check") { actions.tick(e) }
        val icon = when (e.kind) {
            CalEntry.Kind.Birthday, CalEntry.Kind.Anniversary -> IconId.Birthday
            CalEntry.Kind.Target -> IconId.Target
            else -> null
        }
        // The flag is the only sign of a target where the text is just the name: kept at 3:1 on what is under it,
        // the row's fill when picked, else the box's [box] (a picked Month day), else the page (6.7).
        val under = if (on) c.selected.compositeOver(c.background) else box ?: c.background
        if (icon != null) SkinIcon(icon, legibleText(c.accent, under, c), sizeDp = skin.type.small)
        // In a narrow place (a Week column, a Month box) a target is its flag and the project's name (owner, 2026-12-30);
        // the row says "Target: <name>" once, so the name isn't read twice.
        val short = narrow && e.kind == CalEntry.Kind.Target
        val text = if (short) e.title else e.text
        Label(text, role, if (e.done) c.faint else c.text, maxLines = 1, modifier = Modifier.weight(1f).then(if (short) Modifier.clearAndSetSemantics {} else Modifier))
        if (e.locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
    }
}

/** Day and Week: a day header (Week), the all-day row and the hour grid; in Tasks mode each day's task list. */
@Composable
private fun HourView(data: CalendarData, actions: CalendarActions) {
    val skin = LocalSkin.current
    val c = skin.colors
    val (from, to) = calendarRange(data.view, data.date)
    val days = data.days.filter { it.date in from..to }
    val week = data.view == CalendarView.Week
    Column(Modifier.fillMaxSize()) {
        if (week) {
            Row(Modifier.fillMaxWidth().background(c.header)) {
                Spacer(Modifier.width(GUTTER_WIDTH.dp))
                for (d in days) {
                    val picked = d.date == data.date
                    Box(
                        Modifier.weight(1f).background(if (picked) c.selected else Color.Transparent)
                            .clicks({ actions.pickDay(d.date) }, { actions.openDay(d.date) })
                            .padding(vertical = skin.metrics.xsDp).testTag("day-${d.date}"),
                        contentAlignment = Alignment.Center,
                    ) {
                        Label("${weekdayName(d.date)} ${d.date % 100}", TextRole.Small, if (d.date == data.today) c.today else c.text, bold = d.date == data.today)
                    }
                }
            }
        }
        if (data.mode == CalendarMode.Tasks) {
            Row(Modifier.weight(1f).fillMaxWidth()) {
                Spacer(Modifier.width(GUTTER_WIDTH.dp))
                for (d in days) {
                    ScrollPane(Modifier.weight(1f).fillMaxHeight().border(GRID_LINE_WIDTH.dp, c.divider), contentModifier = Modifier.padding(skin.metrics.xsDp)) {
                        if (d.entries.isEmpty() && !week) Label("No tasks due on this day", TextRole.Detail, c.faint)
                        for (i in d.entries.indices) EntryChip(data, actions, d, i, if (week) TextRole.Small else TextRole.Detail, narrow = week)
                    }
                }
            }
            return@Column
        }
        // The all-day row: untimed events, events over several days, birthdays and anniversaries.
        Row(Modifier.fillMaxWidth().heightIn(min = skin.metrics.rowHeightDp).testTag("all-day")) {
            Box(Modifier.width(GUTTER_WIDTH.dp).padding(skin.metrics.xsDp)) { Label("All day", TextRole.Caption, c.faint) }
            for (d in days) {
                Column(Modifier.weight(1f).padding(skin.metrics.xsDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp / 2)) {
                    for ((i, e) in d.entries.withIndex()) if (!e.timed) EntryChip(data, actions, d, i, narrow = week)
                }
            }
        }
        Box(Modifier.fillMaxWidth().height(LINE_WIDTH.dp).background(c.divider))
        HourGrid(data, actions, days)
    }
}

@Composable
private fun HourGrid(data: CalendarData, actions: CalendarActions, days: List<CalDay>) {
    val skin = LocalSkin.current
    val c = skin.colors
    val hour = skin.metrics.rowHeightDp * 1.5f
    val firstHourPx = with(LocalDensity.current) { (hour * FIRST_HOUR).roundToPx() }
    val scroll = rememberScrollState(firstHourPx)
    ScrollPane(Modifier.fillMaxSize(), scroll, contentModifier = Modifier.testTag("hour-grid")) {
        Row(Modifier.fillMaxWidth()) {
            Column(Modifier.width(GUTTER_WIDTH.dp)) {
                for (h in 0 until 24) {
                    Box(Modifier.height(hour).fillMaxWidth().padding(end = skin.metrics.sDp), contentAlignment = Alignment.TopEnd) {
                        Label(formatTime(h * 60), TextRole.Caption, c.faint)
                    }
                }
            }
            for (d in days) {
                BoxWithConstraints(Modifier.weight(1f).height(hour * 24).border(GRID_LINE_WIDTH.dp, c.divider)) {
                    Column {
                        for (h in 0 until 24) {
                            Box(Modifier.height(hour).fillMaxWidth()) { Box(Modifier.fillMaxWidth().height(GRID_LINE_WIDTH.dp).background(c.divider)) }
                        }
                    }
                    val width = maxWidth
                    for (p in placeTimed(d.entries)) {
                        val index = d.entries.indexOf(p.entry)
                        val laneWidth = width / p.lanes
                        EventBox(
                            data, actions, d, index,
                            Modifier.offset(x = laneWidth * p.lane, y = hour * (p.start / 60f)).width(laneWidth)
                                .height(hour * ((p.end - p.start) / 60f)),
                        )
                    }
                }
            }
        }
    }
}

/** A timed event in the hour grid: title, time and place. */
@Composable
private fun EventBox(data: CalendarData, actions: CalendarActions, day: CalDay, index: Int, modifier: Modifier) {
    val skin = LocalSkin.current
    val c = skin.colors
    val e = day.entries[index]
    val on = data.selected == e.item && data.occurrence == e.occurrence
    Row(
        modifier.padding(horizontal = EVENT_GAP.dp, vertical = EVENT_GAP.dp).background(if (on) c.selected else c.event)
            .clicks({ pickWith(data, actions, day, e) }, { actions.open(e) }).testTag(entryTag(day, index)),
    ) {
        Box(Modifier.width(EVENT_STRIPE_WIDTH.dp).fillMaxHeight().background(c.eventLine))
        Column(Modifier.padding(horizontal = skin.metrics.xsDp)) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                Label(e.title, TextRole.Small, bold = true, maxLines = 1, modifier = Modifier.weight(1f, fill = false))
                if (e.locked) SkinIcon(IconId.Private, c.faint, sizeDp = skin.type.small)
            }
            val time = formatTime(e.startTime!!) + (e.endTime?.takeIf { it > e.startTime }?.let { "\u2013" + formatTime(it) } ?: "")
            Label(listOf(time, e.place).filter { it.isNotEmpty() }.joinToString(" \u00B7 "), TextRole.Caption, c.secondary, maxLines = 1)
        }
    }
}

@Composable
private fun MonthView(data: CalendarData, actions: CalendarActions) {
    val skin = LocalSkin.current
    val c = skin.colors
    val month = data.date / 100
    Column(Modifier.fillMaxSize()) {
        Row(Modifier.fillMaxWidth().background(c.header)) {
            for (d in data.days.take(7)) Box(Modifier.weight(1f).padding(skin.metrics.xsDp), contentAlignment = Alignment.Center) {
                Label(weekdayName(d.date), TextRole.Caption, c.secondary)
            }
        }
        for (week in data.days.chunked(7)) {
            Row(Modifier.fillMaxWidth().weight(1f)) {
                for (day in week) MonthDay(data, actions, day, day.date / 100 == month)
            }
        }
    }
}

@Composable
private fun RowScope.MonthDay(data: CalendarData, actions: CalendarActions, day: CalDay, inMonth: Boolean) {
    val skin = LocalSkin.current
    val c = skin.colors
    val picked = day.date == data.date
    val isToday = day.date == data.today
    Column(
        Modifier.weight(1f).fillMaxHeight().border(GRID_LINE_WIDTH.dp, c.divider).background(if (picked) c.accentSoft else Color.Transparent)
            .clicks({ actions.pickDay(day.date) }, { actions.openDay(day.date) })
            .padding(skin.metrics.xsDp).testTag("day-${day.date}"),
        verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp / 2),
    ) {
        Label("${day.date % 100}", TextRole.Small, if (isToday) c.today else if (inMonth) c.text else c.faint, bold = isToday)
        val box = if (picked) c.accentSoft.compositeOver(c.background) else c.background
        for (i in 0 until minOf(MONTH_LINES, day.entries.size)) EntryChip(data, actions, day, i, TextRole.Caption, narrow = true, box = box)
        if (day.entries.size > MONTH_LINES) Label("+${day.entries.size - MONTH_LINES} more", TextRole.Caption, c.faint, tag = "more-${day.date}")
    }
}

@Composable
private fun YearView(data: CalendarData, actions: CalendarActions) {
    val skin = LocalSkin.current
    val year = data.date / 10000
    val today = data.today.takeIf { it != 0 }?.toLocalDate() ?: LocalDate.MIN
    val marked = remember(data.marks) { data.marks.mapTo(HashSet()) { it.toLocalDate() } }
    ScrollPane(
        Modifier.fillMaxSize(), contentModifier = Modifier.padding(skin.metrics.lDp).testTag("year"),
        verticalArrangement = Arrangement.spacedBy(skin.metrics.lDp),
    ) {
        for (row in 0 until 4) {
            Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.lDp)) {
                for (col in 0 until 3) {
                    val m = row * 3 + col + 1
                    Box(Modifier.weight(1f)) {
                        SmallMonth(
                            YearMonth.of(year, m), today, data.date.toLocalDate(), marked, "year-$m",
                            onPick = { actions.pickDay(it.toDateInt()) }, onOpen = { actions.openDay(it.toDateInt()) },
                        )
                    }
                }
            }
        }
    }
}
