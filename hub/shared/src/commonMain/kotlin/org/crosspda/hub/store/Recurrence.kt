package org.crosspda.hub.store

// The repeat-rule subset (FREQ, INTERVAL, BYDAY, BYMONTHDAY, UNTIL) and its
// expansion; port of lib/PimStore/src/PimRecurrence.cpp. Dates are YYYYMMDD.

private val DAY_NAMES = arrayOf("MO", "TU", "WE", "TH", "FR", "SA", "SU")
private const val MAX_EMPTY_PERIODS = 1000

private fun isLeapYear(y: Int) = (y % 4 == 0 && y % 100 != 0) || y % 400 == 0

fun daysInMonth(year: Int, month: Int): Int {
    val days = intArrayOf(31, 28, 31, 30, 31, 30, 31, 31, 30, 31, 30, 31)
    if (month !in 1..12) return 0
    return if (month == 2 && isLeapYear(year)) 29 else days[month - 1]
}

private fun validYmd(y: Int, m: Int, d: Int) = y in 1..9999 && m in 1..12 && d >= 1 && d <= daysInMonth(y, m)
private fun makeDate(y: Int, m: Int, d: Int) = y * 10000 + m * 100 + d


/** Days since 1970-01-01 (Howard Hinnant's days_from_civil). */
fun dayNumber(date: Int): Int {
    var y = date / 10000
    val m = date / 100 % 100
    val d = date % 100
    if (m <= 2) y -= 1
    val era = (if (y >= 0) y else y - 399) / 400
    val yoe = y - era * 400
    val doy = (153 * (m + (if (m > 2) -3 else 9)) + 2) / 5 + d - 1
    val doe = yoe * 365 + yoe / 4 - yoe / 100 + doy
    return era * 146097 + doe - 719468
}

fun dateFromDay(day: Int): Int {
    val z = day + 719468
    val era = (if (z >= 0) z else z - 146096) / 146097
    val doe = z - era * 146097
    val yoe = (doe - doe / 1460 + doe / 36524 - doe / 146096) / 365
    var y = yoe + era * 400
    val doy = doe - (365 * yoe + yoe / 4 - yoe / 100)
    val mp = (5 * doy + 2) / 153
    val d = doy - (153 * mp + 2) / 5 + 1
    val m = mp + if (mp < 10) 3 else -9
    if (m <= 2) y += 1
    return makeDate(y, m, d)
}

/** 0 = Monday ... 6 = Sunday. */
fun weekdayOf(date: Int): Int = ((dayNumber(date) % 7) + 7 + 3) % 7

fun addDays(date: Int, days: Int): Int = dateFromDay(dayNumber(date) + days)

