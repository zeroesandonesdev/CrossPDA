package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.FindRequest
import org.crosspda.hub.desktop.ui.components.LocalFind
import org.crosspda.hub.desktop.ui.components.DialogWindow
import org.crosspda.hub.desktop.ui.components.SMALL_DIALOG_WIDTH
import org.crosspda.hub.desktop.ui.components.DIALOG_BUTTON_MIN_WIDTH
import kotlin.math.roundToInt
import org.crosspda.hub.desktop.ui.components.trackInputMode
import org.crosspda.hub.desktop.ui.components.LocalInputMode
import org.crosspda.hub.desktop.ui.components.InputMode
import org.crosspda.hub.desktop.ui.components.ScrollPane
import org.crosspda.hub.desktop.ui.components.MenuBarState
import org.crosspda.hub.desktop.ui.components.CustomFrame
import org.crosspda.hub.desktop.ui.components.TitleBar
import org.crosspda.hub.desktop.ui.components.menuBarWatch
import org.crosspda.hub.desktop.ui.components.SkinMenus
import org.crosspda.hub.desktop.ui.components.rowSurface
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.text.BasicText
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalClipboardManager
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.AnnotatedString
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Role
import androidx.compose.foundation.focusGroup
import androidx.compose.runtime.mutableStateMapOf
import androidx.compose.runtime.snapshots.Snapshot
import androidx.compose.ui.focus.onFocusChanged
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import androidx.compose.foundation.focusable
import androidx.compose.ui.focus.FocusRequester
import org.crosspda.hub.desktop.ui.components.LocalListFocus
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEvent
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.isMetaPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.ClipboardManager
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.DropTargets
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.desktop.ui.components.Menu
import org.crosspda.hub.desktop.ui.components.MenuBar
import org.crosspda.hub.desktop.ui.components.MenuEntry
import org.crosspda.hub.desktop.ui.components.Rail
import org.crosspda.hub.desktop.ui.components.RailEntry
import org.crosspda.hub.desktop.ui.components.StatusSeparator
import org.crosspda.hub.desktop.ui.components.StatusStrip
import org.crosspda.hub.desktop.ui.components.StatusText
import org.crosspda.hub.desktop.ui.components.ToolButton
import org.crosspda.hub.desktop.ui.components.ToolSeparator
import org.crosspda.hub.desktop.ui.layouts.FrameLayout
import org.crosspda.hub.desktop.ui.layouts.Panels
import org.crosspda.hub.desktop.ui.layouts.Screen
import org.crosspda.hub.desktop.ui.layouts.ScreenLayouts
import org.crosspda.hub.desktop.ui.panels.AgendaPanel
import org.crosspda.hub.desktop.ui.panels.ProjectWindow
import org.crosspda.hub.desktop.ui.panels.AgendaScroll
import org.crosspda.hub.desktop.ui.panels.CalendarActions
import org.crosspda.hub.desktop.ui.panels.CalendarData
import org.crosspda.hub.desktop.ui.panels.CalendarPanel
import org.crosspda.hub.desktop.ui.panels.CalendarSideActions
import org.crosspda.hub.desktop.ui.panels.CalendarSideData
import org.crosspda.hub.desktop.ui.panels.CalendarSidePanel
import org.crosspda.hub.desktop.ui.panels.ChangeCategoryWindow
import org.crosspda.hub.desktop.ui.panels.ContactDetailsPane
import org.crosspda.hub.desktop.ui.panels.ContactWindow
import org.crosspda.hub.desktop.ui.panels.ContactsActions
import org.crosspda.hub.desktop.ui.panels.ContactsData
import org.crosspda.hub.desktop.ui.panels.ContactsPanel
import org.crosspda.hub.desktop.ui.panels.EventWindow
import org.crosspda.hub.desktop.ui.panels.PaneData
import org.crosspda.hub.desktop.ui.panels.TaskDetailsPane
import org.crosspda.hub.desktop.ui.panels.TaskWindow
import org.crosspda.hub.desktop.ui.panels.TaskWindowFacts
import org.crosspda.hub.desktop.ui.panels.TasksActions
import org.crosspda.hub.desktop.ui.panels.TasksData
import org.crosspda.hub.desktop.ui.panels.TasksPanel
import org.crosspda.hub.desktop.ui.panels.OptionsWindow
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.SkinChoice
import org.crosspda.hub.desktop.ui.skin.SkinController

/** Overlays over the frame; while one is open the frame's shortcuts are off. */
private sealed class Overlay {
    data class Pin(val dialog: PinDialog) : Overlay()
    data class Restore(val step: RestoreStep) : Overlay()
    data object Options : Overlay()
    data object About : Overlay()
    /** Change category for these tasks (the Tasks table's menu). */
    data class Category(val ids: List<org.crosspda.hub.store.RecordId>) : Overlay()
    /** Delete on the Projects screen: the question naming the members kept (pim-projects D14). */
    data class DeleteProject(val id: org.crosspda.hub.store.RecordId, val title: String, val kept: String) : Overlay()
}

/** The version jpackage stamps on the installed app; none when run from Gradle. */
private fun appVersion(): String = System.getProperty("jpackage.app-version")?.let { "version $it" } ?: "development build"

/** The window's title, in Windows' title bar or ours. */
const val APP_TITLE = "CrossPDA Hub"

/** Hint shown while Sync now can't run: no device is waiting. */
const val SYNC_NOW_HINT = "No device waiting \u2014 on the device open Sync > Wait for computer"

/**
 * The main window (design D1): menu bar, toolbar, icon bar, the screen,
 * status bar. The Agenda is the new screen; Calendar, Contacts, Tasks and
 * Notes are today's screens, hosted until redesign groups 4-8 replace them.
 * [options] null (tests) keeps options in memory; [skins] null leaves the
 * skin list empty; [onFirewallNote] and [onExit] null grey those menu items.
 * [frame] non-null draws our own title bar with the menus in it (the custom
 * window frame, design "Window frame"); null keeps the menu bar row.
 */
