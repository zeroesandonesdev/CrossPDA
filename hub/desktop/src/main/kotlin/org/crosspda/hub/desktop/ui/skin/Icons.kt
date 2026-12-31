package org.crosspda.hub.desktop.ui.skin

import androidx.compose.foundation.Image
import androidx.compose.foundation.layout.size
import androidx.compose.runtime.Composable
import androidx.compose.runtime.remember
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.ColorFilter
import androidx.compose.ui.graphics.SolidColor
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.StrokeJoin
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.painter.BitmapPainter
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.graphics.vector.PathBuilder
import androidx.compose.ui.graphics.vector.path
import androidx.compose.ui.graphics.vector.rememberVectorPainter
import androidx.compose.ui.unit.dp

// CrossPDA's own line icons (design D16): drawn here on a 24-unit grid, no
// third-party artwork. A user skin may replace any of them with an SVG file.

/** Every icon the app draws. The name (lower case) is the SVG file name in a skin folder. */
enum class IconId {
    Agenda, Calendar, Contacts, Tasks, Notes, Sync,
    New, Delete, Cut, Copy, Paste, Find, Private,
    Event, Task, Note, Contact, Birthday,
    /** The Projects screen and a project (pim-projects), and a project's target date (D10). */
    Projects, Project, Target,
    /** A note's attachment (pim-projects D8). */
    File;

    /** File name in a skin folder: `agenda.svg`. */
    val fileName: String get() = name.lowercase() + ".svg"
}

/** The skin's icons: the built-in set, with some replaced by a skin's SVGs, already drawn on the skin worker. */
class SkinIcons(val drawn: Map<IconId, ImageBitmap> = emptyMap()) {
    override fun equals(other: Any?): Boolean = other is SkinIcons && drawn == other.drawn

    override fun hashCode(): Int = drawn.hashCode()

    companion object {
        val BuiltIn = SkinIcons()
    }
}

/**
 * Draws [id] at the skin's icon size. Built-in icons take [tint]; a skin's
 * SVG icon keeps its own colours. Nothing is decoded here.
 */
@Composable
fun SkinIcon(id: IconId, tint: Color, modifier: Modifier = Modifier, sizeDp: Float? = null) {
    val skin = LocalSkin.current
    val bitmap = skin.icons.drawn[id]
    val size = (sizeDp ?: skin.metrics.iconSize).dp
    if (bitmap != null) {
        Image(remember(bitmap) { BitmapPainter(bitmap) }, contentDescription = id.name, modifier = modifier.size(size))
    } else {
        Image(rememberVectorPainter(builtInIcon(id)), contentDescription = id.name, modifier = modifier.size(size), colorFilter = ColorFilter.tint(tint))
    }
}

private val cache = HashMap<IconId, ImageVector>()

/** The built-in vector for [id]. */
fun builtInIcon(id: IconId): ImageVector = synchronized(cache) { cache.getOrPut(id) { draw(id) } }

private fun draw(id: IconId): ImageVector = ImageVector.Builder(id.name, 24.dp, 24.dp, 24f, 24f).path(
    fill = null, stroke = SolidColor(Color.Black), strokeLineWidth = 1.8f,
    strokeLineCap = StrokeCap.Round, strokeLineJoin = StrokeJoin.Round,
) { shape(id) }.build()

private fun PathBuilder.circle(cx: Float, cy: Float, r: Float) {
    moveTo(cx - r, cy)
    arcToRelative(r, r, 0f, true, false, 2 * r, 0f)
    arcToRelative(r, r, 0f, true, false, -2 * r, 0f)
    close()
}

private fun PathBuilder.line(x1: Float, y1: Float, x2: Float, y2: Float) {
    moveTo(x1, y1)
    lineTo(x2, y2)
}

private fun PathBuilder.box(l: Float, t: Float, r: Float, b: Float) {
    moveTo(l, t)
    lineTo(r, t)
    lineTo(r, b)
    lineTo(l, b)
    close()
}

