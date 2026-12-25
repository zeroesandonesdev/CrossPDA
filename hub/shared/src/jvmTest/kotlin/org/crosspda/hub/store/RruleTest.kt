package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** test/pim_fixtures/rrule/cases.json, as test/pim_store/FixtureTest.cpp checks it. */
class RruleTest {
    @Test
    fun casesExpandAsTheFixturesSay() {
        val doc = fixtureJson("rrule/cases.json")
        val cases = doc["cases"]!!.arr
        assertTrue(cases.size >= 20)
        for (c in cases) {
            val o = c.obj
            val text = o["rule"]!!.str
            val rule = assertNotNull(RepeatRule.parse(text), o["name"]!!.str)
            assertEquals(text, rule.format(), "writer order")
            val got = occurrences(rule, o["start"]!!.num.toInt(), o["spanDays"]!!.num.toInt(), o["from"]!!.num.toInt(),
                o["to"]!!.num.toInt(), o["excluded"]!!.arr.map { it.num.toInt() })
            assertEquals(o["occurrences"]!!.arr.map { it.num.toInt() }, got, o["name"]!!.str)
        }
        val invalid = doc["invalid"]!!.arr
        assertTrue(invalid.size >= 10)
        for (c in invalid) assertNull(RepeatRule.parse(c.obj["rule"]!!.str), c.obj["why"]!!.str)
    }

    @Test
    fun nextAndPreviousOccurrences() {
        val weekly = RepeatRule.parse("FREQ=WEEKLY;BYDAY=TU,TH")!!
        assertEquals(20270107, nextOccurrence(weekly, 20270105, 20270106))
        assertEquals(20270105, previousOccurrence(weekly, 20270105, 20270106))
        assertEquals(0, previousOccurrence(weekly, 20270105, 20270104))
        assertEquals(3, weekdayOf(20270107)) // a Thursday
    }
}
