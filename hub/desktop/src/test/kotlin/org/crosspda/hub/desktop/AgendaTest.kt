package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Link
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.Tag
import org.crosspda.hub.store.encodeLink
import org.crosspda.hub.store.encodeTag
import kotlin.test.assertNotNull
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.WallClock
import org.crosspda.hub.store.setDone
import java.io.File
import java.nio.file.Files
import java.time.LocalDateTime
import java.time.ZoneId
import java.time.ZoneOffset
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue
import org.crosspda.hub.desktop.AgendaEntry.Kind

// The device's agenda tests (test/pim_ui/PimAgendaTest.cpp) for the kinds
// the hub has: same names, same store, same order. Alarms, books read and
// notebook filters are device-only and left out.

// Sunday 13 December 2026, 11:30 UTC, as the device tests.
private const val TODAY = 20261213
private const val TOMORROW = 20261214
private const val YESTERDAY = 20261212
private const val NOW = 11 * 60 + 30
private val UTC: ZoneId = ZoneOffset.UTC

private fun hm(h: Int, m: Int) = h * 60 + m

private fun at(date: Int, h: Int, m: Int): Long =
    LocalDateTime.of(date / 10000, date / 100 % 100, date % 100, h, m).toInstant(ZoneOffset.UTC).toEpochMilli()

private class MovingClock(var now: Long) : WallClock {
    override fun nowMs() = now
}

class AgendaTest {
    private val folders = ArrayList<File>()

    @AfterTest
    fun cleanUp() {
        folders.forEach { it.deleteRecursively() }
    }

    /** The device test's Agenda fixture over a new hub store. */
    private inner class Agenda {
        val clock = MovingClock(at(TODAY, 11, 30))
        val store: PimStore
        val dir: File
        var filter = AgendaFilter()

        init {
            dir = Files.createTempDirectory("hub-agenda").toFile().also { folders += it }
            store = PimStore(JvmFiles(), clock, SecureRandomSource, dir.path)
            assertNotEquals(Log.OpenStatus.Failed, store.open().log.status)
            store.privateShown = true
        }

        fun create(item: Item, `when`: Long): RecordId {
            clock.now = `when`
            assertTrue(store.createItem(item))
            clock.now = at(TODAY, 11, 30)
            return item.id
        }

        /** [start] < 0: all day. */
        fun event(title: String, date: Int, start: Int, made: Long = 0, endDate: Int = 0, rule: String = ""): RecordId {
            val e = Item(title = title, roles = Role.EVENT, startDate = date, repeatRule = rule)
            if (endDate != 0) e.endDate = endDate
            if (start < 0) e.allDay = true else {
                e.startTime = start
                e.endTime = start + 30
            }
            return create(e, if (made != 0L) made else at(20261201, 9, 0))
        }

        fun task(title: String, due: Int, made: Long = 0): RecordId =
            create(Item(title = title, roles = Role.TASK, dueDate = due.takeIf { it != 0 }), if (made != 0L) made else at(20261201, 9, 0))

        fun timedTask(title: String, date: Int, start: Int): RecordId = create(
            Item(title = title, roles = Role.TASK or Role.EVENT, dueDate = date, startDate = date, startTime = start, endTime = start + 30),
            at(20261201, 9, 0),
        )

        fun doneTask(title: String, due: Int, doneAt: Long): RecordId {
            val id = task(title, due)
            val t = store.item(id)!!
            setDone(t, true, doneAt)
            clock.now = doneAt
            assertTrue(store.saveItem(t))
            clock.now = at(TODAY, 11, 30)
            return id
        }

        fun note(title: String, made: Long) = create(Item(title = title, roles = Role.NOTE), made)

        fun contact(name: String, made: Long, birthday: Int = 0): RecordId =
            create(Item(title = name, firstName = name, roles = Role.CONTACT, birthday = birthday.takeIf { it != 0 }), made)

        /** Gives [item] the category [name] at [when], so its latest change stays there. */
        fun categorise(item: RecordId, name: String, `when`: Long) {
            clock.now = `when`
            assertTrue(store.tagItem(item, name))
            clock.now = at(TODAY, 11, 30)
        }

        fun only(kind: AgendaKind, vararg names: String, none: Boolean = false) {
            filter = filter.copy(categories = filter.categories + (kind to AgendaCategories(none, names.toList())))
        }

        fun day(date: Int): List<AgendaEntry> = buildAgendaDay(store, filter, date, TODAY, NOW, UTC)
    }

