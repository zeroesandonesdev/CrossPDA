package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.ToolButton
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.components.MarkdownView
import org.crosspda.hub.desktop.ui.components.toggleCheckbox
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.RowScope
import androidx.compose.foundation.layout.fillMaxSize
import org.crosspda.hub.desktop.ui.components.ScrollPane
import androidx.compose.ui.Alignment
import androidx.compose.ui.platform.testTag
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateListOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.text.input.TextFieldValue
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.RecordId

/** How long typing must pause before the text is saved. */
const val SAVE_DELAY_MS = 1500L

/**
 * The title and the Markdown body. Typing is kept here and saved after a
 * pause ([SAVE_DELAY_MS]), when a field loses focus, and when the item is
 * left, so a log entry isn't written for every key. Only fields typed in are
 * saved (AppModel.saveText): a sync's change to another field is never
 * written back, and one to the body underneath typing ends in a conflict
 * note. Text from a sync replaces a field only when nothing typed in it is
 * unsaved and no save of it is on its way.
 */
@Composable
fun TextEditor(
    model: AppModel, item: Item, canEdit: Boolean = true,
    /** Non-zero: [item] is a series and the text is for only this date (saved to its changed copy). */
    occurrence: Int = 0,
    /**
     * Notes' View (design D9): the body rendered. A checkbox ticked there
     * changes only its mark and is saved at once, through the same save as
     * typing, so a sync's change meanwhile is handled the same way.
     */
    view: Boolean = false,
    /** Double-clicking the rendered text: switch to Edit. */
    onEditRequest: () -> Unit = {},
    /** A web link clicked in View. */
    onLink: (String) -> Unit = {},
    /** Above the title: the Notes info strip, told whether typing is still being saved. */
    header: @Composable ColumnScope.(saving: Boolean) -> Unit = {},
    /** At the title's right (View | Edit). */
    titleEnd: @Composable RowScope.() -> Unit = {},
    modifier: Modifier = Modifier,
) = key(item.id) {
    val p = LocalSkin.current.colors
    val scope = rememberCoroutineScope()
    val d = remember { Draft(item.id, item.title, item.body) }
    val dirty = d.title.text != d.expectedTitle || d.body.text != d.expectedBody

    val save = rememberUpdatedState {
        val t = d.title.text.takeIf { it != d.expectedTitle }
        val b = d.body.text.takeIf { it != d.expectedBody }
        if (t != null || b != null) {
            val bases = listOf(d.confirmedBody) + d.sentBodies
            t?.let { d.sentTitles += it }
            b?.let { d.sentBodies += it }
            // Once a copy for the date exists, saves go to it as an item of its own.
            val only = if (d.target == item.id) occurrence else 0
            val edit = TextEdit(d.target, t, b, bases, d.title.text, d.body.text, d.isPrivate, d.notebook, d.conflictNote, only)
            model.saveText(edit, moved = { d.target = it }) { r ->
                // Applied on the UI thread, which also writes these fields as the user types.
                scope.launch { d.landed(r, edit) }
            }
        }
    }
    // Kept while the item is shown: when a sync deletes it, the selection has already moved on.
    SideEffect {
        if (model.selected?.id == item.id) {
            d.isPrivate = model.selectedPrivate
            d.notebook = model.selectedNotebookId
        }
    }
    LaunchedEffect(item.title, item.body, d.sentTitles.size + d.sentBodies.size) { d.adopt(item.title, item.body) }
    LaunchedEffect(d.title.text, d.body.text) {
        delay(SAVE_DELAY_MS)
        save.value()
    }
    DisposableEffect(Unit) { onDispose { save.value() } }
    // Leaving Edit saves what was typed now, not after the pause.
    LaunchedEffect(view) { if (view) save.value() }

    val editable = model.editable && canEdit
    val saving = dirty || d.sentTitles.isNotEmpty() || d.sentBodies.isNotEmpty()
    // The body takes the height the strip, the title and the Markdown buttons leave, and scrolls by itself.
    BoxWithConstraints(modifier.fillMaxSize()) {
        // The header (strip, notices, link search) takes at most this share of the height and scrolls past it, so the body keeps the rest.
        val headerMax = maxHeight * HEADER_SHARE
        Column(Modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(8.dp)) {
            ScrollPane(Modifier.fillMaxWidth().heightIn(max = headerMax).testTag("note-header"), verticalArrangement = Arrangement.spacedBy(8.dp)) {
                header(saving)
            }
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                Box(Modifier.weight(1f)) {
                    if (view) {
                        Label(d.title.text.ifEmpty { "(untitled)" }, TextRole.EditorTitle, if (d.title.text.isEmpty()) p.faint else p.text, tag = "view-title")
                    } else {
                        TextBox(
                            d.title, { d.title = it }, "title", Modifier.fillMaxWidth(), placeholder = "Title", enabled = editable,
                            role = TextRole.EditorTitle, framed = false, fieldModifier = Modifier.onFocusChanged { if (!it.isFocused) save.value() },
                        )
                    }
                }
                titleEnd()
            }
            if (view) {
                ScrollPane(Modifier.weight(1f).fillMaxWidth().testTag("note-view-pane")) {
                    MarkdownView(
                        d.body.text, "note-view",
                        onToggle = if (!editable) null else { at ->
                            d.body = TextFieldValue(toggleCheckbox(d.body.text, at))
                            save.value()
                        },
                        onDoubleClick = onEditRequest,
                        onLink = onLink,
                        modifier = Modifier.fillMaxWidth().padding(8.dp),
                    )
                }
                return@Column
            }
            Row(horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                ToolButton("Bold", "tool-bold", editable) { d.body = toggleBold(d.body) }
                ToolButton("Heading", "tool-heading", editable) { d.body = toggleLinePrefix(d.body, "# ") }
                ToolButton("List", "tool-list", editable) { d.body = toggleLinePrefix(d.body, "- ") }
                ToolButton("Checkbox", "tool-checkbox", editable) { d.body = toggleLinePrefix(d.body, "- [ ] ") }
            }
            TextBox(
                d.body, { d.body = it }, "body", Modifier.fillMaxWidth().weight(1f), enabled = editable, singleLine = false,
                role = TextRole.Editor, classicPadding = 8.dp, visualTransformation = MarkdownStyle(p.link, p.faint),
                fieldModifier = Modifier.onFocusChanged { if (!it.isFocused) save.value() }, fillHeight = true,
            )
        }
    }
}

