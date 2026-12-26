package org.crosspda.hub.desktop

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.ItemError
import org.crosspda.hub.store.LabelledText
import org.crosspda.hub.store.LinkType
import org.crosspda.hub.store.Pin
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.RepeatRule
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.addDays
import org.crosspda.hub.store.dayNumber
import org.crosspda.hub.store.setDone
import org.crosspda.hub.sync.HubRestoreResult
import org.crosspda.hub.sync.HubSync
import org.crosspda.hub.sync.restoreOnHub
import org.crosspda.hub.store.RestoreMode
import org.crosspda.hub.store.RestoreStatus
import org.crosspda.hub.store.backupDir
import org.crosspda.hub.store.backupSnapshot
import org.crosspda.hub.store.unfinishedRestore
import org.crosspda.hub.sync.keepAsConflictNote
import java.time.LocalDate
import java.time.ZoneId
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.TimeUnit

/** The icon bar's entries, in its order (design D1); [key] is how Options > Start in saves it. */
enum class Section(val label: String, val role: Int, val key: String) {
    Agenda("Agenda", 0, "agenda"),
    Calendar("Calendar", Role.EVENT, "calendar"),
    Contacts("Contacts", Role.CONTACT, "contacts"),
    Tasks("Tasks", Role.TASK, "tasks"),
    Notes("Notes", Role.NOTE, "notes"),
    Sync("Sync", 0, "sync"),
    ;

    companion object {
        fun parse(key: String?): Section? = entries.firstOrNull { it.key == key }
    }
}

/** Why Delete on an Agenda line that repeats does nothing. */
const val AGENDA_REPEAT_DELETE = "Open it to delete something that repeats"

/** The Agenda line picked: its day and [AgendaRow.key]. */
data class AgendaPick(val date: Int, val key: String)

/** One list line: the item and the text shown for it. */
data class Row(val id: RecordId, val title: String, val detail: String)

/** One notebook in the sidebar tree, [depth] levels below the top. */
data class NotebookRow(val id: RecordId, val name: String, val depth: Int, val parent: RecordId)

/** A subtask line in the task editor. */
data class SubtaskRow(val id: RecordId, val title: String, val done: Boolean)

/** A tag on the selected item. */
data class TagRow(val id: RecordId, val name: String)

/**
 * An event edit window (design D10) open on [item] as it was when the window
 * opened: the baselines OK compares against. [occurrence] names the date of
 * a repeating event it was opened on (0: the event itself). [seq] tells one
 * opening from the next.
 */
class EventWindowAt(
    val item: Item, val occurrence: Int, val tags: List<TagRow>, val links: List<LinkedRow>, val notebook: RecordId, val isPrivate: Boolean,
    val seq: Int,
)

/** Today as YYYYMMDD in the computer's time zone. */
fun localToday(): Int = LocalDate.now().let { it.year * 10000 + it.monthValue * 100 + it.dayOfMonth }

/**
 * The window's state over one store. Store reads and edits run on one worker
 * thread, in order, and hold [lock] (the server's store lock), so a sync
 * session never changes the store under a read and a click never waits for a
 * merge. Edits go through [sync] (HubSync.edit, inside the lock: the same
 * lock order as sessions), which queues them while a session runs (design
 * D12); without [sync] (tests) they write the store directly. Each read's
 * results are published in one snapshot, so the list and the selection change
 * in the same frame. While [syncRunning] the editor is read-only.
 */
