package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.LINE_WIDTH
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.launch
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.isShiftPressed
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.accentFillFor
import org.crosspda.hub.desktop.ui.components.LazyScrollPane
import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.background
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.LazyListState
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableIntStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshotFlow
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.isMetaPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withContext
import org.crosspda.hub.desktop.AgendaDayView
import org.crosspda.hub.desktop.AgendaEntry
import org.crosspda.hub.desktop.AgendaPick
import org.crosspda.hub.desktop.AgendaRow
import org.crosspda.hub.desktop.formatTime
import org.crosspda.hub.desktop.longDate
import org.crosspda.hub.desktop.nowLineIndex
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.NowLine
import org.crosspda.hub.desktop.ui.components.TimelineRow
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole

// The Agenda (design D2): one timeline across the whole screen, a day after
// another, opening with now in view. One click picks a line, a double click
// or Enter opens it, the box ticks a task off.

/** Lines above the now line left in view when the Agenda opens or jumps to now. */
private const val ABOVE_NOW = 3

/** Where [AgendaPanel] should scroll; [n] makes each ask a new one. */
internal sealed class Jump {
    abstract val n: Int

    data class Now(override val n: Int) : Jump()
    data class Day(val step: Int, override val n: Int) : Jump()
}

/** The Agenda's scroll position, shared with the frame's keys (Ctrl+T, Alt+Left / Right). */
class AgendaScroll {
    internal val list = LazyListState()
    private var count = 0
    internal var jump by mutableStateOf<Jump?>(null)
    /** The day at the top of the view, or 0 before the first layout. */
    var topDay by mutableIntStateOf(0)
        internal set

    fun now() {
        jump = Jump.Now(++count)
    }

    /** A day back (-1) or on (1) from the day at the top. */
    fun step(direction: Int) {
        jump = Jump.Day(direction, ++count)
    }

    /** The find bar over the timeline is open (redesign 16.12). */
    var finding by mutableStateOf(false)
        private set
    /** Counts Finds: each one puts the focus in the bar's box, its text selected. */
    var findAsked by mutableIntStateOf(0)
        private set

    /** Find: opens the find bar (or goes back to its box). */
    fun find() {
        finding = true
        findAsked++
    }

    fun closeFind() {
        finding = false
    }
}

/** The find bar's box width, in dp. */
private const val FIND_BOX_WIDTH = 240f

/** One line of the timeline as laid out: a day's heading, a line, the now line or a day not built yet. */
private sealed class Line(val key: String, val date: Int) {
    class Heading(date: Int) : Line("day-$date", date)
    class Entry(date: Int, val row: AgendaRow) : Line("row-$date-${row.key}", date)
    class Now(date: Int) : Line("now", date)
    class Loading(date: Int) : Line("loading-$date", date)
}

private fun lines(days: List<AgendaDayView>, today: Int, now: Int): List<Line> {
    val out = ArrayList<Line>()
    for (d in days) {
        out += Line.Heading(d.date)
        val rows = d.rows
        if (rows == null) {
            out += Line.Loading(d.date)
            continue
        }
        val at = if (d.date == today) nowLineIndex(rows, now) else -1
        for ((i, r) in rows.withIndex()) {
            if (i == at) out += Line.Now(d.date)
            out += Line.Entry(d.date, r)
        }
        if (at == rows.size) out += Line.Now(d.date)
    }
    return out
}

/**
 * The Agenda panel. [days] come from the store's worker; [onInView] tells
 * it which days are shown so the ones near them are built. [onMinute] is
 * called each minute so the now line follows the clock.
 */
