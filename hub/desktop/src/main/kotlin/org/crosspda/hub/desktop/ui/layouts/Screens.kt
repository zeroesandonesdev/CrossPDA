package org.crosspda.hub.desktop.ui.layouts

import org.crosspda.hub.desktop.ui.components.LINE_WIDTH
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
    /** Tasks' notebooks: the table lists the notebook picked. */
    const val TASK_NOTEBOOKS = "task-notebooks"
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
    /** Projects (pim-projects D14, D18): the project list and the project page. */
    const val PROJECT_LIST = "project-list"
    const val PROJECT_PAGE = "project-page"

    /** The details panes, which Hide details and View > Details pane turn off. */
    val DETAILS = setOf(TASK_DETAILS, CONTACT_DETAILS)
}

/** The screens, by the icon bar entry's key. */
object ScreenLayouts {
    // Default widths and the limits a divider drags between (design D19).
    private const val TASK_NOTEBOOKS_WIDTH = 170f
    private const val TASK_NOTEBOOKS_MIN = 140f
    private const val TASK_NOTEBOOKS_MAX = 320f
    private const val NOTEBOOKS_WIDTH = 200f
    private const val NOTEBOOKS_MIN = 150f
    private const val NOTEBOOKS_MAX = 360f
    private const val NOTE_LIST_WIDTH = 340f
    private const val NOTE_LIST_MIN = 220f
    private const val NOTE_LIST_MAX = 560f
    private const val CALENDAR_SIDE_WIDTH = 380f
    private const val CALENDAR_SIDE_MIN = 300f
    private const val CALENDAR_SIDE_MAX = 600f
    private const val DETAILS_MIN = 240f
    private const val DETAILS_MAX = 480f
    private const val PROJECT_LIST_WIDTH = 300f
    private const val PROJECT_LIST_MIN = 240f
    private const val PROJECT_LIST_MAX = 480f

    val agenda = listOf(Slot.Fill(Panels.AGENDA))
    val calendar = listOf(
        Slot.Fill(Panels.CALENDAR),
        Slot.Fixed(Panels.CALENDAR_SIDE, CALENDAR_SIDE_WIDTH, CALENDAR_SIDE_MIN, CALENDAR_SIDE_MAX, "Calendar side panel"),
    )
    val notes = listOf(
        Slot.Fixed(Panels.NOTEBOOKS, NOTEBOOKS_WIDTH, NOTEBOOKS_MIN, NOTEBOOKS_MAX, "Notebooks"),
        Slot.Fixed(Panels.NOTE_LIST, NOTE_LIST_WIDTH, NOTE_LIST_MIN, NOTE_LIST_MAX, "Note list"),
        Slot.Fill(Panels.NOTE),
    )
    val sync = listOf(Slot.Fill(Panels.SYNC))
    val tasks = listOf(
        Slot.Fixed(Panels.TASK_NOTEBOOKS, TASK_NOTEBOOKS_WIDTH, TASK_NOTEBOOKS_MIN, TASK_NOTEBOOKS_MAX, "Notebooks"),
        Slot.Fill(Panels.TASKS),
        Slot.Fixed(Panels.TASK_DETAILS, DETAILS_WIDTH, DETAILS_MIN, DETAILS_MAX, "Details pane"),
    )
    val projects = listOf(
        Slot.Fixed(Panels.PROJECT_LIST, PROJECT_LIST_WIDTH, PROJECT_LIST_MIN, PROJECT_LIST_MAX, "Project list"),
        Slot.Fill(Panels.PROJECT_PAGE),
    )
    val contacts = listOf(Slot.Fill(Panels.CONTACTS), Slot.Fixed(Panels.CONTACT_DETAILS, DETAILS_WIDTH, DETAILS_MIN, DETAILS_MAX, "Details pane"))

    fun of(key: String): List<Slot> = when (key) {
        "agenda" -> agenda
        "calendar" -> calendar
        "sync" -> sync
        "tasks" -> tasks
        "contacts" -> contacts
        "notes" -> notes
        "projects" -> projects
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
        Box(Modifier.fillMaxWidth().height(LINE_WIDTH.dp).background(c.divider))
        Row(Modifier.weight(1f).fillMaxWidth()) {
            rail()
            Box(Modifier.weight(1f).fillMaxHeight()) { screen() }
        }
        Box(Modifier.fillMaxWidth().height(LINE_WIDTH.dp).background(c.divider))
        statusBar()
    }
}

/**
 * A screen's panels per [slots], with a line between neighbours; a
 * resizable pane's line is its divider, its width from [widths] and a
 * picked one sent to [onWidth], null for the default (design D19).
 */
@Composable
fun Screen(
    slots: List<Slot>, visible: (String) -> Boolean = { true },
    widths: Map<String, Float> = emptyMap(), onWidth: (String, Float?) -> Unit = { _, _ -> },
    panel: @Composable (String) -> Unit,
) {
    Columns(slots, Modifier.fillMaxSize(), visible, widths, onWidth) { id -> panel(id) }
}