    private fun List<AgendaEntry>.countOf(id: RecordId) = count { it.item == id }
    private fun List<AgendaEntry>.countKind(kind: Kind) = count { it.kind == kind }

    // Spec "Today at 11:30" without the alarm and the book: the 9:00 task, the note made at 10:00,
    // the contact made at 10:30, the floating tasks, the 12:30 and 21:00 events.
    @Test
    fun todayAtHalfPastEleven() {
        val a = Agenda()
        val task9 = a.timedTask("Call the bank", TODAY, hm(9, 0))
        val note = a.note("Shopping", at(TODAY, 10, 0))
        val contact = a.contact("Ann", at(TODAY, 10, 30))
        val float1 = a.task("Post a letter", TODAY)
        val float2 = a.task("Water plants", TODAY)
        val lunch = a.event("Lunch", TODAY, hm(12, 30))
        val film = a.event("Film", TODAY, hm(21, 0))
        val later = a.event("Dentist", TOMORROW, hm(12, 0), at(TODAY, 10, 0))

        val today = a.day(TODAY)
        assertEquals(7, today.size)
        assertEquals(task9, today[0].item)
        assertEquals(hm(9, 0), today[0].minute)
        assertEquals(note, today[1].item)
        assertEquals(Kind.Note, today[1].kind)
        assertEquals(hm(10, 0), today[1].minute)
        assertEquals(contact, today[2].item)
        assertEquals(Kind.Contact, today[2].kind)
        assertEquals(hm(10, 30), today[2].minute)
        for (i in 3..4) {
            assertEquals(Kind.Task, today[i].kind)
            assertTrue(today[i].floating)
            assertEquals(NOW, today[i].minute)
        }
        assertEquals(setOf(float1, float2), setOf(today[3].item, today[4].item))
        assertEquals(lunch, today[5].item)
        assertEquals(film, today[6].item)
        assertEquals(0, today.countOf(later))
    }

    // Spec "Later": tomorrow's timed task and events in time order, the untimed task at the top.
    @Test
    fun later() {
        val a = Agenda()
        val task10 = a.timedTask("Report", TOMORROW, hm(10, 0))
        val noon = a.event("Dentist", TOMORROW, hm(12, 0))
        val three = a.event("Meeting", TOMORROW, hm(15, 0))
        val due = a.task("Bins", TOMORROW)
        val tomorrow = a.day(TOMORROW)
        assertEquals(listOf(due, task10, noon, three), tomorrow.map { it.item })
        assertEquals(-1, tomorrow[0].minute)
        assertFalse(tomorrow[0].floating)
    }

    // Spec "Earlier": yesterday's done task, note, contact and events in time order.
    @Test
    fun earlier() {
        val a = Agenda()
        val done = a.doneTask("Pay rent", YESTERDAY, at(YESTERDAY, 9, 0))
        val note = a.note("Ideas", at(YESTERDAY, 9, 30))
        val contact = a.contact("Bob", at(YESTERDAY, 13, 27))
        val talk = a.event("Talk", YESTERDAY, hm(17, 30))
        val late = a.event("Late show", YESTERDAY, hm(21, 0))
        val earlier = a.day(YESTERDAY)
        assertEquals(listOf(done, note, contact, talk, late), earlier.map { it.item })
        assertEquals(Kind.TaskDone, earlier[0].kind)
        assertEquals(hm(9, 0), earlier[0].minute)
        assertEquals(hm(13, 27), earlier[2].minute)
        assertEquals(0, a.day(TODAY).countOf(done))
    }

    @Test
    fun eventMadeForTomorrow() {
        val a = Agenda()
        val dentist = a.event("Dentist", TOMORROW, hm(12, 0), at(TODAY, 10, 0))
        assertEquals(0, a.day(TODAY).countOf(dentist))
        val tomorrow = a.day(TOMORROW)
        assertEquals(1, tomorrow.size)
        assertEquals(dentist, tomorrow[0].item)
        assertEquals(hm(12, 0), tomorrow[0].minute)
    }