@Composable
fun HubApp(
    model: AppModel,
    files: FileChooser = AwtFileChooser(null),
    options: AppOptions? = null,
    skins: SkinController? = null,
    onFirewallNote: (() -> Unit)? = null,
    onExit: (() -> Unit)? = null,
    /** Help > Update firmware... (hub-firmware-update 4.1); null greys it. */
    onUpdateFirmware: (() -> Unit)? = null,
    /** Opens a note's web link (tests put their own in). */
    browse: (java.net.URI) -> Unit = ::desktopBrowse,
    frame: CustomFrame? = null,
    /** The Sync page's last section, under Backup (This computer, redesign 16.9). */
    syncFoot: @Composable () -> Unit = {},
    /** Dialogs from outside the frame (the Sync page's Remove question, the start-up notice), drawn on the window's dialog layer. */
    pageDialogs: List<PageDialog> = emptyList(),
    syncPage: @Composable () -> Unit,
) {
    val opts = options ?: remember { AppOptions(null) }
    // One made here (no options file) is this window's to close.
    if (options == null) DisposableEffect(opts) { onDispose { opts.close() } }
    // The model's first read, once the window is composed and Compose listens for changes. It
    // rewrites every value, so a publish that landed during the first composition (which
    // Compose drops) is drawn anyway.
    LaunchedEffect(model) { model.windowShown() }
    LaunchedEffect(opts) { opts.windowShown() }
    LaunchedEffect(model, opts.settings.agenda) { model.setAgendaFilter(opts.settings.agenda) }
    var overlay by remember { mutableStateOf<Overlay?>(null) }
    // Puts the focus back on the page button that opened [overlay] (Restore...); null: the screen's list.
    var returnFocus by remember { mutableStateOf<(() -> Boolean)?>(null) }
    val agendaScroll = remember { AgendaScroll() }
    // Find's asks, which the shown screen's search box answers (redesign 16.12).
    val findRequest = remember { FindRequest() }
    val rootFocus = remember { FocusRequester() }
    val agendaFocus = remember { FocusRequester() }
    // Panels holding text boxes that have the focus now: the frame leaves them their keys.
    val typingIn = remember { mutableStateMapOf<String, Boolean>() }
    val section = model.section
    // The keys go to the Agenda's timeline (arrows work at once) or the frame, when a screen
    // opens and when an overlay closes; never while an overlay is open.
    val modal = overlay != null || model.itemWindow != null || pageDialogs.any { it.open }
    // The screen's list (the Tasks, Contacts or Notes table), which gets the focus back when
    // a dialog closes, so its keys work at once.
    val listFocus = remember { FocusRequester() }
    val wasModal = remember { booleanArrayOf(false) }
    LaunchedEffect(modal, section) {
        val closed = wasModal[0] && !modal
        wasModal[0] = modal
        if (modal) return@LaunchedEffect
        if (section == Section.Agenda) {
            runCatching { agendaFocus.requestFocus() }
            return@LaunchedEffect
        }
        if (closed) {
            // A frame first: a screen just switched to (a task opened from the Agenda) is laid out by then.
            withFrameNanos { }
            // The Sync page's dialog puts the focus where its answer says (before the Sync log's table).
            returnFocus?.let { back ->
                returnFocus = null
                if (back()) return@LaunchedEffect
            }
            if (pageDialogs.any { it.refocus() }) return@LaunchedEffect
            if (runCatching { listFocus.requestFocus(FocusDirection.Enter) }.getOrDefault(false)) return@LaunchedEffect
        }
        runCatching { rootFocus.requestFocus() }
    }
    // The status bar's date, moved on at midnight on every screen; stops with the window.
    var dateNow by remember { mutableStateOf(model.today()) }
    LaunchedEffect(model) {
        withContext(Dispatchers.Default) {
            while (true) {
                delay(msToNextDay())
                Snapshot.withMutableSnapshot { dateNow = model.today() }
                model.reload()
            }
        }
    }
    // Hiding private items clears the clipboard if it still holds a private item's text Copy put
    // there (the device clears its clipboard on hide, PimService::setPrivateShown).
    val clipboard = LocalClipboardManager.current
    LaunchedEffect(model.privateShown) {
        if (!model.privateShown) {
            val text = model.takePrivateCopy()
            if (text != null && clipboard.getText()?.text == text) clipboard.setText(AnnotatedString(""))
        }
    }
    // Notes: View or Edit (Edit whenever another note is picked, owner 2026-12-26), and the tree's drop targets.
    var noteView by remember { mutableStateOf(false) }
    LaunchedEffect(model.selected?.id) { noteView = false }
    val notebookDrop = remember { DropTargets<RecordId>() }
    val links = remember(model) { LinkOpener(model::notice, browse) }
    DisposableEffect(links) { onDispose { links.close() } }
    val pickedRow = model.agendaPick?.let { p -> model.agendaDays.firstOrNull { it.date == p.date }?.rows?.firstOrNull { it.key == p.key } }
    // New on the Projects screen asks for the new project's name in the list (counted, so each ask opens it).
    var newProjectAsked by remember { mutableStateOf(0) }
    var newProjectHandled by remember { mutableStateOf(0) }
    val actions = FrameActions(
        model, opts, files, clipboard, agendaScroll, findRequest, pickedRow, { overlay = it; returnFocus = null }, typing = typingIn.values.any { it },
        askNewProject = { newProjectAsked++ },
    ) { noteView = !noteView }

    val menuList = menus(model, opts, actions, onFirewallNote, onExit, onUpdateFirmware)
    val menuState = remember { MenuBarState() }

    val inputMode = remember { InputMode() }
    CompositionLocalProvider(LocalInputMode provides inputMode, LocalFind provides findRequest, LocalFileChooser provides files) {
    SkinMenus {
    Box(
        // Keys and presses anywhere in the window tell the focus outlines whether the keyboard is in use.
        Modifier.fillMaxSize().trackInputMode(inputMode).menuBarWatch(menuState).focusRequester(rootFocus).focusable()
            // The menu bar sees keys first (Alt, F10, Alt+letter; everything while it has the keyboard).
            .onPreviewKeyEvent { e -> menuState.onKey(e, menuList, enabled = !modal) }
            .onKeyEvent { e -> !modal && e.type == KeyEventType.KeyDown && actions.shortcut(e) },
    ) {
        FrameLayout(
            menuBar = {
                if (frame == null) MenuBar(menuList, state = menuState)
                else TitleBar(APP_TITLE, frame) { MenuBar(menuList, state = menuState, inTitleBar = true) }
            },
            toolbar = { Toolbar(model, actions) },
            rail = {
                // Sync at the foot, below a gap (design D1).
                val entry = @Composable { s: Section ->
                    RailEntry(iconFor(s), s.label, "section-${s.name}", section == s, badge = s == Section.Sync && model.deviceWaiting) { model.show(s) }
                }
                Rail(foot = { entry(Section.Sync) }) {
                    for (s in Section.entries) if (s != Section.Sync) entry(s)
                }
            },
            statusBar = { StatusBar(model, opts, skins, pickedRow, dateNow) },
        ) {
            CompositionLocalProvider(LocalListFocus provides listFocus) {
            Screen(
                ScreenLayouts.of(section.key), visible = { it !in Panels.DETAILS || opts.settings.detailsPanes },
                widths = opts.settings.paneWidths.mapValues { it.value.toFloat() },
                // Saved through the options' one writer (design D19).
                onWidth = { id, w ->
                    val now = opts.settings.paneWidths
                    opts.save(opts.settings.copy(paneWidths = if (w == null) now - id else now + (id to w.roundToInt())))
                },
            ) { panel ->
                // Panels with text boxes report whether one has the focus (forgotten when the panel goes).
                val watch = if (panel in TYPING_PANELS) Modifier.onFocusChanged { typingIn[panel] = it.hasFocus }.focusGroup() else Modifier
                if (panel in TYPING_PANELS || panel in TABLE_PANELS) DisposableEffect(panel) { onDispose { typingIn.remove(panel) } }
                val filters = Modifier.onFocusChanged { typingIn[panel] = it.hasFocus }.focusGroup()
                Box(watch.fillMaxSize()) {
                when (panel) {
                    Panels.AGENDA -> AgendaPanel(
                        days = model.agendaDays, today = model.agendaToday, now = model.agendaNow,
                        pick = model.agendaPick, scroll = agendaScroll,
                        onPick = { model.agendaPick = it },
                        onOpen = { row, date -> model.openFromAgenda(row, date) },
                        onTick = { if (model.editable) model.tickFromAgenda(it) },
                        onDelete = { if (model.editable) model.deleteFromAgenda(it) },
                        onCopy = { actions.copyRow(it) },
                        onInView = { a, b -> model.agendaInView(a, b) },
                        onMinute = { model.reload() },
                        entered = model.agendaEntered,
                        focus = agendaFocus,
                    )
                    Panels.TASK_NOTEBOOKS -> TaskNotebooks(model)
                    Panels.NOTEBOOKS -> NotebookColumn(model, opts, notebookDrop)
                    Panels.NOTE_LIST -> NoteList(model, notebookDrop, filters) { noteView = false }
                    Panels.NOTE -> NotePane(model, noteView, { noteView = it }, links::open)
                    Panels.CALENDAR -> CalendarScreen(model)
                    Panels.CALENDAR_SIDE -> CalendarSide(model)
                    // The Sync page, with Backup and Restore, then This computer, below it (design D12, D19).
                    Panels.SYNC -> ScrollPane(
                        Modifier.fillMaxSize(), contentModifier = Modifier.padding(LocalSkin.current.metrics.xlDp),
                        verticalArrangement = Arrangement.spacedBy(LocalSkin.current.metrics.xlDp),
                    ) {
                        syncPage()
                        BackupSection(model, files, enabled = overlay !is Overlay.Restore) { step, back ->
                            overlay = Overlay.Restore(step)
                            returnFocus = back
                        }
                        syncFoot()
                    }
                    Panels.TASKS -> TasksScreen(model, actions, filters) { overlay = Overlay.Category(it) }
                    Panels.CONTACTS -> ContactsScreen(model, filters)
                    Panels.PROJECT_LIST -> ProjectList(model, filters, newProjectAsked, newProjectHandled) { newProjectHandled = it }
                    Panels.PROJECT_PAGE -> ProjectPagePane(model)
                    Panels.TASK_DETAILS -> TaskDetailsPane(paneData(model, Role.TASK), { model.openItem(it) }, actions::toggleDetails, actions::openSelected)
                    Panels.CONTACT_DETAILS -> ContactDetailsPane(paneData(model, Role.CONTACT), { model.openItem(it) }, actions::toggleDetails, actions::openSelected)
                }
                }
            }
            }
        }
        when (val o = overlay) {
            is Overlay.Pin -> PinDialogBox(model, o.dialog, switchTo = { overlay = Overlay.Pin(it) }, close = { overlay = null })
            is Overlay.Restore -> RestoreDialogBox(model, files, o.step, switchTo = { overlay = Overlay.Restore(it) }, close = { overlay = null })
            Overlay.Options -> OptionsWindow(
                settings = opts.settings,
                skin = skins?.choice ?: SkinChoice.System,
                skinFolders = skins?.available.orEmpty(),
                nativeSkin = skins?.windows == true,
                tagNames = model.tagNames,
                onRefreshSkins = { skins?.refresh() },
                onOk = { s, skin ->
                    opts.save(s)
                    if (skins != null && skin != skins.choice) skins.select(skin)
                    overlay = null
                },
                onCancel = { overlay = null },
            )
            Overlay.About -> AboutBox(appVersion()) { overlay = null }
            is Overlay.Category -> ChangeCategoryWindow(
                model.tagNames,
                onPick = { model.changeCategory(o.ids, it); overlay = null },
                onCancel = { overlay = null },
            )
            // Drawn after the item windows, below.
            is Overlay.DeleteProject -> {}
            null -> {}
        }
        for (d in pageDialogs) d.content()
        model.itemWindow?.let { at ->
            key(at.seq) {
                when (at.kind) {
                    WindowKind.Event -> EventEditWindow(model, at)
                    WindowKind.Task -> TaskEditWindow(model, at)
                    WindowKind.Contact -> ContactEditWindow(model, at)
                    WindowKind.Project -> ProjectEditWindow(model, at) { page -> overlay = Overlay.DeleteProject(page.id, page.title, projectDeleteText(page)) }
                }
            }
        }
        // From the Project dialog's Move to Trash too: over the dialog, which stays open under it and closes only once trashed.
        (overlay as? Overlay.DeleteProject)?.let { o ->
            DeleteProjectQuestion(o.title, o.kept, onDelete = {
                model.trashItem(o.id)
                if (model.itemWindow?.item?.id == o.id) model.closeWindow()
                overlay = null
            }, onCancel = { overlay = null })
        }
    }
    }
    }
}

