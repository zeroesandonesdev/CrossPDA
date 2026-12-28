package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.ui.unit.dp
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.background
import androidx.compose.foundation.focusGroup
import androidx.compose.foundation.focusable
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.withFrameNanos
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.FocusDirection
import androidx.compose.ui.focus.FocusRequester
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
    /**
     * Where the focus goes when the dialog opens and comes back (the title
     * box), and where Tab past the last control goes. Null: an empty box
     * holds the focus until Tab moves it to a control.
     */
    initialFocus: FocusRequester? = null,
    /** A box that takes the focus in place of [initialFocus] when given (a field with a problem). */
    focusFirst: () -> FocusRequester? = { null },
    content: @Composable androidx.compose.foundation.layout.BoxScope.() -> Unit,
) {
    val focus = remember { FocusRequester() }
    // The empty box is a stop only while it holds the focus in place of [initialFocus].
    var boxStop by remember { mutableStateOf(initialFocus == null) }
    LaunchedEffect(refocus) {
        if (initialFocus == null) {
            focus.requestFocus()
            return@LaunchedEffect
        }
        // A frame first: a dialog's body is laid out (and its title box attached) after this composition.
        withFrameNanos { }
        val first = focusFirst()
        if (first != null && runCatching { first.requestFocus(FocusDirection.Enter) }.getOrDefault(false)) return@LaunchedEffect
        if (initialFocus.requestFocus(FocusDirection.Enter)) return@LaunchedEffect
        // Not attached (a tab not shown): the empty box.
        boxStop = true
        withFrameNanos { }
        focus.requestFocus()
    }
    Box(
        Modifier.fillMaxSize().background(LocalSkin.current.colors.scrim)
            // A pointer target over the whole window: hit first, so nothing under it gets the event.
            .pointerInput(Unit) { awaitPointerEventScope { while (true) awaitPointerEvent() } }
            // Focus never leaves the group: Tab past the last control goes back to the first
            // one ([initialFocus]), or stays in the dialog.
            .focusProperties {
                onExit = {
                    cancelFocusChange()
                    if (initialFocus != null && requestedFocusDirection == FocusDirection.Next) runCatching { initialFocus.requestFocus() }
                }
            }.focusGroup()
            // Keys the dialog handles (Escape) wherever the focus is inside it.
            .onPreviewKeyEvent(onPreviewKey),
        contentAlignment = Alignment.Center,
    ) {
        // Holds the focus taken from the editor until Tab moves it to a control (no Tab stop with [initialFocus]).
        Box(
            Modifier.matchParentSize().focusRequester(focus).focusProperties { canFocus = boxStop }
                .focusable().testTag("modal-focus"),
        )
        content()
    }
}

/** A device's or a job's state as a small round mark in [color] (the text beside it says the state). */
@Composable
fun StatusDot(color: androidx.compose.ui.graphics.Color, tag: String? = null) {
    val size = LocalSkin.current.metrics.mDp
    Box(
        Modifier.size(size).background(color, androidx.compose.foundation.shape.CircleShape)
            .then(if (tag != null) Modifier.testTag(tag) else Modifier),
    )
}

/** A 1 dp line across, in the divider colour, between rows of a section. */
@Composable
fun RowRule() {
    Box(Modifier.fillMaxWidth().height(1.dp).background(LocalSkin.current.colors.divider))
}