    // Spec "Floating task": after what is at 11:30 itself, before the 12:30 event; the oldest due first.
    @Test
    fun floatingTaskAtTheCurrentTime() {
        val a = Agenda()
        val lunch = a.event("Lunch", TODAY, hm(12, 30))
        val atNow = a.event("Call", TODAY, NOW)
        val old = a.create(Item(title = "Old floating", roles = Role.TASK, dueDate = 20261210, floating = true), at(20261201, 9, 0))
        val fresh = a.task("Today's", TODAY)
        val today = a.day(TODAY)
        assertEquals(listOf(atNow, old, fresh, lunch), today.map { it.item })
        assertEquals(20261210, today[1].dueDate)
    }

    // Spec "Three days back": the reach, and 7 days at most.
    @Test
    fun reach() {
        assertEquals(7, AgendaFilter().daysBack)
        assertEquals(7, AgendaFilter().daysAhead)
        val f = AgendaFilter(daysBack = 3, daysAhead = 0)
        assertEquals(20261210, f.firstDay(TODAY))
        assertEquals(TODAY, f.lastDay(TODAY))
        assertEquals(20261206, AgendaFilter(daysBack = 200).firstDay(TODAY))
        // The Agenda's days are exactly the reach, the far ones not built until asked for.
        val a = Agenda()
        val days = agendaDays(a.store, f, TODAY, NOW, UTC) { it == TODAY }
        assertEquals(listOf(20261210, 20261211, 20261212, TODAY), days.map { it.date })
        assertEquals(listOf(true, true, true, false), days.map { it.rows == null })
    }

    // A note edited on a later day is listed only at its last change.
    @Test
    fun noteAtItsLatestChange() {
        val a = Agenda()
        val id = a.note("Plan", at(YESTERDAY, 9, 0))
        val note = a.store.item(id)!!
        note.body = "Changed"
        a.clock.now = at(TODAY, 8, 15)
        assertTrue(a.store.saveItem(note))
        assertEquals(0, a.day(YESTERDAY).countOf(id))
        val today = a.day(TODAY)
        assertEquals(1, today.countOf(id))
        assertEquals(hm(8, 15), today[0].minute)
    }

    // Birthdays at the top of the day; a repeating event on each of its days; a multi-day event on each day.
    @Test
    fun birthdaysRepeatsAndLongEvents() {
        val a = Agenda()
        val ann = a.contact("Ann", at(20261101, 9, 0), 19801214)
        val gym = a.event("Gym", YESTERDAY, hm(7, 0), rule = "FREQ=DAILY")
        val trip = a.event("Trip", YESTERDAY, -1, endDate = TOMORROW)
        val tomorrow = a.day(TOMORROW)
        assertEquals(3, tomorrow.size)
        assertEquals(trip, tomorrow[0].item)
        assertEquals(2, tomorrow[0].dayIndex)
        assertEquals(3, tomorrow[0].dayCount)
        assertEquals(ann, tomorrow[1].item)
        assertEquals(Kind.Birthday, tomorrow[1].kind)
        assertEquals(gym, tomorrow[2].item)
        assertEquals(hm(7, 0), tomorrow[2].minute)
        assertEquals(1, a.day(TODAY).countOf(gym))
    }

    // Private records stay off the Agenda until shown (the store's setting, as everywhere on the desktop).
    @Test
    fun privateEntriesShowOnlyWhenShown() {
        val a = Agenda()
        a.store.privateShown = false
        val hidden = a.create(
            Item(title = "Interview", roles = Role.EVENT, startDate = TODAY, startTime = 15 * 60, endTime = 16 * 60, isPrivate = true),
            at(20261201, 9, 0),
        )
        val note = a.create(Item(title = "Diary", roles = Role.NOTE, isPrivate = true), at(TODAY, 9, 0))
        assertEquals(0, a.day(TODAY).countOf(hidden))
        assertEquals(0, a.day(TODAY).countOf(note))
        a.store.privateShown = true
        assertEquals(1, a.day(TODAY).countOf(hidden))
        assertEquals(1, a.day(TODAY).countOf(note))
        // Shown with a lock.
        val rows = agendaDays(a.store, AgendaFilter(0, 0), TODAY, NOW, UTC).single().rows!!
        assertTrue(rows.first { it.item == hidden }.locked)
    }

