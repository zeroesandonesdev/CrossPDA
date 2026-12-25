package org.crosspda.hub.desktop

import org.crosspda.hub.store.Item
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.WallClock
import java.io.File
import java.nio.file.Files
import java.time.ZoneId
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotEquals
import kotlin.test.assertTrue

private const val H = 60
private val LONDON_PC: ZoneId = ZoneId.of("Europe/London")

/** Events shown in the PC's time: mirrors test/pim_ui/PimEventTimeTest.cpp with a London PC. */
class EventTimeTest {
    private val dir: File = Files.createTempDirectory("hub-time").toFile()
    private val store = PimStore(JvmFiles(), object : WallClock {
        override fun nowMs() = 1_796_112_000_000 // 2026-12-01
    }, SecureRandomSource, dir.path).also { assertNotEquals(Log.OpenStatus.Failed, it.open().log.status) }

    @AfterTest
    fun cleanUp() {
        dir.deleteRecursively()
    }

    /** [start] < 0: all day; [end] < 0: no end. */
    private fun event(title: String, date: Int, start: Int, end: Int, zone: String, rule: String = "", endDate: Int = 0): RecordId {
        val e = Item(title = title, roles = Role.EVENT, startDate = date, timeZone = zone, repeatRule = rule)
        if (endDate != 0) e.endDate = endDate
        if (start < 0) e.allDay = true else {
            e.startTime = start
            if (end >= 0) e.endTime = end
        }
        assertTrue(store.createItem(e))
        return e.id
    }

    private fun on(from: Int, to: Int) = deviceOccurrences(store, from, to, LONDON_PC)

    @Test
    fun newYorkOnALondonPcInDecember() {
        val call = event("Call", 20261210, 9 * H, 10 * H, "America/New_York")
        val found = on(20261210, 20261210).single()
        assertEquals(call, found.item)
        assertEquals(20261210, found.date)
        assertEquals(14 * H, found.startTime) // 5 hours behind
        assertEquals(15 * H, found.endTime)
        assertEquals(20261210, found.eventDate)
    }

    /** The US changes on 14 March, Europe on 28 March 2027: four hours apart in between. */
    @Test
    fun marchGapWeeks() {
        event("Standup", 20270301, 9 * H, 10 * H, "America/New_York", "FREQ=WEEKLY")
        assertEquals(listOf(14 * H, 14 * H, 13 * H, 13 * H, 14 * H, 14 * H), on(20270301, 20270405).map { it.startTime })
    }

    @Test
    fun lateEveningMovesToTheNextDay() {
        event("Late", 20261210, 21 * H, 22 * H, "America/New_York")
        assertTrue(on(20261210, 20261210).isEmpty())
        val next = on(20261211, 20261211).single()
        assertEquals(20261211, next.date)
        assertEquals(2 * H, next.startTime)
        assertEquals(20261210, next.eventDate) // opens and edits by its own date
    }

    @Test
    fun crossingMidnightCoversBothDays() {
        event("Show", 20261210, 18 * H, 21 * H, "America/New_York")
        val first = on(20261210, 20261210).single()
        assertEquals(1, on(20261211, 20261211).size)
        assertEquals(20261210, first.date)
        assertEquals(20261211, first.endDate)
        assertEquals(23 * H, first.startTime)
        assertEquals(2 * H, first.endTime)
        // Listed on both days, untimed, as other multi-day events.
        for (day in calendarDays(store, 20261210, 20261211, 20261210, CalendarMode.Events, LONDON_PC) { "" }) {
            val e = day.entries.single()
            assertEquals(false, e.timed, "${day.date}")
            assertEquals(20261210, e.eventDate, "${day.date}")
        }
    }

    @Test
    fun endingAtThePcsMidnightStaysOnOneDay() {
        event("Evening", 20261210, 14 * H, 19 * H, "America/New_York") // 19:00-24:00 in London
        val found = on(20261210, 20261211).single()
        assertEquals(20261210, found.endDate)
        assertEquals(23 * H + 59, found.endTime)
    }

    @Test
    fun allDayFloatingAndUnknownKeepTheirTimes() {
        event("Holiday", 20261210, -1, -1, "America/New_York")
        event("Lunch", 20261210, 12 * H, 13 * H, "")
        event("Odd", 20261210, 15 * H, 16 * H, "Mars/Olympus_Mons")
        val found = on(20261210, 20261210)
        assertEquals(listOf(12 * H, 15 * H, null), found.map { it.startTime }) // untimed last
        for (o in found) assertEquals(o.date, o.eventDate)
    }

    /** As the device's IANA table: an offset or other non-region name keeps the stored times. */
    @Test
    fun onlyRegionNamesMoveTimes() {
        for (zone in listOf("+05:00", "Z", "UTC+5")) event("Odd $zone", 20261210, 9 * H, 10 * H, zone)
        assertEquals(listOf(9 * H, 9 * H, 9 * H), on(20261210, 20261210).map { it.startTime })
    }

    @Test
    fun rowKeysForgetASaveThatWasNotWritten() {
        val keys = RowKeys()
        assertEquals(listOf(0, 1), keys.match(listOf("a", "b")))
        keys.sent(0, "x")
        keys.unsent(0, "x")
        // "x" (from elsewhere) takes no row's key by a claim that never landed; "a"'s place went to "b".
        assertEquals(listOf(1, 2), keys.match(listOf("b", "x")))
    }

    /** A daily 19:30 New York event starts at 00:30 London on the 14th (the 13th's) and again at 23:30 (the 14th's). */
    @Test
    fun twoOccurrencesOnOnePcDay() {
        val daily = event("Evening", 20270310, 19 * H + 30, 20 * H, "America/New_York", "FREQ=DAILY")
        val found = on(20270314, 20270314)
        assertEquals(listOf(30, 23 * H + 30), found.map { it.startTime })
        assertEquals(listOf(20270313, 20270314), found.map { it.eventDate })
        val entries = calendarDays(store, 20270314, 20270314, 20270314, CalendarMode.Events, LONDON_PC) { "" }.single().entries
        assertEquals(listOf(daily, daily), entries.map { it.item })
        assertEquals(listOf(20270313, 20270314), entries.map { it.eventDate })
    }
}