private fun PathBuilder.shape(id: IconId) {
    when (id) {
        IconId.Agenda -> {
            line(6f, 4f, 6f, 20f)
            for (y in listOf(6f, 12f, 18f)) {
                circle(6f, y, 1.4f)
                line(10f, y, 20f, y)
            }
        }
        IconId.Calendar, IconId.Event -> {
            box(4f, 5.5f, 20f, 20f)
            line(4f, 10f, 20f, 10f)
            line(8.5f, 3.5f, 8.5f, 7.5f)
            line(15.5f, 3.5f, 15.5f, 7.5f)
            if (id == IconId.Calendar) {
                line(8f, 14f, 9f, 14f)
                line(12f, 14f, 13f, 14f)
                line(8f, 17f, 9f, 17f)
            }
        }
        IconId.Contacts, IconId.Contact -> {
            circle(12f, 8.5f, 3.5f)
            moveTo(5f, 20f)
            curveTo(5f, 15f, 19f, 15f, 19f, 20f)
        }
        IconId.Tasks -> {
            box(4f, 4.5f, 10f, 10.5f)
            line(5.5f, 7.5f, 7f, 9f)
            line(7f, 9f, 9.5f, 6f)
            line(13f, 7.5f, 20f, 7.5f)
            box(4f, 13.5f, 10f, 19.5f)
            line(13f, 16.5f, 20f, 16.5f)
        }
        IconId.Task -> {
            box(5f, 5f, 19f, 19f)
            line(8.5f, 12f, 11f, 14.5f)
            line(11f, 14.5f, 15.5f, 9.5f)
        }
        IconId.Notes, IconId.Note -> {
            moveTo(6f, 3.5f)
            lineTo(14f, 3.5f)
            lineTo(18.5f, 8f)
            lineTo(18.5f, 20.5f)
            lineTo(6f, 20.5f)
            close()
            line(14f, 3.5f, 14f, 8f)
            line(14f, 8f, 18.5f, 8f)
            line(9f, 12.5f, 15.5f, 12.5f)
            line(9f, 16f, 15.5f, 16f)
        }
        IconId.Sync -> {
            moveTo(19f, 10f)
            curveTo(18f, 6.5f, 15.2f, 4.5f, 12f, 4.5f)
            curveTo(9f, 4.5f, 6.6f, 6.2f, 5.5f, 8.5f)
            line(19f, 5f, 19f, 10f)
            line(19f, 10f, 14.5f, 10f)
            moveTo(5f, 14f)
            curveTo(6f, 17.5f, 8.8f, 19.5f, 12f, 19.5f)
            curveTo(15f, 19.5f, 17.4f, 17.8f, 18.5f, 15.5f)
            line(5f, 19f, 5f, 14f)
            line(5f, 14f, 9.5f, 14f)
        }
        IconId.New -> {
            line(12f, 5f, 12f, 19f)
            line(5f, 12f, 19f, 12f)
        }
        IconId.Delete -> {
            line(4.5f, 6.5f, 19.5f, 6.5f)
            line(9.5f, 6.5f, 10f, 4f)
            line(10f, 4f, 14f, 4f)
            line(14f, 4f, 14.5f, 6.5f)
            moveTo(6.5f, 6.5f)
            lineTo(7.5f, 20f)
            lineTo(16.5f, 20f)
            lineTo(17.5f, 6.5f)
            line(10.5f, 10f, 10.5f, 16.5f)
            line(13.5f, 10f, 13.5f, 16.5f)
        }
        IconId.Cut -> {
            circle(7f, 17f, 2.6f)
            circle(17f, 17f, 2.6f)
            line(8.8f, 15.2f, 17f, 4f)
            line(15.2f, 15.2f, 7f, 4f)
        }
        IconId.Copy -> {
            box(8.5f, 8.5f, 19.5f, 19.5f)
            moveTo(15.5f, 8.5f)
            lineTo(15.5f, 4.5f)
            lineTo(4.5f, 4.5f)
            lineTo(4.5f, 15.5f)
            lineTo(8.5f, 15.5f)
        }
        IconId.Paste -> {
            box(5.5f, 5.5f, 18.5f, 20.5f)
            box(9f, 3.5f, 15f, 7f)
            line(8.5f, 11.5f, 15.5f, 11.5f)
            line(8.5f, 15f, 15.5f, 15f)
        }
        IconId.Find -> {
            circle(10.5f, 10.5f, 5.5f)
            line(14.5f, 14.5f, 19.5f, 19.5f)
        }
        IconId.Private -> {
            box(5.5f, 10.5f, 18.5f, 20f)
            moveTo(8.5f, 10.5f)
            lineTo(8.5f, 8f)
            curveTo(8.5f, 3.5f, 15.5f, 3.5f, 15.5f, 8f)
            lineTo(15.5f, 10.5f)
            line(12f, 14f, 12f, 16.5f)
        }
        IconId.Projects, IconId.Project -> {
            moveTo(3.5f, 6f)
            lineTo(9.5f, 6f)
            lineTo(11.5f, 8.5f)
            lineTo(20.5f, 8.5f)
            lineTo(20.5f, 19f)
            lineTo(3.5f, 19f)
            close()
            if (id == IconId.Projects) line(3.5f, 11.5f, 20.5f, 11.5f)
        }
        IconId.File -> {
            moveTo(6f, 3.5f)
            lineTo(14f, 3.5f)
            lineTo(18.5f, 8f)
            lineTo(18.5f, 20.5f)
            lineTo(6f, 20.5f)
            close()
            moveTo(14f, 3.5f)
            lineTo(14f, 8f)
            lineTo(18.5f, 8f)
        }
        IconId.Target -> {
            line(6f, 3.5f, 6f, 20.5f)
            moveTo(6f, 4.5f)
            lineTo(18.5f, 4.5f)
            lineTo(15f, 8.5f)
            lineTo(18.5f, 12.5f)
            lineTo(6f, 12.5f)
        }
        IconId.Birthday -> {
            box(5f, 12f, 19f, 20f)
            line(5f, 15.5f, 19f, 15.5f)
            line(12f, 12f, 12f, 8.5f)
            moveTo(12f, 4f)
            curveTo(13.5f, 5.5f, 13.2f, 7f, 12f, 7f)
            curveTo(10.8f, 7f, 10.5f, 5.5f, 12f, 4f)
        }
    }
}