    // Calendar parity: a carried floating task on today only; a repeating task on its latest missed
    // date and from today; an overdue task on its own day and on today.
    @Test
    fun tasksFollowTheCalendar() {
        val a = Agenda()
        val floating = a.create(Item(title = "Floating", roles = Role.TASK, dueDate = 20261210, floating = true), at(20261201, 9, 0))
        val repeat = a.create(Item(title = "Call the bank", roles = Role.TASK, dueDate = 20261208, repeatRule = "FREQ=DAILY"), at(20261201, 9, 0))
        val overdue = a.task("Overdue", 20261210)

        val today = a.day(TODAY)
        for (id in listOf(floating, repeat, overdue)) assertEquals(1, today.countOf(id))
        for (e in today) {
            assertTrue(e.floating)
            assertEquals(NOW, e.minute)
        }
        assertEquals(3, today.size)
        assertEquals(repeat, today[2].item)
        assertEquals(TODAY, today[2].dueDate)

        val yesterday = a.day(YESTERDAY)
        assertEquals(0, yesterday.countOf(floating))
        assertEquals(1, yesterday.countOf(repeat))
        assertEquals(0, yesterday.countOf(overdue))
        assertEquals(0, a.day(20261211).countOf(repeat))
        val tenth = a.day(20261210)
        assertEquals(1, tenth.countOf(overdue))
        assertFalse(tenth.isEmpty() || tenth[0].floating)
        val tomorrow = a.day(TOMORROW)
        assertEquals(0, tomorrow.countOf(floating))
        assertEquals(0, tomorrow.countOf(overdue))
        assertEquals(1, tomorrow.countOf(repeat))
    }

    // Spec "Undated task on today": after the dated ones, by priority then title; not on other days.
    @Test
    fun undatedTasksOnToday() {
        val a = Agenda()
        val lunch = a.event("Lunch", TODAY, hm(12, 30))
        val dated = a.task("Dated", TODAY)
        val alpha = a.create(Item(title = "Alpha", roles = Role.TASK, priority = 3), at(20261201, 9, 0))
        val zulu = a.task("Zulu", 0)
        val bravo = a.task("Bravo", 0)
        val done = a.create(Item(title = "Done", roles = Role.TASK, done = true, completedAt = at(20261201, 10, 0)), at(20261201, 9, 0))
        a.store.privateShown = false
        val secret = a.create(Item(title = "Secret", roles = Role.TASK, isPrivate = true), at(20261201, 9, 0))

        val today = a.day(TODAY)
        assertEquals(listOf(dated, bravo, zulu, alpha, lunch), today.map { it.item })
        for (i in 1..3) {
            assertTrue(today[i].floating)
            assertEquals(NOW, today[i].minute)
        }
        assertEquals(0, today.countOf(done))
        assertEquals(0, today.countOf(secret))
        for (other in listOf(YESTERDAY, TOMORROW)) assertEquals(0, a.day(other).countOf(zulu))
    }

    // Spec "Tasks by Home and Work": only tasks in those categories, due or done; events not filtered by it.
    @Test
    fun tasksByHomeAndWork() {
        val a = Agenda()
        val made = at(20261201, 9, 0)
        val home = a.task("Bins", TODAY)
        val work = a.task("Report", TODAY)
        val shop = a.task("Milk", TODAY)
        val plain = a.task("Plain", TODAY)
        val undated = a.task("Someday", 0)
        val done = a.doneTask("Filed", TODAY, at(TODAY, 10, 0))
        val event = a.event("Market", TODAY, hm(15, 0))
        a.categorise(home, "Home", made)
        a.categorise(work, "Work", made)
        a.categorise(shop, "Shop", made)
        a.categorise(undated, "Shop", made)
        a.categorise(done, "Shop", at(TODAY, 10, 0))
        a.categorise(event, "Shop", made)
        a.only(AgendaKind.Tasks, "Home", "Work")
        val today = a.day(TODAY)
        assertEquals(1, today.countOf(home))
        assertEquals(1, today.countOf(work))
        assertEquals(0, today.countOf(shop))
        assertEquals(0, today.countOf(plain))
        assertEquals(0, today.countOf(undated))
        assertEquals(0, today.countOf(done))
        assertEquals(1, today.countOf(event))
    }