data class RepeatRule(
    val freq: Freq = Freq.Daily,
    val interval: Int = 1,
    /** Weekly: bit 0 = Monday ... bit 6 = Sunday; 0 = the start's weekday. */
    val weekdays: Int = 0,
    val monthDay: Int = 0,
    val ordinal: Int = 0,
    val ordinalDay: Int = 0,
    /** Last possible date, included; 0 = for ever. */
    val until: Int = 0,
) {
    enum class Freq { Daily, Weekly, Monthly, Yearly }

    /** The writer's order: FREQ;INTERVAL;BYDAY;BYMONTHDAY;UNTIL, leaving out INTERVAL=1 and unused parts. */
    fun format(): String {
        val sb = StringBuilder("FREQ=").append(freq.name.uppercase())
        if (interval > 1) sb.append(";INTERVAL=").append(interval)
        if (weekdays != 0) {
            sb.append(";BYDAY=").append((0 until 7).filter { weekdays and (1 shl it) != 0 }.joinToString(",") { DAY_NAMES[it] })
        } else if (ordinal != 0) {
            sb.append(";BYDAY=").append(ordinal).append(DAY_NAMES[ordinalDay % 7])
        }
        if (monthDay != 0) sb.append(";BYMONTHDAY=").append(monthDay)
        if (until != 0) sb.append(";UNTIL=").append(until.toString().padStart(8, '0'))
        return sb.toString()
    }

    companion object {
        /** Null for anything outside the supported subset. */
        fun parse(text: String): RepeatRule? {
            if (text.endsWith(";")) return null
            var rule = RepeatRule()
            var haveFreq = false
            var haveInterval = false
            var haveByDay = false
            var haveMonthDay = false
            var haveUntil = false
            var anyOrdinal = false
            var byDayCount = 0
            if (text.isEmpty()) return null
            for (part in text.split(';')) {
                val eq = part.indexOf('=')
                if (eq < 0) return null
                val key = part.substring(0, eq)
                val value = part.substring(eq + 1)
                when {
                    key == "FREQ" && !haveFreq -> {
                        haveFreq = true
                        rule = rule.copy(
                            freq = when (value) {
                                "DAILY" -> Freq.Daily
                                "WEEKLY" -> Freq.Weekly
                                "MONTHLY" -> Freq.Monthly
                                "YEARLY" -> Freq.Yearly
                                else -> return null
                            },
                        )
                    }
                    key == "INTERVAL" && !haveInterval -> {
                        haveInterval = true
                        val n = parseUint(value) ?: return null
                        if (n !in 1..99) return null
                        rule = rule.copy(interval = n.toInt())
                    }
                    key == "BYDAY" && !haveByDay -> {
                        haveByDay = true
                        for (p in value.split(',')) {
                            var name = p
                            var ordinal = 0
                            if (p.length == 3 && p[0] in '1'..'4') {
                                ordinal = p[0] - '0'
                                name = p.substring(1)
                            }
                            val day = DAY_NAMES.indexOf(name)
                            if (day < 0) return null
                            if (ordinal != 0) {
                                anyOrdinal = true
                                rule = rule.copy(ordinal = ordinal, ordinalDay = day)
                            } else {
                                if (rule.weekdays and (1 shl day) != 0) return null
                                rule = rule.copy(weekdays = rule.weekdays or (1 shl day))
                            }
                            byDayCount++
                        }
                    }
                    key == "BYMONTHDAY" && !haveMonthDay -> {
                        haveMonthDay = true
                        val n = parseUint(value) ?: return null
                        if (n !in 1..31) return null
                        rule = rule.copy(monthDay = n.toInt())
                    }
                    key == "UNTIL" && !haveUntil -> {
                        haveUntil = true
                        if (value.length != 8) return null
                        val n = parseUint(value)?.toInt() ?: return null
                        if (!validYmd(n / 10000, n / 100 % 100, n % 100)) return null
                        rule = rule.copy(until = n)
                    }
                    else -> return null
                }
            }
            if (!haveFreq) return null
            when (rule.freq) {
                Freq.Daily, Freq.Yearly -> if (haveByDay || haveMonthDay) return null
                Freq.Weekly -> if (anyOrdinal || haveMonthDay || (haveByDay && rule.weekdays == 0)) return null
                Freq.Monthly -> if (haveByDay && (!anyOrdinal || byDayCount != 1 || haveMonthDay)) return null
            }
            return rule
        }

        private fun parseUint(s: String): Long? {
            if (s.isEmpty() || s.length > 9 || s.any { it !in '0'..'9' }) return null
            return s.toLong()
        }
    }
}

/** Steps through the occurrences of one rule from a lower bound. */
class OccurrenceWalker(private val rule: RepeatRule, private val start: Int, lowerBound: Int) {
    private val startDay = dayNumber(start)
    private val lower = maxOf(lowerBound, start)
    private var period: Long
    private val pending = IntArray(7)
    private var pendingCount = 0
    private var pendingIndex = 0
    private var emptyPeriods = 0
    private var started = false

