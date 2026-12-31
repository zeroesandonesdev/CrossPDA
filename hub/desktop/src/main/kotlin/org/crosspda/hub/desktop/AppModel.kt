package org.crosspda.hub.desktop

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import org.crosspda.hub.store.AttachmentFiles
import org.crosspda.hub.store.BlobFiles
import org.crosspda.hub.store.ByteSource
import org.crosspda.hub.store.FileInfo
import org.crosspda.hub.store.JvmBlobFiles
import org.crosspda.hub.store.fileFields
import org.crosspda.hub.store.fileInfo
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
    Projects("Projects", Role.PROJECT, "projects"),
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
data class NotebookRow(
    val id: RecordId, val name: String, val depth: Int, val parent: RecordId,
    /**
     * [leaf]: no notebooks under it. [empty]: also no items, hidden private
     * ones included and trashed ones not: the store's (and the device's) test
     * for deleting it.
     */
    val leaf: Boolean = true, val empty: Boolean = true,
)

/** A subtask line in the task editor. */
data class SubtaskRow(
    val id: RecordId, val title: String, val done: Boolean,
    /** A repeating subtask: its dates are ticked in its own window, so the task window shows no tick box. */
    val repeats: Boolean = false,
)

/** A tag on the selected item. */
data class TagRow(val id: RecordId, val name: String)

/** A note the sync log names. */
data class NoteRef(val id: RecordId, val title: String)

/** Which edit window (design D10). */
enum class WindowKind(val noun: String) { Event("event"), Task("task"), Contact("contact"), Project("project") }

/**
 * An edit window (design D10) open on [item] as it was when the window
 * opened: the baselines OK compares against. [occurrence] names the date of
 * a repeating event it was opened on (0: the event itself). [seq] tells one
 * opening from the next. A task window also gets its subtasks, its parent
 * and its dates due, as the read saw them.
 */
class ItemWindowAt(
    val kind: WindowKind, val item: Item, val occurrence: Int, val tags: List<TagRow>, val links: List<LinkedRow>,
    val notebook: RecordId, val isPrivate: Boolean, val seq: Int,
    val subtasks: List<SubtaskRow> = emptyList(), val parent: Row? = null,
    val due: PimStore.TaskDue = PimStore.TaskDue(), val repeats: Boolean = false,
    /** A new item's draft: nothing is in the store until OK (the item has no ID yet). */
    val isNew: Boolean = false,
    /** For a new subtask: the task it goes under. */
    val newParent: RecordId = RecordId.ZERO,
    /** The projects it is in, in the project order (pim-projects 6.4). */
    val projects: List<RecordId> = emptyList(),
)

/** Link, New from an edit window: the item to make and link once the window is saved or left. */
data class LinkRequest(val role: Int, val title: String, val start: Int = DAY_START_MINUTES, val join: Boolean = false)

/** An event's window is an item window of kind [WindowKind.Event]. */
typealias EventWindowAt = ItemWindowAt

