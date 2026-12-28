package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.skin.SkinChoice
import org.crosspda.hub.desktop.ui.skin.builtInSkin
import org.crosspda.hub.desktop.ui.skin.windows.FrameOverride
import org.crosspda.hub.desktop.ui.skin.windows.readSystemLook

/** Run in its own JVM by WindowsLookTest.linuxNeverLoadsJna: the start-up skin path, with the real reader. */
fun main() {
    val look = readSystemLook()
    builtInSkin(SkinChoice.Native, false, look)
    systemFileChooser(null)
    // The custom frame isn't asked for here (no -Dhub.frame), as in a normal Linux start.
    val marker = java.io.File(System.getProperty("java.io.tmpdir"), "hub-probe-${ProcessHandle.current().pid()}")
    check(!customFrameThisStart(FrameOverride.parse(System.getProperty("hub.frame")), System.getProperty("os.name").orEmpty(), marker))
    println("probe done")
}
