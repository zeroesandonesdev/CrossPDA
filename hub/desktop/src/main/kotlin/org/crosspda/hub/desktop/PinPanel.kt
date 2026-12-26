package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.ModalScrim
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.BasicTextField
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.input.key.KeyEventType
import androidx.compose.ui.input.key.key
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.key.type
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import org.crosspda.hub.store.Pin

/** Which PIN dialog is open (the device's togglePrivate and choosePin flows). */
enum class PinDialog { Show, New, Choose, Change, Remove }

/** The sidebar's "Private: shown / hidden" and "PIN: On / Off" rows. */
@Composable
fun PrivacyRows(model: AppModel, open: (PinDialog) -> Unit) {
    val p = LocalSkin.current.colors
    val privateLabel = "Private: " + if (model.privateShown) "shown" else "hidden"
    SidebarButton(privateLabel, "private-toggle") {
        when {
            !model.pinSet -> {} // no PIN: always shown, as on the device
            model.privateShown -> model.hidePrivate()
            else -> open(PinDialog.Show)
        }
    }
    SidebarButton("PIN: " + if (model.pinSet) "On" else "Off", "pin-row") {
        open(if (model.pinSet) PinDialog.Choose else PinDialog.New)
    }
    if (model.pinUnreadable) Label("The PIN can't be read; change or remove it", TextRole.Small, p.secondary)
}

@Composable
private fun SidebarButton(text: String, tag: String, onClick: () -> Unit) {
    Box(Modifier.padding(vertical = 2.dp)) { ActionButton(text, tag, onClick = onClick) }
}

/** The PIN dialog over the window; [close] when done or cancelled. */
@Composable
fun PinDialogBox(model: AppModel, dialog: PinDialog, switchTo: (PinDialog) -> Unit, close: () -> Unit) {
    val p = LocalSkin.current.colors
    val scope = rememberCoroutineScope()
    var current by remember(dialog) { mutableStateOf("") }
    var first by remember(dialog) { mutableStateOf("") }
    var second by remember(dialog) { mutableStateOf("") }
    var message by remember(dialog) { mutableStateOf<String?>(null) }
    var busy by remember(dialog) { mutableStateOf(false) }
    // Results come from the store's worker; they're applied on the UI thread.
    val finish: (PinResult) -> Unit = { r ->
        scope.launch {
            busy = false
            if (r == PinResult.SavedOldCopyLeft) {
                // Area 13 holds the new PIN and wins; only the old area 7 copy is left behind.
                model.notice("PIN changed (an old copy in this store's settings couldn't be removed)")
                close()
            } else if (r == PinResult.Ok) close() else {
                message = when (r) {
                    PinResult.Wrong -> "Wrong PIN"
                    PinResult.Wait -> "Too many wrong tries: wait and try again"
                    PinResult.Invalid -> "A PIN is ${Pin.MIN_DIGITS} to ${Pin.MAX_DIGITS} digits"
                    PinResult.Differ -> "PINs don't match"
                    PinResult.Changed -> if (dialog == PinDialog.Show) "The PIN changed on another copy: enter the new one" else "Not saved: the PIN changed on another copy"
                    else -> "PIN not saved"
                }
                current = ""
                if (r != PinResult.Wrong && r != PinResult.Wait) {
                    first = ""
                    second = ""
                }
            }
        }
    }
    val needsCurrent = !model.pinUnreadable
    val submit: () -> Unit = {
        if (!busy) {
            busy = true
            message = null
            when (dialog) {
                PinDialog.Show -> model.showPrivate(current, finish)
                PinDialog.New -> model.setPin(null, first, second, finish)
                PinDialog.Change -> model.setPin(current, first, second, finish)
                PinDialog.Remove -> model.removePin(current, finish)
                PinDialog.Choose -> busy = false
            }
        }
    }
    ModalScrim {
        Column(
            Modifier.width(360.dp).background(p.background).border(1.dp, p.secondary).padding(20.dp).testTag("pin-dialog"),
            verticalArrangement = Arrangement.spacedBy(10.dp),
        ) {
            when (dialog) {
                PinDialog.Show -> {
                    Label("Show private items", TextRole.Title, bold = true)
                    PinField("PIN", current, { current = it }, "pin-current", submit)
                }
                PinDialog.New -> {
                    Label("New PIN", TextRole.Title, bold = true)
                    Label("Private items are then hidden until the PIN is entered, here and on every paired copy after a sync.", TextRole.Detail, p.secondary)
                    PinField("New PIN", first, { first = it }, "pin-new", submit)
                    PinField("Confirm", second, { second = it }, "pin-confirm", submit)
                }
                PinDialog.Choose -> {
                    Label("PIN", TextRole.Title, bold = true)
                    Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                        ActionButton("Change", "pin-change") { switchTo(PinDialog.Change) }
                        ActionButton("Remove", "pin-remove") { switchTo(PinDialog.Remove) }
                    }
                }
                PinDialog.Change -> {
                    Label("Change PIN", TextRole.Title, bold = true)
                    if (needsCurrent) PinField("Current PIN", current, { current = it }, "pin-current", submit)
                    PinField("New PIN", first, { first = it }, "pin-new", submit)
                    PinField("Confirm", second, { second = it }, "pin-confirm", submit)
                }
                PinDialog.Remove -> {
                    Label("Remove PIN", TextRole.Title, bold = true)
                    Label("Private items are then shown on every paired copy after a sync.", TextRole.Detail, p.secondary)
                    if (needsCurrent) PinField("Current PIN", current, { current = it }, "pin-current", submit)
                }
            }
            message?.let { Box(Modifier.testTag("pin-message").semantics(mergeDescendants = true) {}) { Label(it, TextRole.Detail, p.secondary) } }
            Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                if (dialog != PinDialog.Choose) ActionButton(if (dialog == PinDialog.Remove) "Remove" else "OK", "pin-ok", enabled = !busy, onClick = submit)
                ActionButton("Cancel", "pin-cancel", onClick = close)
            }
        }
    }
}

/** A masked field taking digits only, up to [Pin.MAX_DIGITS]. */
@Composable
private fun PinField(label: String, value: String, onChange: (String) -> Unit, tag: String, onSubmit: () -> Unit) {
    val p = LocalSkin.current.colors
    Column(verticalArrangement = Arrangement.spacedBy(2.dp)) {
        Label(label, TextRole.Detail, p.secondary)
        Box(Modifier.border(1.dp, p.divider).padding(horizontal = 6.dp, vertical = 4.dp)) {
            BasicTextField(
                value, { typed -> onChange(typed.filter { it in '0'..'9' }.take(Pin.MAX_DIGITS)) },
                singleLine = true, visualTransformation = PasswordVisualTransformation(),
                keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.NumberPassword),
                textStyle = LocalSkin.current.style(TextRole.Body, p.text), cursorBrush = SolidColor(p.text),
                modifier = Modifier.width(200.dp).testTag(tag).onPreviewKeyEvent {
                    if (it.type == KeyEventType.KeyDown && (it.key == Key.Enter || it.key == Key.NumPadEnter)) {
                        onSubmit()
                        true
                    } else {
                        false
                    }
                },
            )
        }
    }
}
