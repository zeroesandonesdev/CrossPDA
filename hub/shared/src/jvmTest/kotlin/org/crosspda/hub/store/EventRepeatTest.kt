package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/**
 * Repeating events and the calendar's due tasks, mirroring
 * test/pim_store/RepeatStoreTest.cpp (Repeats.*) case for case.
 */
class EventRepeatTest {
    private fun newStore(): TestStore = TestStore().also {
        it.open()
        assertTrue(it.store.ensureDefaultNotebook("Inbox"))
    }

    private fun reopen(t: TestStore) = PimStore(t.files, t.clock, CountingRandom(77), "/CrossPDA").also { it.open() }

    private fun training(s: PimStore, time: Int = 13 * 60): RecordId {
        val event = Item(title = "Training", roles = Role.EVENT, startDate = 20270102, startTime = time, endTime = time + 90, repeatRule = "FREQ=WEEKLY;BYDAY=SA")
        assertTrue(s.createItem(event))
        return event.id
    }

    private fun bins(s: PimStore, due: Int, lastHandled: Int? = null): RecordId {
        val task = Item(title = "Bins", roles = Role.TASK, dueDate = due, repeatRule = "FREQ=WEEKLY;BYDAY=TU", lastHandled = lastHandled)
        assertTrue(s.createItem(task))
        return task.id
    }

    private fun dates(list: List<PimStore.Occurrence>) = list.map { it.date }

    @Test
    fun occurrencesForARangeAndAWeek() {
        val t = newStore()
        val id = training(t.store)
        assertTrue(t.store.createItem(Item(title = "Dentist", roles = Role.EVENT, startDate = 20270114, startTime = 9 * 60)))
        val s = reopen(t)
        assertEquals(listOf(20270102, 20270109, 20270114, 20270116, 20270123, 20270130), dates(s.eventOccurrences(20270101, 20270131)))
        val week = s.eventOccurrences(20270111, 20270117)
        assertEquals(2, week.size)
        assertEquals(id, week[1].item)
        assertEquals(20270116, week[1].date)
        assertEquals(13 * 60, week[1].startTime)
        assertTrue(week[1].repeating)
        assertEquals(1, s.eventsOn(20270123).size)
    }

    @Test
    fun multiDayRepeatingEventCoversEveryDay() {
        val s = newStore().store
        val camp = Item(title = "Camp", roles = Role.EVENT, allDay = true, startDate = 20270130, endDate = 20270201, repeatRule = "FREQ=WEEKLY;INTERVAL=4")
        assertTrue(s.createItem(camp))
        for (day in listOf(20270130, 20270131, 20270201, 20270227, 20270301)) assertEquals(1, s.eventsOn(day).size, "$day")
        assertTrue(s.eventsOn(20270202).isEmpty())
        val feb = s.eventOccurrences(20270201, 20270201)
        assertEquals(1, feb.size)
        assertEquals(20270130, feb[0].date)
        assertEquals(20270201, feb[0].endDate)
    }

    @Test
    fun trainingCancelledOnce() {
        val t = newStore()
        val id = training(t.store)
        assertTrue(t.store.deleteOccurrence(id, 20270116))
        assertEquals(listOf(20270102, 20270109, 20270123, 20270130), dates(reopen(t).eventOccurrences(20270101, 20270131)))
    }

    @Test
    fun trainingMovedOnce() {
        val t = newStore()
        val s = t.store
        val id = training(s)
        val changed = assertNotNull(s.occurrenceTemplate(id, 20270116))
        assertEquals("Training", changed.title)
        assertTrue(changed.repeatRule.isEmpty())
        changed.startTime = 15 * 60
        changed.endTime = 16 * 60 + 30
        assertTrue(s.changeOccurrence(id, 20270116, changed))
        val moved = changed.id
        assertEquals(moved, s.changedOccurrence(id, 20270116))
        assertEquals(null, s.changedOccurrence(id, 20270123))
        // Not an occurrence any more, and not a date the series gives.
        assertFalse(s.changeOccurrence(id, 20270116, assertNotNull(s.occurrenceTemplate(id, 20270116))))
        assertFalse(s.changeOccurrence(id, 20270117, assertNotNull(s.occurrenceTemplate(id, 20270117))))
        val r = reopen(t)
        val day = r.eventOccurrences(20270116, 20270116)
        assertEquals(1, day.size)
        assertEquals(moved, day[0].item)
        assertEquals(15 * 60, day[0].startTime)
        val other = r.eventOccurrences(20270123, 20270123)
        assertEquals(1, other.size)
        assertEquals(id, other[0].item)
        assertEquals(13 * 60, other[0].startTime)
    }

    @Test
    fun shiftedSeriesKeepsItsChangedOccurrence() {
        val t = newStore()
        val s = t.store
        val id = training(s)
        val changed = assertNotNull(s.occurrenceTemplate(id, 20270116))
        changed.startTime = 15 * 60
        changed.endTime = 16 * 60
        assertTrue(s.changeOccurrence(id, 20270116, changed))
        val series = s.item(id)!!
        series.startDate = 20270103 // Sundays now
        series.repeatRule = "FREQ=WEEKLY;BYDAY=SU"
        assertTrue(s.saveItem(series))
        assertTrue(s.shiftOccurrences(id) { addDays(it, 1) })
        val r = reopen(t)
        val week = r.eventOccurrences(20270116, 20270117)
        assertEquals(1, week.size) // the changed one on Saturday; Sunday's is replaced
        assertEquals(changed.id, week[0].item)
        assertEquals(listOf(20270110), dates(r.eventOccurrences(20270110, 20270110)))
    }

