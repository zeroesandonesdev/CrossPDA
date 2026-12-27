package org.crosspda.hub.desktop.ui.skin.windows

import androidx.compose.ui.text.ExperimentalTextApi
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.platform.SystemFont
import org.jetbrains.skia.FontMgr

// What the Native skin takes from Windows (design D17): the accent palette,
// light or dark, and the system font. Read off the UI thread at start and
// whenever the window is activated. Anything that fails means the defaults.

/** Windows' look, as far as it could be read; [None] means the skin's own values. */
data class SystemLook(
    val accent: AccentPalette? = null,
    /** Windows' "app mode": true for dark, null when unknown (then the toolkit's own reading). */
    val dark: Boolean? = null,
    /** The family name of the system font, or null for the skin's font. */
    val font: String? = null,
) {
    companion object {
        val None = SystemLook()
    }
}

/** The registry values behind a [SystemLook], each null when missing. */
class RegistryValues(val accentPalette: ByteArray?, val accentColor: Int?, val appsUseLightTheme: Int?)

/** The fonts tried, best first: Windows 11's, then Windows 10's. */
val SYSTEM_FONTS = listOf("Segoe UI Variable Text", "Segoe UI")

/** The first of [SYSTEM_FONTS] that [installed] has, or null. */
fun pickSystemFont(installed: (String) -> Boolean): String? = SYSTEM_FONTS.firstOrNull { runCatching { installed(it) }.getOrDefault(false) }

/** The look from the registry [values] and the installed fonts. */
fun lookFrom(values: RegistryValues?, installed: (String) -> Boolean): SystemLook = SystemLook(
    accent = values?.let { accentFrom(it.accentPalette, it.accentColor) },
    dark = values?.appsUseLightTheme?.let { it == 0 },
    font = pickSystemFont(installed),
)

/** True when Skia finds the font family [name]. */
private fun skiaHas(name: String): Boolean = FontMgr.default.matchFamily(name).use { it.count() > 0 }

/**
 * Windows' look, or [SystemLook.None] anywhere else and on any failure.
 * [read] runs only on Windows, so nothing Windows-only is loaded elsewhere.
 */
fun readSystemLook(
    osName: String = System.getProperty("os.name").orEmpty(),
    read: () -> RegistryValues? = { WindowsReader.read() },
    installed: (String) -> Boolean = ::skiaHas,
): SystemLook {
    if (!osName.startsWith("Windows")) return SystemLook.None
    return try {
        useBundledJnaDispatch()
        lookFrom(read(), installed)
    } catch (_: Throwable) {
        // A missing native library or an unexpected registry layout: the skin's own values.
        SystemLook.None
    }
}

/** The font family for the system font [name], in the weights the skin uses. */
@OptIn(ExperimentalTextApi::class)
fun systemFontFamily(name: String): FontFamily = FontFamily(SystemFont(name, FontWeight.Normal), SystemFont(name, FontWeight.SemiBold))