/**
 * A dialog from outside the frame on the window's dialog layer (the Sync
 * page's Remove question, the start-up notice): [open] while shown, so the frame's keys wait as for the other
 * dialogs; [refocus] puts the focus back once it closes (true if it did).
 */
class PageDialog(val open: Boolean, val refocus: () -> Boolean, val content: @Composable () -> Unit)

/** Why Find is greyed on the Sync page. */
private const val NOTHING_TO_FIND = "Nothing to find here"

/** The panels with text boxes. */
private val TYPING_PANELS = setOf(Panels.NOTE, Panels.NOTEBOOKS, Panels.SYNC, Panels.CALENDAR, Panels.CALENDAR_SIDE, Panels.PROJECT_PAGE)

/** The table screens: only their filter boxes count as typing, so the frame's keys reach the table. */
private val TABLE_PANELS = setOf(Panels.TASKS, Panels.CONTACTS, Panels.NOTE_LIST, Panels.PROJECT_LIST)

/** The Calendar's main panel, fed from the model. */
@Composable
private fun CalendarScreen(model: AppModel) {
    val selected = model.selected
    val data = CalendarData(
        view = model.calendarView, mode = model.calendarMode, date = model.calendarDate, today = model.today(),
        days = model.calendarDays, marks = model.calendarMarks, selected = selected?.id, occurrence = model.selectedOccurrence,
        notice = model.editNotice, canNew = model.editable && model.calendarDate != 0,
    )
    val actions = CalendarActions(
        step = { model.stepCalendar(it) },
        today = { model.showCalendar(date = model.today()) },
        goTo = { model.showCalendar(date = it) },
        view = { model.showCalendar(view = it) },
        mode = { model.showCalendar(mode = it) },
        select = { model.selectEntry(it.item, it.occurrence) },
        // Tasks and birthdays open their task or contact window over the Calendar.
        // A target marker opens its project's page (pim-projects D10).
        open = { e ->
            when (e.kind) {
                CalEntry.Kind.Event -> model.openEventWindow(e.item, e.occurrence)
                CalEntry.Kind.Target -> model.openItem(e.item)
                else -> model.openWindow(e.item)
            }
        },
        // A repeating task is ticked as the device ticks it: whichever date is due (it is never done itself).
        tick = { e -> if (model.editable) model.toggleDone(e.item, !e.done) },
        pickDay = { model.showCalendar(date = it) },
        openDay = { model.showCalendar(view = CalendarView.Day, date = it) },
        // The day and mode as the worker has them: a click right after Today or the arrows uses the new day.
        new = { model.createOnCalendarDay() },
        edit = { selected?.let { if (it.has(Role.PROJECT)) model.openItem(it.id) else model.openEventWindow(it.id, model.selectedOccurrence) } },
        dismissNotice = { model.dismissNotice() },
    )
    CalendarPanel(data, actions, editEnabled = selected?.has(Role.EVENT) == true, modifier = Modifier.fillMaxSize())
}

