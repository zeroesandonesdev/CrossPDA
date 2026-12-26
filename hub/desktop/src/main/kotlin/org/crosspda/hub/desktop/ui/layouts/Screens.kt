package org.crosspda.hub.desktop.ui.layouts

import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.components.DETAILS_WIDTH
import org.crosspda.hub.desktop.ui.skin.LocalSkin

// Where everything goes (design D1, D4): the frame's parts, and each
// screen's panels left to right. Moving a panel is a change here only.

/** Panel ids the screens use. */
object Panels {
    const val AGENDA = "agenda"
    /** The hosted screens' left column (Tasks' notebooks, privacy, backup) until group 8 replaces it. */
    const val SIDE = "side"
    /** Notes (design D9): the notebook tree, the note list and the note. */
    const val NOTEBOOKS = "notebooks"
    const val NOTE_LIST = "note-list"
    const val NOTE = "note"
    const val CALENDAR = "calendar"
    /** The Calendar's small months and Tasks | Contacts list. */
    const val CALENDAR_SIDE = "calendar-side"
    const val SYNC = "sync"
    const val TASKS = "tasks"
    const val TASK_DETAILS = "task-details"
    const val CONTACTS = "contacts"
    const val CONTACT_DETAILS = "contact-details"

    /** The details panes, which Hide details and View > Details pane turn off. */
    val DETAILS = setOf(TASK_DETAILS, CONTACT_DETAILS)
}

/** The screens, by the icon bar entry's key. */
object ScreenLayouts {
    private const val SIDE_WIDTH = 170f
    private const val NOTEBOOKS_WIDTH = 200f
    private const val NOTE_LIST_WIDTH = 340f
    private const val CALENDAR_SIDE_WIDTH = 250f

    val agenda = listOf(Slot.Fill(Panels.AGENDA))
    val calendar = listOf(Slot.Fill(Panels.CALENDAR), Slot.Fixed(Panels.CALENDAR_SIDE, CALENDAR_SIDE_WIDTH))
    val notes = listOf(Slot.Fixed(Panels.NOTEBOOKS, NOTEBOOKS_WIDTH), Slot.Fixed(Panels.NOTE_LIST, NOTE_LIST_WIDTH), Slot.Fill(Panels.NOTE))
    val sync = listOf(Slot.Fixed(Panels.SIDE, SIDE_WIDTH), Slot.Fill(Panels.SYNC))
    // The hosted left column (Private, PIN, Backup) stays until group 8 moves them to the menus and toolbar.
    val tasks = listOf(Slot.Fixed(Panels.SIDE, SIDE_WIDTH), Slot.Fill(Panels.TASKS), Slot.Fixed(Panels.TASK_DETAILS, DETAILS_WIDTH))
    val contacts = listOf(Slot.Fixed(Panels.SIDE, SIDE_WIDTH), Slot.Fill(Panels.CONTACTS), Slot.Fixed(Panels.CONTACT_DETAILS, DETAILS_WIDTH))

    fun of(key: String): List<Slot> = when (key) {
        "agenda" -> agenda
        "calendar" -> calendar
        "sync" -> sync
        "tasks" -> tasks
        "contacts" -> contacts
        "notes" -> notes
        else -> notes
    }
}

/**
 * The window: menu bar and toolbar across the top, the icon bar down the
 * left, the screen in the rest, the status bar across the foot.
 */
@Composable
fun FrameLayout(
    menuBar: @Composable () -> Unit,
    toolbar: @Composable () -> Unit,
    rail: @Composable () -> Unit,
    statusBar: @Composable () -> Unit,
    modifier: Modifier = Modifier,
    screen: @Composable () -> Unit,
) {
    val c = LocalSkin.current.colors
    Column(modifier.fillMaxSize().background(c.background)) {
        menuBar()
        toolbar()
        Box(Modifier.fillMaxWidth().height(1.dp).background(c.divider))
        Row(Modifier.weight(1f).fillMaxWidth()) {
            rail()
            Box(Modifier.weight(1f).fillMaxHeight()) { screen() }
        }
        Box(Modifier.fillMaxWidth().height(1.dp).background(c.divider))
        statusBar()
    }
}

/** A screen's panels per [slots], with a divider between neighbours. */
@Composable
fun Screen(slots: List<Slot>, visible: (String) -> Boolean = { true }, panel: @Composable (String) -> Unit) {
    val c = LocalSkin.current.colors
    val shown = slots.filter { visible(it.id) }
    Columns(shown, Modifier.fillMaxSize()) { id ->
        Row(Modifier.fillMaxSize()) {
            Box(Modifier.weight(1f).fillMaxHeight()) { panel(id) }
            if (id != shown.last().id) Box(Modifier.width(1.dp).fillMaxHeight().background(c.divider))
        }
    }
}