@OptIn(ExperimentalFoundationApi::class)
@Composable
fun AgendaPanel(
    days: List<AgendaDayView>,
    today: Int,
    now: Int,
    pick: AgendaPick?,
    scroll: AgendaScroll,
    onPick: (AgendaPick?) -> Unit,
    onOpen: (AgendaRow, Int) -> Unit,
    onTick: (AgendaRow) -> Unit,
    onDelete: (AgendaRow) -> Unit,
    onCopy: (AgendaRow) -> Unit,
    onInView: (Int, Int) -> Unit,
    onMinute: () -> Unit,
    /** Changes each time the Agenda comes on screen with a fresh read: it scrolls to now then. */
    entered: Int = 0,
    /** The timeline's focus, so the window can give it the keys. */
    focus: FocusRequester = remember { FocusRequester() },
    modifier: Modifier = Modifier,
) {
    val skin = LocalSkin.current
    val c = skin.colors
    val scope = rememberCoroutineScope()
    val all = remember(days, today, now) { lines(days, today, now) }
    val list = scroll.list
    val entries = all.filterIsInstance<Line.Entry>()
    val picked = pick?.let { p -> entries.firstOrNull { it.date == p.date && it.row.key == p.key } }
    // A line that went (deleted, filtered, a sync) is no longer picked.
    LaunchedEffect(pick, picked == null, days) { if (pick != null && picked == null && days.any { it.date == pick.date && it.rows != null }) onPick(null) }

    val latest by rememberUpdatedState(all)
    // Opens with now in view: on each read that brings the Agenda on screen (the days it
    // brings come in the same frame), once there is something to show.
    val day by rememberUpdatedState(today)
    LaunchedEffect(entered) {
        val ls = snapshotFlow { latest }.first { it.isNotEmpty() }
        list.scrollToItem(nowIndex(ls, day).minus(ABOVE_NOW).coerceAtLeast(0))
    }
    LaunchedEffect(scroll.jump) {
        val j = scroll.jump ?: return@LaunchedEffect
        val ls = latest
        if (ls.isEmpty()) return@LaunchedEffect
        val target = when (j) {
            is Jump.Now -> nowIndex(ls, today).minus(ABOVE_NOW).coerceAtLeast(0)
            is Jump.Day -> {
                val top = ls.getOrNull(list.firstVisibleItemIndex)?.date ?: today
                val headings = ls.withIndex().filter { it.value is Line.Heading }
                val at = headings.indexOfFirst { it.value.date == top }
                headings.getOrNull((at + j.step).coerceIn(0, headings.lastIndex))?.index ?: 0
            }
        }
        list.scrollToItem(target)
        // Done: a new panel for this scroll state (the Agenda opened again) mustn't repeat it.
        scroll.jump = null
    }
    // Which days are in view: they and the days near them get built; the top one is "the day" for [<] and [>].
    LaunchedEffect(list) {
        snapshotFlow { list.layoutInfo.visibleItemsInfo.map { it.index } }.collect { shown ->
            val ls = latest
            val dates = shown.mapNotNull { ls.getOrNull(it)?.date }
            if (dates.isEmpty()) return@collect
            scroll.topDay = ls.getOrNull(list.firstVisibleItemIndex)?.date ?: dates.first()
            onInView(dates.min(), dates.max())
        }
    }
    val minute by rememberUpdatedState(onMinute)
    LaunchedEffect(Unit) {
        // Off the UI dispatcher: a wait here never holds the window (or a test) up.
        withContext(Dispatchers.Default) {
            while (true) {
                delay(60_000 - System.currentTimeMillis() % 60_000)
                minute()
            }
        }
    }

    Column(modifier.fillMaxSize()) {
        Row(
            Modifier.fillMaxWidth().background(c.header).padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp),
            verticalAlignment = Alignment.CenterVertically,
            horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
        ) {
            // No screen name: the icon bar says it (design D19).
            ActionLink("\u25C0", "agenda-prev", { scroll.step(-1) }, description = "Previous day")
            ActionLink("Now", "agenda-now", { scroll.now() }, primary = true)
            ActionLink("\u25B6", "agenda-next", { scroll.step(1) }, description = "Next day")
            Spacer(Modifier.weight(1f))
            // The day at the top of the view: the one ◀ and ▶ move from.
            Label(if (scroll.topDay != 0) longDate(scroll.topDay) else "", TextRole.Body, c.text, bold = true, tag = "agenda-top", maxLines = 1)
        }
        // The bar closes when the Agenda goes (another screen): coming back, the timeline has the keys.
        DisposableEffect(scroll) { onDispose { scroll.closeFind() } }
        if (scroll.finding) FindBar(scroll, all, picked, onPick = { at, e ->
            onPick(AgendaPick(e.date, e.row.key))
            // The found line under its day's heading.
            scope.launch { list.scrollToItem((at - 1).coerceAtLeast(0)) }
        }, onClose = {
            scroll.closeFind()
            // Back to the timeline, the found line still picked.
            runCatching { focus.requestFocus() }
        })
        LazyScrollPane(list, Modifier.weight(1f).fillMaxWidth()) { gutter ->
            LazyColumn(
                Modifier.fillMaxSize().then(gutter).focusRequester(focus).focusable().testTag("agenda")
                    .onKeyEvent { e ->
                        if (e.type != KeyEventType.KeyDown) return@onKeyEvent false
                        val ctrl = e.isCtrlPressed || e.isMetaPressed
                        val row = picked?.row
                        val i = picked?.let { entries.indexOf(it) } ?: -1
                        when {
                            e.key == Key.DirectionDown && !e.isAltPressed -> {
                                entries.getOrNull(i + 1)?.let { onPick(AgendaPick(it.date, it.row.key)) }
                                true
                            }
                            e.key == Key.DirectionUp && !e.isAltPressed -> {
                                entries.getOrNull(if (i < 0) 0 else i - 1)?.let { onPick(AgendaPick(it.date, it.row.key)) }
                                true
                            }
                            row == null -> false
                            e.key == Key.Enter || e.key == Key.NumPadEnter || (ctrl && e.key == Key.E) -> { onOpen(row, picked.date); true }
                            e.key == Key.Delete -> { onDelete(row); true }
                            ctrl && e.key == Key.C -> { onCopy(row); true }
                            else -> false
                        }
                    },
                state = list,
            ) {
                for (line in all) {
                    // A day's date line stays at the top while its lines scroll under it.
                    if (line is Line.Heading) {
                        stickyHeader(key = line.key) { DayHeading(line.date, today) }
                        continue
                    }
                    item(key = line.key) {
                    when (line) {
                        is Line.Heading -> {}
                        is Line.Now -> NowLine(formatTime(now))
                        is Line.Loading -> Box(Modifier.fillMaxWidth().padding(skin.metrics.lDp).testTag("agenda-loading-${line.date}")) {
                            Label("\u2026", TextRole.Small, c.faint)
                        }
                        is Line.Entry -> {
                            val r = line.row
                            TimelineRow(
                                time = r.time,
                                title = r.title,
                                detail = r.detail,
                                tag = "agenda-row-${line.date}-${r.title}",
                                icon = iconOf(r.kind),
                                checked = r.checked,
                                onCheck = { onTick(r) },
                                muted = line.date < today,
                                selected = picked === line,
                                locked = r.locked,
                                onSelect = {
                                    onPick(AgendaPick(line.date, r.key))
                                    focus.requestFocus()
                                },
                                onOpen = { onOpen(r, line.date) },
                                divider = true,
                            )
                        }
                    }
                    }
                }
            }
        }
    }
}

