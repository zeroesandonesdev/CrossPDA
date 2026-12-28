package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.components.DialogWindow
import org.crosspda.hub.desktop.ui.components.SMALL_DIALOG_WIDTH
import org.crosspda.hub.desktop.ui.components.DIALOG_BUTTON_MIN_WIDTH
import org.crosspda.hub.desktop.ui.components.ActionLink
import org.crosspda.hub.desktop.ui.components.FieldRow
import org.crosspda.hub.desktop.ui.components.MessageBar
import org.crosspda.hub.desktop.ui.components.MessageKind
import androidx.compose.ui.focus.FocusRequester
import androidx.compose.runtime.key
import org.crosspda.hub.desktop.ui.components.TextBox
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.text.input.PasswordVisualTransformation
import androidx.compose.ui.unit.dp
import kotlinx.coroutines.launch
import org.crosspda.hub.store.Pin

/** Which PIN dialog is open (the device's togglePrivate and choosePin flows). */
enum class PinDialog { Show, New, Choose, Change, Remove }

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
    val first_ = remember(dialog) { FocusRequester() }
    val title = when (dialog) {
        PinDialog.Show -> "Show private items"
        PinDialog.New -> "New PIN"
        PinDialog.Choose -> "PIN"
        PinDialog.Change -> "Change PIN"
        PinDialog.Remove -> "Remove PIN"
    }
    // A fresh card for each step, so the focus starts in its first field.
    key(dialog) {
        DialogWindow(
            title = title,
            tag = "pin-dialog",
            onClose = close,
            width = SMALL_DIALOG_WIDTH.dp,
            initialFocus = first_.takeIf { dialog != PinDialog.Choose && (dialog != PinDialog.Remove || needsCurrent) },
            message = { message?.let { MessageBar(it, "pin-message", MessageKind.Problem) } },
            footerEnd = {
                ActionLink("Cancel", "pin-cancel", close, minWidth = DIALOG_BUTTON_MIN_WIDTH.dp)
                if (dialog != PinDialog.Choose) {
                    // Remove is destructive, so not the accent button.
                    ActionLink(if (dialog == PinDialog.Remove) "Remove" else "OK", "pin-ok", submit, enabled = !busy, primary = dialog != PinDialog.Remove, minWidth = DIALOG_BUTTON_MIN_WIDTH.dp)
                }
            },
        ) {
            when (dialog) {
                PinDialog.Show -> {
                    if (model.pinUnreadable) Label("The PIN can't be read; change or remove it (Tools, PIN\u2026)", TextRole.Detail, p.secondary, tag = "pin-unreadable")
                    PinField("PIN", current, { current = it }, "pin-current", submit, first_)
                }
                PinDialog.New -> {
                    Label("Private items are then hidden until the PIN is entered, here and on every paired copy after a sync.", TextRole.Detail, p.secondary)
                    PinField("New PIN", first, { first = it }, "pin-new", submit, first_)
                    PinField("Confirm", second, { second = it }, "pin-confirm", submit)
                }
                PinDialog.Choose -> {
                    if (model.pinUnreadable) Label("The PIN can't be read; change or remove it", TextRole.Detail, p.secondary, tag = "pin-unreadable")
                    Row(horizontalArrangement = Arrangement.spacedBy(LocalSkin.current.metrics.mDp)) {
                        ActionLink("Change", "pin-change", { switchTo(PinDialog.Change) })
                        ActionLink("Remove", "pin-remove", { switchTo(PinDialog.Remove) })
                    }
                }
                PinDialog.Change -> {
                    if (needsCurrent) PinField("Current PIN", current, { current = it }, "pin-current", submit, first_)
                    PinField("New PIN", first, { first = it }, "pin-new", submit, if (needsCurrent) null else first_)
                    PinField("Confirm", second, { second = it }, "pin-confirm", submit)
                }
                PinDialog.Remove -> {
                    Label("Private items are then shown on every paired copy after a sync.", TextRole.Detail, p.secondary)
                    if (needsCurrent) PinField("Current PIN", current, { current = it }, "pin-current", submit, first_)
                }
            }
        }
    }
}

/** A PIN box's width: 200 dp of text plus the box's padding. */
private const val PIN_FIELD_WIDTH = 212f

/** A masked field taking digits only, up to [Pin.MAX_DIGITS], in a [FieldRow] named [label]. */
@Composable
private fun PinField(label: String, value: String, onChange: (String) -> Unit, tag: String, onSubmit: () -> Unit, focus: FocusRequester? = null) {
    FieldRow(label) {
        TextBox(
            value, { typed -> onChange(typed.filter { it in '0'..'9' }.take(Pin.MAX_DIGITS)) }, tag, Modifier.width(PIN_FIELD_WIDTH.dp),
            role = TextRole.Body, visualTransformation = PasswordVisualTransformation(),
            keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.NumberPassword), onSubmit = onSubmit,
            focusRequester = focus,
        )
    }
}