/** The Calendar's side panel, fed from the model. */
@Composable
private fun CalendarSide(model: AppModel) {
    val data = CalendarSideData(
        date = model.calendarDate, today = model.today(), marks = model.calendarMarks, tab = model.sideTab,
        category = model.sideCategory, categories = model.tagNames, query = model.sideQuery, rows = model.sideRows, selected = model.selected?.id,
        canTick = model.editable,
    )
    val actions = CalendarSideActions(
        pickDay = { model.showCalendar(date = it) },
        month = { model.showCalendar(date = addMonths(model.calendarDate, it)) },
        tab = { model.setSide(tab = it) },
        category = { model.setSide(category = it) },
        lookUp = { model.setSide(query = it) },
        select = { model.select(it.id) },
        // Tasks and contacts open in their edit window over the Calendar.
        open = { model.openWindow(it.id) },
        // As the Agenda's box: a repeating task's due date is handled, else done flips.
        tick = { row -> model.toggleDone(row.id, if (row.repeating) true else !row.done) },
    )
    CalendarSidePanel(data, actions, Modifier.fillMaxSize())
}

/**
 * The event edit window open on [at]. The draft starts from the event as the
 * window opened (the baselines); OK saves the fields changed against them
 * ([AppModel.saveEvent]), and the model closes the window once saved.
 */
@Composable
private fun EventEditWindow(model: AppModel, at: EventWindowAt) {
    val item = at.item
    val shown = if (at.occurrence != 0) at.occurrence else item.startDate
    val base = remember { eventDraftOf(item, shown, at.tags.map { it.name }, at.links.map { it.id }, at.notebook).copy(projects = at.projects) }
    EventWindow(
        base = base,
        occurrence = at.occurrence,
        repeatRule = item.repeatRule,
        timeZone = item.timeZone,
        today = model.today(),
        tagNames = model.tagNames,
        notebooks = model.notebooks,
        linked = at.links,
        hits = if (model.linkSearch?.forId == item.id) model.linkHits else emptyList(),
        editable = model.editable,
        saving = model.eventSaving,
        saveProblem = model.eventSaveProblem,
        onSearch = { q, role -> model.searchLinks(item.id, q, role) },
        onSave = { d, only, then, link -> model.saveEvent(at, base, d, only, then, link) },
        onCancel = { model.closeEventWindow() },
        onOpen = { model.openItem(it) },
        onNew = { model.linkNew(item.id, it.role, it.title, it.start) },
        onDeleteDate = {
            model.deleteOccurrence(item.id, at.occurrence)
            model.closeEventWindow()
        },
        onDeleteAll = {
            model.trashItem(item.id)
            model.closeEventWindow()
        },
        projects = model.allProjects,
    )
}

/** The task edit window open on [at], as [EventEditWindow]. */
@Composable
private fun TaskEditWindow(model: AppModel, at: ItemWindowAt) {
    val item = at.item
    val base = remember { taskDraftOf(item, at.tags.map { it.name }, at.links.map { it.id }, at.notebook).copy(projects = at.projects) }
    val facts = remember { TaskWindowFacts(item.repeatRule, at.due.missed, at.due.next, at.repeats, at.parent, at.subtasks, model.today(), at.isNew) }
    TaskWindow(
        base = base,
        facts = facts,
        tagNames = model.tagNames,
        notebooks = model.notebooks,
        linked = at.links,
        hits = if (model.linkSearch?.forId == item.id) model.linkHits else emptyList(),
        editable = model.editable,
        saving = model.windowSaving,
        saveProblem = model.windowSaveProblem,
        onSearch = { q, role -> model.searchLinks(item.id, q, role) },
        onSave = { d, then, link -> model.saveTask(at, base, d, then, link) },
        onCancel = { model.closeWindow() },
        onOpen = { model.openItem(it) },
        onNew = { model.linkNew(item.id, it.role, it.title, it.start) },
        onDelete = {
            model.trashItem(item.id)
            model.closeWindow()
        },
        projects = model.allProjects,
    )
}

/**
 * The Project dialog open on [at] (pim-projects 6.3), as [TaskEditWindow].
 * Move to Trash asks as Delete does ([askDelete]), naming what stays; the
 * dialog stays open under the question, so No keeps the typing.
 */
@Composable
private fun ProjectEditWindow(model: AppModel, at: ItemWindowAt, askDelete: (ProjectPage) -> Unit) {
    val item = at.item
    val base = remember { projectDraftOf(item, at.tags.map { it.name }, at.links.map { it.id }) }
    ProjectWindow(
        base = base,
        today = model.today(),
        tagNames = model.tagNames,
        linked = at.links,
        hits = if (model.linkSearch?.forId == item.id) model.linkHits else emptyList(),
        editable = model.editable,
        saving = model.windowSaving,
        saveProblem = model.windowSaveProblem,
        onSearch = { q, role -> model.searchLinks(item.id, q, role) },
        onSave = { d, then, link -> model.saveProject(at, base, d, then, link) },
        onCancel = { model.closeWindow() },
        onOpen = { model.openItem(it) },
        onNew = { model.linkNew(item.id, it.role, it.title, it.start) },
        onDelete = {
            val page = model.projectPage?.takeIf { it.id == item.id }
            if (page != null) {
                askDelete(page)
            } else {
                model.trashItem(item.id)
                model.closeWindow()
            }
        },
    )
}

/** The contact edit window open on [at], as [EventEditWindow]. */
@Composable
private fun ContactEditWindow(model: AppModel, at: ItemWindowAt) {
    val item = at.item
    val base = remember { contactDraftOf(item, at.tags.map { it.name }, at.links.map { it.id }, at.notebook).copy(projects = at.projects) }
    ContactWindow(
        base = base,
        customLabels = model.customLabels,
        today = model.today(),
        tagNames = model.tagNames,
        notebooks = model.notebooks,
        isNew = at.isNew,
        linked = at.links,
        hits = if (model.linkSearch?.forId == item.id) model.linkHits else emptyList(),
        editable = model.editable,
        saving = model.windowSaving,
        saveProblem = model.windowSaveProblem,
        onSearch = { q, role -> model.searchLinks(item.id, q, role) },
        onSave = { d, then, newAfter, link -> model.saveContact(at, base, d, then, newAfter, link) },
        onCancel = { model.closeWindow() },
        onOpen = { model.openItem(it) },
        onNew = { model.createContact() },
        onLinkNew = { model.linkNew(item.id, it.role, it.title, it.start) },
        onDelete = {
            model.trashItem(item.id)
            model.closeWindow()
        },
        projects = model.allProjects,
    )
}

