package org.crosspda.hub.desktop.ui.components

import androidx.compose.ui.semantics.Role
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import java.time.DayOfWeek
import java.time.LocalDate
import java.time.YearMonth
import java.time.format.TextStyle
import java.util.Locale

// A small month (design D6): Monday-first weeks like the device, days with
// items in bold, today in the today colour, the picked day filled.

/** The 42 days shown for [month]: from the Monday on or before the 1st. */
fun monthGrid(month: YearMonth): List<LocalDate> {
    val first = month.atDay(1)
    val start = first.minusDays((first.dayOfWeek.value - DayOfWeek.MONDAY.value).toLong())
    return List(42) { start.plusDays(it.toLong()) }
}

/**
 * The small month for [month], tagged [tag]; days are tagged "[tag]-<yyyy-mm-dd>".
 * [onMonth] gets -1 or +1 from the arrows; null hides them. A double click
 * on a day calls [onOpen] after [onPick].
 */
@Composable
fun SmallMonth(
    month: YearMonth,
    today: LocalDate,
    selected: LocalDate?,
    marked: Set<LocalDate>,
    tag: String,
    onPick: (LocalDate) -> Unit,
    onMonth: ((Int) -> Unit)? = null,
    onOpen: (LocalDate) -> Unit = {},
) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(Modifier.border(1.dp, c.divider).padding(skin.metrics.sDp).testTag(tag)) {
        Row(Modifier.fillMaxWidth().padding(bottom = skin.metrics.sDp), verticalAlignment = Alignment.CenterVertically) {
            if (onMonth != null) Box(Modifier.focusOutline().clickable(role = Role.Button) { onMonth(-1) }.then(described("Previous month")).padding(horizontal = skin.metrics.sDp).testTag("$tag-prev")) {
                Label("\u25C0", TextRole.Small, c.secondary)
            }
            Label(month.month.getDisplayName(TextStyle.FULL, Locale.UK), TextRole.Detail, bold = true, modifier = Modifier.weight(1f))
            Label("${month.year}", TextRole.Small, c.secondary)
            if (onMonth != null) Box(Modifier.focusOutline().clickable(role = Role.Button) { onMonth(1) }.then(described("Next month")).padding(horizontal = skin.metrics.sDp).testTag("$tag-next")) {
                Label("\u25B6", TextRole.Small, c.secondary)
            }
        }
        Row(Modifier.fillMaxWidth()) {
            for (d in DayOfWeek.entries) Box(Modifier.weight(1f), contentAlignment = Alignment.Center) {
                Label(d.getDisplayName(TextStyle.NARROW, Locale.UK), TextRole.Caption, c.faint)
            }
        }
        for (week in monthGrid(month).chunked(7)) {
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.SpaceEvenly) {
                for (day in week) {
                    val inMonth = YearMonth.from(day) == month
                    val isSelected = day == selected
                    val color = when {
                        isSelected -> c.onAccent
                        day == today -> c.today
                        inMonth -> c.text
                        else -> c.faint
                    }
                    Box(
                        Modifier.weight(1f).background(if (isSelected) accentFillFor(c) else Color.Transparent, RoundedCornerShape(skin.metrics.cornerSmallDp))
                            .clicks({ onPick(day) }, { onOpen(day) }).padding(vertical = skin.metrics.xsDp).testTag("$tag-$day"),
                        contentAlignment = Alignment.Center,
                    ) {
                        Label("${day.dayOfMonth}", TextRole.Small, color, bold = day in marked || day == today)
                    }
                }
            }
        }
    }
}