/** The most of the editor's height its header (the Notes strip) takes before it scrolls. */
private const val HEADER_SHARE = 0.5f

/**
 * The editor's text and what it knows of the store's: [confirmedTitle] /
 * [confirmedBody] are the store's text as of the last save that landed (or
 * a sync's text taken in), and [sentTitles] / [sentBodies] the saves still
 * on their way, in order. A field is unsaved when it differs from the last
 * one sent, else the confirmed one.
 */
private class Draft(id: RecordId, title: String, body: String) {
    /** The item saves go to: a note made again replaces a deleted one (set at once, from the save's thread). */
    @Volatile var target: RecordId = id
    /** The item's privacy (its own or its series') and notebook, for a note made again. */
    var isPrivate = false
    var notebook = RecordId.ZERO
    /** The conflict note this draft's typing went into, while the user types on over the synced text. */
    var conflictNote: RecordId? = null
    var title by mutableStateOf(TextFieldValue(title))
    var body by mutableStateOf(TextFieldValue(body))
    var confirmedTitle by mutableStateOf(title)
    var confirmedBody by mutableStateOf(body)
    val sentTitles = mutableStateListOf<String>()
    val sentBodies = mutableStateListOf<String>()
    val expectedTitle: String get() = sentTitles.lastOrNull() ?: confirmedTitle
    val expectedBody: String get() = sentBodies.lastOrNull() ?: confirmedBody

    /** Takes a sync's text into each field with nothing unsaved and no save on its way. */
    fun adopt(storeTitle: String, storeBody: String) {
        if (sentTitles.isEmpty() && title.text == confirmedTitle && storeTitle != confirmedTitle) {
            title = TextFieldValue(storeTitle)
            confirmedTitle = storeTitle
        }
        if (sentBodies.isEmpty() && body.text == confirmedBody && storeBody != confirmedBody) {
            body = TextFieldValue(storeBody)
            confirmedBody = storeBody
        }
    }

    fun landed(r: TextSave, e: TextEdit) {
        e.title?.let { sentTitles.remove(it) }
        e.body?.let { sentBodies.remove(it) }
        when (r) {
            // Not written: the field falls back to the confirmed text, so it shows as unsaved and is sent again.
            is TextSave.Failed -> {}
            is TextSave.Saved -> {
                if (e.title != null) confirmedTitle = r.title
                if (e.body != null) {
                    r.conflictNote?.let { conflictNote = it }
                    if (r.body == e.body) {
                        confirmedBody = r.body
                    } else if (body.text == e.body && sentBodies.isEmpty()) {
                        // A conflict: the typed text is in the note, so show the synced text; typing from here starts afresh.
                        body = TextFieldValue(r.body)
                        confirmedBody = r.body
                        conflictNote = null
                    }
                    // A conflict with more typed since: the confirmed text stays the old one, so the next
                    // save of this field goes to a conflict note too and never overwrites the synced text.
                }
            }
            is TextSave.Recreated -> {
                confirmedTitle = e.screenTitle
                confirmedBody = e.screenBody
            }
        }
    }
}