/** The Tasks table, fed from the model; [askCategory] opens Change category for the tasks given. */
@Composable
private fun TasksScreen(model: AppModel, frame: FrameActions, filters: Modifier, askCategory: (List<org.crosspda.hub.store.RecordId>) -> Unit) {
    FollowSelection(model.selected?.id?.takeIf { model.selected?.has(Role.TASK) == true }, model.taskLines.filter { it.key in model.taskSelection }.map { it.id }) { id ->
        model.taskSelection = model.taskLines.firstOrNull { it.id == id }?.let { setOf(it.key) } ?: emptySet()
    }
    val data = TasksData(
        lines = model.taskLines, view = model.taskView, categories = model.tagNames, selection = model.taskSelection,
        editable = model.editable, notice = model.editNotice, offer = model.parentOffer, projects = model.allProjects,
    )
    val actions = TasksActions(
        select = { keys ->
            model.taskSelection = keys
            // The pane and the status bar follow the first row picked.
            model.taskLines.firstOrNull { it.key in keys }?.let { if (it.id != model.selected?.id) model.select(it.id) }
        },
        open = { model.openWindow(it, WindowKind.Task) },
        // A repeating row ticks its own date (nothing if it was handled meanwhile).
        tick = { line -> model.toggleDone(line.id, !line.done, line.due.takeIf { line.repeating }) },
        view = { model.showTasks(it) },
        cut = { rows -> frame.copyTasks(rows); model.trashItems(rows.map { it.id }) },
        copy = { rows -> frame.copyTasks(rows) },
        paste = { frame.pasteTasks() },
        delete = { model.trashItems(it) },
        newTask = { model.createItem(Role.TASK) },
        newSubtask = { model.newSubtask(it) },
        changeCategory = askCategory,
        markDone = { rows -> model.markDone(rows.map { TaskTick(it.id, it.due.takeIf { _ -> it.repeating }) }) },
        dismissNotice = { model.dismissNotice() },
        offerDone = { model.markParentDone(it) },
        offerLeave = { model.leaveParentOpen() },
    )
    TasksPanel(data, actions, Modifier.fillMaxSize(), filters)
}

/** The Contacts table, fed from the model. */
@Composable
private fun ContactsScreen(model: AppModel, filters: Modifier) {
    FollowSelection(model.selected?.id?.takeIf { model.selected?.has(Role.CONTACT) == true }, model.contactSelection.toList()) { id ->
        model.contactSelection = setOf(id)
    }
    val data = ContactsData(
        lines = model.contactLines, category = model.contactCategory, categories = model.tagNames, query = model.contactQuery,
        selection = model.contactSelection, editable = model.editable, notice = model.editNotice,
    )
    val actions = ContactsActions(
        select = { ids ->
            model.contactSelection = ids
            model.contactLines.firstOrNull { it.id in ids }?.let { if (it.id != model.selected?.id) model.select(it.id) }
        },
        open = { model.openWindow(it, WindowKind.Contact) },
        category = { model.setContactFilter(category = it) },
        lookUp = { model.setContactFilter(query = it) },
        newContact = { model.createContact() },
        dismissNotice = { model.dismissNotice() },
    )
    ContactsPanel(data, actions, Modifier.fillMaxSize(), filters)
}

/**
 * The table's selection follows an item opened elsewhere (a link, the
 * Agenda, a new item): when the model's [selected] item isn't among the
 * [picked] ones, [pick] makes it the selection.
 */
@Composable
private fun FollowSelection(selected: org.crosspda.hub.store.RecordId?, picked: List<org.crosspda.hub.store.RecordId>, pick: (org.crosspda.hub.store.RecordId) -> Unit) {
    LaunchedEffect(selected) { if (selected != null && selected !in picked) pick(selected) }
}

/** What a details pane shows: the model's selected item if it has [role]. */
private fun paneData(model: AppModel, role: Int): PaneData {
    val item = model.selected?.takeIf { it.has(role) }
    return PaneData(
        item, if (item != null) model.selectedTags else emptyList(), if (item != null) model.linked else emptyList(),
        parent = model.parentTask.takeIf { item != null }, subtasks = if (item != null) model.subtasks else emptyList(),
        nextDue = model.nextDue, missedDue = model.missedDue, repeats = item != null && model.selectedRepeats,
        notebook = if (item != null) model.selectedNotebook else "",
    )
}

/** Milliseconds to just past the next local midnight. */
private fun msToNextDay(): Long {
    val now = java.time.ZonedDateTime.now()
    val next = now.toLocalDate().plusDays(1).atStartOfDay(now.zone)
    return java.time.Duration.between(now, next).toMillis() + 1000
}

private fun iconFor(s: Section): IconId = when (s) {
    Section.Agenda -> IconId.Agenda
    Section.Calendar -> IconId.Calendar
    Section.Contacts -> IconId.Contacts
    Section.Tasks -> IconId.Tasks
    Section.Notes -> IconId.Notes
    Section.Projects -> IconId.Projects
    Section.Sync -> IconId.Sync
}

