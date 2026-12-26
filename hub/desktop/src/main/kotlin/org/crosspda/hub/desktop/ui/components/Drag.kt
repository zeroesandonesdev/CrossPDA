package org.crosspda.hub.desktop.ui.components

import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.composed
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.layout.boundsInWindow
import androidx.compose.ui.layout.onGloballyPositioned

/**
 * Where a dragged row can be dropped (a Table's [RowDrag]): each target's
 * place in the window, kept while it is on screen. [hover] is the target
 * under the pointer during a drag, for drawing.
 */
class DropTargets<K> {
    private val places = HashMap<K, Rect>()
    var hover by mutableStateOf<K?>(null)

    fun at(p: Offset): K? = places.entries.firstOrNull { it.value.contains(p) }?.key

    internal fun place(key: K, r: Rect) {
        places[key] = r
    }

    internal fun forget(key: K) {
        places.remove(key)
        if (hover == key) hover = null
    }
}

/** Makes this a drop target for [key]. */
fun <K> Modifier.dropTarget(targets: DropTargets<K>, key: K): Modifier = composed {
    DisposableEffect(targets, key) { onDispose { targets.forget(key) } }
    onGloballyPositioned { targets.place(key, it.boundsInWindow()) }
}
