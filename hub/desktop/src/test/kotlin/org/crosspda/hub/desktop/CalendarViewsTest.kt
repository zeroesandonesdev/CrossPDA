package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNull
import kotlin.test.assertTrue

// Redesign group 4's pure parts: the views' ranges and steps, the hour grid's
// lanes, and the event window's draft (what OK may save).
class CalendarViewsTest {
    @Test
    fun rangesAndSteps() {
        assertEquals(20270104 to 20270110, calendarRange(CalendarView.Week, 20270107)) // Monday to Sunday
        assertEquals(20270104 to 20270110, calendarRange(CalendarView.Week, 20270104))
        assertEquals(20270101 to 20271231, calendarRange(CalendarView.Year, 20270619))
        assertEquals(20270114, calendarStep(CalendarView.Week, 20270107, 1))
        assertEquals(20280228, calendarStep(CalendarView.Year, 20270228, 1))
        assertEquals(20270228, calendarStep(CalendarView.Year, 20280229, -1)) // clamped to the month
        assertEquals(20270228, calendarStep(CalendarView.Month, 20270131, 1))
        // The marks cover the shown month and the next, and the whole year in Year view.
        assertEquals(20271201 to 20280131, markRange(CalendarView.Day, 20271215))
        assertEquals(20270101 to 20280131, markRange(CalendarView.Year, 20271215))
    }

    @Test
    fun titles() {
        assertEquals("4 - 10 January 2027", calendarTitle(CalendarView.Week, 20270107))
        assertEquals("28 December 2026 - 3 January 2027", weekTitle(20261230))
        assertEquals("25 - 31 January 2027", weekTitle(20270125))
        assertEquals("1 - 7 February 2027", weekTitle(20270203))
        assertEquals("29 March - 4 April 2027", weekTitle(20270401))
        assertEquals("2027", calendarTitle(CalendarView.Year, 20270401))
        assertEquals("", calendarTitle(CalendarView.Day, 0))
    }

    private fun timed(title: String, start: Int, end: Int?) =
        CalEntry(CalEntry.Kind.Event, RecordId.ZERO, title, 20270105, 20270105, start, end, false)

    @Test
    fun overlappingEventsShareTheWidth() {
        val a = timed("a", 9 * 60, 10 * 60)
        val b = timed("b", 9 * 60 + 30, 11 * 60)
        val c = timed("c", 10 * 60, 10 * 60 + 30) // overlaps b only: a's lane is free again
        val d = timed("d", 12 * 60, null) // alone, the shortest box
        val allDay = CalEntry(CalEntry.Kind.Event, RecordId.ZERO, "x", 20270105, 20270105, null, null, false)
        val placed = placeTimed(listOf(d, c, b, a, allDay)).associateBy { it.entry.title }
        assertEquals(setOf("a", "b", "c", "d"), placed.keys)
        assertEquals(listOf(0, 1, 0), listOf("a", "b", "c").map { placed[it]!!.lane })
        assertEquals(listOf(2, 2, 2), listOf("a", "b", "c").map { placed[it]!!.lanes })
        assertEquals(1, placed["d"]!!.lanes)
        assertEquals(12 * 60 + GRID_MIN_MINUTES, placed["d"]!!.end)
    }

    private fun event(): Item = Item(title = "Swim", roles = Role.EVENT).also { startEvent(it, 20270105, 18 * 60) }

    @Test
    fun theDraftAndWhatOkMaySave() {
        val e = event().apply { endTime = 19 * 60; alarms = mutableListOf(15L); location = "Pool" }
        val base = eventDraftOf(e, 20270112, listOf("Sport"))
        assertEquals("2027-01-12", base.date)
        assertEquals("2027-01-12", base.endDate)
        assertEquals("18:00", base.start)
        assertEquals(listOf(15L), base.alarms)
        assertNull(draftProblem(base))
        assertEquals("The end must be after the start", draftProblem(base.copy(end = "17:00"))?.text)
        assertEquals("end", draftProblem(base.copy(end = "17:00"))?.field)
        assertEquals("start", draftProblem(base.copy(start = "6pm"))?.field)
        assertEquals("endDate", draftProblem(base.copy(endDate = "2027-01-11"))?.field)
        assertEquals("Type the start as HH:MM", draftProblem(base.copy(start = "6pm"))?.text)
        assertEquals("The end date must not be before the start date", draftProblem(base.copy(endDate = "2027-01-11"))?.text)
        assertNull(draftProblem(base.copy(endDate = "2027-01-13", end = "09:00"))) // ends the next morning
        assertNull(draftProblem(base.copy(allDay = true, start = "", end = "")))
        assertNull(draftProblem(base.copy(end = ""))) // no end: it keeps its length
        // Repeat, private and tags belong to every date.
        assertFalse(seriesWideChanged(base, base.copy(title = "x", location = "y", alarms = emptyList())))
        assertTrue(seriesWideChanged(base, base.copy(isPrivate = true)))
        assertTrue(seriesWideChanged(base, base.copy(repeat = RepeatChoice.Daily)))
        assertTrue(seriesWideChanged(base, base.copy(tags = listOf("Sport", "Club"))))
        assertFalse(seriesWideChanged(base, base.copy(tags = listOf("sport")))) // case only
        assertEquals(listOf("Club") to listOf("Sport"), tagChanges(listOf("Sport"), listOf("Club")))
        assertTrue(seriesWideChanged(base, base.copy(links = listOf(RecordId.parse("214c1ff0074a0bf4ed258c9639ff05d2")!!))))
        // The end date follows a typed start date, keeping the length, until it is typed itself.
        val two = base.copy(endDate = "2027-01-13")
        assertEquals("2027-01-10", withStartDate(two, two, "2027-01-09", endTyped = false).endDate)
        assertEquals("2027-01-13", withStartDate(two, two, "2027-01-09", endTyped = true).endDate)
        assertEquals("2027-01-13", withStartDate(two, two, "2027-01-0", endTyped = false).endDate)
    }

    @Test
    fun theSpanAndReminders() {
        val e = event()
        assertTrue(setEventSpan(e, 2))
        assertEquals(20270107, e.endDate)
        assertFalse(setEventSpan(e, -1))
        e.endTime = 17 * 60 // fine over three days
        assertTrue(setEventSpan(e, 0))
        assertNull(e.endDate)
        assertEquals(19 * 60, e.endTime) // back to one day: it ends an hour after its start
        assertEquals(listOf("At the start", "15 min before", "1 hour before", "2 hours before", "1 day before", "90 min before"),
            listOf(0L, 15L, 60L, 120L, 1440L, 90L).map { alarmLabel(it) })
        // Clicking a weekday from another repeat keeps the start's own day.
        val d = eventDraftOf(e, 20270105, emptyList()) // a Tuesday
        assertEquals(0b0000011, toggledWeekdays(d, 0, 20270105)) // Tuesday and Monday
    }
}
