package org.crosspda.hub.desktop.ui.components

import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsHoveredAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.Canvas
import androidx.compose.runtime.Composable
import androidx.compose.runtime.SideEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Rect
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.drawscope.DrawScope
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.graphics.painter.Painter
import androidx.compose.ui.layout.boundsInWindow
import androidx.compose.ui.layout.onGloballyPositioned
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.platform.testTag
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.IntRect
import androidx.compose.ui.unit.dp
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.TextRole
import kotlin.math.roundToInt

// Our own title bar for the custom window frame (design "Window frame", task
// 14.8). Drawn only when the frame is Custom; until the window procedure
// (14.9) and the switch-over (14.10) nothing in the app turns that on.

/** Height of the title bar, in dp. */
const val TITLE_BAR_HEIGHT = 40f
/** Width of each caption button, in dp (Windows 11's). */
const val CAPTION_BUTTON_WIDTH = 46f
/** The band along the top that resizes the window when it isn't maximised, in dp. */
const val TITLE_RESIZE_BAND = 4f

/** Windows' close-button red on hover, the same in light and dark; white on it is 5.6:1. */
internal val CloseHover = Color(0xFFC42B1C)
/** Pressed: the same red at 90 %. */
internal val ClosePressed = Color(0xE6C42B1C)
internal val OnClose = Color(0xFFFFFFFF)

/** What the caption buttons do; the window's own state in the app, fakes in tests. */
interface WindowControls {
    /** Read while composing, so a state-backed value redraws maximise / restore. */
    val maximised: Boolean
    fun minimise()
    fun toggleMaximise()
    fun close()
}

/**
 * The custom frame's parts: the buttons' actions, the app icon, and who gets
 * the geometry. [onGeometry] runs on the UI thread (AWT's event thread). The
 * window procedure runs on AWT's toolkit thread and must never call Compose,
 * so the two meet only through a [TitleBarGeometryRef]: [onGeometry] writes
 * it, the window procedure reads it.
 */
class CustomFrame(
    val controls: WindowControls,
    val icon: Painter? = null,
    val onGeometry: (TitleBarGeometry) -> Unit = {},
    val pointer: CaptionPointer = CaptionPointer(),
)

/** The three caption buttons. */
enum class CaptionPart { Minimise, Maximise, Close }

/**
 * Hover and press on the caption buttons as Windows reports them. On the
 * custom frame the buttons are Windows' own hit-test areas (so maximise
 * offers Snap Layouts), and the pointer never reaches Compose there: the
 * window procedure posts what it sees here, on the UI thread.
 */
class CaptionPointer {
    var hovered by mutableStateOf<CaptionPart?>(null)
    var pressed by mutableStateOf<CaptionPart?>(null)
}

/**
 * The latest [TitleBarGeometry], handed from the UI thread (writer) to the
 * window procedure on AWT's toolkit thread (reader). The geometry is
 * immutable, so a volatile reference is all the sharing needs.
 */
class TitleBarGeometryRef {
    @Volatile var value: TitleBarGeometry? = null
}

/**
 * Where the title bar's parts are, in physical pixels relative to the client
 * area's top left (the Compose root; Compose lays out at the window's scale,
 * so its pixels are physical ones). `WM_NCHITTEST` gives screen coordinates:
 * the window procedure (14.9) converts them with `ScreenToClient` first.
 * Immutable: the window procedure reads it on AWT's toolkit thread.
 */
data class TitleBarGeometry(
    val captionHeight: Int,
    /** The strip left of the menus, with the app icon: the system menu (click) and close (double-click), `HTSYSMENU`. */
    val icon: IntRect,
    /** Rows along the top that resize the window; 0 when maximised. */
    val resizeBand: Int,
    /** Where a press drags the window (and a double-click maximises): the title and the empty space. */
    val drag: List<IntRect>,
    val minimise: IntRect,
    val maximise: IntRect,
    val close: IntRect,
)

/**
 * The geometry from the measured parts: [iconEnd] is where the menus start,
 * [dragStart] where they end, [density] the window's scale.
 */
fun titleBarGeometry(
    captionHeight: Int, iconEnd: Int, dragStart: Int, minimise: IntRect, maximise: IntRect, close: IntRect,
    density: Float, maximised: Boolean,
): TitleBarGeometry = TitleBarGeometry(
    captionHeight = captionHeight,
    icon = IntRect(0, 0, iconEnd, captionHeight),
    resizeBand = if (maximised) 0 else (TITLE_RESIZE_BAND * density).roundToInt(),
    drag = if (dragStart < minimise.left) listOf(IntRect(dragStart, 0, minimise.left, captionHeight)) else emptyList(),
    minimise = minimise, maximise = maximise, close = close,
)

private fun Rect.toPixels() = IntRect(left.roundToInt(), top.roundToInt(), right.roundToInt(), bottom.roundToInt())

/** The measured parts, kept between layouts; publishes when a complete geometry changes. */
private class GeometryParts(var publish: (TitleBarGeometry) -> Unit) {
    var height = -1
    var iconEnd = -1
    var dragStart = -1
    var minimise: IntRect? = null
    var maximise: IntRect? = null
    var close: IntRect? = null
    var density = 1f
    var maximised = false
    private var last: TitleBarGeometry? = null

    fun update() {
        val g = titleBarGeometry(
            height.takeIf { it >= 0 } ?: return, iconEnd.takeIf { it >= 0 } ?: return, dragStart.takeIf { it >= 0 } ?: return,
            minimise ?: return, maximise ?: return, close ?: return, density, maximised,
        )
        if (g != last) {
            last = g
            publish(g)
        }
    }
}

