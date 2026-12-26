package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.focusable
import androidx.compose.ui.focus.focusProperties
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.ui.focus.focusRequester
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.gestures.detectTapGestures
import androidx.compose.runtime.Composable
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.focus.onFocusChanged
import kotlinx.coroutines.delay
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.runtime.rememberCoroutineScope
import kotlinx.coroutines.launch
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.semantics.onClick
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.unit.dp

/** A bordered button that does nothing while [enabled] is false. */
@Composable
fun ActionButton(label: String, tag: String, enabled: Boolean = true, selected: Boolean = false, onClick: () -> Unit) {
    val p = LocalSkin.current.colors
    Box(
        Modifier.border(1.dp, if (enabled) p.secondary else p.divider)
            .background(if (selected) p.selected else androidx.compose.ui.graphics.Color.Transparent)
            .clickable(enabled = enabled, onClick = onClick).padding(horizontal = 10.dp, vertical = 4.dp).testTag(tag),
    ) {
        Label(label, TextRole.Detail, if (enabled) p.text else p.faint)
    }
}

/**
 * A toolbar button that never takes focus, so the text field keeps its
 * selection (a focusable button would collapse it before the click lands).
 */
@Composable
fun ToolButton(label: String, tag: String, enabled: Boolean, onClick: () -> Unit) {
    val p = LocalSkin.current.colors
    val action by rememberUpdatedState(onClick)
    Box(
        Modifier.border(1.dp, if (enabled) p.secondary else p.divider)
            .pointerInput(enabled) { if (enabled) detectTapGestures { action() } }
            .semantics { if (enabled) onClick { action(); true } }
            .padding(horizontal = 10.dp, vertical = 4.dp).testTag(tag),
    ) {
        Label(label, TextRole.Detail, if (enabled) p.text else p.faint)
    }
}

/** A one-line text box; Enter calls [onSubmit]. */
@Composable
fun TextInput(
    value: String, onChange: (String) -> Unit, tag: String, modifier: Modifier = Modifier, placeholder: String = "",
    enabled: Boolean = true, onSubmit: () -> Unit = {},
) {
    val p = LocalSkin.current.colors
    Box(modifier.border(1.dp, p.divider).padding(horizontal = 6.dp, vertical = 4.dp)) {
        if (value.isEmpty() && placeholder.isNotEmpty()) Label(placeholder, TextRole.Detail, p.faint)
        BasicTextField(
            value, onChange, singleLine = true, readOnly = !enabled,
            textStyle = LocalSkin.current.style(TextRole.Detail, p.text), cursorBrush = SolidColor(p.text),
            modifier = Modifier.width(220.dp).testTag(tag).onPreviewKeyEvent {
                if (it.type == KeyEventType.KeyDown && (it.key == Key.Enter || it.key == Key.NumPadEnter)) {
                    if (enabled) onSubmit()
                    true
                } else {
                    false
                }
            },
        )
    }
}

/** A tick box with a label; clicking either toggles it. */
@Composable
fun TickBox(checked: Boolean, label: String, tag: String, enabled: Boolean = true, onToggle: () -> Unit) {
    val p = LocalSkin.current.colors
    Row(Modifier.clickable(enabled = enabled, onClick = onToggle).padding(vertical = 2.dp).testTag(tag), verticalAlignment = Alignment.CenterVertically) {
        Box(Modifier.size(16.dp).border(1.dp, if (enabled) p.secondary else p.divider), contentAlignment = Alignment.Center) {
            if (checked) Label("✓", TextRole.Small)
        }
        Spacer(Modifier.width(6.dp))
        Label(label, TextRole.Body, if (checked) p.faint else p.text)
    }
}

/**
 * A one-line field saved after a pause in typing ([SAVE_DELAY_MS]), on
 * Enter, when it loses focus and when it goes away (the item left). [save]
 * gets the text the store held as far as this field knows (`was`: the last
 * text sent, else the store's text typing started from), the typed text, and
 * a callback for the result (null: saved, else why not). It is called only
 * when the typed text differs from `was`, so a sync's change is never
 * written back unless the user typed here; text differing only in spaces at
 * the ends is nothing to save (the store trims). A new store value is taken
 * in while nothing typed is unsaved. A refused save keeps the text, marked
 * "Not saved" until a later save lands or the text is typed back, and is
 * sent again on the next pause, Enter or focus loss, but not as the field
 * goes away. Callers key it by item (and row).
 */