/**
 * The find bar (redesign 16.12): a box ("agenda-find") whose text finds a
 * line by title or detail in the days loaded. Typing goes to the first match
 * at or after the top of the view; Enter goes to the next, Shift+Enter to the
 * previous (both wrap); "No match" says when none has it; Escape or the
 * close mark closes the bar, the line found staying picked.
 */
@Composable
private fun FindBar(scroll: AgendaScroll, all: List<Line>, picked: Line.Entry?, onPick: (Int, Line.Entry) -> Unit, onClose: () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    var query by remember { mutableStateOf("") }
    fun matches(q: String): List<IndexedValue<Line.Entry>> {
        val text = q.trim()
        if (text.isEmpty()) return emptyList()
        return all.withIndex().mapNotNull { (i, l) ->
            (l as? Line.Entry)?.takeIf { it.row.title.contains(text, ignoreCase = true) || it.row.detail.contains(text, ignoreCase = true) }?.let { IndexedValue(i, it) }
        }
    }
    val found = matches(query)
    fun first(list: List<IndexedValue<Line.Entry>>) {
        val top = scroll.list.firstVisibleItemIndex
        (list.firstOrNull { it.index >= top } ?: list.firstOrNull())?.let { onPick(it.index, it.value) }
    }
    fun step(by: Int) {
        if (found.isEmpty()) return
        val at = found.indexOfFirst { it.value === picked }
        if (at < 0) return first(found)
        val next = found[(at + by + found.size) % found.size]
        onPick(next.index, next.value)
    }
    // Each Find after the bar is shown (a frame on, so the box is there) selects the box's text.
    var ask by remember { mutableIntStateOf(0) }
    LaunchedEffect(scroll.findAsked) {
        withFrameNanos { }
        ask++
    }
    Row(
        // Escape anywhere in the bar closes it.
        Modifier.fillMaxWidth().background(c.header).padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp)
            .onPreviewKeyEvent { e ->
                if (e.key != Key.Escape) return@onPreviewKeyEvent false
                if (e.type == KeyEventType.KeyDown) onClose()
                true
            }.testTag("agenda-find-bar"),
        verticalAlignment = Alignment.CenterVertically,
        horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp),
    ) {
        // Enter and Shift+Enter step through the matches in the box only: on a button they press it.
        Box(
            Modifier.onPreviewKeyEvent { e ->
                if (e.key != Key.Enter && e.key != Key.NumPadEnter) return@onPreviewKeyEvent false
                if (e.type == KeyEventType.KeyDown) step(if (e.isShiftPressed) -1 else 1)
                true
            },
        ) {
            TextBox(
                query, { query = it; first(matches(it)) }, "agenda-find", Modifier.width(FIND_BOX_WIDTH.dp), "Find in the Agenda",
                selectAllOn = ask, name = "Find in the Agenda",
            )
        }
        ActionLink("\u25B2", "agenda-find-prev", { step(-1) }, enabled = found.isNotEmpty(), description = "Previous match")
        ActionLink("\u25BC", "agenda-find-next", { step(1) }, enabled = found.isNotEmpty(), description = "Next match")
        if (query.isNotBlank() && found.isEmpty()) Label("No match", TextRole.Detail, c.text, tag = "agenda-find-none")
        Spacer(Modifier.weight(1f))
        ActionLink("\u2715", "agenda-find-close", onClose, description = "Close find")
    }
}

