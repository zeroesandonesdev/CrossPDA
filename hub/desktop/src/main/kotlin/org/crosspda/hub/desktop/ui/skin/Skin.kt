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
import org.crosspda.hub.desktop.ui.skin.windows.SystemLook
import org.crosspda.hub.desktop.ui.skin.windows.systemFontFamily
import org.crosspda.hub.desktop.ui.skin.windows.withAccent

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

/**
 * How components draw their controls. Classic: square outlines (Light, Dark,
 * System). Fluent: the Windows 11 shapes (Native, design D17).
 */
enum class SkinStyle { Classic, Fluent }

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
    val style: SkinStyle = SkinStyle.Classic,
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

// Native (design D17): WinUI's type ramp (Caption 12, Body 14, Body Large 18,
// Subtitle 20, Title 28), corners (controls 4, overlays 8) and theme colours
// from microsoft-ui-xaml's Common_themeresources_any.xaml, made opaque over
// their backgrounds. The accent is Windows' default blue until task 14.3
// reads the user's.

val NativeType = SkinType(caption = 12f, small = 12f, detail = 14f, body = 14f, heading = 18f, title = 20f, editorTitle = 28f, editor = 14f, display = 40f)

val NativeMetrics = DefaultMetrics.copy(cornerSmall = 4f, cornerLarge = 8f, rowHeight = 32f, iconSize = 16f)

val NativeLightColors = SkinColors(
    background = Color(0xFFFFFFFF), sidebar = Color(0xFFF9F9F9), selected = Color(0xFFE0EEF9), text = Color(0xFF1B1B1B),
    secondary = Color(0xFF616161), faint = Color(0xFF6B6B6B), divider = Color(0xFFE5E5E5), scrim = Color(0x4D000000),
    link = Color(0xFF003E92), canvas = Color(0xFFF3F3F3), accent = Color(0xFF005FB8), onAccent = Color(0xFFFFFFFF),
    accentSoft = Color(0xFFEBF3FB), header = Color(0xFFF3F3F3), rail = Color(0xFFF3F3F3), railText = Color(0xFF1B1B1B),
    railSelected = Color(0xFF005FB8), event = Color(0xFFE0EEF9), eventLine = Color(0xFF005FB8), today = Color(0xFFC42B1C),
    badge = Color(0xFF9D5D00),
)

val NativeDarkColors = SkinColors(
    background = Color(0xFF2C2C2C), sidebar = Color(0xFF282828), selected = Color(0xFF26394A), text = Color(0xFFFFFFFF),
    secondary = Color(0xFFCFCFCF), faint = Color(0xFFA0A0A0), divider = Color(0xFF3D3D3D), scrim = Color(0x4D000000),
    link = Color(0xFF99EBFF), canvas = Color(0xFF202020), accent = Color(0xFF60CDFF), onAccent = Color(0xFF000000),
    accentSoft = Color(0xFF233545), header = Color(0xFF202020), rail = Color(0xFF202020), railText = Color(0xFFFFFFFF),
    railSelected = Color(0xFF60CDFF), event = Color(0xFF26394A), eventLine = Color(0xFF60CDFF), today = Color(0xFFFF99A4),
    badge = Color(0xFFFCE100),
)

val NativeLightSkin = Skin("Native", dark = false, colors = NativeLightColors, type = NativeType, metrics = NativeMetrics, style = SkinStyle.Fluent)
val NativeDarkSkin = Skin("Native", dark = true, colors = NativeDarkColors, type = NativeType, metrics = NativeMetrics, style = SkinStyle.Fluent)

/** Which skin the user chose (Tools > Options > Skin). */
sealed class SkinChoice {
    /** Light or Dark, following the system setting (the default). */
    data object System : SkinChoice()
    data object Light : SkinChoice()
    data object Dark : SkinChoice()
    /** The Windows 11 look, light or dark following the system (design D17). */
    data object Native : SkinChoice()
    /** A skin folder under `<store>/skins/`. */
    data class User(val folder: String) : SkinChoice()

    /** How the choice is written in `options.json`. */
    val key: String get() = when (this) {
        System -> "system"
        Light -> "light"
        Dark -> "dark"
        Native -> "native"
        is User -> "user:$folder"
    }

    companion object {
        /** With no saved choice: Native on Windows, System elsewhere. */
        fun default(windows: Boolean): SkinChoice = if (windows) Native else System

        /** The saved [key]; null (nothing saved) gives [default]. */
        fun parse(key: String?, windows: Boolean = onWindows()): SkinChoice = when {
            key == null -> default(windows)
            key == "system" -> System
            key == "light" -> Light
            key == "dark" -> Dark
            key == "native" -> Native
            key.startsWith("user:") && isSkinFolderName(key.removePrefix("user:")) -> User(key.removePrefix("user:"))
            else -> System
        }
    }
}

/** True on Windows, where the Native skin is offered and is the default. */
fun onWindows(osName: String = System.getProperty("os.name").orEmpty()): Boolean = osName.startsWith("Windows")

/** The Native skin with what [look] has from Windows: its accent and font (design D17). */
fun nativeSkin(dark: Boolean, look: SystemLook = SystemLook.None): Skin {
    val base = if (dark) NativeDarkSkin else NativeLightSkin
    if (look.accent == null && look.font == null) return base
    return base.copy(
        colors = look.accent?.let { withAccent(base.colors, it, dark) } ?: base.colors,
        font = look.font?.let { systemFontFamily(it) } ?: base.font,
    )
}

/** WinUI's `LayerFillColorDefault`: panes over Mica. */
val MicaLayerLight = Color(0x80FFFFFF)
val MicaLayerDark = Color(0x4C3A3A3A)

/**
 * [skin] over Mica (design "Window frame", task 14.8): the canvas, title bar
 * and icon bar are clear so the material shows, side panes take WinUI's
 * translucent layer fill, and everything holding text to read (the main
 * background, tables, editors, selections) stays opaque so text is sharp.
 * Used only with the custom frame.
 */
fun micaVariant(skin: Skin): Skin = skin.copy(
    colors = skin.colors.copy(
        canvas = Color.Transparent,
        rail = Color.Transparent,
        sidebar = if (skin.dark) MicaLayerDark else MicaLayerLight,
    ),
)

/** The built-in skin for [choice] when the system is [dark]; user skins start from their own base. */
fun builtInSkin(choice: SkinChoice, dark: Boolean, look: SystemLook = SystemLook.None): Skin = when (choice) {
    SkinChoice.Light -> LightSkin
    SkinChoice.Dark -> DarkSkin
    SkinChoice.Native -> nativeSkin(dark, look)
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
