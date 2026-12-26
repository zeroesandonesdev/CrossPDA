package org.crosspda.hub.desktop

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
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.text.BasicText
import androidx.compose.foundation.verticalScroll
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
import org.crosspda.hub.store.backupName
import androidx.compose.foundation.focusable
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEvent
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.isAltPressed
import androidx.compose.ui.input.key.isCtrlPressed
import androidx.compose.ui.input.key.isMetaPressed
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.ClipboardManager
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.EditWindow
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
import org.crosspda.hub.desktop.ui.panels.AgendaScroll
import org.crosspda.hub.desktop.ui.panels.CalendarActions
import org.crosspda.hub.desktop.ui.panels.CalendarData
import org.crosspda.hub.desktop.ui.panels.CalendarPanel
import org.crosspda.hub.desktop.ui.panels.CalendarSideActions
import org.crosspda.hub.desktop.ui.panels.CalendarSideData
import org.crosspda.hub.desktop.ui.panels.CalendarSidePanel
import org.crosspda.hub.desktop.ui.panels.EventWindow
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
}

/** The version jpackage stamps on the installed app; none when run from Gradle. */
private fun appVersion(): String = System.getProperty("jpackage.app-version")?.let { "version $it" } ?: "development build"

/** Hint shown while Sync now can't run (redesign group 9 finds waiting devices). */
const val SYNC_NOW_HINT = "No device waiting \u2014 on the device open Sync > Wait for computer"

/**
 * The main window (design D1): menu bar, toolbar, icon bar, the screen,
 * status bar. The Agenda is the new screen; Calendar, Contacts, Tasks and
 * Notes are today's screens, hosted until redesign groups 4-8 replace them.
 * [options] null (tests) keeps options in memory; [skins] null leaves the
 * skin list empty; [onFirewallNote] and [onExit] null grey those menu items.
 */
