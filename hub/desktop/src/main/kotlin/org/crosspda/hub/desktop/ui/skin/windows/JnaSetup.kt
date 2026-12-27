package org.crosspda.hub.desktop.ui.skin.windows

import java.io.File

/**
 * Points JNA at the `jnidispatch.dll` the Windows packages carry in the app's
 * resources folder (task 14.6), so JNA doesn't unpack it to %TEMP% at each
 * start. Call it on Windows before the first JNA class is used. Without the
 * file, or when the property is already set, JNA is left to unpack its own copy.
 */
internal fun useBundledJnaDispatch(resourcesDir: String? = System.getProperty("compose.application.resources.dir")) {
    if (resourcesDir == null || System.getProperty(JNA_BOOT_PATH) != null) return
    if (File(resourcesDir, "jnidispatch.dll").isFile) System.setProperty(JNA_BOOT_PATH, resourcesDir)
}

internal const val JNA_BOOT_PATH = "jna.boot.library.path"
