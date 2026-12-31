package org.crosspda.hub.desktop.ui.panels

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ProjectLine
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import org.crosspda.hub.desktop.ui.components.Flyout
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MenuRow
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.skin.IconId
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import org.crosspda.hub.store.RecordId

// An item's projects (pim-projects 6.4, D14): a chip per project, a click
// opening it, its mark removing the item from it; then "+ Project", a
// search over every project with New project... at its foot. In an item
// dialog the chips are part of the draft; in the Notes strip they save at once.

/** The flyout's box width. */
private const val PROJECT_BOX_WIDTH = 220f

/** The most projects the flyout lists for what is typed. */
private const val PROJECT_HITS = 8

/**
 * The chips of [chosen] (named from [all]) and of [newNames] (projects Save
 * makes; a dialog only), then "+ Project". [open] null: a click does nothing.
 */
@OptIn(ExperimentalLayoutApi::class)
@Composable
fun ProjectChips(
    chosen: List<RecordId>, all: List<ProjectLine>, enabled: Boolean,
    open: ((RecordId) -> Unit)?, add: (RecordId) -> Unit, remove: (RecordId) -> Unit, addNew: (String) -> Unit,
    newNames: List<String> = emptyList(), removeNew: (String) -> Unit = {},
) {
    val skin = LocalSkin.current
    val gap = Arrangement.spacedBy(skin.metrics.sDp)
    FlowRow(horizontalArrangement = gap, verticalArrangement = gap, itemVerticalAlignment = Alignment.CenterVertically) {
        ProjectChipList(chosen, all, enabled, open, remove, newNames, removeNew)
        ProjectAdder(chosen, all, enabled, add, addNew)
    }
}

/** The chips alone, for a row that wraps its own items (the Notes strip). */
@Composable
fun ProjectChipList(
    chosen: List<RecordId>, all: List<ProjectLine>, enabled: Boolean, open: ((RecordId) -> Unit)?, remove: (RecordId) -> Unit,
    newNames: List<String> = emptyList(), removeNew: (String) -> Unit = {},
) {
    for (id in chosen) {
        val name = all.firstOrNull { it.id == id }?.title ?: continue
        Chip(
            name, "project-chip-$name", ChipKind.Input, icon = IconId.Project, removeEnabled = enabled,
            onRemove = { remove(id) }, removeTag = "project-chip-remove-$name", onClick = open?.let { { it(id) } },
        )
    }
    for (name in newNames) {
        Chip("$name (new)", "project-chip-new-$name", ChipKind.Input, icon = IconId.Project, removeEnabled = enabled, onRemove = { removeNew(name) }, removeTag = "project-chip-remove-$name")
    }
}

/**
 * "+ Project": a flyout with a Look up box over the projects [chosen]
 * leaves (those whose name holds what is typed), each joined with a click,
 * and New project..., which asks for a name.
 */
@Composable
fun ProjectAdder(chosen: List<RecordId>, all: List<ProjectLine>, enabled: Boolean, add: (RecordId) -> Unit, addNew: (String) -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    var open by remember { mutableStateOf(false) }
    var naming by remember { mutableStateOf(false) }
    var typed by remember { mutableStateOf("") }
    Box {
        Chip("Project", "project-add", ChipKind.Add, enabled = enabled) { open = true; naming = false; typed = "" }
        if (open) {
            val close = { open = false }
            Flyout("project-popup", close) {
                Column(Modifier.padding(skin.metrics.sDp), verticalArrangement = Arrangement.spacedBy(skin.metrics.xsDp)) {
                    if (naming) {
                        val make = {
                            if (typed.isNotBlank()) {
                                addNew(typed.trim())
                                open = false
                            }
                        }
                        TextBox(typed, { typed = it }, "project-new-name", Modifier.width(PROJECT_BOX_WIDTH.dp), "Name of the new project", enabled = enabled, onSubmit = make)
                        Row(horizontalArrangement = Arrangement.spacedBy(skin.metrics.sDp)) {
                            ActionLink("Create", "project-new-name-ok", make, enabled = enabled && typed.isNotBlank(), primary = true)
                            ActionLink("Cancel", "project-new-name-cancel", close)
                        }
                    } else {
                        TextBox(typed, { typed = it }, "project-search", Modifier.width(PROJECT_BOX_WIDTH.dp), "Look up projects", enabled = enabled)
                        val left = all.filter { it.id !in chosen && (typed.isBlank() || it.title.contains(typed.trim(), ignoreCase = true)) }
                        if (left.isEmpty()) Label(if (all.size == chosen.size) "In every project" else "No project matches", TextRole.Small, c.secondary)
                        for (p in left.take(PROJECT_HITS)) MenuRow(p.title, "project-pick-${p.title}", enabled) { add(p.id); open = false }
                        MenuRow("New project\u2026", "project-new", enabled) { naming = true; typed = "" }
                    }
                }
            }
        }
    }
}

/**
 * The Projects row of an item dialog's Organise group (6.4), part of the
 * draft [state]: [projects] and [newNames] change through [change]; a chip
 * clicked opens its project as a link does (asked first when changes are typed).
 */
@Composable
fun <D> DraftProjects(
    state: DraftState<D>, projects: List<RecordId>, newNames: List<String>, all: List<ProjectLine>,
    onCancel: () -> Unit, onOpen: (RecordId) -> Unit, change: (List<RecordId>, List<String>) -> Unit,
) {
    org.crosspda.hub.desktop.ui.components.FieldRow("Projects", "projects-row") {
        ProjectChips(
            projects, all, enabled = true,
            open = { id ->
                all.firstOrNull { it.id == id }?.let { state.names[id] = org.crosspda.hub.desktop.LinkedRow(id, it.title, org.crosspda.hub.store.Role.PROJECT) }
                state.requestOpen(id, onCancel, onOpen)
            },
            add = { if (it !in projects) change(projects + it, newNames) },
            remove = { change(projects - it, newNames) },
            addNew = { n -> if (newNames.none { it.equals(n, ignoreCase = true) }) change(projects, newNames + n) },
            newNames = newNames, removeNew = { change(projects, newNames - it) },
        )
    }
}
