package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import org.crosspda.hub.desktop.ui.components.SMALL_DIALOG_WIDTH
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.input.key.Key
import org.crosspda.hub.desktop.ui.components.Label
import org.crosspda.hub.desktop.ui.skin.DarkSkin
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.LocalSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.net.PORT_DISCOVERY
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsDisplayed
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.v2.runComposeUiTest
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.WallClock
import java.io.File
import java.nio.file.Files
import java.util.concurrent.CountDownLatch
import kotlin.concurrent.thread
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotEquals
import kotlin.test.assertTrue

private val FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

/** The fixture's time, so the store's clock check sees no clock behind the log. */
private object FixtureClock : WallClock {
    override fun nowMs() = 1_798_804_800_000
}

@OptIn(ExperimentalTestApi::class)
class HubAppTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        folders.forEach { it.deleteRecursively() }
    }

    private fun tempFolder(prefix: String): File = Files.createTempDirectory(prefix).toFile().also { folders += it }

    /** A model over a store folder holding a copy of a fixture log, as the app opens it. */
    private fun fixtureModel(name: String, lock: Any = Any()): AppModel {
        val dir = tempFolder("hub-ui")
        FIXTURES.resolve("logs/$name.log").copyTo(File(dir, "records-1.log"))
        val store = PimStore(JvmFiles(), FixtureClock, SecureRandomSource, dir.path)
        assertNotEquals(Log.OpenStatus.Failed, store.open().log.status)
        return AppModel(store, lock, today = { 20270105 }).also { models += it }
    }

    /** Lets the model's reads finish, then the frame that shows them. */
    private fun ComposeUiTest.settle(model: AppModel) {
        model.awaitIdle()
        waitForIdle()
    }

    @Test
    fun opensTheBasicStoreAndListsItsNotes() = runComposeUiTest {
        val model = fixtureModel("basic")
        setContent { HubApp(model) { Label("sync page") } }
        settle(model)

        // Notes: the plain note and the note-and-task, not the plain tasks.
        onNodeWithTag("row-Fence posts").assertIsDisplayed()
        onNodeWithTag("row-Plan the shed").assertIsDisplayed()
        assertEquals(listOf("Fence posts", "Plan the shed"), model.rows.map { it.title }.sorted())

        onNodeWithTag("row-Fence posts").performClick()
        settle(model)
        onNodeWithTag("notebook-picker").assertTextContains("Fence", substring = true)
        onNodeWithTag("body").assertTextEquals("Need 12 posts.\nTreated, 2.4 m.")

        // The notebook tree filters Notes: Fence holds one note.
        onNodeWithTag("notebook-Fence").performClick()
        settle(model)
        assertEquals(listOf("Fence posts"), model.rows.map { it.title })

        onNodeWithTag("section-Tasks").performClick()
        settle(model)
        onNodeWithTag("row-Order gravel").assertIsDisplayed()
        assertEquals(setOf("Order gravel", "Measure the path", "Plan the shed"), model.rows.map { it.title }.toSet())

        // The Calendar opens on today (the fixture's today is 2027-01-05); Month shows its month.
        onNodeWithTag("section-Calendar").performClick()
        settle(model)
        onNodeWithTag("cal-title").assertTextEquals("Tue 5 January 2027")
        onNodeWithTag("cal-view-2").performClick()
        settle(model)
        onNodeWithTag("cal-title").assertTextEquals("January 2027")
        assertEquals(listOf("Builders' merchant"), model.calendarDays.first { it.date == 20270109 }.entries.map { it.title })
        onNodeWithText("Builders' merchant", substring = true).assertIsDisplayed()

        onNodeWithTag("section-Contacts").performClick()
        settle(model)
        onNodeWithTag("row-Sam Field").performClick()
        settle(model)
        // The details pane shows the picked contact (its edit window opens with a double click).
        onNodeWithTag("contact-details-title").assertTextEquals("Sam Field")
        onNodeWithText("+44 20 7946 0000").assertIsDisplayed()

        onNodeWithTag("section-Sync").performClick()
        settle(model)
        onNodeWithText("sync page").assertIsDisplayed()
    }

    @Test
    fun clicksDoNotWaitForTheStoreLock() = runComposeUiTest {
        val lock = Any()
        val model = fixtureModel("basic", lock)
        setContent { HubApp(model) {} }
        settle(model)

        // A "session" holds the store lock; the click returns at once and the list follows once it's free.
        val held = CountDownLatch(1)
        val release = CountDownLatch(1)
        val session = thread(isDaemon = true) { synchronized(lock) { held.countDown(); release.await() } }
        held.await()
        try {
            onNodeWithTag("section-Tasks").performClick()
            waitForIdle()
            assertEquals(Section.Notes, model.section)
        } finally {
            release.countDown()
        }
        session.join()
        settle(model)
        assertEquals(Section.Tasks, model.section)
        onNodeWithTag("row-Order gravel").assertIsDisplayed()
    }

    // The window sets syncRunning from the server's SessionStarted / SessionEnded events (SyncPageTest).
    @Test
    fun syncRunningShowsAndMakesTheEditorReadOnly() = runComposeUiTest {
        val model = fixtureModel("basic")
        setContent { HubApp(model) {} }
        assertTrue(model.editable)
        model.syncRunning = true
        onNodeWithText("Sync running: editing waits").assertIsDisplayed()
        assertFalse(model.editable)
    }

    @Test
    fun darkThemeFollowsTheSetting() = runComposeUiTest {
        var seen: Skin? = null
        setContent { HubTheme(dark = true) { seen = LocalSkin.current } }
        waitForIdle()
        assertEquals(DarkSkin, seen)
    }

    @Test
    fun firewallNoteShowsOnceAndIsRemembered() {
        val dir = File(tempFolder("hub-fw"), "new-store")
        assertTrue(firewallNoteNeeded(dir))
        markFirewallNoteShown(dir)
        assertFalse(firewallNoteNeeded(dir))
    }

    // 16.10: the start-up notice is a 480 dp dialog card in both styles; OK, Escape and the close mark close it.
    @Test
    fun theFirewallNoteIsASmallCard() {
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            runSkikoComposeUiTest(size = Size(1000f, 700f)) {
                var closed = 0
                setContent { HubTheme(skin = skin) { FirewallNote { closed++ } } }
                val width = with(density) { onNodeWithTag("firewall-note").fetchSemanticsNode().size.width.toDp().value }
                assertEquals(SMALL_DIALOG_WIDTH, width, 0.5f, "${skin.style}")
                onNodeWithTag("firewall-note-title").assertTextEquals("Allow CrossPDA Hub on your network")
                val check = controlProblems("firewall-note")
                assertTrue(check.visited >= 2 && check.problems.isEmpty(), check.problems.joinToString())
                onNodeWithTag("firewall-note").performKeyInput { pressKey(Key.Escape) }
                assertEquals(1, closed)
                onNodeWithTag("firewall-note-close").performClick()
                assertEquals(2, closed)
                onNodeWithTag("firewall-ok").performClick()
                assertEquals(3, closed)
            }
        }
    }

    @Test
    fun firewallNoteNamesThePorts() = runComposeUiTest {
        var closed = false
        setContent { FirewallNote { closed = true } }
        onNodeWithText("$PORT_DISCOVERY", substring = true).assertIsDisplayed()
        onNodeWithText("OK").performClick()
        assertTrue(closed)
    }
}
