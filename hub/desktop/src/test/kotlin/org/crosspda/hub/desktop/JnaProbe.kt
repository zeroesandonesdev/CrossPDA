package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.skin.SkinChoice
import org.crosspda.hub.desktop.ui.skin.builtInSkin
import org.crosspda.hub.desktop.ui.skin.windows.readSystemLook

/** Run in its own JVM by WindowsLookTest.linuxNeverLoadsJna: the start-up skin path, with the real reader. */
fun main() {
    val look = readSystemLook()
    builtInSkin(SkinChoice.Native, false, look)
    systemFileChooser(null)
    println("probe done")
}
