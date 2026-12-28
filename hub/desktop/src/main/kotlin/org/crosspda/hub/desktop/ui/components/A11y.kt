package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.PointerEventPass
import androidx.compose.ui.input.key.onPreviewKeyEvent
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.RectangleShape
import androidx.compose.ui.graphics.Shape
import androidx.compose.ui.graphics.drawOutline
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin

// Keyboard focus (redesign 15.11): a control reached with Tab shows a 2 dp
// outline in the text colour (at least 3:1 on every background the skins
// use), rounded in Native and square in Classic. The outline shows only
// while the keyboard is in use: after a key, until the next pointer press,
// so focus put back in code after a mouse pick (a dropdown's button) shows
// none.

/** Whether the keyboard or the pointer was used last, one per window ([LocalInputMode]). */
class InputMode {
    /** True after a key event, false after a pointer press. */
    var keyboard by mutableStateOf(false)
}

/** The window's [InputMode], given at its root; parts shown without a window share a default that only popups move. */
val LocalInputMode = staticCompositionLocalOf { InputMode() }

/**
 * Put on a window's root (and a popup's, which gets its own events): a key
 * event anywhere under it means the keyboard is in use, a pointer press
 * means it isn't. Neither is consumed.
 */
fun Modifier.trackInputMode(mode: InputMode): Modifier = this
    .onPreviewKeyEvent { mode.keyboard = true; false }
    .pointerInput(mode) {
        awaitPointerEventScope {
            while (true) {
                val e = awaitPointerEvent(PointerEventPass.Initial)
                if (e.type == PointerEventType.Press) mode.keyboard = false
            }
        }
    }

/** The focus outline's width. */
private const val OUTLINE_WIDTH = 2f

/**
 * The keyboard focus outline around the control this is put before (its
 * clickable or focusable comes after it in the chain): drawn over the
 * control while it has the focus, in [shape] (by default the skin's small
 * corner in Native, square in Classic), and only while the keyboard is in
 * use ([InputMode]).
 */
@Composable
fun Modifier.focusOutline(shape: Shape? = null): Modifier {
    val skin = LocalSkin.current
    var focused by remember { mutableStateOf(false) }
    val outline = shape ?: if (skin.fluent) RoundedCornerShape(skin.metrics.cornerSmallDp) else RectangleShape
    val color = skin.colors.text
    val mode = LocalInputMode.current
    return this.onFocusChanged { focused = it.isFocused }.drawWithContent {
        drawContent()
        if (focused && mode.keyboard) {
            val w = OUTLINE_WIDTH.dp.toPx()
            drawOutline(outline.createOutline(size, layoutDirection, this), color, style = Stroke(w))
        }
    }
}
