package org.crosspda.hub.desktop.ui.components

import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberUpdatedState
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.input.pointer.PointerEventType
import androidx.compose.ui.input.pointer.isPrimaryPressed
import androidx.compose.ui.input.pointer.pointerInput

/**
 * One click calls [onClick], a double click then calls [onDouble]. The press
 * is taken, so a box under this one (a calendar day under an event) doesn't
 * also see it; a press a child took (a checkbox) is left alone.
 */
fun Modifier.clicks(onClick: () -> Unit, onDouble: () -> Unit = {}): Modifier = composed {
    val click by rememberUpdatedState(onClick)
    val double by rememberUpdatedState(onDouble)
    val counter = remember { DoubleClick() }
    pointerInput(Unit) {
        awaitPointerEventScope {
            while (true) {
                val ev = awaitPointerEvent()
                if (ev.type != PointerEventType.Press) continue
                val isDouble = counter.press(ev)
                val change = ev.changes.first()
                if (change.isConsumed || !ev.buttons.isPrimaryPressed) continue
                change.consume()
                click()
                if (isDouble) double()
            }
        }
    }
}
