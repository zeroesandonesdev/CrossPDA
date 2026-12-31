package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.dayNumber
import java.time.DateTimeException
import java.time.LocalDate
import java.time.LocalDateTime
import java.time.ZoneId

/** Zones differ from this PC by at most 26 hours, so two days either side (PimEventTime.cpp kZoneSlackDays). */
private const val ZONE_SLACK_DAYS = 2

/** The IANA region names Java knows; offsets like "+05:00", "Z" or "UTC+5" are not among them. */
private val REGION_IDS: Set<String> = ZoneId.getAvailableZoneIds()

/**
 * An event's own zone, or null when it keeps its stored times: all day,
 * floating, or not an IANA region name (the device looks names up in its
 * IANA table, so an offset or an unknown name keeps the stored times there too).
 */
fun eventZone(event: Item): ZoneId? {
    if (event.allDay || event.startTime == null || event.timeZone !in REGION_IDS) return null
    return try {
        ZoneId.of(event.timeZone)
    } catch (_: DateTimeException) {
        null
    }
}

private fun localDate(d: Int): LocalDate = LocalDate.of(d / 10000, d / 100 % 100, d % 100)

private fun ymd(d: LocalDate): Int = d.year * 10000 + d.monthValue * 100 + d.dayOfMonth

/**
 * [o] moved from its event's zone to [device]'s dates and minutes, as
 * EventTimes::toDevice (lib/PimUi/src/PimEventTime.cpp); unchanged (null)
 * when it keeps its stored times. An end at the PC's midnight becomes 23:59
 * the day before, not an empty extra day. [PimStore.Occurrence.eventDate] is kept.
 */
fun toDevice(o: PimStore.Occurrence, event: Item, device: ZoneId): PimStore.Occurrence? {
    val own = eventZone(event) ?: return null
    val startTime = o.startTime ?: return null
    val start = LocalDateTime.of(localDate(o.date), java.time.LocalTime.of(startTime / 60, startTime % 60)).atZone(own)
    val here = start.withZoneSameInstant(device)
    val date = ymd(here.toLocalDate())
    val minute = here.hour * 60 + here.minute
    val lastDay = maxOf(o.endDate, o.date)
    val endTime = o.endTime
    return if (endTime != null) {
        val endAt = LocalDateTime.of(localDate(lastDay), java.time.LocalTime.of(endTime / 60, endTime % 60)).atZone(own)
        val end = (if (endAt.isBefore(start)) start else endAt).withZoneSameInstant(device)
        var endDate = ymd(end.toLocalDate())
        var endMinute = end.hour * 60 + end.minute
        if (endMinute == 0 && endDate > date) {
            endDate = addDays(endDate, -1)
            endMinute = 23 * 60 + 59
        }
        o.copy(date = date, endDate = endDate, startTime = minute, endTime = endMinute)
    } else {
        o.copy(date = date, endDate = addDays(date, dayNumber(lastDay) - dayNumber(o.date)), startTime = minute)
    }
}

/**
 * [PimStore.eventOccurrences] in this PC's days ([device]), as
 * deviceOccurrences (lib/PimUi/src/PimEventTime.cpp): the range widened by
 * two days, timed events with a known zone moved, those touching
 * [from]..[to] kept, sorted again by date, start and item. [only] as the store's.
 */
fun deviceOccurrences(store: PimStore, from: Int, to: Int, device: ZoneId, only: Set<RecordId>? = null): List<PimStore.Occurrence> {
    var moved = false
    // One copy of each event, not one per occurrence (the store hands out copies).
    val events = HashMap<RecordId, Item?>()
    val out = store.eventOccurrences(addDays(from, -ZONE_SLACK_DAYS), addDays(to, ZONE_SLACK_DAYS), only = only).mapNotNull { o ->
        val event = if (o.item in events) events[o.item] else store.item(o.item).also { events[o.item] = it }
        val shown = event?.let { toDevice(o, it, device) }?.also { moved = true } ?: o
        shown.takeIf { it.date <= to && from <= maxOf(it.endDate, it.date) }
    }
    return if (!moved) out else out.sortedWith(compareBy<PimStore.Occurrence>({ it.date }, { it.startTime ?: PimStore.NO_TIME }, { it.item }))
}
