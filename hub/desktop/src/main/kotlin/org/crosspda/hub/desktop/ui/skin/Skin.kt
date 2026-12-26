package org.crosspda.hub.desktop.ui.skin

import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.CompositionLocalProvider
import androidx.compose.runtime.staticCompositionLocalOf
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

// The look of the desktop app (design D4, D5): every colour, text size, font,
// spacing, corner and icon comes from here. Screens never hold their own.

/** Colour roles. The first nine are the hub-sync palette's; the rest came with the redesign. */
data class SkinColors(
    /** Window and editor background. */
    val background: Color,
    /** Panes beside the main content (lists, details). */
    val sidebar: Color,
    /** A selected row. */
    val selected: Color,
    val text: Color,
    /** Labels and secondary text. */
    val secondary: Color,
    /** Hints, empty states, done items. */
    val faint: Color,
    val divider: Color,
    /** The dimmed layer behind a dialog. */
    val scrim: Color,
    val link: Color,
    /** Behind the window's content (the margin around panels). */
    val canvas: Color,
    val accent: Color,
    /** Text and icons drawn on [accent]. */
    val onAccent: Color,
    /** Soft accent: chips, priority marks, the selected tab. */
    val accentSoft: Color,
    /** Table headers. */
    val header: Color,
    val rail: Color,
    val railText: Color,
    val railSelected: Color,
    val event: Color,
    val eventLine: Color,
    /** Today's date, overdue dates and the now line. */
    val today: Color,
    /** The waiting-device dot and other badges. */
    val badge: Color,
)

/** What a piece of text is; its size and weight come from the skin. */
enum class TextRole { Caption, Small, Detail, Body, Heading, Title, EditorTitle, Editor, Display }

/** Text sizes in sp, one per [TextRole]. */
data class SkinType(
    val caption: Float, val small: Float, val detail: Float, val body: Float,
    val heading: Float, val title: Float, val editorTitle: Float, val editor: Float,
    /** Large figures, such as the pairing code. */
    val display: Float,
) {
    fun size(role: TextRole): Float = when (role) {
        TextRole.Caption -> caption
        TextRole.Small -> small
        TextRole.Detail -> detail
        TextRole.Body -> body
        TextRole.Heading -> heading
        TextRole.Title -> title
        TextRole.EditorTitle -> editorTitle
        TextRole.Editor -> editor
        TextRole.Display -> display
    }
}

/** Spacing steps, corners and fixed sizes in dp. */
data class SkinMetrics(
    val xs: Float, val s: Float, val m: Float, val l: Float, val xl: Float,
    val cornerSmall: Float, val cornerLarge: Float,
    val rowHeight: Float, val iconSize: Float, val railWidth: Float,
) {
    val xsDp: Dp get() = xs.dp
    val sDp: Dp get() = s.dp
    val mDp: Dp get() = m.dp
    val lDp: Dp get() = l.dp
    val xlDp: Dp get() = xl.dp
    val cornerSmallDp: Dp get() = cornerSmall.dp
    val cornerLargeDp: Dp get() = cornerLarge.dp
    val rowHeightDp: Dp get() = rowHeight.dp
    val iconSizeDp: Dp get() = iconSize.dp
    val railWidthDp: Dp get() = railWidth.dp
}

/** A complete look: colours, type, metrics, font and icons. */
data class Skin(
    val name: String,
    val dark: Boolean,
    val colors: SkinColors,
    val type: SkinType,
    val metrics: SkinMetrics,
    val font: FontFamily = FontFamily.Default,
    val icons: SkinIcons = SkinIcons.BuiltIn,
) {
    /** The text style for [role], in [color] (the text colour by default). */
    fun style(role: TextRole, color: Color = colors.text, bold: Boolean = false): TextStyle = TextStyle(
        fontSize = type.size(role).sp, color = color, fontFamily = font,
        fontWeight = if (bold || role == TextRole.Heading || role == TextRole.EditorTitle) FontWeight.SemiBold else FontWeight.Normal,
    )
}

val DefaultType = SkinType(caption = 11f, small = 12f, detail = 13f, body = 14f, heading = 16f, title = 18f, editorTitle = 20f, editor = 14f, display = 32f)