class AppModel(
    private val store: PimStore,
    private val lock: Any,
    private val sync: HubSync? = null,
    /** Today as YYYYMMDD; the screens use it for due dates (fixed in tests). */
    val today: () -> Int = ::localToday,
    private val nowMs: () -> Long = System::currentTimeMillis,
    /** This PC's time zone: events with a zone are shown in it (fixed in tests). */
    private val zone: () -> ZoneId = ZoneId::systemDefault,
    /** A clock that never goes back (ms), for the wait after wrong PIN tries. */
    private val monoMs: () -> Long = { System.nanoTime() / 1_000_000 },
    /** Where the wrong PIN tries are kept across restarts (the device keeps them in RTC memory); null: not kept. */
    private val pinWaitFile: java.io.File? = null,
    /**
     * The screen shown first. The app passes Options > Start in (Agenda by
     * default); tests default to Notes, the screen they were written for.
     */
    start: Section = Section.Notes,
) : AutoCloseable {
    private val worker = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-store").apply { isDaemon = true } }
    /** Salt for new PINs. */
    private val random = java.security.SecureRandom()

    /** What the user asked to see; set on [worker], or by an edit a session queued. */
    private var wantSection = start
    @Volatile private var wantNotebook: RecordId? = null
    @Volatile private var wantSelected: RecordId? = null
    /** The occurrence opened for a repeating event (YYYYMMDD), 0 for none. */
    @Volatile private var wantOccurrence = 0
    @Volatile private var wantCalView = CalendarView.Day
    @Volatile private var wantCalMode = CalendarMode.Events
    /** The calendar's day; 0 until the first read sets today. */
    @Volatile private var wantCalDate = 0
    /** The Calendar's side list: its tab, category filter and Look up text. */
    @Volatile private var wantSideTab = SideTab.Tasks
    @Volatile private var wantSideCategory: CategoryFilter = CategoryFilter.All
    @Volatile private var wantSideQuery = ""
    /** An event (and occurrence) whose edit window opens with the next publish that shows it selected. */
    @Volatile private var pendingWindow: Pair<RecordId, Int>? = null
    private var windowSeq = 0
    /** The link search open: its text and tab role, for [LinkSearch.forId]; null when closed. */
    @Volatile private var wantSearch: LinkSearch? = null
    /** An item just made private while private items are hidden: it stays open until another is opened (PimRecordSettings.cpp togglePrivateItem). */
    @Volatile private var keptOpen: RecordId? = null
    /**
     * The PIN fields the PIN was entered for (task 9.5). Private items show while the store still
     * holds exactly these: any change, by a sync or here, hides them again, as the device's
     * applyReceived and setPin do (design D13). Set and read on [worker].
     */
    private var unlockedFor: List<ByteArray>? = null
    /** Wrong PIN tries in a row, and when their wait ends on [monoMs]; on [worker], loaded from [pinWaitFile] first. */
    private var pinFailures = 0
    private var pinWaitUntil = 0L
    private var pinWaitLoaded = false
    /** Private items were shown at the last read: hiding them closes any private item left open. */
    private var shownBefore = true
    /** Text Copy put on the clipboard from a private item; cleared from the clipboard when they're hidden. */
    @Volatile private var privateCopy: String? = null
    /** Runs after a PIN is checked and before it is acted on (tests: a sync changing the PIN meanwhile). */
    internal var afterPinCheck: () -> Unit = {}
    /** The item open when [parentOffer] was made; the offer goes when another is opened. */
    @Volatile private var offerShownWith: RecordId? = null

    // Declared before the states that use it.
    private val rp = Republisher()

    var section by mutableStateOf(start, rp.policy())
        private set
    /** The notebook filter for Notes and Tasks; null = every notebook. */
    var notebook by mutableStateOf<RecordId?>(null, rp.policy())
        private set
    var rows by mutableStateOf(emptyList<Row>(), rp.policy())
        private set
    var notebooks by mutableStateOf(emptyList<NotebookRow>(), rp.policy())
        private set
    /** The default notebook, which can't be deleted. */
    var defaultNotebook by mutableStateOf(RecordId.ZERO, rp.policy())
        private set
    var selected by mutableStateOf<Item?>(null, rp.policy())
        private set
    /** The selected item's notebook (its ID and name) and tags. */
    var selectedNotebookId by mutableStateOf(RecordId.ZERO, rp.policy())
        private set
    var selectedNotebook by mutableStateOf("", rp.policy())
        private set
    var subtasks by mutableStateOf(emptyList<SubtaskRow>(), rp.policy())
        private set
    /** The selected subtask's parent task, or null. */
    var parentTask by mutableStateOf<Row?>(null, rp.policy())
        private set
    /** The selected repeating task's next due date (YYYYMMDD), or 0. */
    var nextDue by mutableStateOf(0, rp.policy())
        private set
    var syncRunning by mutableStateOf(false)
    /** Why the last read failed, or null; the lists keep their last good contents. */
    var readError by mutableStateOf<String?>(null, rp.policy())
        private set
    /** Why the last edit wasn't saved, or null. */
    var editError by mutableStateOf<String?>(null, rp.policy())
        private set
    /** Something an edit did that the user should know (a conflict note, a recreated note), or null. */
    var editNotice by mutableStateOf<String?>(null, rp.policy())
        private set
    /** The selected repeating task's missed date (YYYYMMDD), or 0. */
    var missedDue by mutableStateOf(0, rp.policy())
        private set
    /** The selected task repeats (its rule reads and it has a start), as the device's repeat index. */
    var selectedRepeats by mutableStateOf(false, rp.policy())
        private set
    /** A PIN is set (on any copy: area 13 is shared). */
    var pinSet by mutableStateOf(false, rp.policy())
        private set
    /** The PIN is set but can't be read: it matches nothing, and is changed or removed without it. */
    var pinUnreadable by mutableStateOf(false, rp.policy())
        private set
    /** A restore was cut short: the file it was restoring (from `restore.unfinished`), or null. */
    var restoreUnfinished by mutableStateOf<String?>(null, rp.policy())
        private set
    /** Private items are shown: no PIN, or the PIN was entered for the PIN the store holds. */
    var privateShown by mutableStateOf(true, rp.policy())
        private set
    /** The selected item is private (its own flag or its series'). */
    var selectedPrivate by mutableStateOf(false, rp.policy())
        private set
    var calendarView by mutableStateOf(CalendarView.Day, rp.policy())
        private set
    var calendarMode by mutableStateOf(CalendarMode.Events, rp.policy())
        private set
    /** The calendar's day (YYYYMMDD): the day shown, and the month around it. */
    var calendarDate by mutableStateOf(0, rp.policy())
        private set
    /** The days the calendar view shows, each with its entries. */
    var calendarDays by mutableStateOf(emptyList<CalDay>(), rp.policy())
        private set
    /** Days with something on them, for the small months and the Year view (see [markRange]). */
    var calendarMarks by mutableStateOf(emptySet<Int>(), rp.policy())
        private set
    var sideTab by mutableStateOf(SideTab.Tasks, rp.policy())
        private set
    var sideCategory by mutableStateOf<CategoryFilter>(CategoryFilter.All, rp.policy())
        private set
    /** The side list's Look up text, as the list was filtered by it. */
    var sideQuery by mutableStateOf("", rp.policy())
        private set
    /** The side list's lines for [sideTab]. */
    var sideRows by mutableStateOf(emptyList<SideRow>(), rp.policy())
        private set
    /** The event edit window open, or null. Set with the publish that selects its event; closed on the UI thread. */
    var eventWindow by mutableStateOf<EventWindowAt?>(null)
        private set
    /** The window's OK is being saved (its buttons wait). */
    var eventSaving by mutableStateOf(false)
        private set
    /** Why the window's last OK saved nothing (it stays open), or null. */
    var eventSaveProblem by mutableStateOf<String?>(null)
        private set
    /** The occurrence opened for a repeating event (YYYYMMDD; a date the series still gives), 0 otherwise. */
    var selectedOccurrence by mutableStateOf(0, rp.policy())
        private set
    /** For a changed occurrence: its series, else zero. */
    var selectedSeriesOf by mutableStateOf(RecordId.ZERO, rp.policy())
        private set
    /** The four custom contact fields' names (store-wide), as the device shows them. */
    var customLabels by mutableStateOf(List(4) { "Custom ${it + 1}" }, rp.policy())
        private set
    /** The selected item's linked items, both directions (task 9.4). */
    var linked by mutableStateOf(emptyList<LinkedRow>(), rp.policy())
        private set
    /** Every tag on the selected item, by name (owner 2026-12-25: plain tags on the desktop, not one category). */
    var selectedTags by mutableStateOf(emptyList<TagRow>(), rp.policy())
        private set
    /** Every tag name, for suggestions. */
    var tagNames by mutableStateOf(emptyList<String>(), rp.policy())
        private set
    /** The link search shown (null: closed) and what it lists. */
    var linkSearch by mutableStateOf<LinkSearch?>(null, rp.policy())
        private set
    var linkHits by mutableStateOf(emptyList<LinkedRow>(), rp.policy())
        private set
    /** "All subtasks of ... are done. Mark it done too?": the parent offered after its last subtask was ticked. */
    var parentOffer by mutableStateOf<Row?>(null, rp.policy())
        private set

    /** What the Agenda shows (Options > Agenda). */
    @Volatile private var wantAgendaFilter = AgendaFilter()
    /** Agenda days asked for (in view, plus a margin): only these are built. On [worker]; reset when today or the filter changes. */
    private val agendaWanted = HashSet<Int>()
    private var agendaBuiltFor: Pair<Int, AgendaFilter>? = null

    /** Every day in the Agenda's reach; a day's rows are null until it is scrolled near. */
    var agendaDays by mutableStateOf(emptyList<AgendaDayView>(), rp.policy())
        private set
    /** Today and the minute now (this PC's time) at the last Agenda read. */
    var agendaToday by mutableStateOf(0, rp.policy())
        private set
    var agendaNow by mutableStateOf(0, rp.policy())
        private set
    /** Counts the reads that brought the Agenda on screen; the panel scrolls to now on each. */
    var agendaEntered by mutableStateOf(0, rp.policy())
        private set
    /** The section the last publish showed (on [worker]). */
    private var publishedSection: Section? = null
    /** The Agenda line picked (one click). UI thread only; the panel drops it when the line goes. */
    var agendaPick by mutableStateOf<AgendaPick?>(null)
    /**
     * A device waits for this computer (Sync > Wait for computer). Always
     * false until waiting devices are found (redesign group 9); the icon bar
     * badge and Sync now follow it.
     */
    var deviceWaiting by mutableStateOf(false)

    /** Counts the user's openings of an item, so the editor asks again which dates a change is for. UI thread. */
    var opened by mutableStateOf(0)
        private set

    fun dismissNotice() {
        editNotice = null
    }
    val editable: Boolean get() = !syncRunning

    // No read here: the window's first composition starts it (HubApp). A publish while Compose
    // isn't yet listening can be missed, and later equal values never redraw the screen.

    fun show(s: Section, notebook: RecordId? = null) = post {
        if (s != wantSection) wantSelected = null
        wantSection = s
        wantNotebook = notebook
    }

    fun select(id: RecordId?) {
        opened++
        selectNow(id)
    }

    private fun selectNow(id: RecordId?) = post {
        wantSelected = id
        wantOccurrence = 0
    }

    /** Opens an item from the calendar: a repeating event's occurrence on [date] (its start date otherwise). */
    fun selectEntry(id: RecordId, date: Int) {
        opened++
        selectEntryNow(id, date)
    }

    private fun selectEntryNow(id: RecordId, date: Int) = post {
        wantSelected = id
        wantOccurrence = date
    }

    /** The calendar's view, mode or day; null keeps it. */
    fun showCalendar(view: CalendarView? = null, mode: CalendarMode? = null, date: Int? = null) = post {
        view?.let { wantCalView = it }
        mode?.let { wantCalMode = it }
        date?.let { wantCalDate = it }
    }

    /** The side list's tab, category filter or Look up text; null keeps it. */
    fun setSide(tab: SideTab? = null, category: CategoryFilter? = null, query: String? = null) = post {
        tab?.let { wantSideTab = it }
        category?.let { wantSideCategory = it }
        query?.let { wantSideQuery = it }
    }

    /**
     * Opens event [id] in its edit window, selected; [occurrence] names the
     * date of a repeating event (0: the event itself). The window opens with
     * the publish that shows the event, so it starts from what that read saw.
     */
    fun openEventWindow(id: RecordId, occurrence: Int = 0) {
        opened++
        post {
            wantSelected = id
            wantOccurrence = occurrence
            pendingWindow = id to occurrence
        }
    }

    fun closeEventWindow() {
        eventWindow = null
        eventSaving = false
        eventSaveProblem = null
        closeLinkSearch()
    }

    /** One view step back (-1) or on (1): a day, week, month or year. */
    fun stepCalendar(direction: Int) = post { wantCalDate = calendarStep(wantCalView, calDate(), direction) }

    private fun calDate(): Int {
        if (wantCalDate == 0) wantCalDate = today()
        return wantCalDate
    }

    // --- The Agenda (design D2) ---

    /** Sets what the Agenda shows (Options > Agenda). */
    fun setAgendaFilter(filter: AgendaFilter) = post { wantAgendaFilter = filter }

    /**
     * The panel shows [first]..[last]: builds those days and [AGENDA_MARGIN]
     * either side if they aren't yet. UI thread (reads [agendaDays]).
     */
    fun agendaInView(first: Int, last: Int) {
        val from = addDays(first, -AGENDA_MARGIN)
        val to = addDays(last, AGENDA_MARGIN)
        if (agendaDays.none { it.rows == null && it.date in from..to }) return
        post {
            var d = from
            while (d <= to) {
                agendaWanted += d
                d = addDays(d, 1)
            }
        }
    }

    /** Opens an Agenda line: an event in its edit window over its day in the Calendar, the rest as [openItem]. */
    fun openFromAgenda(row: AgendaRow, date: Int) {
        opened++
        post {
            if (row.kind == AgendaEntry.Kind.Event) {
                wantSection = Section.Calendar
                wantNotebook = null
                wantCalView = CalendarView.Day
                wantCalDate = date
                wantSelected = row.item
                wantOccurrence = row.occurrence
                pendingWindow = row.item to row.occurrence
            } else {
                openNow(row.item)
            }
        }
    }

    /**
     * The Agenda line's checkbox: ticks a task off or a done one back on,
     * through the same edit as the Tasks screen. A repeating task is ticked
     * as the device ticks it: the missed date if there is one, else the next.
     * A repeating task already handled is changed from the task.
     */
    fun tickFromAgenda(row: AgendaRow) {
        when {
            // A repeating task: its missed date, else its next, whichever line was ticked (PimScreen::tickTask).
            row.kind == AgendaEntry.Kind.Task -> toggleDone(row.item, true)
            row.kind == AgendaEntry.Kind.TaskDone && !row.repeating -> toggleDone(row.item, false)
            row.kind == AgendaEntry.Kind.TaskDone -> notice("Open the task to change a repeat already done")
        }
    }

    /**
     * Delete on an Agenda line: the item goes to the trash. Refused for a
     * repeating event or task (one date or all can't be told apart here)
     * and for a birthday or anniversary (it would delete the contact).
     */
    fun deleteFromAgenda(row: AgendaRow) {
        when {
            row.seriesEvent || row.repeating -> notice(AGENDA_REPEAT_DELETE)
            row.kind == AgendaEntry.Kind.Birthday || row.kind == AgendaEntry.Kind.Anniversary -> notice("Open the contact to change a birthday or anniversary")
            else -> trashItem(row.item)
        }
    }

    /** Reads the lists again, e.g. after a sync changed the store. Safe from any thread. */
    fun reload() = post {}

    /**
     * The first read, once the window is composed. Compose drops a change
     * applied while a composition is first being made, so the first frame can
     * show values older than the model's; this publish writes every value even
     * when it equals the model's, so whatever that frame read is drawn again.
     */
    fun windowShown() = post(republishAll = true) {}


    /** Waits until every read and edit asked for so far is done and published (tests). */
    fun awaitIdle() {
        worker.submit {}.get()
    }

    /** Lets queued edits finish (a draft saved as the window closes), then stops the worker. */
    override fun close() {
        closing = true
        worker.shutdown()
        if (!worker.awaitTermination(5, TimeUnit.SECONDS)) {
            System.err.println("CrossPDA Hub: store work still running at close; text typed just before closing may not be saved")
        }
    }

    @Volatile private var closing = false

    /** Shows an edit HubSync ran from its queue that threw (HubSync.onEditError). */
    fun queuedEditFailed(e: Throwable) {
        logError("Queued edit failed", e)
        Snapshot.withMutableSnapshot { editError = "Edit not saved: ${e.message ?: e}" }
    }

    // --- The PIN (task 9.5) ---

    /**
     * Shows private items if [pin] is right (PimScreen::togglePrivate). Wrong tries count as on the
     * device: [Pin.FREE_TRIES] free, then a growing wait during which nothing is checked. They
     * show for the PIN that was checked: if a sync changes it meanwhile, they stay hidden.
     */
    fun showPrivate(pin: String, done: (PinResult) -> Unit) = post {
        val (result, checked) = enterPin(pin)
        afterPinCheck()
        val changed = result == PinResult.Ok && !samePins(checked, synchronized(lock) { store.pinValues() })
        if (result == PinResult.Ok && !changed) unlockedFor = checked.takeIf { it.isNotEmpty() }
        deliver(done, if (changed) PinResult.Changed else result)
    }

    /** Hides private items again (with a PIN set; without one they always show) and closes any left open. */
    fun hidePrivate() = post {
        unlockedFor = null
        keptOpen = null
    }

    /**
     * Sets a new PIN, or changes it ([current] needed unless the stored one is unreadable, as on the
     * device). The new PIN hides private items until it is entered, here and, after a sync, on every
     * paired copy (design D13). Refused if the PIN changed on another copy since it was checked.
     */
    fun setPin(current: String?, new: String, confirm: String, done: (PinResult) -> Unit) = post {
        if (!Pin.valid(new)) return@post deliver(done, PinResult.Invalid)
        if (new != confirm) return@post deliver(done, PinResult.Differ)
        val (check, checked) = currentPinOk(current)
        if (check != PinResult.Ok) return@post deliver(done, check)
        val salt = ByteArray(Pin.SALT_SIZE).also { random.nextBytes(it) }
        val stored = Pin.make(new, salt) ?: return@post deliver(done, PinResult.NotSaved)
        afterPinCheck()
        writePin(checked, stored, done)
    }

    /** Removes the PIN ([current] needed unless the stored one is unreadable); private items then show everywhere. */
    fun removePin(current: String?, done: (PinResult) -> Unit) = post {
        val (check, checked) = currentPinOk(current)
        if (check != PinResult.Ok) return@post deliver(done, check)
        afterPinCheck()
        writePin(checked, null, done)
    }

    /** Shows [text] in the sidebar's message line (where unsaved edits are reported). */
    fun notice(text: String) {
        Snapshot.withMutableSnapshot { editError = text }
    }

    /** Remembers text Copy put on the clipboard if it came from a private item. */
    fun copied(text: String, fromPrivate: Boolean) {
        privateCopy = if (fromPrivate) text else null
    }

    /** The private text Copy left on the clipboard, once private items are hidden (then forgotten). */
    fun takePrivateCopy(): String? = privateCopy.also { privateCopy = null }

    private fun pinWaitLeft(): Long {
        loadPinWait()
        return (pinWaitUntil - monoMs()).coerceAtLeast(0)
    }

    /** Checks [pin] against the stored PIN, counting wrong tries; on [worker]. Returns the PIN fields checked. */
    private fun enterPin(pin: String): Pair<PinResult, List<ByteArray>> {
        val pins = synchronized(lock) { store.pinValues() }
        if (pinWaitLeft() > 0) return PinResult.Wait to pins
        if (pins.isEmpty()) return PinResult.Ok to pins
        // The hash takes a while: outside the lock, so a sync isn't held up.
        if (Pin.check(pins, pin)) {
            if (pinFailures != 0) savePinWait(0)
            return PinResult.Ok to pins
        }
        savePinWait(if (pinFailures < Int.MAX_VALUE) pinFailures + 1 else pinFailures)
        return PinResult.Wrong to pins
    }

    private fun currentPinOk(current: String?): Pair<PinResult, List<ByteArray>> {
        val pins = synchronized(lock) { store.pinValues() }
        if (pins.isEmpty() || pins.none { Pin.iterations(it) != 0 }) return PinResult.Ok to pins // none, or unreadable
        return enterPin(current.orEmpty())
    }

    /** Writes [stored] (null: remove) if the store still holds [checked], the PIN the user just proved. */
    private fun writePin(checked: List<ByteArray>, stored: ByteArray?, done: (PinResult) -> Unit) {
        var outcome = PinResult.NotSaved
        edit(if (stored == null) "PIN removal" else "PIN", { why ->
            done(if (why == null) outcome else if (outcome == PinResult.Changed) PinResult.Changed else PinResult.NotSaved)
        }) { st ->
            if (!samePins(st.pinValues(), checked)) {
                outcome = PinResult.Changed
                throw Refused("the PIN changed on another copy")
            }
            when (st.savePin(stored)) {
                PimStore.PinSave.Saved -> { outcome = PinResult.Ok; true }
                PimStore.PinSave.SavedOldCopyLeft -> { outcome = PinResult.SavedOldCopyLeft; true }
                PimStore.PinSave.NotSaved -> false
            }
        }
    }

    /** Reads the wrong tries kept by an earlier run (PimPin pinWaitAfterSleep: an unknown or backward clock keeps the whole wait). */
    private fun loadPinWait() {
        if (pinWaitLoaded) return
        pinWaitLoaded = true
        val parts = try {
            pinWaitFile?.takeIf { it.exists() }?.readText()?.trim()?.split(' ')?.mapNotNull { it.toLongOrNull() }
        } catch (e: Exception) {
            logError("PIN wait not read", e)
            null
        } ?: return
        if (parts.size != 3) return
        val (failures, savedAt, left) = parts
        val now = nowMs()
        val waitLeft = if (savedAt <= 0 || now <= 0 || now < savedAt) left else (left - (now - savedAt)).coerceAtLeast(0)
        pinFailures = failures.coerceIn(0, Int.MAX_VALUE.toLong()).toInt()
        pinWaitUntil = monoMs() + waitLeft.coerceIn(0, Pin.waitMs(Int.MAX_VALUE))
    }

    /** Records [failures] wrong tries in a row, the wait starting now, and keeps them in [pinWaitFile]. */
    private fun savePinWait(failures: Int) {
        pinFailures = failures
        val wait = Pin.waitMs(failures)
        pinWaitUntil = monoMs() + wait
        val file = pinWaitFile ?: return
        try {
            val tmp = java.io.File(file.path + ".tmp")
            tmp.writeText("$failures ${nowMs()} $wait")
            java.nio.file.Files.move(tmp.toPath(), file.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING, java.nio.file.StandardCopyOption.ATOMIC_MOVE)
        } catch (e: Exception) {
            logError("PIN wait not kept", e)
        }
    }

    /** Hands [result] to [done] after this task's publish, so the window already shows its effect. */
    private fun deliver(done: (PinResult) -> Unit, result: PinResult) {
        try {
            worker.execute { done(result) }
        } catch (_: RejectedExecutionException) {
            done(result)
        }
    }

    // --- Backup and restore (task 10.1) ---

    /** Today's local date (YYYYMMDD) and second of the day in this PC's zone: backup names, as on the device. */
    fun localStamp(): Pair<Int, Int> {
        val t = java.time.Instant.ofEpochMilli(nowMs()).atZone(zone())
        return (t.year * 10000 + t.monthValue * 100 + t.dayOfMonth) to t.toLocalTime().toSecondOfDay()
    }

    /** Where a backup should go for the name the user gave: ".log" added when it has no extension. */
    fun backupTarget(file: java.io.File): java.io.File =
        if ('.' in file.name) file else java.io.File(file.path + ".log")

    /** What `restore.unfinished` names: a bare name for one of this store's own backups (so it is kept until restored, as on the device), else the path. */
    internal fun restoreLabel(file: java.io.File): String {
        val own = try {
            file.canonicalFile.parentFile == java.io.File(store.backupDir).canonicalFile
        } catch (e: Exception) {
            false
        }
        return if (own) file.name else file.absolutePath
    }

    /** The file a cut restore named: its path, or a bare name in this store's `backups` folder. */
    fun restoreAgainFile(name: String): java.io.File =
        java.io.File(name).let { if (it.isAbsolute) it else java.io.File(store.backupDir, name) }

    /**
     * Saves a backup of the whole store to [file] (".log" added if it has no extension), in the
     * device's backup format, so the device can restore it too. The snapshot is taken through
     * HubSync like an edit, so never part way through a session's merge; the file is written
     * after, off the lock, beside the target and moved in once flushed to the disk. Refused inside
     * the hub's own folder. [done] gets the file and null, or why it failed.
     */
    fun backupTo(file: java.io.File, done: (java.io.File, String?) -> Unit) = post {
        val target = backupTarget(file)
        val give = { why: String? ->
            try {
                worker.execute { done(target, why) }
            } catch (_: RejectedExecutionException) {
                done(target, why)
            }
        }
        if (target != file && target.exists()) {
            // The dialog asked about the name typed, not this one: don't replace it unasked.
            return@post give("${target.name} already exists; choose it by its full name to replace it")
        }
        val inside = try {
            val folder = java.io.File(store.dir).canonicalFile
            generateSequence(target.absoluteFile.canonicalFile) { it.parentFile }.any { it == folder }
        } catch (e: Exception) {
            logError("Backup not saved", e)
            return@post give(e.message ?: e.toString())
        }
        if (inside) return@post give("choose a folder outside the hub's own folder")
        val write = { bytes: ByteArray? ->
            // On the worker, off the lock: the disk write doesn't hold up a session.
            post {
                give(
                    try {
                        if (bytes == null) "the store can't be read" else {
                            writeFileSynced(target, bytes)
                            null
                        }
                    } catch (e: Exception) {
                        logError("Backup not saved", e)
                        e.message ?: e.toString()
                    },
                )
            }
        }
        val snapshot = { st: PimStore ->
            val bytes = try {
                st.backupSnapshot()
            } catch (e: Exception) {
                logError("Backup not saved", e)
                null
            }
            write(bytes)
        }
        synchronized(lock) {
            if (sync != null) sync.edit { snapshot(it) } else snapshot(store)
        }
    }

    private fun writeFileSynced(target: java.io.File, bytes: ByteArray) {
        val part = java.io.File(target.absoluteFile.parentFile, target.name + ".part")
        try {
            java.io.FileOutputStream(part).use { out ->
                out.write(bytes)
                out.fd.sync()
            }
            java.nio.file.Files.move(part.toPath(), target.toPath(), java.nio.file.StandardCopyOption.REPLACE_EXISTING)
        } finally {
            part.delete()
        }
    }

    /**
     * Restores the backup in [file] in [mode] (design D15), through HubSync like any edit, so it
     * waits for a running session (design D12). The current data is saved as a backup in the
     * store's `backups` folder first. [done] gets the result after the window shows it.
     */
    fun restoreFrom(file: java.io.File, mode: RestoreMode, done: (HubRestoreResult) -> Unit) = post {
        var reason: String? = null
        val bytes = try {
            file.readBytes()
        } catch (e: Exception) {
            logError("Backup not read", e)
            reason = "can't read ${file.name}: ${e.message ?: e}"
            null
        }
        val give = { r: HubRestoreResult ->
            // A new post, so the window is read again first, then the result.
            post {}
            try {
                worker.execute { done(r) }
            } catch (_: RejectedExecutionException) {
                done(r)
            }
        }
        if (bytes == null) return@post give(HubRestoreResult(RestoreStatus.Refused, null, reason = reason))
        val (date, seconds) = localStamp()
        val run = { st: PimStore ->
            val r = try {
                st.restoreOnHub(bytes, mode, restoreLabel(file), date, seconds)
            } catch (e: Exception) {
                logError("Restore failed", e)
                HubRestoreResult(if (st.unfinishedRestore() != null) RestoreStatus.Unfinished else RestoreStatus.Refused, null, reason = e.message ?: e.toString())
            }
            give(r)
        }
        synchronized(lock) {
            if (sync != null) sync.edit { run(it) } else run(store)
        }
    }

    // --- Edits (task 9.2) ---

    /** A new note or task in the notebook shown (else the default one), selected for editing. */
    fun createItem(role: Int) = edit("New item") { st ->
        val item = Item(roles = role, notebook = wantNotebook ?: RecordId.ZERO)
        st.createItem(item).also { if (it) wantSelected = item.id }
    }

    /** Saves the title and body if they changed. */
    /**
     * Saves the fields the user typed in ([TextEdit.title] / [TextEdit.body],
     * null when not typed in). A typed title is the newer edit and is written
     * (titles are newest-wins, as in a merge). A typed body is written when
     * the store's body is one the editor's text grew from
     * ([TextEdit.bodyBases]); otherwise a sync changed it meanwhile, the
     * synced text stays and the typed text goes into a conflict note (design
     * D7, body only). Typing into an item a sync deleted or trashed becomes a
     * new note, private and in the notebook as the item was; [moved] hears of
     * it at once, so later saves go there. [done] gets the result after the
     * window has been given the store's new state.
     */
    fun saveText(e: TextEdit, moved: (RecordId) -> Unit = {}, done: (TextSave) -> Unit) = post {
        val run = { st: PimStore ->
            var result: TextSave = TextSave.Failed("not run")
            try {
                result = try {
                    writeText(st, e)
                } catch (x: Exception) {
                    logError("Text not saved", x)
                    TextSave.Failed(x.message ?: x.toString())
                }
                afterSave(result, moved)
            } finally {
                // Always, so the editor's "on its way" lists can't stick.
                val r = result
                try {
                    worker.execute { done(r) }
                } catch (_: RejectedExecutionException) {
                    done(r)
                }
            }
        }
        synchronized(lock) {
            if (sync != null) sync.edit { run(it) } else run(store)
        }
    }

    private fun afterSave(result: TextSave, moved: (RecordId) -> Unit) {
        if (result is TextSave.Recreated) moved(result.note)
        if (result is TextSave.Saved && result.target != null) moved(result.target)
        Snapshot.withMutableSnapshot {
            when (result) {
                is TextSave.Failed -> editError = "Text not saved: ${result.why}"
                is TextSave.Saved -> {
                    editError = null
                    if (result.conflict) editNotice = "This text was also changed on another copy: the synced text is kept, and yours is in a conflict note."
                }
                is TextSave.Recreated -> {
                    editError = null
                    editNotice = "This item (or this date of it) was deleted on another copy: your text is saved as a new note."
                    wantSelected = result.note
                }
            }
        }
        if (closing && result is TextSave.Failed) System.err.println("CrossPDA Hub: text typed before closing not saved: ${result.why}")
        // The result goes after this publish, so the editor never takes the old item for newer than its result.
        reload()
    }

    /** Deleted items' recreated notes, so saves already queued for the old ID go to the one new note. */
    private val recreated = java.util.concurrent.ConcurrentHashMap<RecordId, RecordId>()

    private fun resolve(id: RecordId): RecordId {
        var at = id
        repeat(8) { at = recreated[at] ?: return at }
        return at
    }

    /** The draft's earlier conflict note with the fuller text, or null if it is gone (then a new one is made). */
    private fun updateConflictNote(st: PimStore, id: RecordId, body: String): RecordId? {
        val note = st.item(id)?.takeIf { it.trashedAt == null } ?: return null
        if (note.body == body) return id
        note.body = body
        return if (st.saveItem(note)) id else null
    }

    private fun writeText(st: PimStore, e: TextEdit): TextSave {
        // Only one date of a series: its changed copy, made with the first save (as the device).
        // If a sync took the date away first, the text is kept as a note, as for a deleted item.
        val only = if (e.occurrence == 0) null else onlyTarget(st, e.id, e.occurrence)
        if (e.occurrence != 0 && only == null) return recreate(st, st.item(e.id), e, null)
        val id = only ?: resolve(e.id)
        val item = st.item(id)
        if (item == null || item.trashedAt != null) return recreate(st, item, e, id)
        return writeTo(st, id, item, e)
    }

    /**
     * The typed text as a new note, private as [item] was (its own flag or
     * its series') and in its notebook. [replaces]: the deleted item's ID, so
     * saves already queued for it go to the note (null for a date of a
     * series, whose ID stays the series').
     */
    private fun recreate(st: PimStore, item: Item?, e: TextEdit, replaces: RecordId?): TextSave {
        val note = Item(
            title = e.screenTitle, body = e.screenBody, roles = Role.NOTE,
            isPrivate = if (item != null) st.privateItem(item) else e.isPrivate,
            notebook = if (item != null) st.notebookOf(item) else e.notebook,
        )
        if (!st.createItem(note)) return TextSave.Failed("${st.lastError}")
        if (replaces != null) recreated[replaces] = note.id
        return TextSave.Recreated(note.id)
    }

    private fun writeTo(st: PimStore, id: RecordId, item: Item, e: TextEdit): TextSave {
        var changed = false
        if (e.title != null && e.title != item.title) {
            item.title = e.title
            changed = true
        }
        var conflictNote: RecordId? = null
        if (e.body != null && e.body != item.body) {
            if (item.body in e.bodyBases) {
                item.body = e.body
                changed = true
            } else {
                // The note first, so the typed text is kept even if the save below fails; a retry finds it.
                // Typing on after a conflict updates this draft's note rather than making one per pause.
                conflictNote = e.conflictNote?.let { updateConflictNote(st, it, e.body) }
                    ?: st.keepAsConflictNote(st.item(id)!!, e.body, today()) ?: return TextSave.Failed("conflict note not written")
            }
        }
        if (changed && !st.saveItem(item)) return TextSave.Failed("${st.lastError}")
        val now = st.item(id)!!
        return TextSave.Saved(now.title, now.body, conflictNote != null, conflictNote, id.takeIf { e.occurrence != 0 })
    }

    /**
     * Sets a task done or not ([done]: the state the click asked for, so a
     * click queued behind a session can't undo a tick from the device). A
     * repeating task is never done itself: its occurrence on [date] (the date
     * the button showed; null: whichever is due) is completed, as
     * PimScreen::tickTask, and nothing happens if that date was handled meanwhile.
     */
    fun toggleDone(id: RecordId, done: Boolean, date: Int? = null) = edit("Done") { st ->
        val item = st.item(id) ?: return@edit false
        if (repeating(item)) {
            val due = st.taskDue(id, today())
            val target = if (due.missed != 0) due.missed else due.next
            if (target == 0 || (date != null && target != date)) return@edit true
            return@edit st.handleTaskOccurrence(id, today(), true)
        }
        if (item.done == done) return@edit true
        setDone(item, done, nowMs())
        st.saveItem(item).also { ok ->
            // Spec "Last subtask done": offer the parent, never tick it.
            if (ok && done && lastOpenSubtask(st, id)) {
                // A parent hidden as private is not offered (nor shown anywhere).
                val parent = st.item(st.parentOf(id))?.takeIf { !st.hiddenPrivate(it) }
                if (parent != null) {
                    offerShownWith = wantSelected
                    Snapshot.withMutableSnapshot { parentOffer = Row(parent.id, displayTitle(parent), "") }
                }
            }
        }
    }

    /** Ticks the offered parent, unless it was done or made repeating meanwhile (PimScreen::tickTask). */
    fun markParentDone(parent: RecordId) {
        parentOffer = null
        edit("Done") { st ->
            val item = st.item(parent) ?: return@edit false
            if (item.done || item.repeatRule.isNotEmpty()) return@edit true
            setDone(item, true, nowMs())
            st.saveItem(item)
        }
    }

    fun leaveParentOpen() {
        parentOffer = null
    }

    /** Passes over the missed date without doing it (PimRecordSettings.cpp "Skip missed"). */
    fun skipMissed(id: RecordId) = edit("Skip") { st -> st.taskDue(id, today()).missed != 0 && st.handleTaskOccurrence(id, today(), false) }

    /** Sets the due date (YYYYMMDD) or clears it (null); a repeating task keeps one and counts again from today. */
    fun setDueDate(id: RecordId, date: Int?) = editItem(id, "Due date") { item ->
        if (date == null && item.repeatRule.isNotEmpty()) return@editItem false
        item.dueDate = date
        // As the device's restartRepeat: no date before today shows as missed.
        if (date != null && item.repeatRule.isNotEmpty()) item.lastHandled = addDays(today(), -1)
        true
    }

    fun setPriority(id: RecordId, priority: Int) = editItem(id, "Priority") { item ->
        if (item.priority == priority) return@editItem false
        item.priority = priority
        true
    }

    fun setNotebook(id: RecordId, notebook: RecordId) = editItem(id, "Notebook") { item ->
        if (item.notebook == notebook) return@editItem false
        // The note keeps its position, as the device's Move does.
        item.notebook = notebook
        true
    }

    /** A new task with [title] as the last subtask of [parent], in its notebook. */
    fun addSubtask(parent: RecordId, title: String) {
        val clean = title.trim()
        if (clean.isEmpty()) return
        val warning = Warning()
        edit("Subtask", warning = warning) { st ->
            val p = st.item(parent) ?: return@edit false
            // A private task's new subtask is private too, and takes its tags (PimScreen::newTask copies
            // the category; every tag is the desktop's equivalent).
            val child = Item(title = clean, roles = Role.TASK, notebook = st.notebookOf(p), isPrivate = p.isPrivate)
            if (!st.createItem(child)) return@edit false
            // Made: a later step that fails is reported as what it is, not as "not saved".
            if (!st.addSubtask(parent, child.id)) {
                warning.text = "Task \"$clean\" made, but not as a subtask: ${storeWhy(st)}"
                return@edit true
            }
            val missed = st.tagsOf(parent).mapNotNull { st.tag(it)?.name }.filterNot { st.tagItem(child.id, it) }
            if (missed.isNotEmpty()) {
                warning.text = "Subtask \"$clean\" made, but not tagged ${missed.joinToString(", ")}: ${storeWhy(st)}"
            }
            true
        }
    }

    /** What a later step of an edit that did save reports. */
    private class Warning {
        @Volatile var text: String? = null
    }

    private fun storeWhy(st: PimStore) = st.lastError.takeIf { it != ItemError.None }?.toString() ?: "the store refused it"

    fun addTag(id: RecordId, name: String) {
        val clean = typedName(name, TAG_NAME_MAX) ?: return
        edit("Tag") { it.tagItem(id, clean) }
    }

    /** Removes only [tag]; the item's other tags stay. */
    fun removeTag(id: RecordId, tag: RecordId) = edit("Tag") { it.untagItem(id, tag) }

    fun removeFromParent(child: RecordId) = edit("Subtask") { it.removeFromParent(child) }

    /** Moves a note one place up or down among the notes shown (hidden private ones keep their places), as noteMoveTarget. */
    fun moveNote(id: RecordId, up: Boolean) = edit("Move") { st ->
        val item = st.item(id) ?: return@edit false
        val order = st.notesInNotebook(st.notebookOf(item))
        val at = order.indexOf(id)
        when {
            at < 0 -> false
            up -> at > 0 && st.moveNoteBefore(id, order[at - 1])
            at == order.size - 1 -> false
            else -> st.moveNoteBefore(id, order.getOrNull(at + 2) ?: RecordId.ZERO)
        }
    }

    fun createNotebook(name: String, parent: RecordId) {
        val clean = name.trim()
        if (clean.isNotEmpty()) edit("New notebook") { it.createNotebook(clean, parent) != null }
    }

    fun renameNotebook(id: RecordId, name: String) {
        val clean = name.trim()
        if (clean.isNotEmpty()) edit("Rename") { it.renameNotebook(id, clean) }
    }

    /** Only an empty notebook that isn't the default can go (as on the device). */
    fun deleteNotebook(id: RecordId) = edit("Delete notebook") { st ->
        st.deleteNotebook(id).also { if (it && wantNotebook == id) wantNotebook = null }
    }

    /** Moves a notebook one place up among its siblings. */
    fun moveNotebookUp(id: RecordId) = edit("Move") { st ->
        val parent = st.notebook(id)?.parent?.takeIf { st.notebook(it) != null } ?: RecordId.ZERO
        val siblings = st.childNotebooks(parent)
        val at = siblings.indexOf(id)
        at > 0 && st.moveNotebook(id, parent, siblings[at - 1])
    }

    // --- Details and links (task 9.4) ---

    /** Private belongs to the whole item, so a series is not asked which dates; its changed dates follow it. */
    fun setPrivate(id: RecordId, private: Boolean) = editItem(id, "Private", change = privateChange(id, private))

    private fun privateChange(id: RecordId, private: Boolean) = { item: Item ->
        if (item.isPrivate == private) {
            false
        } else {
            item.isPrivate = private
            if (private) keptOpen = id
            true
        }
    }

    /** A task's repeat (the event's own row handles an event's); counts from today. */
    fun setTaskRepeat(id: RecordId, choice: RepeatChoice, weekdays: Int = 0) = editItem(id, "Repeat") { t ->
        // The same choice again counts again from today, as on the device (restartRepeat drops a missed date).
        val was = Triple(t.repeatRule, t.dueDate, t.lastHandled)
        val set = if (choice == RepeatChoice.Weekdays) setTaskRepeatWeekdays(t, weekdays, today()) else setTaskRepeat(t, choice, today())
        set && was != Triple(t.repeatRule, t.dueDate, t.lastHandled)
    }

    /** Move, New notebook: the notebook of that name (a new top-level one if none), then the item moved into it; a new one goes again if the move fails. */
    fun moveToNewNotebook(id: RecordId, name: String) {
        val clean = typedName(name, NOTEBOOK_NAME_MAX) ?: return
        edit("New notebook") { st ->
            val item = st.item(id) ?: return@edit false
            if (item.trashedAt != null) throw Refused("it is in the Trash")
            val existing = notebookNamed(st, clean)
            if (existing != null && existing == item.notebook) return@edit true // already there: nothing to write
            val to = existing ?: st.createNotebook(clean) ?: return@edit false
            item.notebook = to
            st.saveItem(item).also { ok -> if (!ok && existing == null) st.deleteNotebook(to) }
        }
    }

    /**
     * Link, New: a note, task or event titled [title], made in the item's
     * notebook, linked to it and opened (PimRecordScreen::newLinked). An event
     * is today from [start] (the day-start hour, 08:00, unless asked), an hour long.
     */
    fun linkNew(id: RecordId, role: Int, title: String, start: Int = DAY_START_MINUTES) {
        val clean = title.trim()
        if (clean.isEmpty()) return
        opened++
        val warning = Warning()
        edit("New ${roleLabel(role).lowercase()}", warning = warning) { st ->
            val from = st.item(id) ?: return@edit false
            val made = Item(title = clean, roles = role, notebook = st.notebookOf(from))
            if (role == Role.EVENT) startEvent(made, today(), start)
            if (!st.createItem(made)) return@edit false
            // Made either way: a failed link is reported, and the new item opens on its own.
            if (!st.attach(id, made.id)) warning.text = "\"$clean\" made, but not linked: ${storeWhy(st)}"
            openNow(made.id)
            true
        }
    }

    /** Link, Existing: attaches [chosen] to the item. */
    fun linkExisting(id: RecordId, chosen: RecordId) {
        wantSearch = null
        edit("Link") { it.attach(id, chosen) }
    }

    /** Modify link, Edit link: [chosen] in place of [old]; linked first, so a failure keeps the old link. */
    fun replaceLink(id: RecordId, old: RecordId, chosen: RecordId) {
        wantSearch = null
        edit("Link") { st -> notHidden(st, old) && st.attach(id, chosen) && unlinkItems(st, id, old) }
    }

    /** Remove link: both items are kept. */
    fun unlink(id: RecordId, other: RecordId) = edit("Link") { st -> notHidden(st, other) && unlinkItems(st, id, other) }

    /** A link to an item hidden as private is not changed (it isn't shown either). */
    private fun notHidden(st: PimStore, id: RecordId): Boolean {
        val item = st.item(id) ?: return true
        if (st.hiddenPrivate(item)) throw Refused("that item is private")
        return true
    }

    /** Opens [id] in the section of its main role (following a link). */
    fun openItem(id: RecordId) {
        opened++
        post { openNow(id) }
    }

    private fun openNow(id: RecordId) {
        val item = store.item(id) ?: return
        val section = sectionFor(mainRole(item.roles))
        wantSection = section
        wantNotebook = null
        wantSelected = id
        wantOccurrence = 0
        if (section == Section.Calendar && item.startDate != 0) wantCalDate = item.startDate
        // An event opens in its edit window (spec: events, tasks and contacts open in their edit window).
        if (section == Section.Calendar) pendingWindow = id to 0
    }

    /** Shows the link search for [forId] on [role]'s tab, listing what [query] finds (no text: the most recently changed). */
    fun searchLinks(forId: RecordId, query: String, role: Int, replacing: RecordId? = null) = post {
        wantSearch = LinkSearch(forId, query, role, replacing)
    }

    fun closeLinkSearch() = post { wantSearch = null }

    // --- Calendar and Contacts (task 9.3) ---

    /** A new appointment on [date] from [start], an hour long (as the device's New), selected. */
    fun createEvent(date: Int, start: Int = 9 * 60) = edit("New event") { st -> createEventNow(st, date, start) }

    private fun createEventNow(st: PimStore, date: Int, start: Int): Boolean {
        val event = Item()
        startEvent(event, date, start)
        return st.createItem(event).also {
            if (it) {
                selectCreated(event.id)
                pendingWindow = event.id to 0
            }
        }
    }

    /** A new to-do due on [date] (the Calendar's Tasks mode), selected. */
    fun createDatedTask(date: Int) = edit("New task") { st -> createDatedTaskNow(st, date) }

    private fun createDatedTaskNow(st: PimStore, date: Int): Boolean {
        val task = Item(roles = Role.TASK, dueDate = date)
        return st.createItem(task).also { if (it) selectCreated(task.id) }
    }

    /** The Calendar's New: an event, or a task in Tasks mode, on the day shown as the worker has it. */
    fun createOnCalendarDay() = edit("New") { st ->
        val date = calDate()
        if (wantCalMode == CalendarMode.Tasks) createDatedTaskNow(st, date) else createEventNow(st, date, 9 * 60)
    }

    fun createContact() = edit("New contact") { st ->
        val contact = Item(roles = Role.CONTACT)
        st.createItem(contact).also { if (it) selectCreated(contact.id) }
    }

    private fun selectCreated(id: RecordId) {
        wantSelected = id
        wantOccurrence = 0
    }

    /** Opens a changed occurrence made for [series]' [date] if that occurrence is still the one open. */
    private fun openCopy(series: RecordId, date: Int, copy: RecordId) {
        if (wantSelected == series && wantOccurrence == date) selectCreated(copy)
    }

    /**
     * The item a change to only [series]' [date] goes to, as the device's
     * "Only <date>" (EventViewScreen saveOccurrence): the date's changed copy
     * if one was made, else a new one, made with [change] applied
     * (occurrenceTemplate, change, changeOccurrence) and opened. [change]
     * returns false when there is nothing to write; then no copy is made.
     */
    private fun changeOnly(st: PimStore, series: RecordId, date: Int, change: (Item) -> Boolean): Boolean {
        st.changedOccurrence(series, date)?.let { id ->
            val copy = st.item(id) ?: return false
            if (copy.trashedAt != null) throw Refused("this date was deleted on another copy")
            openCopy(series, date, id)
            return !change(copy) || st.saveItem(copy)
        }
        if (!st.producesDate(series, date)) throw Refused("this date was changed or removed on another copy")
        val copy = st.occurrenceTemplate(series, date) ?: return false
        if (!change(copy)) return true
        return st.changeOccurrence(series, date, copy).also { if (it) openCopy(series, date, copy.id) }
    }

    /** The item text typed for only [series]' [date] goes to (its copy, made now if needed), or null if the date is gone. */
    private fun onlyTarget(st: PimStore, series: RecordId, date: Int): RecordId? {
        st.changedOccurrence(series, date)?.let { id ->
            openCopy(series, date, id)
            return id.takeIf { st.item(it)?.trashedAt == null }
        }
        if (!st.producesDate(series, date)) return null
        val copy = st.occurrenceTemplate(series, date) ?: return null
        return if (st.changeOccurrence(series, date, copy)) copy.id.also { openCopy(series, date, it) } else null
    }

    /** Changes event [id] ([only] 0), or only its occurrence on [only] (see [changeOnly]). */
    private fun editEvent(id: RecordId, only: Int, what: String, done: ((String?) -> Unit)? = null, change: (Item) -> Boolean) =
        edit(what, done) { st -> changeEvent(st, id, only, change) }

    private fun changeEvent(st: PimStore, id: RecordId, only: Int, change: (Item) -> Boolean): Boolean {
        if (only != 0) return changeOnly(st, id, only, change)
        val event = st.item(id) ?: return false
        return !change(event) || st.saveItem(event)
    }

    /** Deletes one occurrence (no Trash: there is no item to keep, as on the device). */
    fun deleteOccurrence(series: RecordId, date: Int) = edit("Delete") { st ->
        st.deleteOccurrence(series, date).also { if (it && wantSelected == series) wantSelected = null }
    }

    /** Moves the item to the Trash (a whole series with its changed occurrences, as the device's All dates). */
    fun trashItem(id: RecordId) = edit("Delete") { st ->
        st.trashItem(id).also { if (it && wantSelected == id) wantSelected = null }
    }

    /**
     * Moves the event shown on [shown] to [to], as PimRecordScreen::moveWholeEvent:
     * a single event, a changed occurrence or (with [only]) one date onto
     * [to], keeping its span; a series by the same calendar step (monthly and
     * yearly onto the new day), its changed occurrences moving with it, and
     * the occurrence shown moving too (EventViewScreen). A series is moved
     * only from a date it still gives, so a sync's move can't make a stale
     * date count the step.
     */
    fun moveEvent(id: RecordId, shown: Int, to: Int, only: Int = 0) = edit("Date") { st -> moveEventIn(st, id, shown, to, only) }

    private fun moveEventIn(st: PimStore, id: RecordId, shown: Int, to: Int, only: Int): Boolean {
        if (only != 0) return changeOnly(st, id, only) { e ->
            if (e.startDate == to) return@changeOnly false
            setEventDate(e, to)
            true
        }
        val event = st.item(id) ?: return false
        if (event.repeatRule.isEmpty()) {
            if (event.startDate == to) return true
            setEventDate(event, to)
            return st.saveItem(event)
        }
        if (shown != event.startDate && !st.producesDate(id, shown)) throw Refused(STALE_DATES)
        if (to == shown) return true
        val step = seriesShift(event, shown, to)
        moveSeries(event, step)
        val ok = st.saveItem(event) && st.shiftOccurrences(id) { shiftDate(it, step) }
        if (ok && wantSelected == id && wantOccurrence == shown) wantOccurrence = shiftDate(shown, step)
        return ok
    }

    fun setAllDay(id: RecordId, only: Int = 0) = editEvent(id, only, "All day", change = ::allDayChange)

    private fun allDayChange(e: Item): Boolean {
        if (e.allDay) return false
        setAllDay(e)
        return true
    }

    /** The start time; a one-day event keeps its length. */
    fun setEventStart(id: RecordId, minutes: Int, only: Int = 0) = editEvent(id, only, "Start", change = startChange(minutes))

    private fun startChange(minutes: Int) = { e: Item ->
        if (!e.allDay && e.startTime == minutes) {
            false
        } else {
            setEventStart(e, minutes)
            true
        }
    }

    /** The end time; null removes it (the record allows an event with a start and no end). */
    fun setEventEnd(id: RecordId, minutes: Int?, only: Int = 0) = editEvent(id, only, "End", change = endChange(minutes))

    private fun endChange(minutes: Int?) = { e: Item ->
        when {
            e.endTime == minutes -> false
            minutes == null -> {
                e.endTime = null
                true
            }
            !setEventEnd(e, minutes) -> throw Refused("the end must be after the start")
            else -> true
        }
    }

    /** Repeat always changes the series; an event that is also a task counts again from today, as the device. */
    fun setRepeat(id: RecordId, choice: RepeatChoice, weekdays: Int = 0) = editItem(id, "Repeat", change = repeatChange(choice, weekdays))

    private fun repeatChange(choice: RepeatChoice, weekdays: Int) = { e: Item ->
        val was = Triple(e.repeatRule, e.startDate, e.lastHandled)
        val set = if (choice == RepeatChoice.Weekdays) setEventRepeatWeekdays(e, weekdays) else setEventRepeat(e, choice)
        if (set) {
            // A task that is also an event counts again from today, also on the same choice again (restartRepeat).
            if (e.has(Role.TASK)) restartRepeat(e, today())
            if (e.repeatRule.isEmpty()) e.lastHandled = null
        }
        set && was != Triple(e.repeatRule, e.startDate, e.lastHandled)
    }

    fun setLocation(id: RecordId, text: String, only: Int = 0, done: ((String?) -> Unit)? = null) =
        editEvent(id, only, "Location", done, locationChange(text))

    private fun locationChange(text: String) = { e: Item ->
        val clean = text.trim()
        if (e.location == clean) {
            false
        } else {
            e.location = clean
            true
        }
    }

    /** The reminders, minutes before the start (the record's alarm offsets). */
    fun setAlarms(id: RecordId, minutes: List<Long>, only: Int = 0) = editEvent(id, only, "Reminders", change = alarmsChange(minutes))

    private fun alarmsChange(minutes: List<Long>) = { e: Item ->
        if (e.alarms == minutes) {
            false
        } else {
            e.alarms = minutes.toMutableList()
            true
        }
    }

    /** How many days after its start the event ends (0: the same day). */
    fun setEventSpan(id: RecordId, days: Int, only: Int = 0) = editEvent(id, only, "End date", change = spanChange(days))

    private fun spanChange(days: Int) = { e: Item ->
        when {
            dayNumber(lastDay(e)) - dayNumber(e.startDate) == days -> false
            !setEventSpan(e, days) -> throw Refused("the end date must not be before the start")
            else -> true
        }
    }

    /**
     * OK in the event window (design D10), as one edit: each field changed
     * against [base] (the window's baselines) is written with the same change
     * the single calls make, in order, so a field a sync changed meanwhile
     * that wasn't typed in stays as the sync made it; the title and note go
     * through the text save (a note changed by a sync keeps the synced text,
     * the typed one going to a conflict note). What would be refused (the
     * event or the date gone, a series moved from a date it no longer gives)
     * is checked before anything is written: then nothing is saved and the
     * window stays open with the reason. A later refusal stops the rest and
     * its error stays shown. [only] non-zero: the changes are for that date of
     * the series alone; series-wide fields (repeat, private, tags, links) are
     * never sent with it. Once saved, [openAfter] (a linked item) is opened.
     */
    fun saveEvent(at: EventWindowAt, base: EventDraft, d: EventDraft, only: Int, openAfter: RecordId? = null) {
        val id = at.item.id
        val shown = parseDate(base.date) ?: return
        val date = parseDate(d.date) ?: return
        val endDate = parseDate(d.endDate) ?: return
        val baseEnd = parseDate(base.endDate) ?: return
        val textChanged = d.title != base.title || d.body != base.body
        val fieldsChanged = d.copy(title = base.title, body = base.body) != base
        val text = TextEdit(
            id, d.title.takeIf { it != base.title }, d.body.takeIf { it != base.body }, listOf(base.body),
            d.title, d.body, at.isPrivate, at.notebook, occurrence = only,
        )
        // The writes, in order; each true when written or nothing needed writing.
        val steps = ArrayList<(PimStore) -> Boolean>()
        if (date != shown) steps += { st -> moveEventIn(st, id, shown, date, only) }
        val span = dayNumber(endDate) - dayNumber(date)
        if (span != dayNumber(baseEnd) - dayNumber(shown)) steps += { st -> changeEvent(st, id, only, spanChange(span)) }
        if (d.allDay) {
            if (!base.allDay) steps += { st -> changeEvent(st, id, only, ::allDayChange) }
        } else {
            val start = parseTime(d.start) ?: return
            if (base.allDay || d.start != base.start) steps += { st -> changeEvent(st, id, only, startChange(start)) }
            if (d.end != base.end || base.allDay) {
                val end = if (d.end.isBlank()) null else parseTime(d.end) ?: return
                // A cleared end on a timed event that had none stays none; an all-day event made timed gets the end shown.
                if (end != null || base.end.isNotBlank() || base.allDay) steps += { st -> changeEvent(st, id, only, endChange(end)) }
            }
        }
        if (d.location.trim() != base.location.trim()) steps += { st -> changeEvent(st, id, only, locationChange(d.location)) }
        if (d.alarms != base.alarms) steps += { st -> changeEvent(st, id, only, alarmsChange(d.alarms)) }
        if (only == 0) {
            if (d.repeat != base.repeat || d.weekdays != base.weekdays) steps += { st -> changeItem(st, id, repeatChange(d.repeat, d.weekdays)) }
            if (d.isPrivate != base.isPrivate) steps += { st -> changeItem(st, id, privateChange(id, d.isPrivate)) }
            val (added, removed) = tagChanges(base.tags, d.tags)
            for (name in added) typedName(name, TAG_NAME_MAX)?.let { clean -> steps += { st -> st.tagItem(id, clean) } }
            for (name in removed) {
                // A tag or link a sync already removed counts as removed, as adds already count.
                at.tags.firstOrNull { it.name.equals(name.trim(), ignoreCase = true) }?.let { t ->
                    steps += { st -> st.untagItem(id, t.id) || t.id !in st.tagsOf(id) }
                }
            }
            for (other in base.links - d.links.toSet()) {
                steps += { st -> notHidden(st, other) && (unlinkItems(st, id, other) || other !in attachedTo(st, id)) }
            }
            for (other in d.links - base.links.toSet()) steps += { st -> notHidden(st, other) && st.attach(id, other) }
        }
        eventSaving = true
        eventSaveProblem = null
        // Only this window's state: another window opened meanwhile keeps its own.
        fun finish(update: () -> Unit): Boolean = Snapshot.withMutableSnapshot {
            (eventWindow?.seq == at.seq).also { mine ->
                if (mine) {
                    eventSaving = false
                    update()
                }
            }
        }
        post {
            var finished = false
            val run = { st: PimStore ->
                var why: String? = null
                // Every store write takes a new version, so the clock tells whether anything was written.
                val before = st.clock.last
                try {
                    if (fieldsChanged) checkEventSave(st, id, shown, date, only)
                    if (textChanged) {
                        val result = writeText(st, text)
                        afterSave(result) {}
                        when (result) {
                            is TextSave.Failed -> throw Refused("text: ${result.why}")
                            is TextSave.Recreated -> if (steps.isNotEmpty()) throw Refused("the event was deleted on another copy")
                            is TextSave.Saved -> Unit
                        }
                    }
                    for (step in steps) {
                        if (!step(st)) throw Refused(storeWhy(st))
                    }
                } catch (e: Refused) {
                    why = e.message
                } catch (e: Exception) {
                    logError("Event not saved", e)
                    why = e.message ?: e.toString()
                }
                val wrote = st.clock.last != before
                val problem = why
                Snapshot.withMutableSnapshot {
                    if (problem != null) editError = "Event not saved: $problem" + if (wrote) " (the changes before it were saved)" else ""
                    else if (!textChanged) editError = null
                }
                // Nothing written: the window stays open with the reason, the typing kept.
                val mine = finish { if (problem != null && !wrote) eventSaveProblem = problem else eventWindow = null }
                finished = true
                if (problem != null && closing) System.err.println("CrossPDA Hub: event not saved while closing: $problem")
                if (problem == null || wrote) {
                    wantSearch = null
                    // Not over another window opened while the save waited.
                    if (problem == null && mine) openAfter?.let { openNow(it) }
                    reload()
                }
            }
            val guarded = { st: PimStore ->
                try {
                    run(st)
                } finally {
                    // Something thrown past the save's own handling (an Error): Saving… must not stay.
                    if (!finished) finish { eventSaveProblem = "the save stopped; check the event and try again" }
                }
            }
            synchronized(lock) {
                if (sync != null) sync.edit { guarded(it) } else guarded(store)
            }
        }
    }

    /** What would refuse a window's save, checked before anything is written. */
    private fun checkEventSave(st: PimStore, id: RecordId, shown: Int, date: Int, only: Int) {
        val event = st.item(id)?.takeIf { it.trashedAt == null } ?: throw Refused("the event was deleted on another copy")
        if (only != 0) {
            val copy = st.changedOccurrence(id, only)
            if (copy != null && st.item(copy)?.trashedAt != null) throw Refused("this date was deleted on another copy")
            if (copy == null && !st.producesDate(id, only)) throw Refused("this date was changed or removed on another copy")
        } else if (date != shown && event.repeatRule.isNotEmpty() && shown != event.startDate && !st.producesDate(id, shown)) {
            throw Refused(STALE_DATES)
        }
    }

    /**
     * One of the contact's one-line fields (newest wins). A name field
     * renames the contact as the device does (first and last name, one of
     * them, or the company); a contact can't be left without a name.
     */
    fun setContactText(id: RecordId, field: ContactText, text: String, done: ((String?) -> Unit)? = null) = editItem(id, field.label, done) { c ->
        val clean = text.trim()
        if (field.get(c) == clean) return@editItem false
        field.set(c, clean)
        if (field.isName) {
            val title = contactTitle(c)
            if (title.isEmpty()) throw Refused("a contact needs a name")
            c.title = title
        }
        true
    }

    fun addLabelled(id: RecordId, email: Boolean, label: Int, text: String) {
        val clean = text.trim()
        if (clean.isEmpty()) return
        editItem(id, if (email) "Email" else "Phone") { c ->
            labelled(c, email).add(LabelledText(label, clean))
            true
        }
    }

    /**
     * Changes the phone or email that showed [was] to [text] (empty removes
     * it). Entries are found by their text, not their place, as the device's
     * sameEntry. If a sync changed or removed it meanwhile, the typed text is
     * added as a new entry with [label], so both are kept (the D7 idea).
     */
    fun changeLabelled(id: RecordId, email: Boolean, was: String, label: Int, text: String, done: ((String?) -> Unit)? = null) =
        edit(if (email) "Email" else "Phone", done) { st ->
            val c = st.item(id) ?: return@edit false
            val list = labelled(c, email)
            val clean = text.trim()
            val at = list.indexOfFirst { it.text == was }
            var keptBoth = false
            when {
                at >= 0 && clean == was -> return@edit true
                at >= 0 && clean.isEmpty() -> list.removeAt(at)
                at >= 0 -> list[at] = list[at].copy(text = clean)
                clean.isEmpty() -> return@edit true // gone already
                list.any { it.text == clean } -> throw Refused("it is already in the list")
                else -> {
                    list.add(LabelledText(label, clean))
                    keptBoth = true
                }
            }
            st.saveItem(c).also { ok ->
                if (ok && keptBoth) {
                    Snapshot.withMutableSnapshot {
                        editNotice = "This ${if (email) "email" else "phone"} was changed on another copy: the synced one and yours are both kept."
                    }
                }
            }
        }

    fun relabel(id: RecordId, email: Boolean, was: String, label: Int) = editItem(id, "Label") { c ->
        val list = labelled(c, email)
        val at = list.indexOfFirst { it.text == was }
        if (at < 0) throw Refused("it was changed on another copy")
        if (list[at].label == label) return@editItem false
        list[at] = list[at].copy(label = label)
        true
    }

    /** Removes the phone or email that showed [was]; kept if a sync changed it meanwhile. */
    fun removeLabelled(id: RecordId, email: Boolean, was: String) = editItem(id, if (email) "Email" else "Phone") { c ->
        val list = labelled(c, email)
        val at = list.indexOfFirst { it.text == was }
        if (at < 0) throw Refused("it was changed on another copy")
        list.removeAt(at)
        true
    }

    /** A birthday or anniversary (YYYYMMDD, or MMDD without a year), or null to clear it. */
    fun setContactDate(id: RecordId, birthday: Boolean, date: Int?) = editItem(id, if (birthday) "Birthday" else "Anniversary") { c ->
        if ((if (birthday) c.birthday else c.anniversary) == date) return@editItem false
        if (birthday) c.birthday = date else c.anniversary = date
        true
    }

    private fun labelled(c: Item, email: Boolean): MutableList<LabelledText> = if (email) c.emails else c.phones

    private fun editItem(id: RecordId, what: String, done: ((String?) -> Unit)? = null, change: (Item) -> Boolean) =
        edit(what, done) { st -> changeItem(st, id, change) }

    private fun changeItem(st: PimStore, id: RecordId, change: (Item) -> Boolean): Boolean {
        val item = st.item(id) ?: return false
        // Nothing to write is not a failure.
        return !change(item) || st.saveItem(item)
    }

    /**
     * Runs [change] on the worker, inside the store lock and through HubSync
     * (queued while a session runs), then publishes. A false result shows
     * "[what] not saved".
     */
    private fun edit(what: String, done: ((String?) -> Unit)? = null, warning: Warning? = null, change: (PimStore) -> Boolean) = post {
        val run = { st: PimStore ->
            var why = ""
            val ok = try {
                change(st)
            } catch (e: Refused) {
                why = ": ${e.message}"
                false
            } catch (e: Exception) {
                logError("$what not saved", e)
                why = ": ${e.message ?: e}"
                false
            }
            if (!ok && why.isEmpty()) why = st.lastError.takeIf { it != ItemError.None }?.let { " ($it)" }.orEmpty()
            if (!ok && closing) System.err.println("CrossPDA Hub: $what not saved while closing$why")
            // A later step that failed in an edit that saved is shown from here, so it also arrives
            // when a running session queued the edit.
            Snapshot.withMutableSnapshot { editError = if (ok) warning?.text else "$what not saved$why" }
            // After this task's publish, so the caller finds the window holding the result.
            if (done != null) {
                val result = if (ok) null else why.removePrefix(": ").trim().ifEmpty { "not saved" }
                try {
                    worker.execute { done(result) }
                } catch (_: RejectedExecutionException) {
                    done(result)
                }
            }
        }
        synchronized(lock) {
            if (sync != null) sync.edit { run(it) } else run(store)
        }
    }

    private fun post(republishAll: Boolean = false, change: () -> Unit) {
        try {
            worker.execute {
                change()
                try {
                    if (republishAll) rp.all { publish(); rewriteMessages() } else publish()
                } catch (e: Exception) {
                    Snapshot.withMutableSnapshot { readError = "Can't read the store: ${e.message}" }
                }
            }
        } catch (_: RejectedExecutionException) {
            // Closed: the window is going away.
        }
    }

    private class View(
        val section: Section, val notebook: RecordId?, val notebooks: List<NotebookRow>, val defaultNotebook: RecordId,
        val rows: List<Row>, val selected: Item?, val selectedNotebookId: RecordId, val selectedNotebook: String,
        val subtasks: List<SubtaskRow>, val parentTask: Row?, val nextDue: Int,
        val missedDue: Int, val repeats: Boolean, val private: Boolean,
        val calView: CalendarView, val calMode: CalendarMode, val calDate: Int, val calDays: List<CalDay>,
        val occurrence: Int, val seriesOf: RecordId, val customLabels: List<String>,
        val linked: List<LinkedRow>, val tags: List<TagRow>, val tagNames: List<String>,
        val search: LinkSearch?, val hits: List<LinkedRow>,
        val pinSet: Boolean, val pinUnreadable: Boolean, val privateShown: Boolean,
        val restoreUnfinished: String?,
        val agendaDays: List<AgendaDayView>?, val agendaToday: Int, val agendaNow: Int,
        val calMarks: Set<Int>, val sideTab: SideTab, val sideCategory: CategoryFilter, val sideQuery: String, val sideRows: List<SideRow>,
    )

    /** The messages publish() doesn't write, written again for [windowShown]. */
    private fun rewriteMessages() = Snapshot.withMutableSnapshot {
        editError = editError
        editNotice = editNotice
        parentOffer = parentOffer
    }

    private fun publish() {
        // In the lock with the read: an edit a session queued (which runs in the lock) and that
        // selects something comes before the read, which sees it, or after, and isn't undone here.
        // The window asked for is taken with the read, so it opens on exactly what the read saw.
        var opening: EventWindowAt? = null
        val v = synchronized(lock) {
            read().also { v ->
                wantSelected = v.selected?.id
                wantOccurrence = v.occurrence
                val window = pendingWindow
                pendingWindow = null
                opening = window?.let { (id, _) ->
                    v.selected?.takeIf { it.id == id && it.has(Role.EVENT) }?.let { e ->
                        // The occurrence as the read checked it: 0 if the series no longer gives the date asked for.
                        EventWindowAt(e.deepCopy(), if (e.repeatRule.isNotEmpty()) v.occurrence else 0, v.tags, v.linked, v.selectedNotebookId, v.private, ++windowSeq)
                    }
                }
            }
        }
        Snapshot.withMutableSnapshot {
            if (opening != null) {
                eventWindow = opening
                eventSaving = false
                eventSaveProblem = null
            }
            if (parentOffer != null && v.selected?.id != offerShownWith) parentOffer = null
            readError = null
            section = v.section
            notebook = v.notebook
            notebooks = v.notebooks
            defaultNotebook = v.defaultNotebook
            rows = v.rows
            selected = v.selected
            selectedNotebookId = v.selectedNotebookId
            selectedNotebook = v.selectedNotebook
            subtasks = v.subtasks
            parentTask = v.parentTask
            nextDue = v.nextDue
            missedDue = v.missedDue
            selectedRepeats = v.repeats
            selectedPrivate = v.private
            calendarView = v.calView
            calendarMode = v.calMode
            calendarDate = v.calDate
            calendarDays = v.calDays
            selectedOccurrence = v.occurrence
            selectedSeriesOf = v.seriesOf
            customLabels = v.customLabels
            linked = v.linked
            selectedTags = v.tags
            tagNames = v.tagNames
            linkSearch = v.search
            linkHits = v.hits
            pinSet = v.pinSet
            pinUnreadable = v.pinUnreadable
            privateShown = v.privateShown
            restoreUnfinished = v.restoreUnfinished
            v.agendaDays?.let { agendaDays = it }
            if (v.section == Section.Agenda && publishedSection != Section.Agenda) agendaEntered++
            agendaToday = v.agendaToday
            agendaNow = v.agendaNow
            calendarMarks = v.calMarks
            sideTab = v.sideTab
            sideCategory = v.sideCategory
            sideQuery = v.sideQuery
            sideRows = v.sideRows
        }
        publishedSection = v.section
    }

    private fun read(): View {
        // No PIN: private items are shown, as on the device (PimService::setPrivateShown). With one,
        // only after it was entered for the very PIN the store holds now.
        val pins = store.pinValues()
        val shownNow = pins.isEmpty() || unlockedFor?.let { samePins(it, pins) } == true
        if (!shownNow || pins.isEmpty()) unlockedFor = null
        // Hidden again (by hand or by a new PIN): a private item left open closes too. An item just
        // made private while they're hidden still stays open (keptOpen set after this read).
        if (shownBefore && !shownNow) keptOpen = null
        shownBefore = shownNow
        store.privateShown = shownNow
        val s = wantSection
        val nb = wantNotebook?.takeIf { store.notebook(it) != null && (s == Section.Notes || s == Section.Tasks) }
        val list = if (s.role == 0 || s == Section.Calendar) emptyList() else {
            val ids = when {
                nb != null && s == Section.Notes -> store.notesInNotebook(nb)
                nb != null -> store.itemsInNotebook(nb, s.role)
                else -> store.itemsWithRole(s.role)
            }
            sortFor(s, ids.mapNotNull { store.item(it) }).map { Row(it.id, displayTitle(it), detail(s, it)) }
        }
        // The calendar opens events, tasks and contacts (birthdays) alike: any listed item.
        val item = if (s == Section.Calendar) {
            wantSelected?.let { store.item(it) }?.takeIf { it.trashedAt == null && (!store.hiddenPrivate(it) || it.id == keptOpen) }
        } else {
            wantSelected?.takeIf { id -> list.any { it.id == id } }?.let { store.item(it) }
                ?: wantSelected?.takeIf { it == keptOpen }?.let { store.item(it) }?.takeIf { it.trashedAt == null }
        }
        if (keptOpen != null && keptOpen != wantSelected) keptOpen = null
        val occurrence = wantOccurrence.takeIf { item != null && item.has(Role.EVENT) && item.repeatRule.isNotEmpty() && store.producesDate(item.id, it) } ?: 0
        val seriesOf = item?.let { i -> store.linksOf(i.id).firstOrNull { it.type == LinkType.OccurrenceOf && it.outgoing }?.other } ?: RecordId.ZERO
        val search = wantSearch?.takeIf { item != null && it.forId == item.id }.also { if (it == null) wantSearch = null }
        val calDate = calDate()
        val titleOf = { id: RecordId -> store.item(id)?.let { displayTitle(it) }.orEmpty() }
        val inCalendar = s == Section.Calendar
        // The Year view lists no entries, only marks.
        val calDays = if (!inCalendar || wantCalView == CalendarView.Year) emptyList() else {
            val (from, to) = calendarRange(wantCalView, calDate)
            calendarDays(store, from, to, today(), wantCalMode, zone(), title = titleOf)
        }
        val calMarks = if (!inCalendar) emptySet() else markRange(wantCalView, calDate).let { (from, to) -> calendarMarks(store, from, to, today(), wantCalMode, zone()) }
        val sideTab = wantSideTab
        val sideCategory = wantSideCategory
        val sideQuery = wantSideQuery
        val sideRows = when {
            !inCalendar -> emptyList()
            sideTab == SideTab.Tasks -> sideTasks(store, calDate, today(), sideCategory, sideQuery, titleOf)
            else -> sideContacts(store, sideCategory, sideQuery, titleOf)
        }
        val agendaToday = today()
        val agendaNow = java.time.Instant.ofEpochMilli(nowMs()).atZone(zone()).let { it.hour * 60 + it.minute }
        val agenda = if (s != Section.Agenda) null else readAgenda(agendaToday, agendaNow)
        val nbId = item?.let { store.notebookOf(it) } ?: RecordId.ZERO
        val parent = item?.let { store.parentOf(it.id) }?.takeIf { !it.isZero }?.let { store.item(it) }?.takeIf { !store.hiddenPrivate(it) }
        val due = item?.let { store.taskDue(it.id, today()) } ?: PimStore.TaskDue()
        return View(
            s, nb, notebookTree(), store.defaultNotebook(), list, item, nbId,
            store.notebook(nbId)?.name.orEmpty(),
            item?.takeIf { it.has(Role.TASK) }?.let { i ->
                store.subtasks(i.id).mapNotNull { store.item(it) }.map { SubtaskRow(it.id, displayTitle(it), it.done) }
            }.orEmpty(),
            parent?.let { Row(it.id, displayTitle(it), "") },
            due.next,
            due.missed,
            item != null && repeating(item),
            item != null && store.privateItem(item),
            wantCalView, wantCalMode, calDate, calDays, occurrence, seriesOf,
            List(4) { i -> store.customLabel(i).ifEmpty { "Custom ${i + 1}" } },
            item?.let { linkedItems(store, it.id) }.orEmpty(),
            item?.let { i -> store.tagsOf(i.id).mapNotNull { t -> store.tag(t)?.let { TagRow(t, it.name) } } }
                ?.sortedWith(compareBy({ it.name.lowercase() }, { it.id })).orEmpty(),
            store.allTags().mapNotNull { store.tag(it)?.name }.distinct().sortedBy { it.lowercase() },
            search,
            search?.let { q ->
                val ids = if (q.query.isBlank()) linkableItems(store, q.forId, q.role) else linkableMatches(store, q.forId, q.query, q.role)
                ids.mapNotNull { store.item(it) }.map { LinkedRow(it.id, displayTitle(it), mainRole(it.roles)) }
            }.orEmpty(),
            pins.isNotEmpty(), pins.isNotEmpty() && pins.none { Pin.iterations(it) != 0 }, shownNow,
            store.unfinishedRestore(),
            agenda, agendaToday, agendaNow,
            calMarks, sideTab, sideCategory, sideQuery, sideRows,
        )
    }

    /** The Agenda's days; only those asked for are built (today and the days near it first). */
    private fun readAgenda(today: Int, now: Int): List<AgendaDayView> {
        val filter = wantAgendaFilter
        if (agendaBuiltFor != today to filter) {
            agendaBuiltFor = today to filter
            agendaWanted.clear()
            for (k in -AGENDA_MARGIN..AGENDA_MARGIN) agendaWanted += addDays(today, k)
        }
        return agendaDays(store, filter, today, now, zone()) { it in agendaWanted }
    }

    private fun notebookTree(): List<NotebookRow> {
        val out = ArrayList<NotebookRow>()
        fun walk(parent: RecordId, depth: Int) {
            for (id in store.childNotebooks(parent)) {
                if (out.any { it.id == id }) continue
                out += NotebookRow(id, store.notebook(id)?.name.orEmpty().ifEmpty { "(no name)" }, depth, parent)
                walk(id, depth + 1)
            }
        }
        walk(RecordId.ZERO, 0)
        return out
    }
}