@Composable
fun HubApp(
    model: AppModel,
    files: FileChooser = AwtFileChooser(null),
    options: AppOptions? = null,
    skins: SkinController? = null,
    onFirewallNote: (() -> Unit)? = null,
    onExit: (() -> Unit)? = null,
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
    val agendaScroll = remember { AgendaScroll() }
    val rootFocus = remember { FocusRequester() }
    val agendaFocus = remember { FocusRequester() }
    // Panels holding text boxes that have the focus now: the frame leaves them their keys.
    val typingIn = remember { mutableStateMapOf<String, Boolean>() }
    val section = model.section
    // The keys go to the Agenda's timeline (arrows work at once) or the frame, when a screen
    // opens and when an overlay closes; never while an overlay is open.
    val modal = overlay != null || model.eventWindow != null
    LaunchedEffect(modal, section) {
        if (modal) return@LaunchedEffect
        runCatching { if (section == Section.Agenda) agendaFocus.requestFocus() else rootFocus.requestFocus() }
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
    val pickedRow = model.agendaPick?.let { p -> model.agendaDays.firstOrNull { it.date == p.date }?.rows?.firstOrNull { it.key == p.key } }
    val actions = FrameActions(model, opts, files, clipboard, agendaScroll, pickedRow, { overlay = it }, typing = typingIn.values.any { it })

    Box(
        Modifier.fillMaxSize().focusRequester(rootFocus).focusable()
            .onKeyEvent { e -> !modal && e.type == KeyEventType.KeyDown && actions.shortcut(e) },
    ) {
        FrameLayout(
            menuBar = { MenuBar(menus(model, opts, actions, onFirewallNote, onExit)) },
            toolbar = { Toolbar(model, actions) },
            rail = {
                Rail {
                    for (s in Section.entries) {
                        RailEntry(iconFor(s), s.label, "section-${s.name}", section == s, badge = s == Section.Sync && model.deviceWaiting) { model.show(s) }
                    }
                }
            },
            statusBar = { StatusBar(model, opts, skins, pickedRow, dateNow) },
        ) {
            Screen(ScreenLayouts.of(section.key)) { panel ->
                // Panels with text boxes report whether one has the focus (forgotten when the panel goes).
                val watch = if (panel in TYPING_PANELS) Modifier.onFocusChanged { typingIn[panel] = it.hasFocus }.focusGroup() else Modifier
                if (panel in TYPING_PANELS) DisposableEffect(panel) { onDispose { typingIn.remove(panel) } }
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
                    Panels.SIDE -> SideColumn(model, files, overlay is Overlay.Restore, { overlay = Overlay.Restore(it) }) { overlay = Overlay.Pin(it) }
                    Panels.LIST -> ItemList(model, Modifier.fillMaxSize())
                    Panels.CALENDAR -> CalendarScreen(model)
                    Panels.CALENDAR_SIDE -> CalendarSide(model)
                    Panels.EDITOR -> Editor(model, Modifier.fillMaxSize())
                    Panels.SYNC -> Box(Modifier.fillMaxSize().padding(16.dp)) { syncPage() }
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
            null -> {}
        }
        model.eventWindow?.let { at -> key(at.seq) { EventEditWindow(model, at) } }
    }
}

/** The hosted screens' panels with text boxes. */
private val TYPING_PANELS = setOf(Panels.EDITOR, Panels.SIDE, Panels.SYNC, Panels.CALENDAR, Panels.CALENDAR_SIDE)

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
        open = { e -> if (e.kind == CalEntry.Kind.Event) model.openEventWindow(e.item, e.occurrence) else model.openItem(e.item) },
        // A repeating task is ticked as the device ticks it: whichever date is due (it is never done itself).
        tick = { e -> if (model.editable) model.toggleDone(e.item, !e.done) },
        pickDay = { model.showCalendar(date = it) },
        openDay = { model.showCalendar(view = CalendarView.Day, date = it) },
        // The day and mode as the worker has them: a click right after Today or the arrows uses the new day.
        new = { model.createOnCalendarDay() },
        edit = { selected?.let { model.openEventWindow(it.id, model.selectedOccurrence) } },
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
        // Tasks and contacts open in their own screens until their edit windows come (groups 5 and 6).
        open = { model.openItem(it.id) },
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
    val base = remember { eventDraftOf(item, shown, at.tags.map { it.name }, at.links.map { it.id }) }
    EventWindow(
        base = base,
        occurrence = at.occurrence,
        repeatRule = item.repeatRule,
        timeZone = item.timeZone,
        tagNames = model.tagNames,
        linked = at.links,
        hits = if (model.linkSearch?.forId == item.id) model.linkHits else emptyList(),
        editable = model.editable,
        saving = model.eventSaving,
        saveProblem = model.eventSaveProblem,
        onSearch = { q, role -> model.searchLinks(item.id, q, role) },
        onSave = { d, only, then -> model.saveEvent(at, base, d, only, then) },
        onCancel = { model.closeEventWindow() },
        onOpen = { model.openItem(it) },
        onDeleteDate = {
            model.deleteOccurrence(item.id, at.occurrence)
            model.closeEventWindow()
        },
        onDeleteAll = {
            model.trashItem(item.id)
            model.closeEventWindow()
        },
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
    Section.Sync -> IconId.Sync
}

/** What the menus, toolbar and shortcuts do, in one place. */
private class FrameActions(
    val model: AppModel,
    val opts: AppOptions,
    val files: FileChooser,
    val clipboard: ClipboardManager,
    val agenda: AgendaScroll,
    /** The Agenda line picked, if it is still there. */
    val picked: AgendaRow?,
    val open: (Overlay?) -> Unit,
    /** A text box has the focus: keys that edit text, or move in it, stay with it. */
    val typing: Boolean,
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
            else -> {}
        }
    }

    val hasSelection: Boolean get() = if (section == Section.Agenda) picked != null else section != Section.Sync && model.selected != null

    fun delete() {
        if (!model.editable) return
        if (section == Section.Agenda) {
            picked?.let { model.deleteFromAgenda(it) }
            return
        }
        val item = model.selected ?: return
        if (item.has(Role.EVENT) && item.repeatRule.isNotEmpty()) model.notice("Open the event to delete one date or all dates")
        else model.trashItem(item.id)
    }

    fun copy() {
        if (section == Section.Agenda) {
            picked?.let { copyRow(it) }
            return
        }
        val item = model.selected ?: return
        val text = displayTitle(item)
        clipboard.setText(AnnotatedString(text))
        model.copied(text, model.selectedPrivate)
    }

    fun copyRow(row: AgendaRow) {
        val text = listOf(row.title, row.detail).filter { it.isNotBlank() }.joinToString(" \u2014 ")
        clipboard.setText(AnnotatedString(text))
        model.copied(text, row.locked)
    }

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

    /** Sync now: nothing to sync with until a device waits (group 9); says how to make one wait. */
    fun syncNow() {
        if (!model.deviceWaiting) model.notice(SYNC_NOW_HINT)
    }

    fun find() = model.notice("Find isn't available yet")

    fun backup() {
        val (date, seconds) = model.localStamp()
        val file = files.saveFile(backupName(date, seconds)) ?: return
        model.backupTo(file) { saved, why -> model.notice(if (why == null) "Backed up to ${saved.name}" else "Backup not saved: $why") }
    }

    fun restore() = open(Overlay.Restore(RestoreStep.Choose(null)))

    fun pin() = open(Overlay.Pin(if (model.pinSet) PinDialog.Choose else PinDialog.New))

    /** Show or hide private items, as the side column's Private row. */
    fun togglePrivate() {
        when {
            !model.pinSet -> {}
            model.privateShown -> model.hidePrivate()
            else -> open(Overlay.Pin(PinDialog.Show))
        }
    }

    /** Enter or Ctrl+E: the Calendar's event in its edit window (on the date picked), else the item in its own screen. */
    fun openSelected() {
        val item = model.selected ?: return
        if (section == Section.Calendar && item.has(Role.EVENT)) model.openEventWindow(item.id, model.selectedOccurrence) else model.openItem(item.id)
    }

    /**
     * The frame's shortcuts (design D11). They come here only when the
     * focused control didn't use the key. While a text box has the focus
     * ([typing]) only the app-wide chords act (Ctrl+1-6, Ctrl+N, Ctrl+T,
     * Ctrl+F, F9): Delete, Enter, Ctrl+A, Ctrl+C, Alt+arrows and Ctrl+D stay
     * the text box's. On the Agenda, Enter, Delete, Ctrl+C and Ctrl+E are the
     * timeline's own; here they act on a hosted screen's selection.
     */
    fun shortcut(e: KeyEvent): Boolean {
        val ctrl = e.isCtrlPressed || e.isMetaPressed
        val n = listOf(Key.One, Key.Two, Key.Three, Key.Four, Key.Five, Key.Six).indexOf(e.key)
        val hosted = section != Section.Agenda && section != Section.Sync && !typing
        when {
            ctrl && n >= 0 -> model.show(Section.entries[n])
            ctrl && e.key == Key.N -> newItem()
            ctrl && e.key == Key.T -> today()
            ctrl && e.key == Key.F -> find()
            e.key == Key.F9 -> syncNow()
            typing -> return false
            ctrl && e.key == Key.D -> toggleDetails()
            e.isAltPressed && e.key == Key.DirectionLeft -> step(-1)
            e.isAltPressed && e.key == Key.DirectionRight -> step(1)
            hosted && model.selected != null && e.key == Key.Delete -> delete()
            hosted && model.selected != null && ctrl && e.key == Key.C -> copy()
            hosted && model.selected != null && (e.key == Key.Enter || e.key == Key.NumPadEnter || (ctrl && e.key == Key.E)) -> openSelected()
            else -> return false
        }
        return true
    }
}

