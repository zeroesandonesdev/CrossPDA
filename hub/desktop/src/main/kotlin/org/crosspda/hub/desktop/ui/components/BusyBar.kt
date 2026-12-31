package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.height
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin

/**
 * A striped bar: work under way, amount unknown. It doesn't move, so it
 * never keeps the window (or a UI test) from going idle.
 */
@Composable
fun BusyBar(modifier: Modifier = Modifier) {
    val c = LocalSkin.current.colors
    Canvas(modifier.height(6.dp).testTag("busy-bar")) {
        drawRect(c.accentSoft)
        val stripe = 8.dp.toPx()
        var x = 0f
        while (x < size.width) {
            drawRect(c.accent, Offset(x, 0f), Size(minOf(stripe, size.width - x), size.height))
            x += stripe * 2
        }
    }
}

/** A bar filled to [percent] (0-100): work under way, amount known (a firmware write). */
@Composable
fun ProgressBar(percent: Int, modifier: Modifier = Modifier) {
    val c = LocalSkin.current.colors
    val part = percent.coerceIn(0, 100) / 100f
    Canvas(modifier.height(6.dp).testTag("progress-bar")) {
        drawRect(c.accentSoft)
        drawRect(c.accent, Offset.Zero, Size(size.width * part, size.height))
    }
}