fun displayTitle(item: Item): String = item.title.ifBlank {
    listOf(item.firstName, item.lastName).filter { it.isNotBlank() }.joinToString(" ").ifBlank { "(untitled)" }
}

// Priority 1 is the highest, as on the device (PimList.cpp).
private fun sortFor(section: Section, items: List<Item>): List<Item> = when (section) {
    Section.Tasks -> items.sortedWith(compareBy<Item>({ it.done }, { it.dueDate ?: Int.MAX_VALUE }, { it.priority }, { displayTitle(it).lowercase() }))
    Section.Calendar -> items.sortedWith(compareBy<Item>({ it.startDate }, { it.startTime ?: -1 }, { displayTitle(it).lowercase() }))
    Section.Contacts -> items.sortedWith(compareBy<Item>({ it.lastName.ifBlank { displayTitle(it) }.lowercase() }, { it.firstName.lowercase() }))
    else -> items
}

private fun detail(section: Section, item: Item): String = when (section) {
    Section.Tasks -> listOfNotNull(item.dueDate?.let { "due ${formatDate(it)}" }, if (item.done) "done" else null).joinToString(", ")
    Section.Calendar -> listOfNotNull(formatDate(item.startDate), item.startTime?.let { formatTime(it) }, item.location.ifBlank { null }).joinToString("  ")
    Section.Contacts -> item.phones.firstOrNull()?.text ?: item.emails.firstOrNull()?.text ?: item.company
    else -> item.body.lineSequence().firstOrNull { it.isNotBlank() }.orEmpty().take(80)
}

