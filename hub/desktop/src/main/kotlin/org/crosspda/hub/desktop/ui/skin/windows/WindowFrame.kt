package org.crosspda.hub.desktop.ui.skin.windows

// Which window frame to use (design "Window frame", task 14.8): plain Kotlin,
// tested on Linux. Nothing calls it yet; the window procedure (14.9) and the
// switch-over (14.10) use it. Until then the window is always the normal one.

/** Normal: Windows' own title bar. Custom: our title bar over Mica. */
enum class FrameKind { Normal, Custom }

/** The first Windows 11 build with the Mica backdrop type (22H2). */
const val MICA_MIN_BUILD = 22621

/** `-Dhub.frame`: [Auto] decides; [Custom] and [Normal] are for checks by hand. */
enum class FrameOverride {
    Auto, Custom, Normal;

    companion object {
        fun parse(value: String?): FrameOverride = when (value?.trim()?.lowercase()) {
            "custom" -> Custom
            "normal" -> Normal
            else -> Auto
        }
    }
}

/** What is known before the window opens. */
data class FrameInputs(
    val osName: String,
    /** Windows' build number; null when it couldn't be read. */
    val windowsBuild: Int?,
    /** Settings > Personalisation > Colours > Transparency effects; null when it couldn't be read. */
    val transparency: Boolean?,
    /** The Native skin, or a user skin on it, is in use. */
    val nativeSkin: Boolean,
    /** `native.mica` in options.json is not false. */
    val micaOption: Boolean,
    /** The `mica-starting` marker is left from a start whose frame never drew. */
    val crashedLastStart: Boolean,
    val override: FrameOverride = FrameOverride.Auto,
)

/** Skia's layer once the window is shown. */
data class LayerInfo(val transparent: Boolean, val renderApi: String)

/**
 * The frame for [inputs]. With [layer] null (before the window opens) this
 * says whether the custom frame is wanted, so the rendering flags can be set;
 * once shown, a layer that isn't transparent Direct3D means the normal frame.
 * The custom frame is never used off Windows, whatever the override says.
 */
fun chooseFrame(inputs: FrameInputs, layer: LayerInfo? = null): FrameKind {
    if (!inputs.osName.startsWith("Windows")) return FrameKind.Normal
    val wanted = when (inputs.override) {
        FrameOverride.Normal -> false
        FrameOverride.Custom -> true
        FrameOverride.Auto -> (inputs.windowsBuild ?: 0) >= MICA_MIN_BUILD &&
            inputs.transparency == true &&
            inputs.nativeSkin &&
            inputs.micaOption &&
            !inputs.crashedLastStart
    }
    if (!wanted) return FrameKind.Normal
    if (layer != null && !(layer.transparent && layer.renderApi.equals("DIRECT3D", ignoreCase = true))) return FrameKind.Normal
    return FrameKind.Custom
}
