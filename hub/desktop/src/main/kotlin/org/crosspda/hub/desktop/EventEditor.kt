package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.unit.dp
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.dayNumber

val WEEKDAY_SHORT = listOf("Mon", "Tue", "Wed", "Thu", "Fri", "Sat", "Sun")

/**
 * An event's fields as the device's event view edits them: the date (the
 * event keeps how many days it spans; a series moves by the same calendar
 * step), All day, start (keeping the length) and end, Repeat (always the
 * series), Location, and Delete. Times are in the event's own zone. [shown]
 * is the occurrence opened (the start date for a single event). [only]
 * non-zero: changes are for that date of the series alone (its changed copy
 * is made with the first one). [canEdit] is false until the user has said
 * which dates a change to a repeating event is for.
 */
@Composable
fun EventFields(model: AppModel, item: Item, shown: Int, only: Int, canEdit: Boolean) = key(item.id) {
    val p = LocalSkin.current.colors
    val editable = model.editable && canEdit
    val series = item.repeatRule.isNotEmpty()
    Column(verticalArrangement = Arrangement.spacedBy(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Label("Date", TextRole.Detail, p.secondary)
            key(shown) {
                ValueBox(formatDate(shown), "event-date", "YYYY-MM-DD", editable, "Type a date as YYYY-MM-DD", ::parseDate) {
                    model.moveEvent(item.id, shown, it, only)
                }
            }
            val end = item.endDate
            if (end != null && end > item.startDate) Label("over ${dayNumber(end) - dayNumber(item.startDate) + 1} days", TextRole.Small, p.faint)
        }
        TickBox(item.allDay, "All day", "event-allday", editable) {
            // Unticked by giving it a start time, as on the device.
            if (item.allDay) model.setEventStart(item.id, 9 * 60, only) else model.setAllDay(item.id, only)
        }
        if (!item.allDay) {
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Label("Start", TextRole.Detail, p.secondary)
                ValueBox(item.startTime?.let { formatTime(it) }.orEmpty(), "event-start", "HH:MM", editable, "Type a time as HH:MM", ::parseTime) {
                    model.setEventStart(item.id, it, only)
                }
            }
            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Label("End", TextRole.Detail, p.secondary)
                ValueBox(item.endTime?.let { formatTime(it) }.orEmpty(), "event-end", "HH:MM", editable && item.startTime != null, "Type a time as HH:MM", ::parseTime) {
                    model.setEventEnd(item.id, it, only)
                }
            }
            if (item.timeZone.isNotEmpty()) Label("Times in ${item.timeZone}", TextRole.Small, p.faint)
        }
        // Repeat changes the whole series, so not while changing one date; a changed occurrence has none of its own.
        if (model.selectedSeriesOf.isZero && only == 0) RepeatRow(model, item, editable)
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            Label("Location", TextRole.Detail, p.secondary)
            SavedLine(item.location, "event-location", editable, "Where") { _, typed, done -> model.setLocation(item.id, typed, only, done) }
        }
        FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
            // As the device: Only drops the date from the series (no Trash: there is no item to keep); All dates goes to Trash.
            if (series && shown != 0 && model.selectedOccurrence == shown) {
                ActionButton("Delete only ${dayTitle(shown)}", "delete-only", model.editable) { model.deleteOccurrence(item.id, shown) }
            }
            if (series) {
                ActionButton("Delete all dates", "delete-all", model.editable) { model.trashItem(item.id) }
            } else {
                ActionButton("Move to Trash", "event-delete", model.editable) { model.trashItem(item.id) }
            }
        }
    }
}

@Composable
private fun RepeatRow(model: AppModel, item: Item, editable: Boolean) {
    val p = LocalSkin.current.colors
    val choice = eventRepeat(item)
    FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Label("Repeat", TextRole.Detail, p.secondary)
        for (c in listOf(RepeatChoice.None, RepeatChoice.Daily, RepeatChoice.Weekly, RepeatChoice.Fortnightly, RepeatChoice.Monthly, RepeatChoice.Yearly)) {
            ActionButton(c.label, "repeat-${c.name}", editable, selected = choice == c) { model.setRepeat(item.id, c) }
        }
    }
    // Every X day: the ticked weekdays (the start moves to the first of them).
    val days = repeatWeekdays(item.repeatRule, item.startDate)
    FlowRow(horizontalArrangement = Arrangement.spacedBy(4.dp), verticalArrangement = Arrangement.spacedBy(4.dp)) {
        Label("On days", TextRole.Detail, p.secondary)
        for ((i, name) in WEEKDAY_SHORT.withIndex()) {
            val on = choice == RepeatChoice.Weekdays && days and (1 shl i) != 0
            ActionButton(name, "weekday-$name", editable, selected = on) {
                // From another repeat, the start's own day stays ticked and this day is added (or is it).
                val next = if (choice == RepeatChoice.Weekdays) days xor (1 shl i) else (1 shl org.crosspda.hub.store.weekdayOf(item.startDate)) or (1 shl i)
                if (next != 0) model.setRepeat(item.id, RepeatChoice.Weekdays, next)
            }
        }
    }
    if (choice == RepeatChoice.Other) Label("Repeats: ${item.repeatRule} (made elsewhere; pick a choice above to replace it)", TextRole.Small, p.faint)
}

/**
 * A value typed and set with Enter or Set, checked by [parse]. A new value
 * from the store (a sync) replaces the box only while nothing half-typed is in it.
 */
@Composable
fun ValueBox(value: String, tag: String, placeholder: String, enabled: Boolean, badText: String, parse: (String) -> Int?, set: (Int) -> Unit) {
    val p = LocalSkin.current.colors
    var typed by remember { mutableStateOf(value) }
    var shown by remember { mutableStateOf(value) }
    var bad by remember { mutableStateOf(false) }
    LaunchedEffect(value) {
        if (typed == shown) typed = value
        shown = value
    }
    val submit = {
        val v = parse(typed)
        if (v == null) bad = true else set(v)
    }
    Column {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            TextInput(typed, { typed = it; bad = false }, tag, placeholder = placeholder, enabled = enabled, onSubmit = submit)
            ActionButton("Set", "$tag-set", enabled && typed != shown, onClick = submit)
        }
        if (bad) Label(badText, TextRole.Small, p.secondary)
    }
}