private fun menus(model: AppModel, opts: AppOptions, a: FrameActions, firewall: (() -> Unit)?, exit: (() -> Unit)?): List<Menu> {
    val inText = "In a text box"
    return listOf(
        Menu(
            "file", "File",
            listOf(
                MenuEntry("new", "New", "Ctrl+N", enabled = a.canNew, reason = if (model.editable) "Choose an app first" else "Sync running", action = a::newItem),
                MenuEntry("backup", "Back up\u2026", separatorBefore = true, action = a::backup),
                MenuEntry("restore", "Restore\u2026", action = a::restore),
                MenuEntry("exit", "Exit", enabled = exit != null, separatorBefore = true, action = { exit?.invoke() }),
            ),
        ),
        Menu(
            "edit", "Edit",
            listOf(
                MenuEntry("cut", "Cut", enabled = false, reason = "$inText: Ctrl+X"),
                MenuEntry("copy", "Copy", "Ctrl+C", enabled = a.hasSelection, reason = "Nothing picked", action = a::copy),
                MenuEntry("paste", "Paste", enabled = false, reason = "$inText: Ctrl+V"),
                MenuEntry("delete", "Delete", "Del", enabled = a.hasSelection && model.editable, reason = "Nothing picked", action = a::delete),
                MenuEntry("select-all", "Select all", enabled = false, reason = "$inText: Ctrl+A", separatorBefore = true),
                MenuEntry("find", "Find\u2026", "Ctrl+F", enabled = false, reason = "Not available yet"),
            ),
        ),
        Menu(
            "view", "View",
            listOf(
                MenuEntry("day", "Day", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Day) }),
                MenuEntry("week", "Week", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Week) }),
                MenuEntry("month", "Month", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Month) }),
                MenuEntry("year", "Year", action = { model.show(Section.Calendar); model.showCalendar(view = CalendarView.Year) }),
                MenuEntry("details", "Details pane", "Ctrl+D", checked = opts.settings.detailsPanes, separatorBefore = true, action = a::toggleDetails),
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
                MenuEntry("sync-now", "Sync now", "F9", enabled = false, reason = "No device waiting"),
                MenuEntry("pair", "Pair a device\u2026", action = { model.show(Section.Sync) }),
                MenuEntry("page", "Sync page", "Ctrl+6", action = { model.show(Section.Sync) }),
            ),
        ),
        Menu(
            "help", "Help",
            listOf(
                MenuEntry("about", "About CrossPDA Hub", action = { a.open(Overlay.About) }),
                MenuEntry("firewall", "Firewall note", enabled = firewall != null, action = { firewall?.invoke() }),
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
        ToolButton(IconId.New, "New", "tool-new", a.canNew, a::newItem)
        ToolButton(IconId.Delete, "Delete", "tool-delete", a.hasSelection && model.editable, a::delete)
        ToolSeparator()
        ToolButton(IconId.Copy, "Copy", "tool-copy", a.hasSelection, a::copy)
        ToolSeparator()
        ToolButton(IconId.Agenda, "Today", "tool-today", model.section == Section.Agenda || model.section == Section.Calendar, a::today)
        Spacer(Modifier.weight(1f))
        if (!model.deviceWaiting) Label(SYNC_NOW_HINT, TextRole.Small, skin.colors.faint, maxLines = 1, tag = "sync-hint")
        ToolButton(IconId.Sync, "Sync now", "tool-sync", enabled = false) {}
    }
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
                model.syncRunning -> "Syncing"
                model.deviceWaiting -> "Device waiting"
                else -> "No device waiting"
            },
            "status-sync",
        )
        StatusSeparator()
        StatusText(longDate(date), "status-date")
    }
}