    init {
        val sy = start / 10000
        val sm = start / 100 % 100
        val ly = lower / 10000
        val lm = lower / 100 % 100
        val p: Long = when (rule.freq) {
            RepeatRule.Freq.Daily -> (dayNumber(lower) - startDay).toLong()
            RepeatRule.Freq.Weekly -> ((dayNumber(lower) - (startDay - weekdayOf(start))) / 7).toLong()
            RepeatRule.Freq.Monthly -> ((ly * 12 + lm) - (sy * 12 + sm)).toLong()
            RepeatRule.Freq.Yearly -> (ly - sy).toLong()
        }
        period = maxOf(0L, p) / rule.interval * rule.interval
    }

    private fun fillPeriod(): Boolean {
        pendingCount = 0
        pendingIndex = 0
        val sy = start / 10000
        val sm = start / 100 % 100
        val sd = start % 100
        when (rule.freq) {
            RepeatRule.Freq.Daily -> pending[pendingCount++] = dateFromDay(startDay + period.toInt())
            RepeatRule.Freq.Weekly -> {
                val monday = startDay - weekdayOf(start) + period.toInt() * 7
                val days = if (rule.weekdays != 0) rule.weekdays else 1 shl weekdayOf(start)
                for (d in 0 until 7) if (days and (1 shl d) != 0) pending[pendingCount++] = dateFromDay(monday + d)
            }
            RepeatRule.Freq.Monthly -> {
                val index = sy.toLong() * 12 + (sm - 1) + period
                val y = (index / 12).toInt()
                val m = (index % 12).toInt() + 1
                if (y > 9999) return false
                var d = sd
                if (rule.monthDay != 0) d = rule.monthDay
                if (rule.ordinal != 0) {
                    val first = weekdayOf(makeDate(y, m, 1))
                    d = 1 + (rule.ordinalDay - first + 7) % 7 + 7 * (rule.ordinal - 1)
                }
                if (validYmd(y, m, d)) pending[pendingCount++] = makeDate(y, m, d) // the 31st skips short months
            }
            RepeatRule.Freq.Yearly -> {
                val y = sy + period
                if (y > 9999) return false
                if (validYmd(y.toInt(), sm, sd)) pending[pendingCount++] = makeDate(y.toInt(), sm, sd)
            }
        }
        return true
    }

    /** The next occurrence start, or 0 when the series has ended. */
    fun next(): Int {
        while (true) {
            if (pendingIndex >= pendingCount) {
                if (started) period += rule.interval
                started = true
                if (!fillPeriod()) return 0
                if (pendingCount == 0) {
                    if (++emptyPeriods > MAX_EMPTY_PERIODS) return 0
                    continue
                }
            }
            val date = pending[pendingIndex++]
            if (date < start || date < lower) continue
            if (rule.until != 0 && date > rule.until) return 0
            emptyPeriods = 0
            return date
        }
    }
}

/**
 * Each occurrence start of a series starting on [start], in order, whose days
 * [date, date + spanDays] overlap [from, to], skipping [excluded].
 */
fun occurrences(rule: RepeatRule, start: Int, spanDays: Int, from: Int, to: Int, excluded: Collection<Int> = emptyList()): List<Int> {
    if (start == 0 || to < from) return emptyList()
    val lower = if (dayNumber(from) - spanDays > dayNumber(start)) addDays(from, -spanDays) else start
    val walker = OccurrenceWalker(rule, start, lower)
    val out = ArrayList<Int>()
    var date = walker.next()
    while (date != 0 && date <= to) {
        if (date !in excluded) out += date
        date = walker.next()
    }
    return out
}

fun nextOccurrence(rule: RepeatRule, start: Int, date: Int): Int = OccurrenceWalker(rule, start, date).next()

fun previousOccurrence(rule: RepeatRule, start: Int, date: Int): Int {
    if (start == 0 || date < start) return 0
    var window = 8 * rule.interval
    while (true) {
        val back = dayNumber(date) - window
        val lower = if (back > dayNumber(start)) dateFromDay(back) else start
        val walker = OccurrenceWalker(rule, start, lower)
        var last = 0
        var d = walker.next()
        while (d != 0 && d <= date) {
            last = d
            d = walker.next()
        }
        if (last != 0 || lower == start) return last
        window *= 4
    }
}
