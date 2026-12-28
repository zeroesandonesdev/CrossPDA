package org.crosspda.hub.desktop.ui.panels

import org.crosspda.hub.desktop.ui.components.ScrollPane
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp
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

private const val PAGE_WIDTH = 420f
private const val PAGE_HEIGHT = 380f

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
    ) {
        ScrollPane(
            Modifier.width(PAGE_WIDTH.dp).heightIn(max = PAGE_HEIGHT.dp),
            verticalArrangement = Arrangement.spacedBy(LocalSkin.current.metrics.mDp),
        ) {
            when (page) {
                0 -> GeneralPage(draft, skinDraft, skinFolders, nativeSkin, onRefreshSkins, { draft = it }, { skinDraft = it })
                1 -> AgendaPage(draft, tagNames) { draft = it }
                else -> SyncPageOptions(draft) { draft = it }
            }
        }
    }
}

@Composable
private fun GeneralPage(
    s: AppSettings, skin: SkinChoice, folders: List<String>, native: Boolean, refresh: () -> Unit,
    change: (AppSettings) -> Unit, changeSkin: (SkinChoice) -> Unit,
) {
    val c = LocalSkin.current.colors
    Label("Start in", TextRole.Body, bold = true)
    val starts = START_SCREENS
    RadioList(starts.map { it.label }, starts.indexOf(s.startIn), "options-start") { change(s.copy(startIn = starts[it])) }

    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(LocalSkin.current.metrics.mDp)) {
        Label("Skin", TextRole.Body, bold = true)
        ActionLink("Refresh", "options-skin-refresh", refresh)
    }
    val choices = skinChoices(folders, native).let { if (skin in it) it else it + skin }
    RadioList(choices.map { skinLabel(it) }, choices.indexOf(skin), "options-skin") { changeSkin(choices[it]) }
    Label("Skins are folders in the store folder's skins folder.", TextRole.Small, c.faint)

    Label("Details panes", TextRole.Body, bold = true)
    CheckLine("Show the details pane beside the Tasks and Contacts lists", s.detailsPanes, "options-details") { change(s.copy(detailsPanes = it)) }
}

@Composable
private fun AgendaPage(s: AppSettings, tagNames: List<String>, change: (AppSettings) -> Unit) {
    val skin = LocalSkin.current
    val f = s.agenda
    Label("Reach", TextRole.Body, bold = true)
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
        Label("Days back", TextRole.Detail, modifier = Modifier.width(90.dp))
        Stepper(f.daysBack, 0..MAX_AGENDA_REACH, "options-back") { change(s.copy(agenda = f.copy(daysBack = it))) }
    }
    Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
        Label("Days ahead", TextRole.Detail, modifier = Modifier.width(90.dp))
        Stepper(f.daysAhead, 0..MAX_AGENDA_REACH, "options-ahead") { change(s.copy(agenda = f.copy(daysAhead = it))) }
    }
    Label("Categories", TextRole.Body, bold = true)
    Label("Tick the categories to show. Nothing ticked shows them all.", TextRole.Small, skin.colors.faint)
    for (kind in AgendaKind.entries) {
        val cats = f.categories[kind] ?: AgendaCategories()
        fun set(n: AgendaCategories) = change(s.copy(agenda = f.copy(categories = f.categories + (kind to n))))
        Label(kind.label + if (cats.all) " (all)" else "", TextRole.Detail, bold = true)
        FlowRow(horizontalArrangement = Arrangement.spacedBy(skin.metrics.mDp)) {
            CheckLine("No category", cats.none, "options-cat-${kind.key}-none") { set(cats.copy(none = it)) }
            // Ticked names no longer in the store stay listed, so they can be unticked.
            val names = (tagNames + cats.tags.filter { t -> tagNames.none { it.equals(t, ignoreCase = true) } })
            for (name in names) {
                val on = cats.tags.any { it.equals(name, ignoreCase = true) }
                CheckLine(name, on, "options-cat-${kind.key}-$name") { tick ->
                    set(cats.copy(tags = if (tick) cats.tags + name else cats.tags.filterNot { it.equals(name, ignoreCase = true) }))
                }
            }
        }
    }
}

@Composable
private fun SyncPageOptions(s: AppSettings, change: (AppSettings) -> Unit) {
    CheckLine("Sync automatically", s.syncAutomatically, "options-sync-auto") { change(s.copy(syncAutomatically = it)) }
    Label(
        "About 5 seconds after you save a change, devices waiting for this computer sync it. " +
            "On the device, Automatic sync or Wait for computer keeps it waiting.",
        TextRole.Small, LocalSkin.current.colors.faint,
    )
}