/** YYYYMMDD as YYYY-MM-DD. */
fun formatDate(d: Int): String = if (d <= 0) "" else "%04d-%02d-%02d".format(d / 10000, d / 100 % 100, d % 100)

/** YYYY-MM-DD (or YYYY-M-D) as YYYYMMDD, or null if it isn't a real date. */
fun parseDate(text: String): Int? {
    val parts = text.trim().split('-')
    if (parts.size != 3 || parts[0].length != 4) return null
    val (y, m, d) = parts.map { it.toIntOrNull() ?: return null }
    val date = y * 10000 + m * 100 + d
    return date.takeIf { org.crosspda.hub.store.isValidDate(it) }
}

/** Minutes after midnight as HH:MM. */
fun formatTime(m: Int): String = "%02d:%02d".format(m / 60, m % 60)

/**
 * One text save: the item, the typed fields (null when not typed in), the
 * bodies the typed one grew from (the last one the store confirmed and any
 * still on their way), and the whole text shown with the item's privacy and
 * notebook, for a note made again if a sync deleted the item.
 */
data class TextEdit(
    val id: RecordId, val title: String?, val body: String?, val bodyBases: List<String>,
    val screenTitle: String, val screenBody: String, val isPrivate: Boolean, val notebook: RecordId,
    /** This draft's conflict note from an earlier save, to update rather than add another. */
    val conflictNote: RecordId? = null,
    /** Non-zero: [id] is a series and the text is for only this date (its changed copy; see AppModel.saveText). */
    val occurrence: Int = 0,
)