/** What the menus, toolbar and shortcuts do, in one place. */
private class FrameActions(
    val model: AppModel,
    val opts: AppOptions,
    val files: FileChooser,
    val clipboard: ClipboardManager,
    val agenda: AgendaScroll,
    val findRequest: FindRequest,
    /** The Agenda line picked, if it is still there. */
    val picked: AgendaRow?,
    val open: (Overlay?) -> Unit,
    /** A text box has the focus: keys that edit text, or move in it, stay with it. */
    val typing: Boolean,
    /** New on the Projects screen: the list asks for the new project's name. */
    val askNewProject: () -> Unit = {},
    /** Notes: View | Edit (Ctrl+E). */
    val toggleNoteView: () -> Unit = {},
) {
    val section get() = model.section

    /** New makes an item in the screen's app; the Agenda and Sync page have none. */
    val canNew: Boolean get() = model.editable && section != Section.Agenda && section != Section.Sync

    fun newItem() {
        if (!canNew) return
        when (section) {
            Section.Notes, Section.Tasks -> model.createItem(section.role)
            Section.Contacts -> model.createContact()
            Section.Calendar -> model.createOnCalendarDay()
            Section.Projects -> askNewProject()
            else -> {}
        }
    }

    /** The Tasks table's selected rows, as it shows them. */
    private val pickedTasks: List<TaskLine> get() = model.taskLines.filter { it.key in model.taskSelection }
    private val pickedContacts: List<ContactLine> get() = model.contactLines.filter { it.id in model.contactSelection }

    val hasSelection: Boolean get() = when (section) {
        Section.Agenda -> picked != null
        Section.Sync -> false
        Section.Tasks -> pickedTasks.isNotEmpty()
        Section.Contacts -> pickedContacts.isNotEmpty()
        else -> model.selected != null
    }

    fun delete() {
        if (!model.editable) return
        when (section) {
            Section.Agenda -> picked?.let { model.deleteFromAgenda(it) }
            Section.Tasks -> model.trashItems(pickedTasks.map { it.id })
            Section.Contacts -> model.trashItems(pickedContacts.map { it.id })
            // The question names the members, which stay.
            Section.Projects -> model.projectPage?.let { open(Overlay.DeleteProject(it.id, it.title, projectDeleteText(it))) }
            else -> {
                val item = model.selected ?: return
                when {
                    item.has(Role.EVENT) && item.repeatRule.isNotEmpty() -> model.notice("Open the event to delete one date or all dates")
                    // A Calendar target marker is the project's date (pim-projects D10).
                    section == Section.Calendar && item.has(Role.PROJECT) -> model.notice(TARGET_DELETE)
                    else -> model.trashItem(item.id)
                }
            }
        }
    }

    fun copy() {
        when (section) {
            Section.Agenda -> picked?.let { copyRow(it) }
            Section.Tasks -> copyTasks(pickedTasks)
            Section.Contacts -> pickedContacts.takeIf { it.isNotEmpty() }?.let { rows ->
                copyText(rows.joinToString("\n") { listOf(it.title, it.primary).filter { s -> s.isNotBlank() }.joinToString(" \u2014 ") }, rows.any { it.locked })
            }
            else -> {
                val item = model.selected ?: return
                copyText(displayTitle(item), model.selectedPrivate)
            }
        }
    }

    /** Copy on Tasks: the titles, one a line (a task with two rows once). */
    fun copyTasks(rows: List<TaskLine>) {
        if (rows.isEmpty()) return
        val tasks = rows.distinctBy { it.id }
        copyText(tasks.joinToString("\n") { it.title }, tasks.any { it.locked })
    }

    /** Paste on Tasks: a task for each line on the clipboard. */
    fun pasteTasks() {
        if (!model.editable) return
        clipboard.getText()?.text?.takeIf { it.isNotBlank() }?.let { model.pasteTasks(it) }
    }

    /** Cut works where Delete does (design D19). */
    val canCut: Boolean get() = hasSelection && model.editable

    /** Delete would refuse the selection (and say why): a repeating or birthday line on the Agenda, a repeating event. */
    private val deleteRefused: Boolean get() = when (section) {
        Section.Agenda -> picked?.let {
            it.seriesEvent || it.repeating || it.kind == AgendaEntry.Kind.Birthday || it.kind == AgendaEntry.Kind.Anniversary || it.kind == AgendaEntry.Kind.Target
        } ?: true
        Section.Tasks, Section.Contacts -> false
        else -> model.selected?.let { (it.has(Role.EVENT) && it.repeatRule.isNotEmpty()) || (section == Section.Calendar && it.has(Role.PROJECT)) } ?: true
    }

    /**
     * Cut: Copy, then Delete with its rules, so the items go to the Trash and
     * can be restored. Where Delete refuses, nothing is copied and Delete's
     * reason shows.
     */
    fun cut() {
        if (!canCut) return
        if (!deleteRefused) copy()
        delete()
    }

    /** Paste makes tasks (Tasks) or a note (Notes); greyed elsewhere and while a sync runs. */
    val canPaste: Boolean get() = model.editable && (section == Section.Tasks || section == Section.Notes)

    val pasteReason: String get() = if (!model.editable) "Sync running" else "Paste makes tasks or notes"

    fun paste() {
        if (!canPaste) return
        when (section) {
            Section.Tasks -> pasteTasks()
            Section.Notes -> clipboard.getText()?.text?.takeIf { it.isNotBlank() }?.let { model.pasteNote(it) }
            else -> {}
        }
    }

    /** Puts [text] on the clipboard; private text is taken off it when private items are hidden. */
    private fun copyText(text: String, private: Boolean) {
        clipboard.setText(AnnotatedString(text))
        model.copied(text, private)
    }

    fun copyRow(row: AgendaRow) = copyText(listOf(row.title, row.detail).filter { it.isNotBlank() }.joinToString(" \u2014 "), row.locked)

    fun today() {
        when (section) {
            Section.Agenda -> agenda.now()
            Section.Calendar -> model.showCalendar(date = model.today())
            else -> {}
        }
    }

    fun step(direction: Int) {
        when (section) {
            Section.Agenda -> agenda.step(direction)
            Section.Calendar -> model.stepCalendar(direction)
            else -> {}
        }
    }

    fun toggleDetails() = opts.save(opts.settings.copy(detailsPanes = !opts.settings.detailsPanes))

    /** Sync now: Go to the waiting devices, or says how to make one wait. */
    fun syncNow() {
        if (model.deviceWaiting) model.onSyncNow() else model.notice(SYNC_NOW_HINT)
    }

    /** Find works on every screen but the Sync page, which has nothing to look up. */
    val canFind: Boolean get() = section != Section.Sync

    /** Find: the Agenda's find bar, else the screen's search box, its text selected. */
    fun find() {
        when {
            !canFind -> {}
            section == Section.Agenda -> agenda.find()
            else -> findRequest.ask()
        }
    }

    fun backup() = startBackup(model, files)

    fun restore() = open(Overlay.Restore(RestoreStep.Choose(null)))

    /** Finishes a cut restore on the backup it named (asks for a file if that one is gone). */
    fun restoreAgain() {
        val name = model.restoreUnfinished ?: return
        open(Overlay.Restore(RestoreStep.Choose(model.restoreAgainFile(name).takeIf { it.isFile })))
    }

    fun pin() = open(Overlay.Pin(if (model.pinSet) PinDialog.Choose else PinDialog.New))

    /** Show or hide private items (the toolbar's Private and View > Show / Hide private); nothing without a PIN, as on the device. */
    fun togglePrivate() {
        when {
            !model.pinSet -> {}
            model.privateShown -> model.hidePrivate()
            else -> open(Overlay.Pin(PinDialog.Show))
        }
    }

    /** Enter or Ctrl+E: the Calendar's event in its edit window (on the date picked), a task or contact in its window, else the item in its own screen. */
    fun openSelected() {
        val item = model.selected ?: return
        when {
            section == Section.Calendar && item.has(Role.EVENT) -> model.openEventWindow(item.id, model.selectedOccurrence)
            section == Section.Tasks -> model.openWindow(item.id, WindowKind.Task)
            section == Section.Contacts -> model.openWindow(item.id, WindowKind.Contact)
            else -> model.openItem(item.id)
        }
    }

    /**
     * The frame's shortcuts (design D11). They come here only when the
     * focused control didn't use the key. While a text box has the focus
     * ([typing]) only the app-wide chords act (Ctrl+1-7, Ctrl+N, Ctrl+T,
     * Ctrl+F, F9): Delete, Enter, Ctrl+A, Ctrl+C, Alt+arrows and Ctrl+D stay
     * the text box's. On the Agenda, Enter, Delete, Ctrl+C and Ctrl+E are the
     * timeline's own; here they act on a hosted screen's selection.
     */
    fun shortcut(e: KeyEvent): Boolean {
        // Ctrl+Alt is AltGr on many keyboards (AltGr+E types €): never a shortcut.
        val ctrl = (e.isCtrlPressed || e.isMetaPressed) && !e.isAltPressed
        val n = listOf(Key.One, Key.Two, Key.Three, Key.Four, Key.Five, Key.Six, Key.Seven).indexOf(e.key)
        val hosted = section != Section.Agenda && section != Section.Sync && !typing
        when {
            ctrl && n >= 0 -> model.show(Section.entries[n])
            ctrl && e.key == Key.N -> newItem()
            ctrl && e.key == Key.T -> today()
            ctrl && e.key == Key.F -> if (canFind) find() else return false
            e.key == Key.F9 -> syncNow()
            // Also while typing in the note: Ctrl+E is View | Edit there.
            section == Section.Notes && ctrl && e.key == Key.E -> if (model.selected != null) toggleNoteView() else return false
            typing -> return false
            // Only Tasks and Contacts have a details pane (Notes has its strip, 15.9).
            ctrl && e.key == Key.D -> if (section in DETAILS_SECTIONS) toggleDetails() else return false
            e.isAltPressed && e.key == Key.DirectionLeft -> step(-1)
            e.isAltPressed && e.key == Key.DirectionRight -> step(1)
            hosted && hasSelection && e.key == Key.Delete -> delete()
            hosted && hasSelection && ctrl && e.key == Key.C -> copy()
            hosted && canCut && ctrl && e.key == Key.X -> cut()
            hosted && canPaste && ctrl && e.key == Key.V -> paste()
            hosted && model.selected != null && (e.key == Key.Enter || e.key == Key.NumPadEnter || (ctrl && e.key == Key.E)) -> openSelected()
            else -> return false
        }
        return true
    }
}