/**
 * One 40 dp row: the app icon, [menus], the title, space to drag, then
 * minimise, maximise or restore, and close, each 46 x 40 dp. The caption
 * glyphs are our own lines; close turns red on hover. Text and glyphs dim
 * while the window isn't active, as Windows' own title bars do.
 */
@Composable
fun TitleBar(title: String, frame: CustomFrame, menus: @Composable () -> Unit) {
    val skin = LocalSkin.current
    val c = skin.colors
    val active = LocalWindowInfo.current.isWindowFocused
    val ink = if (active) c.text else c.faint
    val maximised = frame.controls.maximised
    val density = LocalDensity.current.density
    val parts = remember { GeometryParts(frame.onGeometry) }
    SideEffect {
        parts.publish = frame.onGeometry
        parts.density = density
        parts.maximised = maximised
        parts.update()
    }
    Row(
        Modifier.fillMaxWidth().height(TITLE_BAR_HEIGHT.dp).background(c.canvas)
            .onGloballyPositioned { parts.height = it.size.height; parts.update() }
            .testTag("title-bar"),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        Spacer(Modifier.width(skin.metrics.lDp))
        if (frame.icon != null) {
            Image(frame.icon, contentDescription = null, modifier = Modifier.size(16.dp).testTag("title-bar-icon"))
            Spacer(Modifier.width(skin.metrics.sDp))
        }
        Box(
            Modifier.onGloballyPositioned {
                val b = it.boundsInWindow()
                parts.iconEnd = b.left.roundToInt()
                parts.dragStart = b.right.roundToInt()
                parts.update()
            },
        ) { menus() }
        Row(Modifier.weight(1f).fillMaxHeight().testTag("title-bar-drag"), verticalAlignment = Alignment.CenterVertically) {
            Label(title, TextRole.Caption, ink, tag = "title-bar-title", maxLines = 1, modifier = Modifier.padding(horizontal = skin.metrics.lDp))
        }
        CaptionButton("Minimise", "title-bar-minimise", close = false, ink, frame.pointer, CaptionPart.Minimise, { parts.minimise = it; parts.update() }, frame.controls::minimise) { drawMinimise(it) }
        CaptionButton(
            if (maximised) "Restore" else "Maximise", "title-bar-maximise", close = false, ink, frame.pointer, CaptionPart.Maximise,
            { parts.maximise = it; parts.update() }, frame.controls::toggleMaximise,
        ) { if (maximised) drawRestore(it) else drawMaximise(it) }
        CaptionButton("Close", "title-bar-close", close = true, ink, frame.pointer, CaptionPart.Close, { parts.close = it; parts.update() }, frame.controls::close) { drawClose(it) }
    }
}

@Composable
private fun CaptionButton(
    label: String, tag: String, close: Boolean, ink: Color, pointer: CaptionPointer, part: CaptionPart,
    placed: (IntRect) -> Unit, onClick: () -> Unit, glyph: DrawScope.(Color) -> Unit,
) {
    val c = LocalSkin.current.colors
    val source = remember { MutableInteractionSource() }
    val hovered = source.collectIsHoveredAsState().value || pointer.hovered == part
    val pressed = source.collectIsPressedAsState().value || pointer.pressed == part
    val back = when {
        close && pressed -> ClosePressed
        close && hovered -> CloseHover
        pressed -> c.text.copy(alpha = PRESSED_TINT)
        hovered -> c.text.copy(alpha = HOVER_TINT)
        else -> Color.Transparent
    }
    // Hovered or pressed, a button shows at full strength even in an inactive window, as on Windows.
    val glyphColor = when {
        close && (hovered || pressed) -> OnClose
        hovered || pressed -> c.text
        else -> ink
    }
    Box(
        Modifier.width(CAPTION_BUTTON_WIDTH.dp).fillMaxHeight()
            .onGloballyPositioned { placed(it.boundsInWindow().toPixels()) }
            .background(back)
            .clickable(source, indication = null, role = Role.Button, onClick = onClick)
            .semantics { contentDescription = label }
            .testTag(tag),
        contentAlignment = Alignment.Center,
    ) {
        Canvas(Modifier.size(10.dp)) { glyph(glyphColor) }
    }
}

// The glyphs fill a 10 x 10 dp box with 1 dp lines, as Windows 11's do.

private fun DrawScope.line() = 1.dp.toPx()

private fun DrawScope.drawMinimise(color: Color) {
    // On a pixel row's centre, so the line is sharp.
    val w = line()
    val y = kotlin.math.floor(size.height / 2 - w / 2) + w / 2
    drawLine(color, Offset(0f, y), Offset(size.width, y), w)
}

private fun DrawScope.drawMaximise(color: Color) {
    val w = line()
    drawRect(color, Offset(w / 2, w / 2), Size(size.width - w, size.height - w), style = Stroke(w))
}

private fun DrawScope.drawRestore(color: Color) {
    val w = line()
    val back = size.width * 0.2f
    // The front window, bottom left, and the back one's top and right edges behind it.
    drawRect(color, Offset(w / 2, back + w / 2), Size(size.width - back - w, size.height - back - w), style = Stroke(w))
    drawLine(color, Offset(back, w / 2), Offset(size.width - w / 2, w / 2), w)
    drawLine(color, Offset(size.width - w / 2, w / 2), Offset(size.width - w / 2, size.height - back), w)
}

private fun DrawScope.drawClose(color: Color) {
    drawLine(color, Offset(0f, 0f), Offset(size.width, size.height), line())
    drawLine(color, Offset(size.width, 0f), Offset(0f, size.height), line())
}
