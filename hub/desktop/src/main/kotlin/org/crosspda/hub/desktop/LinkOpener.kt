package org.crosspda.hub.desktop

import java.awt.Desktop
import java.net.URI
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.RejectedExecutionException

// Opening a web link from a note's View (design D9). Only http, https and
// mailto links open, checked again here whatever the renderer passed on;
// the browser is started off the UI thread, and a link that can't be opened
// says so in the status bar.

private val SCHEMES = listOf("http://", "https://", "mailto:")

/** [text] as a URI if it is an http or https link with a host, or a mailto link; characters a URI can't hold are quoted. Null otherwise. */
fun linkUri(text: String): URI? {
    if (SCHEMES.none { text.startsWith(it, ignoreCase = true) }) return null
    val uri = runCatching { URI(text) }.getOrNull() ?: runCatching {
        val colon = text.indexOf(':')
        val hash = text.indexOf('#', colon + 1)
        val ssp = if (hash < 0) text.substring(colon + 1) else text.substring(colon + 1, hash)
        URI(text.substring(0, colon), ssp, if (hash < 0) null else text.substring(hash + 1))
    }.getOrNull()
    return uri?.takeIf {
        when (it.scheme?.lowercase()) {
            "http", "https" -> !it.host.isNullOrEmpty() // a web link needs a real host
            "mailto" -> true
            else -> false
        }
    }
}

/** The system browser or mail program; throws if this computer can't open the link. */
fun desktopBrowse(uri: URI) {
    val mail = uri.scheme.equals("mailto", ignoreCase = true)
    val action = if (mail) Desktop.Action.MAIL else Desktop.Action.BROWSE
    if (!Desktop.isDesktopSupported() || !Desktop.getDesktop().isSupported(action)) {
        throw UnsupportedOperationException("this computer can't open ${if (mail) "mail" else "web"} links from the app")
    }
    if (mail) Desktop.getDesktop().mail(uri) else Desktop.getDesktop().browse(uri)
}

/** Opens links on its own thread with [browse]; problems go to [notice]. */
class LinkOpener(private val notice: (String) -> Unit, private val browse: (URI) -> Unit = ::desktopBrowse) : AutoCloseable {
    private val worker: ExecutorService = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-links").apply { isDaemon = true } }

    fun open(text: String) {
        val uri = linkUri(text) ?: return notice("Link not opened: only web and mail links open")
        try {
            worker.execute {
                try {
                    browse(uri)
                } catch (e: Exception) {
                    notice("Link not opened: ${e.message ?: e}")
                }
            }
        } catch (_: RejectedExecutionException) {
            // Closed: the window is going away.
        }
    }

    override fun close() {
        worker.shutdown()
    }
}