val DefaultMetrics = SkinMetrics(
    xs = 2f, s = 4f, m = 8f, l = 12f, xl = 16f, cornerSmall = 4f, cornerLarge = 8f,
    rowHeight = 28f, iconSize = 18f, railWidth = 78f,
)

/** Colours after the approved mock-up (2026-12-26). */
val LightColors = SkinColors(
    background = Color(0xFFFFFFFF), sidebar = Color(0xFFF7F8FA), selected = Color(0xFFDBE7FB), text = Color(0xFF1F2933),
    secondary = Color(0xFF4B5866), faint = Color(0xFF7D8896), divider = Color(0xFFDDE2E8), scrim = Color(0x88000000),
    link = Color(0xFF2F6BD0), canvas = Color(0xFFEEF1F5), accent = Color(0xFF3D7BE0), onAccent = Color(0xFFFFFFFF),
    accentSoft = Color(0xFFE3EDFC), header = Color(0xFFF1F4F8), rail = Color(0xFF24364D), railText = Color(0xFFC9D6E6),
    railSelected = Color(0xFF3D7BE0), event = Color(0xFFE8F0FD), eventLine = Color(0xFF3D7BE0), today = Color(0xFFE0574F),
    badge = Color(0xFFF2A33A),
)

val DarkColors = SkinColors(
    background = Color(0xFF1C2229), sidebar = Color(0xFF20272F), selected = Color(0xFF2A3E5C), text = Color(0xFFE3E8EE),
    secondary = Color(0xFFB4BFCB), faint = Color(0xFF8E9AA7), divider = Color(0xFF323B45), scrim = Color(0xAA000000),
    link = Color(0xFF7FB2F0), canvas = Color(0xFF13171C), accent = Color(0xFF5B97F2), onAccent = Color(0xFFFFFFFF),
    accentSoft = Color(0xFF233652), header = Color(0xFF242C35), rail = Color(0xFF0F1720), railText = Color(0xFF9FB0C3),
    railSelected = Color(0xFF4A8AF0), event = Color(0xFF22344F), eventLine = Color(0xFF5B97F2), today = Color(0xFFF0716A),
    badge = Color(0xFFF2A33A),
)

val LightSkin = Skin("Light", dark = false, colors = LightColors, type = DefaultType, metrics = DefaultMetrics)
val DarkSkin = Skin("Dark", dark = true, colors = DarkColors, type = DefaultType, metrics = DefaultMetrics)

/** Which skin the user chose (Tools > Options > Skin). */
sealed class SkinChoice {
    /** Light or Dark, following the system setting (the default). */
    data object System : SkinChoice()
    data object Light : SkinChoice()
    data object Dark : SkinChoice()
    /** A skin folder under `<store>/skins/`. */
    data class User(val folder: String) : SkinChoice()

    /** How the choice is written in `options.json`. */
    val key: String get() = when (this) {
        System -> "system"
        Light -> "light"
        Dark -> "dark"
        is User -> "user:$folder"
    }

    companion object {
        fun parse(key: String?): SkinChoice = when {
            key == null || key == "system" -> System
            key == "light" -> Light
            key == "dark" -> Dark
            key.startsWith("user:") && isSkinFolderName(key.removePrefix("user:")) -> User(key.removePrefix("user:"))
            else -> System
        }
    }
}

/** The built-in skin for [choice] when the system is [dark]; user skins start from their own base. */
fun builtInSkin(choice: SkinChoice, dark: Boolean): Skin = when (choice) {
    SkinChoice.Light -> LightSkin
    SkinChoice.Dark -> DarkSkin
    else -> if (dark) DarkSkin else LightSkin
}

val LocalSkin = staticCompositionLocalOf { LightSkin }

/** Shorthand for the current skin's colours. */
val skinColors: SkinColors
    @Composable get() = LocalSkin.current.colors

/**
 * Provides the skin. With no [skin] given it follows the system's light or
 * dark setting (owner, 2026-12-25).
 */
@Composable
fun HubTheme(dark: Boolean = isSystemInDarkTheme(), skin: Skin? = null, content: @Composable () -> Unit) =
    CompositionLocalProvider(LocalSkin provides (skin ?: if (dark) DarkSkin else LightSkin), content = content)