/** A window to open with the next publish: the item, a repeating event's date, and which window (null: by its role). */
private data class PendingWindow(val id: RecordId, val occurrence: Int, val kind: WindowKind?)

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
    /** The attachments' bytes (pim-projects D8); null: attachments show as not on this computer and can't be added. */
    private val attachments: AttachmentFiles? = null,
    /** Where picked files are read and Save a copy... writes (the PC's own files; in memory in tests). */
    private val outside: BlobFiles = JvmBlobFiles(),
    /** This computer's name, kept with each file it adds (for "not on this computer"). */
    private val computerName: String = "",
    /** Asks the system to open a file (the copy in `open/`). */
    private val openPath: (String) -> Unit = { java.awt.Desktop.getDesktop().open(java.io.File(it)) },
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
    /** The Tasks table's filters and sort; the Contacts table's category filter and Look up text. */
    @Volatile private var wantTaskView = TaskView()
    @Volatile private var wantContactCategory: CategoryFilter = CategoryFilter.All
    @Volatile private var wantContactQuery = ""
    @Volatile private var wantNoteQuery = ""
    /** The project list's Look up text (pim-projects 6.1). */
    @Volatile private var wantProjectQuery = ""
    /** The conflict notes the chosen sync log entry names, read with every publish; null for none chosen. */
    @Volatile private var wantLogNotes: List<RecordId>? = null
    /** An item whose edit window opens with the next publish, which reads it under the same lock. */
    @Volatile private var pendingWindow: PendingWindow? = null

    /** A new item's draft window to show with the next publish. */
    @Volatile private var pendingNew: ItemWindowAt? = null
    private var windowSeq = 0
    /** The link search open: its text and tab role, for [LinkSearch.forId]; null when closed. */
    @Volatile private var wantSearch: LinkSearch? = null
    /** The item of the edit window open, which may differ from the selection (a project's member): its link search stays. */
    @Volatile private var windowItem: RecordId? = null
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
    /** The notebook filter for Notes; null = every notebook. */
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
    /** The device the running sync is with, for the status bar; null when unknown or none. Set by the window from the Sync page. */
    var syncingWith by mutableStateOf<String?>(null, rp.policy())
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
    /** The sync log entry's conflict notes ([showLogNotes]): those still in the store and not hidden as private. */
    var logNotes by mutableStateOf(emptyList<NoteRef>(), rp.policy())
        private set
    /** The last backup saved in this run: its file name and wall time, or null. */
    var lastBackup by mutableStateOf<Pair<String, Long>?>(null, rp.policy())
        private set
    /** The status bar's "last sync" time, set by the window from the Sync page; null for none. */
    var lastSync by mutableStateOf<String?>(null, rp.policy())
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
    /** The Tasks table: its filters and sort, and its rows (design D7). */
    var taskView by mutableStateOf(TaskView(), rp.policy())
        private set
    var taskLines by mutableStateOf(emptyList<TaskLine>(), rp.policy())
        private set
    /** The Contacts table: its category filter, Look up text and rows, by name (design D8). */
    var contactCategory by mutableStateOf<CategoryFilter>(CategoryFilter.All, rp.policy())
        private set
    var contactQuery by mutableStateOf("", rp.policy())
        private set
    var contactLines by mutableStateOf(emptyList<ContactLine>(), rp.policy())
        private set
    /** The Notes list's Look up text and lines (the rows, with when they changed and their category). */
    var noteQuery by mutableStateOf("", rp.policy())
        private set
    var noteLines by mutableStateOf(emptyList<NoteLine>(), rp.policy())
    var projectQuery by mutableStateOf("", rp.policy())
    /** The project list (pim-projects 6.1), and the selected project's page (6.2; null when none is selected). */
    var projectLines by mutableStateOf(emptyList<ProjectLine>(), rp.policy())
    var projectPage by mutableStateOf<ProjectPage?>(null, rp.policy())
    /** Every listed project, in the project order: the item dialogs' and the strip's "+ Project" (6.4). */
    var allProjects by mutableStateOf(emptyList<ProjectLine>(), rp.policy())
    /** The selected note's attachments (pim-projects 6.5). */
    var noteFiles by mutableStateOf(emptyList<AttachmentLine>(), rp.policy())
    /** A file being copied in (Attach, Replace, Locate), for the progress line; null when none. */
    var fileCopy by mutableStateOf<FileCopy?>(null)
        private set
    /** The projects the selected item is in, in the project order (the Notes strip's chips). */
    var selectedProjects by mutableStateOf(emptyList<RecordId>(), rp.policy())
        private set
    /** The Tasks table's selected rows ([TaskLine.key]) and the Contacts table's. UI thread only. */
    var taskSelection by mutableStateOf(emptySet<String>())
    var contactSelection by mutableStateOf(emptySet<RecordId>())
    /** The edit window open, or null. Set with the publish that reads its item; closed on the UI thread. */
    var itemWindow by mutableStateOf<ItemWindowAt?>(null)
        private set
    /** The window's OK is being saved (its buttons wait). */
    var windowSaving by mutableStateOf(false)
        private set
    /** Why the window's last OK saved nothing (it stays open), or null. */
    var windowSaveProblem by mutableStateOf<String?>(null)
        private set
    /** The event window open, or null. */
    val eventWindow: ItemWindowAt? get() = itemWindow?.takeIf { it.kind == WindowKind.Event }
    val eventSaving: Boolean get() = windowSaving
    val eventSaveProblem: String? get() = windowSaveProblem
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
     * The names of the devices waiting for this computer (Sync > Wait for
     * computer), set by the window from the Sync page; the icon bar badge,
     * Sync now and the status bar follow them.
     */
    var waitingDevices by mutableStateOf(emptyList<String>(), rp.policy())
    /** A device waits for this computer. */
    val deviceWaiting: Boolean get() = waitingDevices.isNotEmpty()
    /** Sync now: Go to every waiting device in turn (set by the window that hosts the Sync page). UI thread. */
    var onSyncNow: () -> Unit = {}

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

    fun showTasks(view: TaskView) = post { wantTaskView = view }

    /** The Notes list's Look up: notes in the notebook shown (all notes if none) holding every word. */
    fun lookUpNotes(query: String) = post { wantNoteQuery = query }

    /** The project list's Look up: projects holding every word, as the store's search. */
    fun lookUpProjects(query: String) = post { wantProjectQuery = query }

    /** The Contacts table's category filter or Look up text; null keeps it. */
    fun setContactFilter(category: CategoryFilter? = null, query: String? = null) = post {
        category?.let { wantContactCategory = it }
        query?.let { wantContactQuery = it }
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
            pendingWindow = PendingWindow(id, occurrence, WindowKind.Event)
        }
    }

    /**
     * Opens [id]'s edit window over the screen shown, selected (the
     * Calendar's tasks and contacts): [kind], or by its main role. A note
     * has none: it opens in Notes, as [openItem]. [select] false keeps the
     * selection (a project's member opened from its page).
     */
    fun openWindow(id: RecordId, kind: WindowKind? = null, select: Boolean = true) {
        opened++
        post {
            val item = store.item(id) ?: return@post
            val k = kind ?: windowKindOf(item.roles)
            if (k == null) {
                openNow(id)
                return@post
            }
            if (select) {
                wantSelected = id
                wantOccurrence = 0
            }
            pendingWindow = PendingWindow(id, 0, k)
        }
    }

    fun closeWindow() {
        itemWindow = null
        windowSaving = false
        windowSaveProblem = null
        post {
            windowItem = null
            wantSearch = null
        }
    }

    fun closeEventWindow() = closeWindow()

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
                pendingWindow = PendingWindow(row.item, row.occurrence, WindowKind.Event)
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
            row.kind == AgendaEntry.Kind.Target -> notice(TARGET_DELETE)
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


    /**
     * Waits until every read and edit asked for so far is done and published
     * (tests); with [timeoutSeconds] above 0, throws a TimeoutException after
     * that long rather than waiting on a stuck job for ever.
     */
    fun awaitIdle(timeoutSeconds: Long = 0) {
        // A file copy first: it hands its edit to the store's worker when it ends.
        val files = runCatching { fileWorker.submit {} }.getOrNull()
        if (files != null) if (timeoutSeconds > 0) files.get(timeoutSeconds, TimeUnit.SECONDS) else files.get()
        val done = worker.submit {}
        if (timeoutSeconds > 0) done.get(timeoutSeconds, TimeUnit.SECONDS) else done.get()
    }

    /** Lets queued edits finish (a draft saved as the window closes), then stops the worker. */
    override fun close() {
        closing = true
        fileWorker.shutdown()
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
        Snapshot.withMutableSnapshot { parentOffer = null }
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

    /** Lists [ids]' notes in [logNotes] (a sync log entry's conflict notes); null clears it. */
    fun showLogNotes(ids: List<RecordId>?) = post { wantLogNotes = ids }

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

    /** [ms] as "26 Dec 09:12" in this PC's zone. */
    fun shortTime(ms: Long): String = java.time.Instant.ofEpochMilli(ms).atZone(zone())
        .format(java.time.format.DateTimeFormatter.ofPattern("d MMM HH:mm", java.util.Locale.ENGLISH))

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
            insideFolder(target, store.dir)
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
                            val at = nowMs()
                            Snapshot.withMutableSnapshot { lastBackup = target.name to at }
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

    /** [bytes] to [target] through a `.part` file moved into place in one step; if the move fails and [target] is gone, the `.part` file is kept and named. */
    private fun writeFileSynced(target: java.io.File, bytes: ByteArray) {
        val part = java.io.File(target.absoluteFile.parentFile, target.name + ".part")
        var keep = false
        try {
            java.io.FileOutputStream(part).use { out ->
                out.write(bytes)
                out.fd.sync()
            }
            try {
                org.crosspda.hub.store.replaceFile(part.toPath(), target.toPath())
            } catch (e: java.io.IOException) {
                if (!target.exists()) {
                    keep = true
                    throw java.io.IOException("it couldn't be put in place; it is kept as ${part.name}", e)
                }
                throw e
            }
        } finally {
            if (!keep) part.delete()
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

    /**
     * New: a task opens on a draft in its window (nothing is written until
     * OK), in no notebook; a note is made at once, in the notebook Notes shows.
     */
    fun createItem(role: Int) {
        if (role == Role.TASK) {
            post {
                synchronized(lock) {
                    // The Project filter's project, as on the device (D17): the new task joins it.
                    val joins = (wantTaskView.project as? ProjectFilter.One)?.id
                        ?.takeIf { wantSection == Section.Tasks && projectFilterLive(store, wantTaskView.project) }
                    openDraft(store, WindowKind.Task, Item(roles = Role.TASK), projects = listOfNotNull(joins))
                }
            }
            return
        }
        edit("New item") { st ->
            val item = Item(roles = role, notebook = wantNotebook?.takeIf { wantSection == Section.Notes } ?: RecordId.ZERO)
            st.createItem(item).also { if (it) wantSelected = item.id }
        }
    }

    /** New project (pim-projects D18): a project titled [title], with no other field, selected on the Projects screen. */
    fun createProject(title: String) {
        val clean = title.trim()
        if (clean.isEmpty()) return
        edit("New project") { st ->
            val project = Item(title = clean, roles = Role.PROJECT)
            st.createItem(project).also {
                if (it) {
                    wantSection = Section.Projects
                    wantSelected = project.id
                }
            }
        }
    }

    /** Edit... on a project page: the Project dialog (6.3). */
    fun openProjectWindow(id: RecordId) {
        opened++
        post { pendingWindow = PendingWindow(id, 0, WindowKind.Project) }
    }

    /**
     * Save in the Project dialog (6.3): the name and description as the
     * other windows' text, both dates in one write (so moving both never
     * passes through a target before the start), then private, tags and links.
     */
    fun saveProject(at: ItemWindowAt, base: ProjectDraft, d: ProjectDraft, openAfter: RecordId? = null, linkAfter: LinkRequest? = null) {
        val id = at.item.id
        if (projectDraftProblem(d) != null) return
        val text = TextEdit(id, d.title.takeIf { it != base.title }, d.body.takeIf { it != base.body }, listOf(base.body), d.title, d.body, at.isPrivate, at.notebook)
        val textChanged = d.title != base.title || d.body != base.body
        val startTyped = d.start.trim() != base.start.trim()
        val targetTyped = d.target.trim() != base.target.trim()
        val start = if (d.start.isBlank()) null else parseDate(d.start)
        val target = if (d.target.isBlank()) null else parseDate(d.target)
        // The dates as they will be: those typed, the others as the store has them now (another copy may have changed one).
        fun after(p: Item) = (if (startTyped) start else p.projectStart) to (if (targetTyped) target else p.projectTarget)
        // Both dates in one write, before the text, so a stored target before the start can be fixed and renamed in one Save.
        val dates = ArrayList<(PimStore) -> Boolean>()
        if (startTyped || targetTyped) {
            dates += { st ->
                changeItem(st, id) { p ->
                    val (newStart, newTarget) = after(p)
                    (newStart != p.projectStart || newTarget != p.projectTarget).also {
                        p.projectStart = newStart
                        p.projectTarget = newTarget
                    }
                }
            }
        }
        val steps = itemWideSteps(at, base.isPrivate, d.isPrivate, base.tags, d.tags, base.links, d.links)
        saveWindow(
            at, text.takeIf { textChanged }, steps, openAfter, linkAfter = linkAfter, preText = dates,
            check = { st ->
                val p = checkItemSave(st, at) ?: return@saveWindow
                if (startTyped || targetTyped) {
                    val (newStart, newTarget) = after(p)
                    if (newStart != null && newTarget != null && newTarget < newStart) {
                        throw Refused("the target date would be before the start date (the start was changed on another copy)")
                    }
                }
            },
        )
    }

    /**
     * The Projects row of an item dialog (6.4), saved with it: joins [now]
     * not in [was], leaves those gone, and makes each of [newNames] as a new
     * project that it joins.
     */
    private fun projectSteps(id: () -> RecordId, was: List<RecordId>, now: List<RecordId>, newNames: List<String>): List<(PimStore) -> Boolean> {
        val steps = ArrayList<(PimStore) -> Boolean>()
        for (p in was - now.toSet()) steps += { st -> notHidden(st, p) && (st.removeFromProject(id(), p) || p !in st.projectsOf(id(), PimStore.Hidden.Include)) }
        for (p in now - was.toSet()) {
            steps += { st ->
                checkProjects(st, listOf(p))
                st.addToProject(id(), p)
            }
        }
        for (name in newNames) steps += { st -> newProjectWith(st, id(), name) }
        return steps
    }

    /** Refuses, before anything is written, projects to join that were trashed or hidden as private meanwhile. */
    private fun checkProjects(st: PimStore, projects: Collection<RecordId>) {
        for (p in projects) {
            val project = st.item(p)
            if (project == null || project.trashedAt != null || !project.has(Role.PROJECT)) throw Refused("a project was deleted on another copy")
            if (st.hiddenPrivate(project)) throw Refused("a project is private and hidden")
        }
    }

    /** A new project named [name] (trimmed), with [member] joined; false if it wasn't made, [Made] if it was but not joined. */
    private fun newProjectWith(st: PimStore, member: RecordId, name: String): Boolean {
        val project = Item(title = name.trim(), roles = Role.PROJECT)
        if (!st.createItem(project)) return false
        if (!st.addToProject(member, project.id)) throw Made("Project \"${project.title}\" made, but not joined: ${storeWhy(st)}")
        return true
    }

    /** The Notes strip's "+ Project" (6.4): [member] joins [project] at once. */
    fun joinProject(member: RecordId, project: RecordId) = edit("Project") { st -> notHidden(st, project) && st.addToProject(member, project) }

    /** The Notes strip's New project...: a project named [name], which [member] joins at once. */
    fun newProjectFor(member: RecordId, name: String) {
        if (name.isBlank()) return
        edit("New project") { st -> newProjectWith(st, member, name) }
    }

    // --- Attachments on notes (pim-projects 6.5, D8) ---

    /** Copies of picked files run here, one at a time, so a large one never holds the store. */
    private val fileWorker = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-files").apply { isDaemon = true } }
    /** Each batch (one drop, one Attach, one Open...) has a number; Cancel names the one it showed. */
    private val batches = java.util.concurrent.atomic.AtomicInteger()
    /** The batch running on the file thread, and the highest batch Cancel was pressed for. */
    @Volatile private var runningBatch = 0
    @Volatile private var cancelledBatch = 0
    private val cancelCopy: Boolean get() = cancelledBatch == runningBatch

    /**
     * Stops the copy of [batch] (the one the progress line showed) and the
     * rest of that batch; nothing of the file being copied is kept. A batch
     * that has ended meanwhile is left alone, as is the next one.
     */
    fun cancelFileCopy(batch: Int = fileCopy?.batch ?: 0) {
        if (batch != 0) cancelledBatch = maxOf(cancelledBatch, batch)
    }

    /** Runs [work] as one batch on the file thread: Cancel applies to all of it. */
    private fun onFiles(work: () -> Unit) {
        val batch = batches.incrementAndGet()
        try {
            fileWorker.execute {
                runningBatch = batch
                if (closing) return@execute
                try {
                    work()
                } catch (e: Exception) {
                    logError("File work failed", e)
                    notice("Not done: ${e.message ?: e}")
                }
            }
        } catch (_: RejectedExecutionException) {
            // Closed: the window is going away.
        }
    }

    /** What [copyIn] gave: the copy, or why there is none. */
    private sealed class CopyIn {
        class Done(val copied: AttachmentFiles.CopyResult.Copied) : CopyIn()
        class Not(val why: String) : CopyIn()
    }

    /** Copies [path] into `files/` with the progress line. */
    private fun copyIn(path: String): CopyIn {
        val files = attachments ?: return CopyIn.Not("attachments can't be kept here")
        val name = fileNameOf(path)
        val source = outside.openRead(path)
            ?: return CopyIn.Not(if (java.io.File(path).isDirectory) "folders can't be attached" else "it can't be read")
        val total = outside.size(path)
        var shown = -1L
        Snapshot.withMutableSnapshot { fileCopy = FileCopy(name, 0, total, runningBatch) }
        val r = try {
            files.copyIn(source, progress = { done ->
                // About a hundred steps, so a large file doesn't flood the screen.
                val step = maxOf(1L, (total ?: 0L) / 100)
                if (done - shown >= step) {
                    shown = done
                    Snapshot.withMutableSnapshot { fileCopy = FileCopy(name, done, total, runningBatch) }
                }
            }, cancelled = { cancelCopy || closing })
        } finally {
            Snapshot.withMutableSnapshot { fileCopy = null }
        }
        return when (r) {
            is AttachmentFiles.CopyResult.Copied -> CopyIn.Done(r)
            AttachmentFiles.CopyResult.Cancelled -> CopyIn.Not("cancelled")
            AttachmentFiles.CopyResult.Failed -> CopyIn.Not("it couldn't be copied")
        }
    }

    /** A new file item for copied bytes from [fileName]. */
    private fun fileItemFor(fileName: String, copied: AttachmentFiles.CopyResult.Copied): Item {
        val type = runCatching { java.net.URLConnection.guessContentTypeFromName(fileName) }.getOrNull().orEmpty()
        val info = FileInfo(fileName, copied.size, copied.sha256, type, computerName)
        return Item(title = fileTitle(fileName), roles = Role.FILE, unknown = fileFields(info).toMutableList())
    }

    /** Makes [file] an attachment of [note] and gives the copied bytes their place; false if refused (the copy is dropped). */
    private fun attachCopied(st: PimStore, note: RecordId, file: Item, fileName: String, copied: AttachmentFiles.CopyResult.Copied): Boolean {
        val files = attachments ?: return false
        val n = st.item(note)
        if (n == null || n.trashedAt != null) {
            files.discard(copied)
            throw Refused("the note was deleted")
        }
        if (st.hiddenPrivate(n)) {
            files.discard(copied)
            throw Refused("the note is private and hidden")
        }
        if (!st.createAttachedFile(file, note)) {
            files.discard(copied)
            return false
        }
        // The record is written: bytes that can't be moved leave it "not on this computer", not lost.
        if (!files.keep(copied, file.id, fileName)) throw Made("\"$fileName\" attached, but its copy couldn't be kept: Locate file... adds it")
        return true
    }

    /**
     * Attach file... or a drop: each of [paths] copied in and attached to
     * [note], one after another. Cancel or closing stops the rest; the files
     * not attached are named in one notice.
     */
    fun attachFiles(note: RecordId, paths: List<String>) = onFiles {
        val missed = java.util.Collections.synchronizedList(ArrayList<String>())
        // The notice waits for every edit's answer: an edit a running session queued answers when the session ends.
        val waiting = java.util.concurrent.atomic.AtomicInteger(1)
        val say = { if (waiting.decrementAndGet() == 0 && missed.isNotEmpty()) notice("Not attached: ${missed.joinToString("; ")}") }
        for ((i, path) in paths.withIndex()) {
            if (closing || cancelCopy) {
                missed += paths.drop(i).map { "${fileNameOf(it)} (cancelled)" }
                break
            }
            val name = fileNameOf(path)
            when (val c = copyIn(path)) {
                is CopyIn.Not -> missed += "$name (${c.why})"
                is CopyIn.Done -> {
                    val file = fileItemFor(name, c.copied)
                    waiting.incrementAndGet()
                    edit("Attachment \"$name\"", done = { why ->
                        if (why != null) missed += "$name ($why)"
                        say()
                    }) { st -> attachCopied(st, note, file, name, c.copied) }
                }
            }
        }
        say()
    }

    /** Replace...: [path] becomes a new file item on [file]'s note, with [file]'s title, and [file] is deleted (D6). */
    fun replaceAttachment(file: RecordId, path: String) = onFiles {
        val name = fileNameOf(path)
        val copied = when (val c = copyIn(path)) {
            is CopyIn.Not -> return@onFiles notice("\"$name\" not used: ${c.why}")
            is CopyIn.Done -> c.copied
        }
        val made = fileItemFor(name, copied)
        edit("Replacement \"$name\"") { st ->
            val old = st.item(file)
            val note = st.noteOf(file)
            if (old == null || note.isZero) {
                attachments?.discard(copied)
                throw Refused("the file it replaces was removed")
            }
            made.title = old.title
            if (!attachCopied(st, note, made, name, copied)) return@edit false
            if (!deleteFile(st, file)) throw Made("\"$name\" attached, but the file it replaces couldn't be removed: ${storeWhy(st)}")
            true
        }
    }

    /** Deletes file item [id] for good; its bytes move to `deleted/` (D8). */
    private fun deleteFile(st: PimStore, id: RecordId): Boolean {
        val info = st.item(id)?.let(::fileInfo)
        if (!st.deleteItem(id)) return false
        if (info != null && attachments?.delete(id, info) == false) System.err.println("CrossPDA Hub: the bytes of a removed file stayed in files/")
        return true
    }

    /** Remove: the attachment is deleted for good (files have no trash of their own). */
    fun removeAttachment(id: RecordId) = edit("Remove") { st -> notHidden(st, st.noteOf(id)) && deleteFile(st, id) }

    /** Rename: the file's title; the file name and bytes stay (D6). */
    fun renameAttachment(id: RecordId, title: String) {
        val clean = title.trim()
        if (clean.isEmpty()) return
        edit("Rename") { st -> notHidden(st, st.noteOf(id)) && changeItem(st, id) { f -> (f.title != clean).also { f.title = clean } } }
    }

    /**
     * The file fields of [id], read in the store lock; null (with a notice) if
     * gone. File thread: bytes a sync brought back from `deleted/` move back
     * first ([bringBackFiles]).
     */
    private fun fileOf(id: RecordId): Pair<Item, FileInfo>? {
        val found = synchronized(lock) { store.item(id)?.let { f -> fileInfo(f)?.let { f to it } } }
        if (found == null) notice("That file was removed") else bringBack(id, found.second)
        return found
    }

    /** Moves file [id]'s bytes back from `deleted/` if they are there and the store can be written (D8); true if it did. */
    private fun bringBack(id: RecordId, info: FileInfo): Boolean {
        val files = attachments ?: return false
        if (!store.writable || files.has(id, info)) return false
        return files.bringBack(id, info) && files.has(id, info)
    }

    /**
     * The note's files shown as not on this computer: those whose bytes wait
     * in `deleted/` (the file was deleted, then a sync brought it back) move
     * back on the file thread, and the screen is read again if any did.
     */
    private fun bringBackFiles(missing: List<Pair<RecordId, FileInfo>>) {
        if (missing.isEmpty() || attachments == null) return
        try {
            fileWorker.execute {
                if (closing) return@execute
                if (missing.count { (id, info) -> bringBack(id, info) } > 0) post {}
            }
        } catch (_: RejectedExecutionException) {
        }
    }

    /**
     * Open: a read-only copy in `open/<id>/` named by its title and
     * extension, opened by the system, so editing it can't change the kept
     * bytes; a copy already there is opened again.
     */
    fun openAttachment(id: RecordId) = onFiles {
        if (closing) return@onFiles
        val (item, info) = fileOf(id) ?: return@onFiles
        val files = attachments ?: return@onFiles
        val path = when (val r = files.copyToOpen(id, info, shownFileName(item.title, info))) {
            is AttachmentFiles.OpenCopy.Ready -> r.path
            is AttachmentFiles.OpenCopy.Busy -> return@onFiles notice("\"${item.title}\" not opened: its last copy is still open in another program; close it and try again")
            AttachmentFiles.OpenCopy.Failed -> return@onFiles notice("\"${item.title}\" not opened: its copy couldn't be made")
        }
        try {
            openPath(path)
        } catch (e: Exception) {
            notice("\"${item.title}\" not opened: ${e.message ?: "no program opens it"}")
        }
    }

    /** [path] is in the store's folder (the log, files/, open/), or that can't be worked out: Save a copy... never writes there. */
    private fun inStoreFolder(path: String): Boolean = try {
        insideFolder(java.io.File(path), store.dir)
    } catch (e: Exception) {
        logError("Store folder check", e)
        true
    }

    /** Save a copy...: the bytes written beside [dest] under a temporary name, then moved into place, so a failure leaves [dest] as it was. */
    fun saveAttachmentCopy(id: RecordId, dest: String) = onFiles {
        val (item, info) = fileOf(id) ?: return@onFiles
        if (inStoreFolder(dest)) return@onFiles notice("Copy of \"${item.title}\" not saved: pick a folder outside the hub's own")
        val source = attachments?.openRead(id, info) ?: return@onFiles notice("\"${item.title}\" not saved: it isn't on this computer")
        val temp = "$dest.${random.nextInt().toUInt().toString(16)}.part"
        val ok = try {
            val sink = outside.create(temp)
            if (sink == null) {
                false
            } else {
                val buffer = ByteArray(64 * 1024)
                var good = true
                while (good && !closing) {
                    val n = source.read(buffer, 0, buffer.size)
                    if (n == ByteSource.END) break
                    good = n >= 0 && sink.write(buffer, 0, n)
                }
                if (good && !closing) sink.finish() else false.also { sink.abandon() }
            }
        } finally {
            source.close()
        }
        val moved = ok && outside.move(temp, dest)
        when {
            moved -> notice("Saved a copy as ${fileNameOf(dest)}")
            // The move failed part-way and the old file is gone: the copy is kept under its temporary name.
            ok && !outside.exists(dest) -> notice("Copy of \"${item.title}\" not put in place: it is kept as ${fileNameOf(temp)}")
            else -> {
                outside.remove(temp)
                notice("Copy of \"${item.title}\" not saved")
            }
        }
    }

    /** Locate file...: [path] is copied in as [id]'s bytes if its SHA-256 matches (D8). */
    fun locateAttachment(id: RecordId, path: String) = onFiles {
        val (_, info) = fileOf(id) ?: return@onFiles
        val copied = when (val c = copyIn(path)) {
            is CopyIn.Not -> return@onFiles notice("\"${fileNameOf(path)}\" not used: ${c.why}")
            is CopyIn.Done -> c.copied
        }
        val files = attachments ?: return@onFiles
        if (!copied.sha256.contentEquals(info.sha256)) {
            files.discard(copied)
            return@onFiles notice("That isn't the same file: its contents are different")
        }
        if (files.keep(copied, id, info.name)) {
            notice("Found \"${info.name}\"")
            post {}
        } else {
            files.discard(copied)
            notice("\"${info.name}\" couldn't be kept")
        }
    }

    /** Opens [item] (not in the store) as a new item's draft window; [tagNames] and [parent] start it. Worker, in the lock. */
    private fun openDraft(
        st: PimStore, kind: WindowKind, item: Item, tagNames: List<String> = emptyList(), parent: RecordId = RecordId.ZERO,
        projects: List<RecordId> = emptyList(),
    ) {
        val tags = tagNames.mapNotNull { n -> st.tagNamed(n)?.let { TagRow(it, n) } }
        val p = st.item(parent)?.takeIf { !st.hiddenPrivate(it) }?.let { Row(it.id, displayTitle(it), "") }
        pendingNew = ItemWindowAt(
            kind, item, 0, tags, emptyList(), st.notebookOf(item), item.isPrivate, ++windowSeq,
            parent = p, isNew = true, newParent = parent, projects = projects,
        )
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
    fun toggleDone(id: RecordId, done: Boolean, date: Int? = null) = edit("Done") { st -> doneIn(st, id, done, date) }

    /** [toggleDone] inside an edit. */
    private fun doneIn(st: PimStore, id: RecordId, done: Boolean, date: Int?): Boolean {
        val item = st.item(id) ?: return false
        if (repeating(item)) {
            val due = st.taskDue(id, today())
            val target = if (due.missed != 0) due.missed else due.next
            if (target == 0 || (date != null && target != date)) return true
            return st.handleTaskOccurrence(id, today(), true)
        }
        if (item.done == done) return true
        setDone(item, done, nowMs())
        return st.saveItem(item).also { ok ->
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
            if (st.hiddenPrivate(item)) throw Refused("that task is private")
            if (item.done || item.repeatRule.isNotEmpty()) return@edit true
            setDone(item, true, nowMs())
            st.saveItem(item)
        }
    }

    fun leaveParentOpen() {
        parentOffer = null
    }

    fun setNotebook(id: RecordId, notebook: RecordId) = editItem(id, "Notebook") { item ->
        if (item.notebook == notebook) return@editItem false
        // The note keeps its position, as the device's Move does.
        item.notebook = notebook
        true
    }

    /**
     * New subtask: a task as the last subtask of [parent], in no notebook,
     * private if it is and with its tags (PimScreen::newTask copies the
     * category; every tag is the desktop's equivalent), selected and opened
     * in its window for its title.
     */
    fun newSubtask(parent: RecordId, title: String = "") = post {
        synchronized(lock) {
            val p = store.item(parent)?.takeIf { it.trashedAt == null && !store.hiddenPrivate(it) } ?: return@synchronized
            val child = Item(title = title.trim(), roles = Role.TASK, isPrivate = p.isPrivate)
            openDraft(store, WindowKind.Task, child, store.tagsOf(parent).mapNotNull { store.tag(it)?.name }, parent)
        }
    }

    // --- The Tasks table's actions on several rows (design D7) ---

    /**
     * Mark done on each picked row, as its done box ticks it: a repeating
     * task's row ticks its own date ([TaskTick.date]), and only if that date
     * is still the one due (PimScreen::tickTask); the caller leaves out rows
     * that can't be ticked. One edit; a task done, deleted or hidden as
     * private meanwhile is left alone, and a failure doesn't stop the others.
     */
    fun markDone(ticks: List<TaskTick>) = edit("Done") { st ->
        ticks.distinct().map { t ->
            st.item(t.id)?.takeIf { it.trashedAt == null && !st.hiddenPrivate(it) }?.let { doneIn(st, t.id, true, t.date) } ?: true
        }.all { it }
    }

    /**
     * Moves each of [ids] to the Trash, as the device's Delete: a repeating
     * task goes whole (it has no separate dates to delete). Already gone counts as done.
     */
    fun trashItems(ids: List<RecordId>) = edit("Delete") { st ->
        ids.distinct().filter { id -> st.item(id)?.let { st.hiddenPrivate(it) } != true }.map { id ->
            (st.trashItem(id) || st.item(id).let { it == null || it.trashedAt != null }).also { if (it && wantSelected == id) wantSelected = null }
        }.all { it }
    }

    /**
     * Change category: each task, and its subtasks, gets [name] in place of
     * its category (empty: none), as the device's setCategoryWithSubtasks.
     */
    fun changeCategory(ids: List<RecordId>, name: String) {
        val clean = if (name.isBlank()) "" else typedName(name, TAG_NAME_MAX) ?: return
        edit("Category") { st ->
            ids.distinct().map { id ->
                st.item(id)?.takeIf { it.trashedAt == null && !st.hiddenPrivate(it) }?.let { setCategoryWithSubtasks(st, id, clean) } ?: true
            }.all { it }
        }
    }

    /**
     * Paste: a new task for each line of [text], in no notebook,
     * all in one write (a failed paste leaves none); the last is selected.
     * Through [edit], so it waits for a running sync. Never private.
     */
    fun pasteTasks(text: String) {
        val titles = text.lines().mapNotNull { typedName(it, TASK_TITLE_MAX) }
        if (titles.isEmpty()) return
        edit("Paste") { st ->
            val items = titles.map { Item(title = it, roles = Role.TASK) }
            st.createItems(items).also { ok -> if (ok) selectCreated(items.last().id) }
        }
    }

    /**
     * Paste on Notes: one new note from [text] ([noteFromText]: the first
     * line with text the title, cut to [NOTE_TITLE_MAX], the rest the body), in the notebook
     * Notes shows (else the default one); selected, so it opens in Edit.
     * One write, through [edit]. Never private.
     */
    fun pasteNote(text: String) {
        val (title, body) = noteFromText(text) ?: return
        edit("Paste") { st ->
            val nb = wantNotebook?.takeIf { wantSection == Section.Notes && st.notebook(it) != null } ?: RecordId.ZERO
            val item = Item(title = title, body = body, roles = Role.NOTE, notebook = nb)
            st.createItem(item).also { ok -> if (ok) selectCreated(item.id) }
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

    /**
     * Moves note [id] just before [before] in its notebook (last if zero), as
     * dragging it in the list does; refused if [before] is in another notebook.
     */
    fun moveNoteBefore(id: RecordId, before: RecordId) = edit("Move") { st ->
        val item = st.item(id) ?: return@edit false
        val target = before.takeIf { !it.isZero }?.let { st.item(it) }
        if (target != null && st.notebookOf(target) != st.notebookOf(item)) return@edit false
        st.moveNoteBefore(id, before)
    }

    /** Moves notebook [id] under [parent] (zero: the top level), last among its new siblings; refuses a cycle. */
    fun moveNotebookTo(id: RecordId, parent: RecordId) = edit("Move") { st -> st.moveNotebook(id, parent, RecordId.ZERO) }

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
    fun linkNew(id: RecordId, role: Int, title: String, start: Int = DAY_START_MINUTES, join: Boolean = false) {
        val clean = title.trim()
        if (clean.isEmpty()) return
        opened++
        val warning = Warning()
        edit("New ${roleLabel(role).lowercase()}", warning = warning) { st ->
            linkNewIn(st, id, LinkRequest(role, clean, start, join))?.let { warning.text = it }
            true
        }
    }

    /**
     * Link, New inside an edit: makes the item in [id]'s notebook, links it
     * and opens it. Returns why the link failed (the item is made and opens
     * anyway), or null. Also used once an edit window's save is done.
     */
    private fun linkNewIn(st: PimStore, id: RecordId, r: LinkRequest): String? {
        val clean = r.title.trim()
        val from = st.item(id)?.takeIf { it.trashedAt == null } ?: return null
        // Link, New on a project page: the new item joins it, in the default notebook (pim-projects D11, D18).
        val toProject = r.join && from.has(Role.PROJECT)
        // A task is in no notebook (tasks-without-notebooks D1); another item goes in [from]'s, else the default one.
        val made = Item(title = clean, roles = r.role, notebook = if (r.role == Role.TASK) RecordId.ZERO else st.notebookOf(from))
        if (r.role == Role.EVENT) startEvent(made, today(), r.start)
        if (r.role == Role.CONTACT) nameContact(made, clean)
        if (!st.createItem(made)) {
            val why = "New ${roleLabel(r.role).lowercase()} not saved: ${storeWhy(st)}"
            Snapshot.withMutableSnapshot { editError = why }
            return null
        }
        val joined = if (toProject) st.addToProject(made.id, id) else st.attach(id, made.id)
        val failed = if (!joined) "\"$clean\" made, but not ${if (toProject) "added to the project" else "linked"}: ${storeWhy(st)}" else null
        if (failed != null) Snapshot.withMutableSnapshot { editError = failed }
        // From a project page, a task, event or contact opens over it; a note opens in Notes.
        if (toProject && windowKindOf(made.roles) != null) {
            pendingWindow = PendingWindow(made.id, 0, null)
        } else {
            openNow(made.id)
        }
        return failed
    }

    /** Link, Existing: attaches [chosen] to the item; [chosen] joins a project instead (pim-projects D18). */
    fun linkExisting(id: RecordId, chosen: RecordId) {
        wantSearch = null
        edit("Link") { st -> if (st.item(id)?.has(Role.PROJECT) == true) st.addToProject(chosen, id) else st.attach(id, chosen) }
    }

    /** Remove from project: the item and the project are both kept. */
    fun removeFromProject(member: RecordId, project: RecordId) = edit("Remove from project") { st ->
        notHidden(st, member) && (st.removeFromProject(member, project) || st.projectsOf(member, PimStore.Hidden.Include).none { it == project })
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
        if (item.has(Role.PROJECT)) {
            wantSection = Section.Projects
            wantNotebook = null
            wantSelected = id
            wantOccurrence = 0
            // Look up could hide it: the project opened shows.
            if (wantProjectQuery.isNotBlank() && id !in store.search(wantProjectQuery)) wantProjectQuery = ""
            return
        }
        val section = sectionFor(mainRole(item.roles))
        wantSection = section
        wantNotebook = null
        wantSelected = id
        wantOccurrence = 0
        if (section == Section.Calendar && item.startDate != 0) wantCalDate = item.startDate
        // Events, tasks and contacts open in their edit window, over their screen (design D10).
        windowKindOf(item.roles)?.let { pendingWindow = PendingWindow(id, 0, it) }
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
                pendingWindow = PendingWindow(event.id, 0, WindowKind.Event)
            }
        }
    }

    /** A new to-do due on [date] (the Calendar's Tasks mode), selected. */
    fun createDatedTask(date: Int) = edit("New task") { st -> createDatedTaskNow(st, date) }

    /** A new task due on [date], as a draft in its window (nothing written until OK). */
    private fun createDatedTaskNow(st: PimStore, date: Int): Boolean {
        openDraft(st, WindowKind.Task, Item(roles = Role.TASK, dueDate = date))
        return true
    }

    /** The Calendar's New: an event, or a task in Tasks mode, on the day shown as the worker has it. */
    fun createOnCalendarDay() = edit("New") { st ->
        val date = calDate()
        if (wantCalMode == CalendarMode.Tasks) createDatedTaskNow(st, date) else createEventNow(st, date, 9 * 60)
    }

    /** A new contact's window, on a draft. */
    fun createContact() = post { synchronized(lock) { createContactNow(store) } }

    /** A new contact, as a draft in its window (nothing written until OK). */
    private fun createContactNow(st: PimStore): Boolean {
        openDraft(st, WindowKind.Contact, Item(roles = Role.CONTACT))
        return true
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
    fun saveEvent(at: EventWindowAt, base: EventDraft, d: EventDraft, only: Int, openAfter: RecordId? = null, linkAfter: LinkRequest? = null) {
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
            steps += itemWideSteps(at, base.isPrivate, d.isPrivate, base.tags, d.tags, base.links, d.links, base.notebook, d.notebook)
            steps += projectSteps({ id }, base.projects, d.projects, d.newProjects)
        }
        saveWindow(
            at, text.takeIf { textChanged }, steps, openAfter, linkAfter = linkAfter,
            check = { st ->
                st.item(id)?.let { if (st.hiddenPrivate(it)) throw Refused("the event is private and hidden") }
                if (fieldsChanged) checkEventSave(st, id, shown, date, only)
                if (only == 0) checkProjects(st, d.projects - base.projects.toSet())
            },
        )
    }

    /**
     * The steps for what every window edits alike: private, tags and links,
     * each changed against the window's baselines. A tag or link a sync
     * already removed counts as removed, as adds already count.
     */
    private fun itemWideSteps(
        at: ItemWindowAt, basePrivate: Boolean, private: Boolean, baseTags: List<String>, tags: List<String>,
        baseLinks: List<RecordId>, links: List<RecordId>, baseNotebook: RecordId = at.notebook, notebook: RecordId = baseNotebook,
    ): List<(PimStore) -> Boolean> {
        val id = at.item.id
        val steps = ArrayList<(PimStore) -> Boolean>()
        if (notebook != baseNotebook) {
            steps += { st ->
                if (st.notebook(notebook) == null) throw Refused("that notebook was deleted on another copy")
                // The item keeps its position, as the device's Move does.
                changeItem(st, id) { item -> (item.notebook != notebook).also { if (it) item.notebook = notebook } }
            }
        }
        if (private != basePrivate) steps += { st -> changeItem(st, id, privateChange(id, private)) }
        val (added, removed) = tagChanges(baseTags, tags)
        for (name in added) typedName(name, TAG_NAME_MAX)?.let { clean -> steps += { st -> st.tagItem(id, clean) } }
        for (name in removed) {
            at.tags.firstOrNull { it.name.equals(name.trim(), ignoreCase = true) }?.let { t ->
                steps += { st -> st.untagItem(id, t.id) || t.id !in st.tagsOf(id) }
            }
        }
        // Removes first, so a replaced link is never there twice.
        for (other in baseLinks - links.toSet()) {
            steps += { st -> notHidden(st, other) && (unlinkItems(st, id, other) || other !in attachedTo(st, id)) }
        }
        for (other in links - baseLinks.toSet()) steps += { st -> notHidden(st, other) && st.attach(id, other) }
        return steps
    }

    /**
     * Saves an edit window's OK as one edit, under the store lock and through
     * HubSync (queued while a session runs). [check] runs first and throws
     * [Refused] for what would refuse the save, so nothing is written then;
     * [text] goes through the text save (typing into an item a sync deleted
     * becomes a new note, which refuses the other [steps]); then each step, in
     * order, true when written or when nothing needed writing; a refusal stops
     * the rest. Nothing written: the window stays open with the reason and the
     * typing kept. Otherwise it closes (a later refusal's error stays shown)
     * and, once fully saved, [next] runs on the worker (opening a linked item,
     * or a new contact), unless another window opened meanwhile.
     */
    private fun saveWindow(
        at: ItemWindowAt, text: TextEdit?, steps: List<(PimStore) -> Boolean>, openAfter: RecordId?,
        check: ((PimStore) -> Unit)? = null, next: ((PimStore) -> Unit)? = null,
        linkAfter: LinkRequest? = null, itemId: () -> RecordId = { at.item.id }, onSaved: (() -> Unit)? = null,
        /** Writes before the text (the Project dialog's dates). */
        preText: List<(PimStore) -> Boolean> = emptyList(),
    ) {
        val noun = at.kind.noun
        val label = noun.replaceFirstChar { it.uppercase() }
        windowSaving = true
        windowSaveProblem = null
        // Only this window's state: another window opened meanwhile keeps its own.
        fun finish(update: () -> Unit): Boolean = Snapshot.withMutableSnapshot {
            (itemWindow?.seq == at.seq).also { mine ->
                if (mine) {
                    windowSaving = false
                    update()
                }
            }
        }
        post {
            var finished = false
            val run = { st: PimStore ->
                var why: String? = null
                var partly = false
                // Every store write takes a new version, so the clock tells whether anything was written.
                val before = st.clock.last
                try {
                    check?.invoke(st)
                    for (step in preText) {
                        if (!step(st)) throw Refused(storeWhy(st))
                    }
                    if (text != null) {
                        val result = writeText(st, text)
                        afterSave(result) {}
                        when (result) {
                            is TextSave.Failed -> throw Refused("text: ${result.why}")
                            is TextSave.Recreated -> if (steps.isNotEmpty()) throw Refused("the $noun was deleted on another copy")
                            is TextSave.Saved -> Unit
                        }
                    }
                    for (step in steps) {
                        if (!step(st)) throw Refused(storeWhy(st))
                    }
                } catch (e: Refused) {
                    why = e.message
                } catch (e: Made) {
                    why = e.message
                    partly = true
                } catch (e: Exception) {
                    logError("$label not saved", e)
                    why = e.message ?: e.toString()
                }
                val wrote = st.clock.last != before
                val problem = why
                Snapshot.withMutableSnapshot {
                    when {
                        problem != null && partly -> editError = problem
                        problem != null -> editError = "$label not saved: $problem" + if (wrote) " (the changes before it were saved)" else ""
                        text == null -> editError = null
                    }
                }
                if (problem == null) onSaved?.invoke()
                // Nothing written: the window stays open with the reason, the typing kept.
                val mine = finish {
                    if (problem != null && !wrote) {
                        windowSaveProblem = problem
                    } else {
                        itemWindow = null
                        windowItem = null
                    }
                }
                finished = true
                if (problem != null && closing) System.err.println("CrossPDA Hub: $noun not saved while closing: $problem")
                if (problem == null || wrote) {
                    wantSearch = null
                    // Not over another window opened while the save waited.
                    if (problem == null && mine) {
                        openAfter?.let { openNow(it) }
                        next?.invoke(st)
                        linkAfter?.let { linkNewIn(st, itemId(), it) }
                    }
                    reload()
                }
            }
            val guarded = { st: PimStore ->
                try {
                    run(st)
                } finally {
                    // Something thrown past the save's own handling (an Error): Saving… must not stay.
                    if (!finished) finish { windowSaveProblem = "the save stopped; check the $noun and try again" }
                }
            }
            synchronized(lock) {
                if (sync != null) sync.edit { guarded(it) } else guarded(store)
            }
        }
    }

    /**
     * OK in the task window (design D10), as [saveEvent]: each field changed
     * against [base] is written as the single edits write it, in order: the
     * date due ticked or skipped first (only if it is still the date the
     * window showed), then done, repeat, due date, priority, and private,
     * tags and links, then the subtasks added and the subtasks ticked.
     * Picking a repeat again counts it again from today.
     */
    fun saveTask(at: ItemWindowAt, base: TaskDraft, d: TaskDraft, openAfter: RecordId? = null, linkAfter: LinkRequest? = null) {
        if (at.isNew) return saveNewTask(at, d, openAfter, linkAfter)
        val id = at.item.id
        val textChanged = d.title != base.title || d.body != base.body
        val fieldsChanged = d.copy(title = base.title, body = base.body) != base
        val text = TextEdit(
            id, d.title.takeIf { it != base.title }, d.body.takeIf { it != base.body }, listOf(base.body),
            d.title, d.body, at.isPrivate, at.notebook,
        )
        val steps = ArrayList<(PimStore) -> Boolean>()
        val target = if (at.due.missed != 0) at.due.missed else at.due.next
        when (d.handle) {
            TaskHandle.Done -> steps += { st -> handleIn(st, id, target, true) }
            TaskHandle.Skip -> steps += { st -> handleIn(st, id, at.due.missed, false) }
            TaskHandle.None -> {}
        }
        if (d.done != base.done) steps += { st -> doneIn(st, id, d.done, null) }
        // The time first (tasks-without-notebooks D3): it adds or takes away the event role the repeat and due date
        // steps follow. Remove time may set the due date (removeTaskTime); a due date typed in the same OK is
        // written after it, so the typed one wins.
        val timeChanged = d.timed != base.timed || (d.timed && (d.timeDate != base.timeDate || d.timeAllDay != base.timeAllDay ||
            d.timeStart != base.timeStart || d.timeEnd != base.timeEnd))
        if (timeChanged) steps += { st -> changeItem(st, id) { item -> applyTaskTime(item, d) } }
        val repeatPicked = d.repeat != base.repeat || d.weekdays != base.weekdays || d.restart
        // With a time it repeats as its event, from the start (as the device's Repeat on a task with a time).
        if (repeatPicked) steps += { st -> changeItem(st, id, if (d.timed) repeatChange(d.repeat, d.weekdays) else taskRepeatChange(d.repeat, d.weekdays)) }
        val dueTyped = d.due.trim() != base.due.trim()
        val dueDate = if (d.due.isBlank()) null else parseDate(d.due) ?: return
        if (dueTyped) steps += { st -> changeItem(st, id, dueChange(dueDate)) }
        if (d.priority != base.priority) steps += { st -> changeItem(st, id, priorityChange(d.priority)) }
        // Remove from parent; already a top-level task counts as done.
        if (d.leaveParent && !base.leaveParent) steps += { st -> st.removeFromParent(id) || st.parentOf(id).isZero }
        // Tasks are in no notebook (tasks-without-notebooks D1): only privacy, tags and links.
        steps += itemWideSteps(at, base.isPrivate, d.isPrivate, base.tags, d.tags, base.links, d.links, at.notebook, at.notebook)
        steps += projectSteps({ id }, base.projects, d.projects, d.newProjects)
        // Then the subtasks (15.6): the new ones first, taking the task's notebook, privacy and tags as just saved, then the
        // ticks, so ticking the last open one while adding another doesn't offer to mark the task done.
        for (title in d.newSubtasks) {
            steps += { st ->
                if (!newSubtaskIn(st, id, title)) {
                    val rest = if (d.subtaskDone.isNotEmpty()) " (nor its subtask ticks)" else ""
                    throw Made("Task saved, but not its subtask \"${title.trim()}\"$rest: ${storeWhy(st)}")
                }
                true
            }
        }
        var skipped = 0
        for ((sub, done) in d.subtaskDone) {
            steps += { st ->
                if (!subtaskDoneIn(st, id, sub, done)) skipped++
                true
            }
        }
        saveWindow(
            at, text.takeIf { textChanged }, steps, openAfter, linkAfter = linkAfter,
            // Ticks left alone because the subtask changed on another copy: said, without stopping anything.
            onSaved = {
                if (skipped > 0) notice("$skipped subtask tick${if (skipped == 1) "" else "s"} not saved: ${if (skipped == 1) "it was" else "they were"} changed on another copy")
            },
            check = { st ->
                checkProjects(st, d.projects - base.projects.toSet())
                val item = checkItemSave(st, at, deleted = fieldsChanged) ?: return@saveWindow
                // Done and Skip were picked for the repeat the window showed.
                if ((d.done != base.done || d.handle != TaskHandle.None) && repeating(item) != at.repeats) {
                    throw Refused("the task's repeat was changed on another copy: check it and try again")
                }
                val repeatsAfter = if (repeatPicked) d.repeat != RepeatChoice.None else item.repeatRule.isNotEmpty()
                // A task with a time repeats from the time's date; Remove time gives it a due date unless one is typed.
                val hasDue = d.timed || when {
                    dueTyped -> dueDate != null
                    base.timed -> true
                    else -> item.dueDate != null || repeatPicked
                }
                if (repeatsAfter && !hasDue) throw Refused("a repeating task needs a due date")
            },
        )
    }

    /**
     * OK on a new task's draft: the task is made with every field at once,
     * then put under its parent, tagged and linked. Made but a later part
     * failed: that is reported as it is (the task stays).
     */
    private fun saveNewTask(at: ItemWindowAt, d: TaskDraft, openAfter: RecordId?, linkAfter: LinkRequest?) {
        var made = RecordId.ZERO
        val parent = at.newParent.takeIf { !d.leaveParent } ?: RecordId.ZERO
        val step = { st: PimStore ->
            if (!parent.isZero) {
                val p = st.item(parent)
                if (p == null || p.trashedAt != null || st.hiddenPrivate(p)) throw Refused("the parent task was deleted on another copy")
            }
            // In no notebook (tasks-without-notebooks D1); a time makes it also an event (D3).
            val t = Item(
                title = d.title.trim(), body = d.body, roles = Role.TASK, priority = d.priority,
                isPrivate = d.isPrivate, dueDate = if (d.due.isBlank()) null else parseDate(d.due),
            )
            applyTaskTime(t, d)
            if (d.timed && d.repeat != RepeatChoice.None) {
                // With a time it repeats as its event, from the start, with no due date added.
                if (d.repeat == RepeatChoice.Weekdays) setEventRepeatWeekdays(t, d.weekdays) else setEventRepeat(t, d.repeat)
                restartRepeat(t, today())
            } else if (d.repeat == RepeatChoice.Weekdays) setTaskRepeatWeekdays(t, d.weekdays, today())
            else if (d.repeat != RepeatChoice.None) setTaskRepeat(t, d.repeat, today())
            if (d.done && t.repeatRule.isEmpty()) setDone(t, true, nowMs())
            if (!st.createItem(t)) {
                false
            } else {
                made = t.id
                selectCreated(t.id)
                val name = displayTitle(t)
                if (!parent.isZero && !st.addSubtask(parent, t.id)) throw Made("Task \"$name\" made, but not as a subtask: ${storeWhy(st)}")
                val missed = d.tags.mapNotNull { typedName(it, TAG_NAME_MAX) }.filterNot { st.tagItem(t.id, it) }
                if (missed.isNotEmpty()) {
                    throw Made("${if (parent.isZero) "Task" else "Subtask"} \"$name\" made, but not tagged ${missed.joinToString(", ")}: ${storeWhy(st)}")
                }
                for (other in d.links) {
                    if (!notHidden(st, other) || !st.attach(t.id, other)) throw Made("Task \"$name\" made, but not linked: ${storeWhy(st)}")
                }
                for (step in projectSteps({ t.id }, emptyList(), d.projects, d.newProjects)) {
                    val why = try {
                        if (step(st)) null else storeWhy(st)
                    } catch (e: Refused) {
                        e.message
                    } catch (e: Made) {
                        e.message
                    }
                    if (why != null) throw Made("Task \"$name\" made, but not added to its projects: $why")
                }
                // Its new subtasks last: they need its id.
                for (title in d.newSubtasks) {
                    if (!newSubtaskIn(st, t.id, title)) throw Made("Task \"$name\" made, but not its subtask \"${title.trim()}\": ${storeWhy(st)}")
                }
                true
            }
        }
        saveWindow(at, null, listOf(step), openAfter, linkAfter = linkAfter, itemId = { made }, check = { st -> checkProjects(st, d.projects) })
    }

    /**
     * A tick from the task window on [sub], a subtask of [parent]: written as
     * the done box writes it (a refused write throws, stopping the save). A
     * subtask deleted, moved to another parent, hidden as private or made
     * repeating on another copy meanwhile is left alone: false, so the
     * window can say so.
     */
    private fun subtaskDoneIn(st: PimStore, parent: RecordId, sub: RecordId, done: Boolean): Boolean {
        val item = st.item(sub) ?: return false
        if (item.trashedAt != null || st.hiddenPrivate(item) || st.parentOf(sub) != parent || repeating(item)) return false
        if (!doneIn(st, sub, done, null)) throw Refused(storeWhy(st))
        return true
    }

    /**
     * A subtask added in the task window: a task titled [title], made last
     * under [parent] in its notebook, private if it is and with its tags, as
     * [newSubtask] makes one but without opening its window. False when it
     * can't be made; made but not put under the parent or not tagged: [Made].
     */
    private fun newSubtaskIn(st: PimStore, parent: RecordId, title: String): Boolean {
        val p = st.item(parent) ?: return false
        val child = Item(title = title.trim(), roles = Role.TASK, isPrivate = p.isPrivate)
        if (!st.createItem(child)) return false
        val name = displayTitle(child)
        if (!st.addSubtask(parent, child.id)) throw Made("Subtask \"$name\" made, but not under its task: ${storeWhy(st)}")
        val missed = st.tagsOf(parent).mapNotNull { st.tag(it)?.name }.filterNot { st.tagItem(child.id, it) }
        if (missed.isNotEmpty()) throw Made("Subtask \"$name\" made, but not tagged ${missed.joinToString(", ")}: ${storeWhy(st)}")
        return true
    }

    /** Ticks ([completed]) or skips a repeating task's [date], if it is still the one due (else nothing to do). */
    private fun handleIn(st: PimStore, id: RecordId, date: Int, completed: Boolean): Boolean {
        val due = st.taskDue(id, today())
        val now = if (due.missed != 0) due.missed else due.next
        if (date == 0 || now != date || (!completed && due.missed != date)) return true
        return st.handleTaskOccurrence(id, today(), completed)
    }

    /**
     * OK in the contact window (design D8, D10), as [saveEvent]: each field
     * changed against [base] is written, newest wins; the name fields
     * together, renaming the contact as the device does (it can't be left
     * without a name). Phones and emails are matched by the text the window
     * started from: one a sync changed or removed meanwhile is kept and the
     * typed one added beside it (the D7 idea); the row made primary goes to
     * the top. [newAfter]: once saved, a new contact opens (the window's New).
     */
    fun saveContact(
        at: ItemWindowAt, base: ContactDraft, d: ContactDraft, openAfter: RecordId? = null, newAfter: Boolean = false,
        linkAfter: LinkRequest? = null,
    ) {
        val next: ((PimStore) -> Unit)? = if (newAfter) { st -> createContactNow(st) } else null
        if (at.isNew) return saveNewContact(at, d, openAfter, next, linkAfter)
        val id = at.item.id
        val textChanged = d.body != base.body
        val fieldsChanged = d.copy(body = base.body) != base
        val text = TextEdit(id, null, d.body, listOf(base.body), contactTitleOf(d), d.body, at.isPrivate, at.notebook)
        val steps = ArrayList<(PimStore) -> Boolean>()
        val names = CONTACT_NAME_FIELDS.filter { it.get(d).trim() != it.get(base).trim() }
        if (names.isNotEmpty()) {
            steps += { st ->
                changeItem(st, id) { c ->
                    for (f in names) f.field.set(c, f.get(d).trim())
                    c.title = contactTitle(c)
                    true
                }
            }
        }
        for (f in CONTACT_TEXT_FIELDS) {
            if (f.get(d).trim() == f.get(base).trim()) continue
            steps += { st -> changeItem(st, id) { c -> (f.field.get(c) != f.get(d).trim()).also { if (it) f.field.set(c, f.get(d).trim()) } } }
        }
        // Both kept: said once the save is through, not before.
        var keptBoth: String? = null
        for (email in listOf(false, true)) {
            val was = if (email) base.emails else base.phones
            val now = if (email) d.emails else d.phones
            if (now == was) continue
            steps += { st ->
                changeItem(st, id) { c ->
                    val merged = mergeEntries(labelled(c, email), was, now)
                    if (merged.keptBoth) keptBoth = "A ${if (email) "email" else "phone"} was changed on another copy: the synced one and yours are both kept."
                    merged.changed
                }
            }
        }
        for (birthday in listOf(true, false)) {
            val typed = if (birthday) d.birthday else d.anniversary
            if (typed.trim() == (if (birthday) base.birthday else base.anniversary).trim()) continue
            val date = if (typed.isBlank()) null else parseContactDate(typed) ?: return
            steps += { st ->
                changeItem(st, id) { c ->
                    ((if (birthday) c.birthday else c.anniversary) != date).also { if (it) { if (birthday) c.birthday = date else c.anniversary = date } }
                }
            }
        }
        steps += itemWideSteps(at, base.isPrivate, d.isPrivate, base.tags, d.tags, base.links, d.links, base.notebook, d.notebook)
        steps += projectSteps({ id }, base.projects, d.projects, d.newProjects)
        saveWindow(
            at, text.takeIf { textChanged }, steps, openAfter, next = next, linkAfter = linkAfter,
            onSaved = { keptBoth?.let { n -> Snapshot.withMutableSnapshot { editNotice = n } } },
            check = { st ->
                checkProjects(st, d.projects - base.projects.toSet())
                val c = checkItemSave(st, at, deleted = fieldsChanged) ?: return@saveWindow
                // The name as it will be: the fields typed, the others as the store has them now.
                if (names.isNotEmpty()) {
                    val after = c.copy()
                    for (f in names) f.field.set(after, f.get(d).trim())
                    if (contactTitle(after).isEmpty()) throw Refused("a contact needs a name")
                }
            },
        )
    }

    /** OK on a new contact's draft: made with every field at once, then tagged and linked. */
    private fun saveNewContact(at: ItemWindowAt, d: ContactDraft, openAfter: RecordId?, next: ((PimStore) -> Unit)?, linkAfter: LinkRequest?) {
        var made = RecordId.ZERO
        val step = { st: PimStore ->
            if (!d.notebook.isZero && st.notebook(d.notebook) == null) throw Refused("that notebook was deleted on another copy")
            val c = Item(roles = Role.CONTACT, notebook = d.notebook, body = d.body, isPrivate = d.isPrivate)
            for (f in CONTACT_NAME_FIELDS + CONTACT_TEXT_FIELDS) f.field.set(c, f.get(d).trim())
            c.title = contactTitle(c)
            if (c.title.isEmpty()) throw Refused("a contact needs a name")
            for (row in d.phones) row.text.trim().takeIf { it.isNotEmpty() }?.let { c.phones += LabelledText(row.label, it) }
            for (row in d.emails) row.text.trim().takeIf { it.isNotEmpty() }?.let { c.emails += LabelledText(row.label, it) }
            c.birthday = d.birthday.takeIf { it.isNotBlank() }?.let { parseContactDate(it) }
            c.anniversary = d.anniversary.takeIf { it.isNotBlank() }?.let { parseContactDate(it) }
            for ((i, v) in d.custom.withIndex()) if (i < c.custom.size) c.custom[i] = v.trim()
            if (!st.createItem(c)) {
                false
            } else {
                made = c.id
                selectCreated(c.id)
                val name = displayTitle(c)
                val missed = d.tags.mapNotNull { typedName(it, TAG_NAME_MAX) }.filterNot { st.tagItem(c.id, it) }
                if (missed.isNotEmpty()) throw Made("Contact \"$name\" made, but not tagged ${missed.joinToString(", ")}: ${storeWhy(st)}")
                for (other in d.links) {
                    if (!notHidden(st, other) || !st.attach(c.id, other)) throw Made("Contact \"$name\" made, but not linked: ${storeWhy(st)}")
                }
                for (step in projectSteps({ c.id }, emptyList(), d.projects, d.newProjects)) {
                    val why = try {
                        if (step(st)) null else storeWhy(st)
                    } catch (e: Refused) {
                        e.message
                    } catch (e: Made) {
                        e.message
                    }
                    if (why != null) throw Made("Contact \"$name\" made, but not added to its projects: $why")
                }
                true
            }
        }
        saveWindow(at, null, listOf(step), openAfter, next = next, linkAfter = linkAfter, itemId = { made }, check = { st -> checkProjects(st, d.projects) })
    }

    /**
     * What refuses a task or contact window's save before anything is
     * written: the item hidden as private (always), or deleted on another
     * copy ([deleted]; a text-only save keeps the text as a new note
     * instead). Returns the item as the store has it, or null if gone.
     */
    private fun checkItemSave(st: PimStore, at: ItemWindowAt, deleted: Boolean = true): Item? {
        val item = st.item(at.item.id)
        if (item != null && st.hiddenPrivate(item)) throw Refused("the ${at.kind.noun} is private and hidden")
        if (item == null || item.trashedAt != null) {
            if (deleted) throw Refused("the ${at.kind.noun} was deleted on another copy")
            return null
        }
        return item
    }

    private fun dueChange(date: Int?) = { item: Item ->
        // A task with a time repeats from its start, so the due date neither restarts nor anchors it (D3, as built).
        val anchors = item.repeatRule.isNotEmpty() && !item.has(Role.EVENT)
        when {
            item.dueDate == date -> false
            // A repeating task counts from its due date, so it keeps one.
            date == null && anchors -> throw Refused("a repeating task needs a due date")
            else -> {
                item.dueDate = date
                // As the device's restartRepeat: no date before today shows as missed.
                if (date != null && anchors) item.lastHandled = addDays(today(), -1)
                true
            }
        }
    }

    private fun priorityChange(priority: Int) = { item: Item ->
        (item.priority != priority).also { if (it) item.priority = priority }
    }

    private fun taskRepeatChange(choice: RepeatChoice, weekdays: Int) = { t: Item ->
        // The same choice again counts again from today, as on the device (restartRepeat drops a missed date).
        val was = Triple(t.repeatRule, t.dueDate, t.lastHandled)
        val set = if (choice == RepeatChoice.Weekdays) setTaskRepeatWeekdays(t, weekdays, today()) else setTaskRepeat(t, choice, today())
        set && was != Triple(t.repeatRule, t.dueDate, t.lastHandled)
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
            var made: String? = null
            val ok = try {
                change(st)
            } catch (e: Refused) {
                why = ": ${e.message}"
                false
            } catch (e: Made) {
                // Something was written; the message says what wasn't.
                made = e.message
                true
            } catch (e: Exception) {
                logError("$what not saved", e)
                why = ": ${e.message ?: e}"
                false
            }
            if (!ok && why.isEmpty()) why = st.lastError.takeIf { it != ItemError.None }?.let { " ($it)" }.orEmpty()
            if (!ok && closing) System.err.println("CrossPDA Hub: $what not saved while closing$why")
            // A later step that failed in an edit that saved is shown from here, so it also arrives
            // when a running session queued the edit.
            Snapshot.withMutableSnapshot { editError = if (ok) made ?: warning?.text else "$what not saved$why" }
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
        val taskView: TaskView, val taskLines: List<TaskLine>?, val contactCategory: CategoryFilter, val contactQuery: String,
        val contactLines: List<ContactLine>?, val noteQuery: String, val noteLines: List<NoteLine>?,
        val projectQuery: String, val projectLines: List<ProjectLine>?, val projectPage: ProjectPage?,
        val allProjects: List<ProjectLine>, val selectedProjects: List<RecordId>, val noteFiles: List<AttachmentLine>,
    )

    /** The messages publish() doesn't write, written again for [windowShown]. */
    private fun rewriteMessages() = Snapshot.withMutableSnapshot {
        editError = editError
        editNotice = editNotice
        parentOffer = parentOffer
        lastBackup = lastBackup
        lastSync = lastSync
    }

    private fun publish() {
        // In the lock with the read: an edit a session queued (which runs in the lock) and that
        // selects something comes before the read, which sees it, or after, and isn't undone here.
        // The window asked for is taken with the read, so it opens on exactly what the read saw.
        var opening: ItemWindowAt? = null
        var windowHidden = false
        var offerHidden = false
        var notesNow = emptyList<NoteRef>()
        val v = synchronized(lock) {
            read().also { v ->
                notesNow = wantLogNotes.orEmpty().distinct().mapNotNull { id ->
                    store.item(id)?.takeIf { it.trashedAt == null && !store.hiddenPrivate(it) }?.let { NoteRef(it.id, displayTitle(it)) }
                }
                wantSelected = v.selected?.id
                wantOccurrence = v.occurrence
                val window = pendingWindow
                pendingWindow = null
                opening = pendingNew ?: window?.let { readWindow(it) }
                pendingNew = null
                opening?.let { windowItem = it.item.id }
                // A window over an item a sync (or hiding) made hidden-private closes; so does an offer of such a parent.
                // A save on its way decides itself (its check refuses a hidden item).
                windowHidden = itemWindow?.takeIf { !it.isNew && !windowSaving }?.let { w ->
                    store.item(w.item.id)?.let { store.hiddenPrivate(it) && it.id != keptOpen }
                } == true
                offerHidden = parentOffer?.let { o -> store.item(o.id)?.let { it.trashedAt != null || store.hiddenPrivate(it) } ?: true } == true
            }
        }
        Snapshot.withMutableSnapshot {
            if (opening != null) {
                itemWindow = opening
                windowSaving = false
                windowSaveProblem = null
            } else if (windowHidden) {
                itemWindow?.let { editNotice = "The ${it.kind.noun} was made private and is hidden: its window closed without saving." }
                itemWindow = null
                windowItem = null
                windowSaving = false
                windowSaveProblem = null
            }
            if (offerHidden) parentOffer = null
            logNotes = notesNow
            // The offer goes when another item is picked; not when the ticked subtask merely left the list (Show: Open).
            if (parentOffer != null && v.selected != null && v.selected.id != offerShownWith) parentOffer = null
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
            taskView = v.taskView
            v.taskLines?.let { taskLines = it }
            contactCategory = v.contactCategory
            contactQuery = v.contactQuery
            v.contactLines?.let { contactLines = it }
            noteQuery = v.noteQuery
            v.noteLines?.let { noteLines = it }
            projectQuery = v.projectQuery
            v.projectLines?.let { projectLines = it }
            projectPage = v.projectPage
            allProjects = v.allProjects
            selectedProjects = v.selectedProjects
            noteFiles = v.noteFiles
        }
        publishedSection = v.section
    }

    /**
     * The window [p] asks for, read under the lock with the publish: the item
     * as the store has it now (not trashed, not hidden as private unless just
     * made private here), if it has the window's role; a repeating event's
     * date only if the series still gives it.
     */
    private fun readWindow(p: PendingWindow): ItemWindowAt? {
        val item = store.item(p.id)?.takeIf { it.trashedAt == null && (!store.hiddenPrivate(it) || it.id == keptOpen) } ?: return null
        val kind = p.kind ?: windowKindOf(item.roles) ?: return null
        val role = when (kind) {
            WindowKind.Event -> Role.EVENT
            WindowKind.Task -> Role.TASK
            WindowKind.Contact -> Role.CONTACT
            WindowKind.Project -> Role.PROJECT
        }
        if (!item.has(role)) return null
        val occurrence = p.occurrence.takeIf { kind == WindowKind.Event && item.repeatRule.isNotEmpty() && store.producesDate(item.id, it) } ?: 0
        val tags = store.tagsOf(item.id).mapNotNull { t -> store.tag(t)?.let { TagRow(t, it.name) } }
            .sortedWith(compareBy({ it.name.lowercase() }, { it.id }))
        val task = kind == WindowKind.Task
        return ItemWindowAt(
            kind, item, occurrence, tags, linkedItems(store, item.id), store.notebookOf(item), store.privateItem(item), ++windowSeq,
            subtasks = if (!task) emptyList() else store.subtasks(item.id).mapNotNull { store.item(it) }.map { SubtaskRow(it.id, displayTitle(it), it.done, repeating(it)) },
            parent = if (!task) null else store.item(store.parentOf(item.id))?.takeIf { !store.hiddenPrivate(it) }?.let { Row(it.id, displayTitle(it), "") },
            due = if (task) store.taskDue(item.id, today()) else PimStore.TaskDue(),
            repeats = task && repeating(item),
            projects = projectsInOrder(store, item.id),
        )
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
        // Notes are filtered by notebook; tasks are in none (tasks-without-notebooks D1).
        val nb = wantNotebook?.takeIf { store.notebook(it) != null && s == Section.Notes }
        // The chosen project went (deleted, trashed, hidden): All projects, as the device's chosenProjectOrReset.
        if (!projectFilterLive(store, wantTaskView.project)) wantTaskView = wantTaskView.copy(project = ProjectFilter.All)
        val taskView = wantTaskView
        val contactCategory = wantContactCategory
        val contactQuery = wantContactQuery
        val tasks = if (s == Section.Tasks) filteredTaskLines(store, taskView, today()) else null
        val contacts = if (s == Section.Contacts) contactLines(store, contactCategory, contactQuery) else null
        val noteQuery = wantNoteQuery
        val notes = if (s == Section.Notes) noteLines(store, nb, noteQuery, zone()) else null
        val projectQuery = wantProjectQuery
        val projects = if (s == Section.Projects) projectLines(store, projectQuery) else null
        val list = when {
            tasks != null -> tasks.distinctBy { it.id }.map { Row(it.id, it.title, "") }
            contacts != null -> contacts.map { Row(it.id, it.name, it.primary) }
            notes != null -> notes.map { Row(it.id, it.title, it.detail) }
            projects != null -> projects.map { Row(it.id, it.title, it.targetText) }
            else -> emptyList()
        }
        // The calendar opens events, tasks and contacts (birthdays) alike: any listed item.
        val item = if (s == Section.Calendar) {
            wantSelected?.let { store.item(it) }?.takeIf { it.trashedAt == null && (!store.hiddenPrivate(it) || it.id == keptOpen) }
        } else {
            wantSelected?.takeIf { id -> list.any { it.id == id } }?.let { store.item(it) }
                ?: wantSelected?.takeIf { it == keptOpen }?.let { store.item(it) }?.takeIf { it.trashedAt == null }
                // The Projects screen always shows a project when there is one (its page fills the screen).
                ?: list.firstOrNull()?.takeIf { s == Section.Projects }?.let { store.item(it.id) }
        }
        if (keptOpen != null && keptOpen != wantSelected) keptOpen = null
        val occurrence = wantOccurrence.takeIf { item != null && item.has(Role.EVENT) && item.repeatRule.isNotEmpty() && store.producesDate(item.id, it) } ?: 0
        val seriesOf = item?.let { i -> store.linksOf(i.id).firstOrNull { it.type == LinkType.OccurrenceOf && it.outgoing }?.other } ?: RecordId.ZERO
        // The selection's search, or the open window's (a project member's window over the project).
        val search = wantSearch?.takeIf { (item != null && it.forId == item.id) || it.forId == windowItem }.also { if (it == null) wantSearch = null }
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
                store.subtasks(i.id).mapNotNull { store.item(it) }.map { SubtaskRow(it.id, displayTitle(it), it.done, repeating(it)) }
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
            taskView, tasks, contactCategory, contactQuery, contacts, noteQuery, notes,
            projectQuery, projects, item?.takeIf { s == Section.Projects && it.has(Role.PROJECT) }?.let { projectPage(store, it.id, today(), zone()) },
            projectLines(store, ""), item?.let { projectsInOrder(store, it.id) }.orEmpty(),
            item?.takeIf { it.has(Role.NOTE) }?.let { attachmentLines(store, attachments, it) }.orEmpty()
                .also { lines -> bringBackFiles(lines.filter { !it.here }.mapNotNull { l -> store.item(l.id)?.let(::fileInfo)?.let { l.id to it } }) },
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
                val leaf = store.childNotebooks(id).isEmpty()
                val empty = leaf && store.itemsInNotebook(id, 0xFF, true, PimStore.Hidden.Include).isEmpty()
                out += NotebookRow(id, store.notebook(id)?.name.orEmpty().ifEmpty { "(no name)" }, depth, parent, leaf, empty)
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


/** The window an item opens in, by its main role; null for a note. */
fun windowKindOf(roles: Int): WindowKind? = when (mainRole(roles)) {
    Role.TASK -> WindowKind.Task
    Role.EVENT -> WindowKind.Event
    Role.CONTACT -> WindowKind.Contact
    else -> null
}

/** YYYYMMDD as YYYY-MM-DD. */
fun formatDate(d: Int): String = if (d <= 0) "" else String.format(java.util.Locale.ROOT, "%04d-%02d-%02d", d / 10000, d / 100 % 100, d % 100)

/** YYYY-MM-DD (or YYYY-M-D) as YYYYMMDD, or null if it isn't a real date. */
fun parseDate(text: String): Int? = org.crosspda.hub.desktop.ui.components.parseDateText(text)

/** Minutes after midnight as HH:MM. */
fun formatTime(m: Int): String = String.format(java.util.Locale.ROOT, "%02d:%02d", m / 60, m % 60)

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
internal fun repeating(item: Item): Boolean =
    item.has(Role.TASK) && RepeatRule.parse(item.repeatRule) != null && (item.dueDate != null || (item.has(Role.EVENT) && item.startDate != 0))

private fun logError(what: String, e: Throwable) {
    System.err.println("CrossPDA Hub: $what")
    e.printStackTrace()
}

/** An edit the rules refuse; its message is shown as the reason, without a stack trace. */
class Refused(message: String) : Exception(message)

/** Delete on a target marker: it is the project's date, not an item of its own (pim-projects D10). */
const val TARGET_DELETE = "Open the project to change its target date"

/** A save that made the item but not every later part of it: reported as it is, not as "not saved". */
class Made(message: String) : Exception(message)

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