private fun menus(model: AppModel, opts: AppOptions, a: FrameActions, firewall: (() -> Unit)?, exit: (() -> Unit)?, firmware: (() -> Unit)?): List<Menu> {
    val inText = "In a text box"
    return listOf(
        Menu(
            "file", "File",
            listOf(
                MenuEntry("new", "New", "Ctrl+N", enabled = a.canNew, reason = if (model.editable) "Choose an app first" else "Sync running", action = a::newItem),
                MenuEntry("backup", "Back up\u2026", separatorBefore = true, action = a::backup),
                MenuEntry("restore", "Restore\u2026", action = a::restore),
                // Only while a restore was cut short (also offered on the Sync page and in the status bar).
                *listOfNotNull(
                    model.restoreUnfinished?.let { MenuEntry("restore-again", "Restore again\u2026", action = a::restoreAgain) },
                ).toTypedArray(),
                MenuEntry("exit", "Exit", enabled = exit != null, separatorBefore = true, action = { exit?.invoke() }),
            ),
        ),
        Menu(
            "edit", "Edit",
            listOf(
                MenuEntry("cut", "Cut", "Ctrl+X", enabled = a.canCut, reason = if (model.editable) "Nothing picked" else "Sync running", action = a::cut),
                MenuEntry("copy", "Copy", "Ctrl+C", enabled = a.hasSelection, reason = "Nothing picked", action = a::copy),
                MenuEntry("paste", "Paste", "Ctrl+V", enabled = a.canPaste, reason = a.pasteReason, action = a::paste),
                MenuEntry("delete", "Delete", "Del", enabled = a.hasSelection && model.editable, reason = "Nothing picked", action = a::delete),
                MenuEntry("select-all", "Select all", enabled = false, reason = "$inText: Ctrl+A", separatorBefore = true),
                MenuEntry("find", "Find\u2026", "Ctrl+F", enabled = a.canFind, reason = NOTHING_TO_FIND, action = a::find),
            ),
        ),
        Menu(
            "view", "View",
            listOf(
                MenuEntry("day", "Day", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Day) }),
                MenuEntry("week", "Week", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Week) }),
                MenuEntry("month", "Month", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Month) }),
                MenuEntry("year", "Year", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Year) }),
                MenuEntry(
                    "details", "Details pane", "Ctrl+D", enabled = model.section in DETAILS_SECTIONS, reason = "Tasks and Contacts only",
                    checked = opts.settings.detailsPanes, separatorBefore = true, action = a::toggleDetails,
                ),
                MenuEntry(
                    "private", if (model.privateShown) "Hide private" else "Show private",
                    enabled = model.pinSet, reason = "Set a PIN first", action = a::togglePrivate,
                ),
            ),
        ),
        Menu(
            "tools", "Tools",
            listOf(
                MenuEntry("pin", "PIN\u2026", action = a::pin),
                MenuEntry("notebooks", "Notebooks\u2026", action = { model.show(Section.Notes) }),
                MenuEntry("options", "Options\u2026", separatorBefore = true, action = { a.open(Overlay.Options) }),
            ),
        ),
        Menu(
            "sync", "Sync",
            listOf(
                MenuEntry("sync-now", "Sync now", "F9", enabled = model.deviceWaiting, reason = SYNC_NOW_HINT, action = a::syncNow),
                MenuEntry("pair", "Pair a device\u2026", action = { model.show(Section.Sync) }),
                MenuEntry("page", "Sync page", "Ctrl+7", action = { model.show(Section.Sync) }),
            ),
        ),
        Menu(
            "help", "Help",
            listOf(
                MenuEntry("about", "About CrossPDA Hub", action = { a.open(Overlay.About) }),
                MenuEntry("firewall", "Firewall note", enabled = firewall != null, action = { firewall?.invoke() }),
                MenuEntry("update-firmware", "Update firmware…", enabled = firmware != null, separatorBefore = true, action = { firmware?.invoke() }),
            ),
        ),
    )
}

@Composable
private fun Toolbar(model: AppModel, a: FrameActions) {
    val skin = LocalSkin.current
    Row(
        Modifier.fillMaxWidth().background(skin.colors.background).padding(horizontal = skin.metrics.sDp, vertical = skin.metrics.xsDp).testTag("toolbar"),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        ToolButton(IconId.New, "New", "tool-new", a.canNew, onClick = a::newItem)
        ToolButton(IconId.Delete, "Delete", "tool-delete", a.hasSelection && model.editable, onClick = a::delete)
        ToolSeparator()
        ToolButton(IconId.Cut, "Cut", "tool-cut", a.canCut, reason = if (model.editable) "Nothing picked" else "Sync running", onClick = a::cut)
        ToolButton(IconId.Copy, "Copy", "tool-copy", a.hasSelection, onClick = a::copy)
        ToolButton(IconId.Paste, "Paste", "tool-paste", a.canPaste, reason = a.pasteReason, onClick = a::paste)
        ToolSeparator()
        ToolButton(IconId.Find, "Find", "tool-find", a.canFind, reason = NOTHING_TO_FIND, onClick = a::find)
        ToolSeparator()
        // No PIN: private items always show, so there is nothing to hide.
        ToolButton(
            IconId.Private, if (model.privateShown) "Private: shown" else "Private: hidden", "private-toggle", model.pinSet,
            reason = "Set a PIN first (Tools, PIN\u2026)", toggled = model.privateShown, onClick = a::togglePrivate,
        )
        ToolSeparator()
        ToolButton(IconId.Agenda, "Today", "tool-today", model.section == Section.Agenda || model.section == Section.Calendar, onClick = a::today)
        Spacer(Modifier.weight(1f))
        // The accent button naming the waiting device; greyed with the hint as its tooltip while none waits.
        ToolButton(
            IconId.Sync, "Sync now", "tool-sync", enabled = model.deviceWaiting, reason = SYNC_NOW_HINT,
            primary = true, detail = waitingText(model.waitingDevices), onClick = a::syncNow,
        )
    }
}

/**
 * A device's name as the hub shows it: without control, format, line and
 * paragraph separator characters (Unicode Cc, Cf, Zl and Zp, bidi controls
 * included), so a name sent by a device can't break a line or reorder the
 * text around it; trimmed, and "Device" when nothing is left.
 */