/** What a text save did. */
sealed interface TextSave {
    /** Written (or nothing needed writing); the store's title and body now. [conflict]: some typed text went into a conflict note. */
    data class Saved(
        val title: String, val body: String, val conflict: Boolean, val conflictNote: RecordId? = null,
        /** The changed copy a text for one date went to; later saves go there. */
        val target: RecordId? = null,
    ) : TextSave
    data class Failed(val why: String) : TextSave
    /** The item was deleted or trashed by a sync; the text is in the new note [note]. */
    data class Recreated(val note: RecordId) : TextSave
}

/** A task the device counts as repeating: a rule it reads and a start (an event's, else the due date). */
private fun repeating(item: Item): Boolean =
    item.has(Role.TASK) && RepeatRule.parse(item.repeatRule) != null && (item.dueDate != null || (item.has(Role.EVENT) && item.startDate != 0))

private fun logError(what: String, e: Throwable) {
    System.err.println("CrossPDA Hub: $what")
    e.printStackTrace()
}

/** An edit the rules refuse; its message is shown as the reason, without a stack trace. */
class Refused(message: String) : Exception(message)

private const val STALE_DATES = "the dates were changed on another copy; open the date again"

/** A contact's one-line fields, as the device's contact view edits them. */
enum class ContactText(val label: String, val isName: Boolean, val get: (Item) -> String, val set: (Item, String) -> Unit) {
    FirstName("First name", true, { it.firstName }, { c, v -> c.firstName = v }),
    LastName("Last name", true, { it.lastName }, { c, v -> c.lastName = v }),
    Company("Company", true, { it.company }, { c, v -> c.company = v }),
    JobTitle("Job title", false, { it.jobTitle }, { c, v -> c.jobTitle = v }),
    Street("Street", false, { it.street }, { c, v -> c.street = v }),
    City("City", false, { it.city }, { c, v -> c.city = v }),
    Region("Region", false, { it.region }, { c, v -> c.region = v }),
    Postcode("Postcode", false, { it.postcode }, { c, v -> c.postcode = v }),
    Country("Country", false, { it.country }, { c, v -> c.country = v }),
    Custom1("Custom 1", false, { it.custom[0] }, { c, v -> c.custom[0] = v }),
    Custom2("Custom 2", false, { it.custom[1] }, { c, v -> c.custom[1] = v }),
    Custom3("Custom 3", false, { it.custom[2] }, { c, v -> c.custom[2] = v }),
    Custom4("Custom 4", false, { it.custom[3] }, { c, v -> c.custom[3] = v }),
}

/** The link search: what it links to [forId], its text, its tab's role, and for Edit link the item it replaces. */
data class LinkSearch(val forId: RecordId, val query: String, val role: Int, val replacing: RecordId? = null)

/** What a PIN action did. */
enum class PinResult { Ok, Wrong, Wait, Invalid, Differ, NotSaved, Changed, SavedOldCopyLeft }

/** The same PIN fields, byte for byte, in the same order. */
private fun samePins(a: List<ByteArray>, b: List<ByteArray>): Boolean =
    a.size == b.size && a.indices.all { a[it].contentEquals(b[it]) }