    // Spec "Contacts by Work only", "Birthday of a filtered-out contact".
    @Test
    fun contactsByWorkOnly() {
        val a = Agenda()
        val ann = a.contact("Ann", at(TODAY, 9, 0), 19801214)
        val bob = a.contact("Bob", at(TODAY, 9, 30), 19751214)
        a.categorise(ann, "Work", at(TODAY, 9, 0))
        a.categorise(bob, "Home", at(TODAY, 9, 30))
        val note = a.note("Home note", at(TODAY, 10, 0))
        a.categorise(note, "Home", at(TODAY, 10, 0))
        a.only(AgendaKind.Contacts, "Work")
        val today = a.day(TODAY)
        assertEquals(1, today.countOf(ann))
        assertEquals(0, today.countOf(bob))
        assertEquals(1, today.countOf(note))
        val tomorrow = a.day(TOMORROW)
        assertEquals(1, tomorrow.countOf(ann))
        assertEquals(0, tomorrow.countOf(bob))
    }

    // Spec "None shows uncategorised"; a filter whose categories are all gone shows everything.
    @Test
    fun noneShowsUncategorised() {
        val a = Agenda()
        val plain = a.note("Plain", at(TODAY, 9, 0))
        val work = a.note("Work note", at(TODAY, 9, 30))
        a.categorise(work, "Work", at(TODAY, 9, 30))
        a.only(AgendaKind.Notes, none = true)
        var today = a.day(TODAY)
        assertEquals(1, today.countOf(plain))
        assertEquals(0, today.countOf(work))
        a.only(AgendaKind.Notes, "Work", none = true)
        today = a.day(TODAY)
        assertEquals(1, today.countOf(plain))
        assertEquals(1, today.countOf(work))
        a.only(AgendaKind.Notes, "Gone")
        today = a.day(TODAY)
        assertEquals(1, today.countOf(plain))
        assertEquals(1, today.countOf(work))
    }

    // A task that is also an event is filtered as an event.
    @Test
    fun timedTaskFollowsEvents() {
        val a = Agenda()
        val call = a.timedTask("Call", TODAY, hm(14, 0))
        a.categorise(call, "Work", at(20261201, 9, 0))
        a.only(AgendaKind.Tasks, none = true)
        assertEquals(1, a.day(TODAY).countOf(call))
        a.only(AgendaKind.Events, none = true)
        assertEquals(0, a.day(TODAY).countOf(call))
        a.only(AgendaKind.Events, "work") // names match without case
        assertEquals(1, a.day(TODAY).countOf(call))
    }

    // The emulator report of 2026-12-16: undated and overdue tasks in the ticked category stay on today.
    @Test
    fun tickedCategoryKeepsUndatedAndOverdueTasks() {
        val a = Agenda()
        val made = at(20261201, 9, 0)
        val bank = a.task("Call the bank", 0)
        val fence = a.task("Fix fence", YESTERDAY)
        val loft = a.task("Sort the loft", 0)
        a.categorise(bank, "h", made)
        a.categorise(fence, "h", made)
        a.only(AgendaKind.Tasks, "h")
        val today = a.day(TODAY)
        assertEquals(listOf(fence, bank), today.map { it.item })
        assertEquals(0, today.countOf(loft))
    }

    // An anniversary follows Contacts as a birthday does. (The device test's subtask half is about
    // how a subtask gets its parent's category, which the desktop does when it is made.)
    @Test
    fun anniversariesFollowContacts() {
        val a = Agenda()
        val sam = a.create(Item(title = "Sam", firstName = "Sam", roles = Role.CONTACT, anniversary = 20101214), at(20261101, 9, 0))
        a.categorise(sam, "Home", at(20261101, 9, 0))
        a.only(AgendaKind.Contacts, none = true)
        assertEquals(0, a.day(TOMORROW).countKind(Kind.Anniversary))
        a.only(AgendaKind.Contacts, "Home")
        assertEquals(1, a.day(TOMORROW).countKind(Kind.Anniversary))
    }

    // An item's category is its first tag by name, as the store names it.
    @Test
    fun theCategoryIsTheFirstTagByName() {
        val a = Agenda()
        val n = a.note("Both", at(TODAY, 9, 0))
        a.categorise(n, "work", at(TODAY, 9, 0))
        a.categorise(n, "Home", at(TODAY, 9, 0))
        assertEquals("Home", categoryName(a.store, n))
        a.only(AgendaKind.Notes, "Work")
        assertEquals(0, a.day(TODAY).countOf(n)) // its category is Home
        a.only(AgendaKind.Notes, "HOME")
        assertEquals(1, a.day(TODAY).countOf(n))
        assertNull(a.store.tagNamed("Shop"))
    }