/** The index of today's now line, else of today's heading, else the first line. */
private fun nowIndex(all: List<Line>, today: Int): Int {
    val now = all.indexOfFirst { it is Line.Now }
    if (now >= 0) return now
    return all.indexOfFirst { it is Line.Heading && it.date == today }.coerceAtLeast(0)
}

private fun iconOf(kind: AgendaEntry.Kind): IconId = when (kind) {
    AgendaEntry.Kind.Event -> IconId.Event
    AgendaEntry.Kind.Birthday, AgendaEntry.Kind.Anniversary -> IconId.Birthday
    AgendaEntry.Kind.Target -> IconId.Target
    AgendaEntry.Kind.Task, AgendaEntry.Kind.TaskDone -> IconId.Task
    AgendaEntry.Kind.Note -> IconId.Note
    AgendaEntry.Kind.Contact -> IconId.Contact
}

/** A day's date line: past days muted, today with its accent "today" badge. */
@Composable
private fun DayHeading(date: Int, today: Int) {
    val skin = LocalSkin.current
    val c = skin.colors
    Column(Modifier.fillMaxWidth().background(c.background).testTag("agenda-day-$date")) {
        Spacer(Modifier.height(skin.metrics.mDp))
        Row(
            Modifier.fillMaxWidth().padding(horizontal = skin.metrics.lDp, vertical = skin.metrics.sDp),
            verticalAlignment = Alignment.CenterVertically,
        ) {
            Label(longDate(date), TextRole.Body, if (date < today) c.faint else c.text, bold = date == today)
            if (date == today) {
                Spacer(Modifier.width(skin.metrics.mDp))
                // The accent, as the mock-up's "today" tag; the today colour stays for the now line and problems.
                Box(
                    Modifier.background(accentFillFor(c), RoundedCornerShape(skin.metrics.cornerSmallDp))
                        .padding(horizontal = skin.metrics.sDp, vertical = skin.metrics.xsDp).testTag("agenda-today-badge"),
                ) {
                    Label("today", TextRole.Caption, c.onAccent, bold = true)
                }
            }
        }
        Box(Modifier.fillMaxWidth().padding(horizontal = skin.metrics.lDp).height(LINE_WIDTH.dp).background(if (date < today) c.divider else c.secondary))
    }
}
