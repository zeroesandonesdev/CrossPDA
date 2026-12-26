package org.crosspda.hub.desktop.ui.layouts

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.width
import androidx.compose.runtime.Composable
import androidx.compose.runtime.key
import androidx.compose.ui.Modifier
import androidx.compose.ui.unit.dp

// Layouts (design D4): a screen is a list of panel slots side by side. Adding
// or moving a panel changes the list in one place; panels never position
// themselves. Layouts live in code only; skin files can't change them (D5).

/** One column of a screen: a panel [id], either a fixed width or a share of what is left. */
sealed interface Slot {
    val id: String

    data class Fixed(override val id: String, val widthDp: Float) : Slot
    data class Fill(override val id: String, val weight: Float = 1f) : Slot
}

/** Lays out [slots] left to right, drawing each with [panel]. Slots whose [visible] is false are left out. */
@Composable
fun Columns(slots: List<Slot>, modifier: Modifier = Modifier, visible: (String) -> Boolean = { true }, panel: @Composable (String) -> Unit) {
    Row(modifier.fillMaxSize()) {
        for (slot in slots) {
            if (!visible(slot.id)) continue
            val m = when (slot) {
                is Slot.Fixed -> Modifier.width(slot.widthDp.dp).fillMaxHeight()
                is Slot.Fill -> Modifier.weight(slot.weight).fillMaxHeight()
            }
            // Keyed by panel: a panel's state goes with it when a screen changes.
            key(slot.id) { Box(m) { panel(slot.id) } }
        }
    }
}
