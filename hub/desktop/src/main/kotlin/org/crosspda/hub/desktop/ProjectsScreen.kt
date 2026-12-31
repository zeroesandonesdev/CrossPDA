package org.crosspda.hub.desktop

import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import org.crosspda.hub.desktop.ui.components.NoticeBar
import org.crosspda.hub.desktop.ui.panels.ProjectListActions
import org.crosspda.hub.desktop.ui.panels.ProjectListData
import org.crosspda.hub.desktop.ui.panels.ProjectListPanel
import org.crosspda.hub.desktop.ui.panels.ProjectPageActions
import org.crosspda.hub.desktop.ui.panels.ProjectPageData
import org.crosspda.hub.desktop.ui.panels.ProjectPagePanel
import org.crosspda.hub.store.Role

// The Projects screen's two panels (pim-projects D14, D18), fed from the
// model: the project list and the selected project's page.

/** The project list; [newAsked] counts the toolbar's New, which opens the name box, and [newHandled] the last one that did. */
@Composable
fun ProjectList(model: AppModel, filters: Modifier, newAsked: Int, newHandled: Int, handled: (Int) -> Unit) {
    val data = ProjectListData(model.projectLines, model.projectPage?.id, model.projectQuery, model.editable, newAsked, newHandled)
    val actions = ProjectListActions(
        select = { model.select(it) },
        lookUp = { model.lookUpProjects(it) },
        newProject = { model.createProject(it) },
        newHandled = handled,
    )
    ProjectListPanel(data, actions, filters = filters)
}

/** The selected project's page; its members open over it (a note in Notes). */
@Composable
fun ProjectPagePane(model: AppModel) {
    val page = model.projectPage
    val data = ProjectPageData(page, model.projectLines.isNotEmpty(), model.editable)
    val actions = ProjectPageActions(
        open = { id -> model.openWindow(id, select = false) },
        // As the Tasks table's box: a repeating row ticks its own date.
        tick = { line -> model.toggleDone(line.id, !line.done, line.due.takeIf { line.repeating }) },
        remove = { id -> page?.let { model.removeFromProject(id, it.id) } },
        linkNew = { role, title, start -> page?.let { model.linkNew(it.id, role, title, start, join = true) } },
        edit = { page?.let { model.openProjectWindow(it.id) } },
        linkExisting = { page?.let { model.searchLinks(it.id, "", Role.NOTE) } },
    )
    ProjectPagePanel(
        data, actions,
        notices = {
            model.parentOffer?.let { parent ->
                MessageBar("All subtasks of \"${parent.title}\" are done. Mark it done too?", "parent-offer", MessageKind.Question) {
                    ActionLink("Mark done", "parent-done", { model.markParentDone(parent.id) }, enabled = model.editable)
                    ActionLink("Leave open", "parent-leave", { model.leaveParentOpen() })
                }
            }
            model.editNotice?.let { NoticeBar(it) { model.dismissNotice() } }
        },
        linkSearch = {
            if (page != null) model.linkSearch?.takeIf { it.forId == page.id }?.let { LinkSearchPanel(model, it, model.editable) }
        },
    )
}