internal fun shownDeviceName(raw: String): String {
    val b = StringBuilder()
    raw.codePoints().forEach { cp ->
        val t = Character.getType(cp)
        val hidden = t == Character.CONTROL.toInt() || t == Character.FORMAT.toInt() ||
            t == Character.LINE_SEPARATOR.toInt() || t == Character.PARAGRAPH_SEPARATOR.toInt()
        if (!hidden) b.appendCodePoint(cp)
    }
    return b.toString().trim().ifEmpty { "Device" }
}

/** Who waits: "X4 Pro waiting", "2 devices waiting", or null for none. */
internal fun waitingText(names: List<String>): String? = when (names.size) {
    0 -> null
    1 -> "${names[0]} waiting"
    else -> "${names.size} devices waiting"
}

/** What the status bar says about the screen: the pick's details and the position in the list. */
private fun selectionText(model: AppModel, picked: AgendaRow?): Pair<String, String> = when (model.section) {
    Section.Agenda -> {
        val day = model.agendaPick?.date ?: model.agendaToday
        val rows = model.agendaDays.firstOrNull { it.date == day }?.rows.orEmpty()
        (picked?.status ?: "") to when {
            picked != null -> "${rows.indexOfFirst { it.key == picked.key } + 1} of ${rows.size} on ${shortDate(day)}"
            day == 0 -> ""
            else -> "${rows.size} ${if (rows.size == 1) "entry" else "entries"} today"
        }
    }
    Section.Sync -> "" to ""
    Section.Calendar -> {
        val day = model.calendarDays.firstOrNull { it.date == model.calendarDate }?.entries.orEmpty()
        (model.selected?.let { displayTitle(it) } ?: "") to "${day.size} on ${if (model.calendarDate != 0) shortDate(model.calendarDate) else ""}"
    }
    else -> {
        val rows = model.rows
        val noun = model.section.label.lowercase().let { if (rows.size == 1) it.removeSuffix("s") else it }
        val at = model.selected?.let { s -> rows.indexOfFirst { it.id == s.id } } ?: -1
        (model.selected?.let { displayTitle(it) } ?: "") to (if (at >= 0) "${at + 1} of ${rows.size} $noun" else "${rows.size} $noun")
    }
}

@Composable
private fun StatusBar(model: AppModel, opts: AppOptions, skins: SkinController?, picked: AgendaRow?, date: Int) {
    val (selection, position) = selectionText(model, picked)
    StatusStrip {
        val error = model.editError
        when {
            model.readError != null -> StatusText(model.readError!!, "status-state", strong = true)
            error != null -> StatusText(error, "edit-error", strong = true)
            model.syncRunning -> StatusText("Sync running: editing waits", "status-state", strong = true)
            model.restoreUnfinished != null -> StatusText(RESTORE_UNFINISHED_STATUS, "status-state", strong = true)
            else -> StatusText("Ready", "status-state")
        }
        StatusSeparator()
        StatusText(selection, "status-selection", Modifier.weight(1f))
        skins?.notice?.let { notice ->
            StatusText(notice, "skin-notice", Modifier.weight(1f, fill = false))
            ActionLink("Dismiss", "skin-notice-dismiss", { skins.dismissNotice() })
        }
        opts.error?.let {
            StatusText(it, "options-error", Modifier.weight(1f, fill = false))
            ActionLink("Dismiss", "options-error-dismiss", { opts.dismissError() })
        }
        StatusText(position, "status-position")
        StatusSeparator()
        StatusText(
            when {
                model.syncRunning -> model.syncingWith?.let { "Syncing with $it" } ?: "Syncing"
                model.deviceWaiting -> waitingText(model.waitingDevices) ?: "Device waiting"
                else -> "No device waiting"
            } + (model.lastSync?.let { " \u00b7 last sync $it" } ?: ""),
            "status-sync", dot = model.syncRunning || model.deviceWaiting,
        )
        StatusSeparator()
        StatusText(longDate(date), "status-date")
    }
}

/** Delete on the Projects screen: "Move "<project>" to the Trash?", naming the members kept; Cancel, Escape or the close mark keep it. */
@Composable
private fun DeleteProjectQuestion(title: String, kept: String, onDelete: () -> Unit, onCancel: () -> Unit) {
    DialogWindow(
        title = "Move \"$title\" to the Trash?", tag = "project-delete", onClose = onCancel, width = SMALL_DIALOG_WIDTH.dp,
        // A destructive answer stays a plain button.
        footerEnd = {
            ActionLink("Move to Trash", "project-delete-yes", onDelete, minWidth = DIALOG_BUTTON_MIN_WIDTH.dp)
            ActionLink("Cancel", "project-delete-no", onCancel, minWidth = DIALOG_BUTTON_MIN_WIDTH.dp)
        },
    ) {
        Label(kept, TextRole.Detail, tag = "project-delete-kept")
        Label("Only the project goes; nothing in it is deleted.", TextRole.Detail, LocalSkin.current.colors.secondary)
    }
}

/** Help > About: the name, the version and what the hub does, on a small card; OK, Escape or the close mark closes it. */
@Composable
private fun AboutBox(version: String, close: () -> Unit) {
    val skin = LocalSkin.current
    DialogWindow(
        title = "About", tag = "about", onClose = close, width = SMALL_DIALOG_WIDTH.dp,
        footerEnd = { ActionLink("OK", "about-ok", close, primary = true, minWidth = DIALOG_BUTTON_MIN_WIDTH.dp) },
    ) {
        Label(APP_TITLE, TextRole.Body, bold = true)
        Label(version, TextRole.Detail, skin.colors.secondary, tag = "about-version")
        Label("Keeps your CrossPDA notes, tasks, calendar and contacts in step with this computer.", TextRole.Detail)
    }
}

/** Tasks' notebooks: the Tasks table lists the notebook picked (and the notebooks below it). */
@Composable
private fun TaskNotebooks(model: AppModel) {
    ScrollPane(Modifier.fillMaxSize().background(LocalSkin.current.colors.sidebar).padding(8.dp)) {
        Label("Notebooks", TextRole.Small, LocalSkin.current.colors.secondary)
        Line("All tasks", selected = model.notebook == null, bold = true, tag = "notebook-all") { model.show(Section.Tasks) }
        for (nb in model.notebooks) {
            Line(nb.name, selected = model.notebook == nb.id, indent = 12 + nb.depth * 12, tag = "notebook-${nb.name}") {
                model.show(Section.Tasks, nb.id)
            }
        }
    }
}

@Composable
private fun Line(text: String, selected: Boolean, bold: Boolean = false, indent: Int = 0, tag: String, onClick: () -> Unit) {
    Box(
        Modifier.fillMaxWidth().then(rowSurface(selected)).clickable(onClick = onClick)
            .padding(start = (6 + indent).dp, top = 5.dp, bottom = 5.dp, end = 6.dp).testTag(tag),
    ) {
        Label(text, TextRole.Body, bold = bold)
    }
}

/** The screens with a details pane, which View > Details pane and Ctrl+D show and hide. */
private val DETAILS_SECTIONS = setOf(Section.Tasks, Section.Contacts)
