package org.crosspda.hub.desktop

import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.text.BasicText
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.window.Window
import androidx.compose.ui.window.application

// Placeholder window until the hub screens (hub-sync group 7).
fun main() = application {
    Window(onCloseRequest = ::exitApplication, title = "CrossPDA Hub") {
        Box(Modifier.fillMaxSize(), contentAlignment = Alignment.Center) {
            BasicText("CrossPDA Hub")
        }
    }
}