@Composable
private fun AboutBox(version: String, close: () -> Unit) {
    val skin = LocalSkin.current
    EditWindow(title = "About", dirty = false, tag = "about", onOk = close, onCancel = close) {
        Label("CrossPDA Hub", TextRole.Title, bold = true)
        Label(version, TextRole.Detail, skin.colors.secondary, tag = "about-version")
        Label("Keeps your CrossPDA notes, tasks, calendar and contacts in step with this computer.", TextRole.Detail)
    }
}

/**
 * The hosted screens' left column (until redesign groups 4-8): notebooks
 * for Notes and Tasks, the Private and PIN rows, and Backup and Restore.
 */
@Composable
private fun SideColumn(model: AppModel, files: FileChooser, restoreOpen: Boolean, openRestore: (RestoreStep) -> Unit, openPin: (PinDialog) -> Unit) {
    Column(Modifier.fillMaxSize().background(LocalSkin.current.colors.sidebar).padding(8.dp).verticalScroll(rememberScrollState())) {
        val s = model.section
        if (s == Section.Notes || s == Section.Tasks) {
            Label("Notebooks", TextRole.Small, LocalSkin.current.colors.secondary)
            Line("All ${s.label.lowercase()}", selected = model.notebook == null, bold = true, tag = "notebook-all") { model.show(s) }
            for (nb in model.notebooks) {
                Line(nb.name, selected = model.notebook == nb.id, indent = 12 + nb.depth * 12, tag = "notebook-${nb.name}") {
                    model.show(s, nb.id)
                }
            }
            NotebookActions(model)
            Spacer(Modifier.height(12.dp))
        }
        PrivacyRows(model, openPin)
        Spacer(Modifier.height(12.dp))
        BackupRows(model, files, enabled = !restoreOpen, openRestore)
    }
}

