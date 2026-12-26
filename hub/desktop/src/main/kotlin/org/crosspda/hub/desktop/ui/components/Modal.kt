package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.background
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.focusProperties
import androidx.compose.ui.focus.focusRequester
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.platform.testTag
import org.crosspda.hub.desktop.ui.skin.LocalSkin

/**
 * The dimmed layer under a dialog. It is hit by every click and scroll the
 * dialog doesn't take, so nothing under it can be clicked while it is open; it
 * takes the keyboard focus from the editor, and Tab moves only between the
 * dialog's own controls. [onPreviewKey] sees every key pressed inside it.
 */
@Composable
fun ModalScrim(
    onPreviewKey: (androidx.compose.ui.input.key.KeyEvent) -> Boolean = { false },
    /** A change takes the focus back to the dialog (after a nested question closes). */
    refocus: Any? = Unit,
    content: @Composable androidx.compose.foundation.layout.BoxScope.() -> Unit,
) {
    val focus = remember { androidx.compose.ui.focus.FocusRequester() }
    LaunchedEffect(refocus) { focus.requestFocus() }
    Box(
        Modifier.fillMaxSize().background(LocalSkin.current.colors.scrim)
            // A pointer target over the whole window: hit first, so nothing under it gets the event.
            .pointerInput(Unit) { awaitPointerEventScope { while (true) awaitPointerEvent() } }
            // Focus never leaves the group: Tab past the last control stays in the dialog.
            .focusProperties { onExit = { cancelFocusChange() } }.focusGroup()
            // Keys the dialog handles (Escape) wherever the focus is inside it.
            .onPreviewKeyEvent(onPreviewKey),
        contentAlignment = Alignment.Center,
    ) {
        // Holds the focus taken from the editor until Tab moves it to a control.
        Box(Modifier.matchParentSize().focusRequester(focus).focusable().testTag("modal-focus"))
        content()
    }
}
