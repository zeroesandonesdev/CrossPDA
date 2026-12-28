package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.FieldGroup
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.DropDown
import org.crosspda.hub.desktop.ui.components.Chip
import org.crosspda.hub.desktop.ui.components.ChipKind
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import org.crosspda.hub.desktop.AgendaCategories
import org.crosspda.hub.desktop.AgendaKind
import org.crosspda.hub.desktop.AppSettings
import org.crosspda.hub.desktop.MAX_AGENDA_REACH
import org.crosspda.hub.desktop.START_SCREENS
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.CheckLine
import org.crosspda.hub.desktop.ui.components.DialogTabs
import org.crosspda.hub.desktop.ui.components.EditWindow
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.RadioList
import org.crosspda.hub.desktop.ui.components.Stepper
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.SkinChoice
import org.crosspda.hub.desktop.ui.skin.TextRole

// Tools > Options (design D11): General, Agenda and Sync pages in an edit
// window. Nothing changes until OK; Cancel leaves every option as it was.

/** The skin choices offered: the built-in three, Native when [native] (Windows), then each skin folder found. */
fun skinChoices(folders: List<String>, native: Boolean): List<SkinChoice> =
    listOf(SkinChoice.System, SkinChoice.Light, SkinChoice.Dark) + listOfNotNull(SkinChoice.Native.takeIf { native }) +
        folders.map { SkinChoice.User(it) }

fun skinLabel(c: SkinChoice): String = when (c) {
    SkinChoice.System -> "Follow the system (light or dark)"
    SkinChoice.Light -> "Light"
    SkinChoice.Dark -> "Dark"
    SkinChoice.Native -> "Native"
    is SkinChoice.User -> c.folder
}

/**
 * The Options window. [skinFolders] are the user skins found, after Native
 * when [nativeSkin] (Windows only) (Refresh asks
 * again through [onRefreshSkins]); [tagNames] are the categories to filter
 * the Agenda by. [onOk] gets the new settings and skin.
 */
@Composable
fun OptionsWindow(
    settings: AppSettings,
    skin: SkinChoice,
    skinFolders: List<String>,
    nativeSkin: Boolean,
    tagNames: List<String>,
    onRefreshSkins: () -> Unit,
    onOk: (AppSettings, SkinChoice) -> Unit,
    onCancel: () -> Unit,
) {
    var draft by remember { mutableStateOf(settings) }
    var skinDraft by remember { mutableStateOf(skin) }
    var page by remember { mutableStateOf(0) }
    EditWindow(
        title = "Options",
        dirty = draft != settings || skinDraft != skin,
        tag = "options",
        onOk = { onOk(draft, skinDraft) },
        onCancel = onCancel,
        tabs = DialogTabs(listOf("General", "Agenda", "Sync"), page, "options-page") { page = it },
        // One height for the three pages, so the card doesn't jump as the tabs change.
        fillHeight = true,
    ) {
        when (page) {
            0 -> GeneralPage(draft, skinDraft, skinFolders, nativeSkin, onRefreshSkins, { draft = it }, { skinDraft = it })
            1 -> AgendaPage(draft, tagNames) { draft = it }
            else -> SyncPageOptions(draft) { draft = it }
        }
    }
}

@Composable
private fun GeneralPage(
    s: AppSettings, skin: SkinChoice, folders: List<String>, native: Boolean, refresh: () -> Unit,
    change: (AppSettings) -> Unit, changeSkin: (SkinChoice) -> Unit,
) {
    val c = LocalSkin.current.colors
    FieldGroup("Start in", "options-start-group") {
        val starts = START_SCREENS
        FieldRow("Open on") {
            DropDown(
                starts.map { it.label }, starts.indexOf(s.startIn), "options-start", { change(s.copy(startIn = starts[it])) },
                itemTags = starts.indices.map { "options-start-$it" },
            )
        }
    }
    FieldGroup("Skin", "options-skin-group", actions = { ActionLink("Refresh", "options-skin-refresh", refresh) }) {
        val choices = skinChoices(folders, native).let { if (skin in it) it else it + skin }
        RadioList(choices.map { skinLabel(it) }, choices.indexOf(skin), "options-skin") { changeSkin(choices[it]) }
        Label("Skins are folders in the store folder's skins folder.", TextRole.Small, c.secondary)
    }
    FieldGroup("Details panes", "options-details-group") {
        CheckLine("Show the details pane beside the Tasks and Contacts lists", s.detailsPanes, "options-details") { change(s.copy(detailsPanes = it)) }
    }
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
private fun AgendaPage(s: AppSettings, tagNames: List<String>, change: (AppSettings) -> Unit) {
    val skin = LocalSkin.current
    val f = s.agenda
    FieldGroup("Reach", "options-reach") {
        FieldRow("Days back") { Stepper(f.daysBack, 0..MAX_AGENDA_REACH, "options-back") { change(s.copy(agenda = f.copy(daysBack = it))) } }
        FieldRow("Days ahead") { Stepper(f.daysAhead, 0..MAX_AGENDA_REACH, "options-ahead") { change(s.copy(agenda = f.copy(daysAhead = it))) } }
    }
    FieldGroup("Categories", "options-categories") {
        Label("Choose the categories to show. None chosen shows them all.", TextRole.Small, skin.colors.secondary)
        val gap = Arrangement.spacedBy(skin.metrics.sDp)
        for (kind in AgendaKind.entries) {
            val cats = f.categories[kind] ?: AgendaCategories()
            fun set(n: AgendaCategories) = change(s.copy(agenda = f.copy(categories = f.categories + (kind to n))))
            FieldRow(kind.label + if (cats.all) " (all)" else "", "options-cat-${kind.key}") {
                FlowRow(horizontalArrangement = gap, verticalArrangement = gap) {
                    Chip("No category", "options-cat-${kind.key}-none", ChipKind.Toggle, selected = cats.none, tick = true) { set(cats.copy(none = !cats.none)) }
                    // Chosen names no longer in the store stay listed, so they can be turned off.
                    val names = (tagNames + cats.tags.filter { t -> tagNames.none { it.equals(t, ignoreCase = true) } })
                    for (name in names) {
                        val on = cats.tags.any { it.equals(name, ignoreCase = true) }
                        Chip(name, "options-cat-${kind.key}-$name", ChipKind.Toggle, selected = on, tick = true) {
                            set(cats.copy(tags = if (!on) cats.tags + name else cats.tags.filterNot { it.equals(name, ignoreCase = true) }))
                        }
                    }
                }
            }
        }
    }
}

@Composable
private fun SyncPageOptions(s: AppSettings, change: (AppSettings) -> Unit) {
    FieldGroup("Sync", "options-sync") {
        CheckLine("Sync automatically", s.syncAutomatically, "options-sync-auto") { change(s.copy(syncAutomatically = it)) }
        Label(
            "About 5 seconds after you save a change, devices waiting for this computer sync it. " +
                "On the device, Automatic sync or Wait for computer keeps it waiting.",
            TextRole.Small, LocalSkin.current.colors.secondary,
        )
    }
}