@Composable
private fun ItemList(model: AppModel, modifier: Modifier) {
    Column(modifier.padding(8.dp)) {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            Label(model.section.label, TextRole.Title, bold = true)
            if (model.section == Section.Notes || model.section == Section.Tasks) {
                ActionButton("+ New", "new-item", model.editable) { model.createItem(model.section.role) }
            }
            if (model.section == Section.Contacts) ActionButton("+ New", "new-item", model.editable) { model.createContact() }
        }
        Spacer(Modifier.height(6.dp))
        // Read here, not in the list's builder: the worker publishes from its own thread,
        // and a read inside the builder could see two different lists in one measure pass.
        val rows = model.rows
        if (rows.isEmpty()) Label("Nothing here yet", TextRole.Detail, LocalSkin.current.colors.faint)
        LazyColumn(Modifier.testTag("item-list")) {
            items(rows, key = { it.id.toString() }) { row ->
                Column(
                    Modifier.fillMaxWidth().background(if (model.selected?.id == row.id) LocalSkin.current.colors.selected else Color.Transparent)
                        .clickable { model.select(row.id) }.padding(6.dp).testTag("row-${row.title}"),
                ) {
                    Label(row.title, TextRole.Body)
                    if (row.detail.isNotEmpty()) Label(row.detail, TextRole.Small, LocalSkin.current.colors.faint)
                }
            }
        }
    }
}

/**
 * The selected item's editor in the hosted Notes, Tasks and Contacts
 * screens, by its roles: the text (title and Markdown body; a contact's name
 * comes from its name fields), then the task and contact fields, and the
 * notebook and tags. An item that is also an event offers its event edit
 * window. Read-only while a sync runs.
 */
@Composable
private fun Editor(model: AppModel, modifier: Modifier) {
    val item = model.selected
    Column(modifier.padding(16.dp).verticalScroll(rememberScrollState()).testTag("editor")) {
        if (item == null) {
            Label("Select an item", TextRole.Body, LocalSkin.current.colors.faint)
            return@Column
        }
        Column(verticalArrangement = Arrangement.spacedBy(12.dp)) {
            model.parentOffer?.let { parent ->
                FlowRow(verticalArrangement = Arrangement.spacedBy(4.dp), horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Box(Modifier.testTag("parent-offer")) { Label("All subtasks of \"${parent.title}\" are done. Mark it done too?", TextRole.Detail, LocalSkin.current.colors.secondary) }
                    ActionButton("Mark done", "parent-done", model.editable) { model.markParentDone(parent.id) }
                    ActionButton("Leave open", "parent-leave") { model.leaveParentOpen() }
                }
            }
            model.editNotice?.let { notice ->
                Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    Box(Modifier.testTag("edit-notice")) { Label(notice, TextRole.Detail, LocalSkin.current.colors.secondary) }
                    ActionButton("OK", "notice-ok") { model.dismissNotice() }
                }
            }
            val contactOnly = item.has(Role.CONTACT) && !item.has(Role.NOTE) && !item.has(Role.TASK) && !item.has(Role.EVENT)
            if (contactOnly) ContactFields(model, item, true)
            TextEditor(
                model, item, true, showTitle = !contactOnly,
                bodyLabel = if (contactOnly || item.has(Role.EVENT) && !item.has(Role.NOTE)) "Notes" else "",
            )
            if (item.has(Role.EVENT)) ActionButton("Edit event\u2026", "edit-event", model.editable) { model.openEventWindow(item.id) }
            if (item.has(Role.TASK)) TaskFields(model, item, model.today(), true)
            if (item.has(Role.CONTACT) && !contactOnly) ContactFields(model, item, true)
            OrganiseFields(model, item, true)
            LinksPanel(model, item, true)
            DetailsPanel(model, item, true)
        }
    }
}

@Composable
private fun Line(text: String, selected: Boolean, bold: Boolean = false, indent: Int = 0, tag: String, onClick: () -> Unit) {
    Box(
        Modifier.fillMaxWidth().background(if (selected) LocalSkin.current.colors.selected else Color.Transparent).clickable(onClick = onClick)
            .padding(start = (6 + indent).dp, top = 5.dp, bottom = 5.dp, end = 6.dp).testTag(tag),
    ) {
        Label(text, TextRole.Body, bold = bold)
    }
}