    @Test
    fun deletingTheSeriesDeletesChangedOccurrences() {
        val t = newStore()
        val s = t.store
        val id = training(s)
        val changed = assertNotNull(s.occurrenceTemplate(id, 20270116))
        changed.startTime = 15 * 60
        changed.endTime = null
        assertTrue(s.changeOccurrence(id, 20270116, changed))
        assertTrue(s.deleteItem(id))
        val r = reopen(t)
        assertNull(r.item(id))
        assertNull(r.item(changed.id))
        assertTrue(r.eventOccurrences(20270101, 20270131).isEmpty())
    }

    @Test
    fun deletingAChangedOccurrenceKeepsTheDateFree() {
        val s = newStore().store
        val id = training(s)
        val changed = assertNotNull(s.occurrenceTemplate(id, 20270116))
        changed.startTime = 15 * 60
        changed.endTime = null
        assertTrue(s.changeOccurrence(id, 20270116, changed))
        assertTrue(s.deleteOccurrence(id, 20270116))
        assertNull(s.item(changed.id))
        assertTrue(s.eventOccurrences(20270116, 20270116).isEmpty())
        assertEquals(1, s.eventOccurrences(20270123, 20270123).size)
    }

    @Test
    fun trashedSeriesHidesItsChangedOccurrences() {
        val s = newStore().store
        val id = training(s)
        val changed = assertNotNull(s.occurrenceTemplate(id, 20270116))
        changed.startTime = 15 * 60
        changed.endTime = null
        assertTrue(s.changeOccurrence(id, 20270116, changed))
        assertTrue(s.trashItem(id))
        assertTrue(s.eventOccurrences(20270101, 20270131).isEmpty())
        assertTrue(s.restoreItem(id))
        assertEquals(5, s.eventOccurrences(20270101, 20270131).size)
    }

    @Test
    fun onlyDatesTheSeriesGivesCanBeDeleted() {
        val s = newStore().store
        val id = training(s)
        assertFalse(s.deleteOccurrence(id, 20270117)) // a Sunday
        assertFalse(s.deleteOccurrence(id, 0))
        assertFalse(s.deleteOccurrence(id, 20271340))
        assertTrue(s.item(id)!!.excludedDates.isEmpty())
        val edit = s.item(id)!!
        edit.title = "Club training"
        assertTrue(s.saveItem(edit))
    }

    @Test
    fun occurrencesCarryTheirSeriesAndEndTime() {
        val s = newStore().store
        val id = training(s)
        val changed = assertNotNull(s.occurrenceTemplate(id, 20270116))
        changed.startTime = 15 * 60
        changed.endTime = 16 * 60
        addRole(changed, Role.TASK) // dropped: a changed occurrence is only an event
        changed.dueDate = 20270116
        assertTrue(s.changeOccurrence(id, 20270116, changed))
        assertFalse(s.item(changed.id)!!.has(Role.TASK))
        val two = s.eventOccurrences(20270109, 20270116)
        assertEquals(2, two.size)
        assertEquals(id, two[0].series)
        assertEquals(13 * 60 + 90, two[0].endTime)
        assertEquals(changed.id, two[1].item)
        assertEquals(id, two[1].series)
        assertFalse(two[1].repeating)
        assertEquals(16 * 60, two[1].endTime)
    }

    @Test
    fun tasksDueBetween() {
        val s = newStore().store
        val weekly = bins(s, 20270105, 20270112) // Tuesdays; the 12th handled
        fun task(title: String, due: Int, done: Boolean = false, floating: Boolean = false) =
            Item(title = title, roles = Role.TASK, dueDate = due, done = done, floating = floating).also { assertTrue(s.createItem(it)) }.id
        val once = task("Once", 20270115, done = true)
        task("Later", 20270301)
        val floating = task("Call", 20270104, floating = true)
        val finished = task("Posted", 20270104, done = true, floating = true)
        val late = task("Late", 20270110)
        val paid = task("Paid", 20270111, done = true)

        fun rows(today: Int): List<Triple<RecordId, Int, Int>> = s.tasksDueBetween(20270101, 20270131, today).onEach {
            assertEquals(it.task == weekly, it.repeating)
        }.map { Triple(it.task, it.date, it.shownOn) }.sortedWith(compareBy({ it.third }, { it.first }))

        fun sorted(want: List<Triple<RecordId, Int, Int>>) = want.sortedWith(compareBy({ it.third }, { it.first }))
        // No today: every date after the last handled one, nothing carried.
        assertEquals(
            sorted(
                listOf(
                    Triple(floating, 20270104, 20270104), Triple(finished, 20270104, 20270104), Triple(late, 20270110, 20270110),
                    Triple(paid, 20270111, 20270111), Triple(once, 20270115, 20270115), Triple(weekly, 20270119, 20270119),
                    Triple(weekly, 20270126, 20270126),
                ),
            ),
            rows(0),
        )
        // Today the 28th: only the latest missed date counts; undone tasks are also on today.
        assertEquals(
            sorted(
                listOf(
                    Triple(floating, 20270104, 20270104), Triple(finished, 20270104, 20270104), Triple(late, 20270110, 20270110),
                    Triple(paid, 20270111, 20270111), Triple(once, 20270115, 20270115), Triple(weekly, 20270126, 20270126),
                    Triple(floating, 20270104, 20270128), Triple(late, 20270110, 20270128),
                ),
            ),
            rows(20270128),
        )
        assertTrue(s.tasksDueBetween(20270131, 20270101, 0).isEmpty())
    }
}