    // Day bounds follow this PC's zone across a clock change: London goes forward at 01:00 UTC on 28 March 2027.
    @Test
    fun dayBoundsInTheDevicesZone() {
        val a = Agenda()
        val london = ZoneId.of("Europe/London")
        val early = a.note("Early", at(20270328, 0, 30)) // 00:30 GMT on the 28th
        val late = a.note("Late", at(20270328, 23, 30)) // 00:30 BST on the 29th
        val before = a.note("Before", at(20270327, 23, 59)) // the 27th
        fun day(d: Int) = buildAgendaDay(a.store, a.filter, d, 20270329, NOW, london)
        val sunday = day(20270328)
        assertEquals(listOf(early), sunday.map { it.item })
        assertEquals(hm(0, 30), sunday[0].minute)
        val monday = day(20270329)
        assertEquals(listOf(late), monday.map { it.item })
        assertEquals(hm(0, 30), monday[0].minute)
        assertEquals(1, day(20270327).countOf(before))
    }

    // "Work" and "work" from two copies are one category: ticking either shows items with both.
    @Test
    fun caseDuplicateCategoriesAreOne() {
        val a = Agenda()
        val ia = a.note("A", at(TODAY, 9, 0))
        val ib = a.note("B", at(TODAY, 9, 0))
        a.categorise(ia, "Work", at(TODAY, 9, 0))
        val first = a.store.tagNamed("Work")!!
        // Another copy's own "work", tagging B: written to the log as a sync would, then read again.
        val other = RecordId.random(SecureRandomSource)
        val log = a.store.log
        assertNotNull(log.append { v, origin -> encodeTag(Tag(other, "work")).copy(version = v, origin = origin) })
        assertNotNull(
            log.append { v, origin ->
                encodeLink(Link(RecordId.random(SecureRandomSource), ib, other, LinkType.HasTag.code)).copy(version = v, origin = origin)
            },
        )
        val store = PimStore(JvmFiles(), a.clock, SecureRandomSource, a.dir.path)
        assertNotEquals(Log.OpenStatus.Failed, store.open().log.status)
        store.privateShown = true
        assertEquals(2, store.allTags().size)
        val shown = store.tagNamed("WORK")!!
        assertEquals(minOf(first, other), shown)
        assertEquals(shown, categoryOf(store, ia))
        assertEquals(shown, categoryOf(store, ib))
        for (ticked in listOf("work", "Work")) {
            val f = AgendaFilter(categories = mapOf(AgendaKind.Notes to AgendaCategories(tags = listOf(ticked))))
            val entries = buildAgendaDay(store, f, TODAY, TODAY, NOW, UTC)
            assertEquals(1, entries.countOf(ia))
            assertEquals(1, entries.countOf(ib))
        }
    }

    // A done task with a rule counts as repeating wherever its dates are (ItemSummary::kRepeats).
    @Test
    fun aDoneTaskWithARuleIsRepeating() {
        val a = Agenda()
        val id = a.create(Item(title = "Water", roles = Role.TASK, dueDate = 20261201, repeatRule = "FREQ=DAILY", completedAt = at(TODAY, 9, 0)), at(20261201, 9, 0))
        val rows = agendaDays(a.store, AgendaFilter(0, 0), TODAY, NOW, UTC).single().rows!!
        val done = rows.single { it.item == id && it.kind == Kind.TaskDone }
        assertTrue(done.repeating)
    }

    // The lines drawn: times, details, checkboxes and the now line's place.
    @Test
    fun rowsShowTimesAndTheNowLine() {
        val a = Agenda()
        a.event("Lunch", TODAY, hm(12, 30))
        a.task("Post a letter", TODAY)
        a.doneTask("Filed", TODAY, at(TODAY, 10, 0))
        a.contact("Ann", at(20261101, 9, 0), 19801213)
        val rows = agendaDays(a.store, AgendaFilter(0, 0), TODAY, NOW, UTC).single().rows!!
        assertEquals(listOf("Ann's birthday (46)", "Filed", "Post a letter", "Lunch"), rows.map { it.title })
        assertEquals(listOf("all day", "10:00", "", "12:30"), rows.map { it.time })
        assertEquals(listOf(null, true, false, null), rows.map { it.checked })
        assertEquals("12:30\u201313:00", rows[3].detail)
        assertEquals(2, nowLineIndex(rows, NOW)) // above the floating task
        assertEquals(rows.size, rows.map { it.key }.toSet().size)
    }
}