@Composable
fun SavedLine(
    value: String, tag: String, enabled: Boolean, placeholder: String = "",
    save: (was: String, typed: String, done: (String?) -> Unit) -> Unit,
) {
    val scope = rememberCoroutineScope()
    var typed by remember { mutableStateOf(value) }
    /** The store's text as this field last knew it. */
    var base by remember { mutableStateOf(value) }
    /** The text last sent, until its save reports back. */
    var pending by remember { mutableStateOf<String?>(null) }
    /** Why the last save was refused, and the text it was for, until one lands or the text goes back. */
    var refused by remember { mutableStateOf<String?>(null) }
    var refusedText by remember { mutableStateOf<String?>(null) }
    LaunchedEffect(value) {
        when {
            // A save is still on its way: the next one counts from it, whatever landed meanwhile.
            pending != null -> {}
            typed.trim() == base.trim() || typed.trim() == value -> {
                typed = value
                base = value
            }
            // Else a sync changed it under unsaved typing: the starting text stays as `was`.
        }
    }
    // The store trims what it saves, so spaces alone are nothing to save.
    val saveNow = rememberUpdatedState { leaving: Boolean ->
        val was = pending ?: base
        // A refused text sent again as the field goes away would fail again, under the next item.
        val hopeless = leaving && refused != null && typed == refusedText
        if (typed.trim() != was.trim() && !hopeless) {
            val text = typed
            pending = text
            save(was, text) { why ->
                scope.launch {
                    if (pending != text) return@launch
                    pending = null
                    if (why == null) {
                        // Saved, or nothing to write: the store holds the trimmed text either way.
                        base = text.trim()
                        refused = null
                        refusedText = null
                    } else {
                        refused = why
                        refusedText = text
                    }
                }
            }
        }
    }
    LaunchedEffect(typed) {
        // Typed back to the stored text: nothing is unsaved any more.
        if (typed.trim() == (pending ?: base).trim()) {
            refused = null
            refusedText = null
        }
        delay(SAVE_DELAY_MS)
        saveNow.value(false)
    }
    DisposableEffect(Unit) { onDispose { saveNow.value(true) } }
    var hadFocus by remember { mutableStateOf(false) }
    Column {
        TextInput(
            typed, { typed = it }, tag, placeholder = placeholder, enabled = enabled, onSubmit = { saveNow.value(false) },
            modifier = Modifier.onFocusChanged {
                if (hadFocus && !it.hasFocus) saveNow.value(false)
                hadFocus = it.hasFocus
            },
        )
        refused?.let { why -> Box(Modifier.testTag("$tag-unsaved")) { Label("Not saved: $why", TextRole.Small, LocalSkin.current.colors.secondary) } }
    }
}

/**
 * A value typed and set with Enter or Set, checked by [parse]. A new value
 * from the store (a sync) replaces the box only while nothing half-typed is in it.
 */
@Composable
fun ValueBox(value: String, tag: String, placeholder: String, enabled: Boolean, badText: String, parse: (String) -> Int?, set: (Int) -> Unit) {
    val p = LocalSkin.current.colors
    var typed by remember { mutableStateOf(value) }
    var shown by remember { mutableStateOf(value) }
    var bad by remember { mutableStateOf(false) }
    LaunchedEffect(value) {
        if (typed == shown) typed = value
        shown = value
    }
    val submit = {
        val v = parse(typed)
        if (v == null) bad = true else set(v)
    }
    Column {
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
            TextInput(typed, { typed = it; bad = false }, tag, placeholder = placeholder, enabled = enabled, onSubmit = submit)
            ActionButton("Set", "$tag-set", enabled && typed != shown, onClick = submit)
        }
        if (bad) Label(badText, TextRole.Small, p.secondary)
    }
}
