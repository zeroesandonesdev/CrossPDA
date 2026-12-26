package org.crosspda.hub.desktop

import java.net.URI
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Opening a note's web link (design D9): only web and mail links, off the UI thread, problems said. */
class LinkOpenerTest {
    @Test
    fun onlyWebAndMailLinksBecomeUris() {
        assertEquals("https://example.com/a%7Cb?q=1#top", linkUri("https://example.com/a|b?q=1#top")!!.toASCIIString())
        assertEquals("https://example.com/x", linkUri("https://example.com/x")!!.toString())
        assertEquals("mailto:a@b.org", linkUri("mailto:a@b.org")!!.toString())
        assertEquals("HTTPS://EXAMPLE.COM", linkUri("HTTPS://EXAMPLE.COM")!!.toString())
        assertNull(linkUri("file:///etc/passwd"))
        assertNull(linkUri("javascript:alert(1)"))
        assertNull(linkUri(":/0123456789abcdef"))
        assertNull(linkUri("https://exa mple.com/%zz"))
    }

    @Test
    fun theBrowserStartsOffTheCallersThreadAndProblemsAreSaid() {
        val opened = ArrayList<Pair<URI, Thread>>()
        val done = CountDownLatch(1)
        LinkOpener({}, { opened += it to Thread.currentThread(); done.countDown() }).use { it.open("https://example.com/a|b") }
        assertTrue(done.await(5, TimeUnit.SECONDS))
        assertEquals("https://example.com/a%7Cb", opened.single().first.toASCIIString())
        assertTrue(opened.single().second != Thread.currentThread())

        val notices = ArrayList<String>()
        val said = CountDownLatch(1)
        LinkOpener({ notices += it; said.countDown() }, { throw UnsupportedOperationException("this computer can't open web links from the app") })
            .use { it.open("https://example.com") }
        assertTrue(said.await(5, TimeUnit.SECONDS))
        assertEquals("Link not opened: this computer can't open web links from the app", notices.single())

        val refused = ArrayList<String>()
        LinkOpener({ refused += it }, { error("must not open") }).use { it.open("file:///etc/passwd") }
        assertEquals(listOf("Link not opened: only web and mail links open"), refused)
    }
}
