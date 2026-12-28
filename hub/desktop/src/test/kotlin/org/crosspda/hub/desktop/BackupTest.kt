package org.crosspda.hub.desktop

import androidx.compose.ui.test.assertIsDisplayed
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.desktop.ui.skin.LightSkin
import org.crosspda.hub.desktop.ui.skin.Skin
import org.crosspda.hub.desktop.ui.components.accentFillFor
import androidx.compose.ui.graphics.toPixelMap
import androidx.compose.ui.test.captureToImage
import org.crosspda.hub.desktop.ui.skin.NativeLightSkin
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.isFocused
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.input.key.Key
import org.crosspda.hub.sync.T_START
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.backups
import org.crosspda.hub.sync.FakeDevice
import org.crosspda.hub.sync.HubSide
import org.crosspda.hub.sync.pair
import org.crosspda.hub.sync.runSession
import java.io.File
import java.nio.file.Files
import java.time.ZoneOffset
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertTrue

private val BACKUP_WINDOW = Size(1100f, 900f)

/** Task 10.1: Backup… and Restore… on the desktop, with the file dialogs given paths. */
@OptIn(ExperimentalTestApi::class)
class BackupTest {
    private val models = ArrayList<AppModel>()
    private val folders = ArrayList<File>()
    private val hub = HubSide()
    private val dev = FakeDevice()
    private val dir: File = Files.createTempDirectory("hub-backup").toFile().also { folders += it }

    /** Answers the dialogs with set files and records what was asked. */
    private class FakeFiles(var save: File?, var open: File?) : FileChooser {
        val asked = ArrayList<String>()
        override fun saveFile(defaultName: String): File? = save.also { asked += "save $defaultName" }
        override fun openFile(): File? = open.also { asked += "open" }
    }

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        folders.forEach { it.deleteRecursively() }
    }

    private fun model() = AppModel(hub.store, Any(), hub.sync, today = { 20261224 }, nowMs = { hub.clock.now }, zone = { ZoneOffset.UTC }).also { models += it }

    /** The window on the Sync page, which holds Back up… and Restore… (design D12). */
    private fun ComposeUiTest.show(model: AppModel, files: FileChooser) {
        setContent { HubTheme { HubApp(model, files) {} } }
        settle(model)
        click(model, "section-Sync")
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        repeat(3) {
            model.awaitIdle()
            waitForIdle()
        }
    }

    private fun ComposeUiTest.click(model: AppModel, tag: String) {
        onNodeWithTag(tag).performClick()
        settle(model)
    }

    private fun sync() = assertEquals(true, runSession(hub, dev).hub?.ok)

    private fun later() {
        hub.clock.now += 60_000
        dev.clock.now += 60_000
    }

    private fun ComposeUiTest.gone(tag: String) = onAllNodesWithTag(tag).fetchSemanticsNodes().isEmpty()

    /** Whether the button [tag] is mostly [skin]'s accent fill. */
    private fun ComposeUiTest.onAccentFill(tag: String, skin: Skin): Boolean {
        val m = onNodeWithTag(tag).captureToImage().toPixelMap()
        val fill = accentFillFor(skin.colors)
        return (0 until m.height).sumOf { y -> (0 until m.width).count { x -> m[x, y] == fill } } > m.width * m.height / 2
    }

    /** A note made on the device and synced. */
    private fun syncedNote(): Item {
        pair(hub, dev)
        assertTrue(dev.store.ensureDefaultNotebook("Inbox"))
        val n = Item(title = "Shed plan", body = "Backup text", roles = Role.NOTE)
        assertTrue(dev.store.createItem(n))
        sync()
        later()
        return n
    }

    // 16.2 review: at the smallest window (960 x 600) no button label in the Backup section or the Restore steps is
    // cut short, in Classic and Native.
    @Test
    fun noButtonLabelIsCutAtTheSmallestWindow() {
        val n = syncedNote()
        val saved = File(dir, "mine.log")
        val files = FakeFiles(saved, saved)
        for (skin in listOf(LightSkin, NativeLightSkin)) {
            try {
                runSkikoComposeUiTest(size = Size(960f, 600f)) {
                    val model = model()
                    setContent { HubTheme(skin = skin) { HubApp(model, files) {} } }
                    settle(model)
                    click(model, "section-Sync")
                    click(model, "backup")
                    assertEquals(emptyList(), cutButtonLabels(), "the Backup section")
                    click(model, "restore")
                    assertEquals(emptyList(), cutButtonLabels(), "Restore: the two ways")
                    click(model, "restore-mode-backup")
                    assertEquals(emptyList(), cutButtonLabels(), "Restore: the check")
                    assertFalse(onAccentFill("restore-ok", skin), "Restore stays a plain button")
                    click(model, "restore-ok")
                    assertEquals(emptyList(), cutButtonLabels(), "Restore: the result")
                    assertTrue(onAccentFill("restore-done", skin), "OK is the accent button")
                    click(model, "restore-done")
                    assertNotNull(hub.store.item(n.id))
                }
            } catch (e: Throwable) {
                throw AssertionError("In the ${skin.style} style: ${e.message}", e)
            }
        }
    }

    /** hub-app spec "Backup" and "Restore from backup makes the backup win", through the window. */
    // 16.10 review: while a restore runs, Escape and the close mark do nothing; once it ends the focus is on OK.
    @Test
    fun aRunningRestoreCannotBeClosed() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        syncedNote()
        val saved = File(dir, "mine.log")
        val files = FakeFiles(saved, saved)
        val lock = Any()
        val model = AppModel(hub.store, lock, hub.sync, today = { 20261224 }, nowMs = { hub.clock.now }, zone = { ZoneOffset.UTC }).also { models += it }
        show(model, files)
        click(model, "backup")
        click(model, "restore")
        click(model, "restore-mode-latest")
        // The model's lock held elsewhere, so the restore waits in its Running step.
        val held = java.util.concurrent.CountDownLatch(1)
        val release = java.util.concurrent.CountDownLatch(1)
        val holder = kotlin.concurrent.thread {
            synchronized(lock) {
                held.countDown()
                release.await()
            }
        }
        try {
            held.await()
            onNodeWithTag("restore-ok").performClick()
            waitForIdle()
            onNodeWithTag("restore-running").assertIsDisplayed()
            onNodeWithTag("restore-dialog").performKeyInput { pressKey(Key.Escape) }
            waitForIdle()
            onNodeWithTag("restore-dialog-close").performClick()
            waitForIdle()
            onNodeWithTag("restore-running").assertIsDisplayed()
        } finally {
            release.countDown()
            holder.join()
        }
        settle(model)
        onNodeWithTag("restore-result").assertIsDisplayed()
        waitUntil(timeoutMillis = 5_000) { focusedTag() == "restore-done" }
        click(model, "restore-done")
        assertTrue(gone("restore-dialog"))
    }

    @Test
    fun aBackupSavedHereRestoresAndSyncsToTheDevice() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        val n = syncedNote()
        val saved = File(dir, "mine.log")
        val files = FakeFiles(saved, saved)
        val model = model()
        show(model, files)
        onNodeWithTag("last-backup").assertTextEquals("No backup made since the hub started")

        click(model, "backup")
        // The device's name for a backup taken now (T_START is 2026-12-24 12:00 UTC, plus a minute).
        assertEquals(listOf("save 2026-12-24-120100.log"), files.asked)
        assertEquals("Backed up to mine.log", model.editError)
        onNodeWithText("Backed up to mine.log").assertExists()
        onNodeWithTag("last-backup").assertTextEquals("Last backup 24 Dec 12:01: mine.log")
        val bytes = saved.readBytes()
        // A whole snapshot (what the device's restore checks), holding the note.
        assertTrue(assertNotNull(Log.readSnapshot(bytes)).any { it.id == n.id })
        assertFalse(File(dir, "mine.log.part").exists())

        // The device's text changes after the backup.
        later()
        assertTrue(dev.store.saveItem(dev.store.item(n.id)!!.apply { body = "Typed on the device" }))
        sync()
        later()
        model.reload()
        settle(model)

        click(model, "restore")
        onNodeWithText(RESTORE_BACKUP_HINT).assertExists()
        onNodeWithText(RESTORE_LATEST_HINT).assertExists()
        click(model, "restore-mode-backup")
        onNodeWithTag("restore-file").assertTextEquals("mine.log")
        onNodeWithTag("restore-sync-note").assertTextEquals(RESTORE_SYNC_NOTE)
        assertEquals("Typed on the device", hub.store.item(n.id)!!.body) // nothing yet
        click(model, "restore-ok")
        onNodeWithTag("restore-result").assertTextContains("Restored. Paired devices get the change at the next sync.", substring = true)
        onNodeWithTag("restore-result").assertTextContains("kept in 1 conflict note", substring = true)
        onNodeWithTag("restore-result").assertTextContains("as 2026-12-24-120300.log", substring = true)
        assertEquals(listOf("2026-12-24-120300.log"), hub.store.backups()) // the safety backup
        click(model, "restore-done")
        assertTrue(gone("restore-dialog"))

        sync()
        assertEquals("Backup text", dev.store.item(n.id)!!.body)
        assertTrue(dev.store.itemsWithRole(Role.NOTE).any { dev.store.item(it)!!.body == "Typed on the device" })
    }

    /** Cancel in the file dialog leaves the dialog open and changes nothing; a damaged file is refused. */
    @Test
    fun cancellingTheFileDialogOrADamagedFileChangesNothing() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        val n = syncedNote()
        val files = FakeFiles(null, null)
        val model = model()
        show(model, files)

        click(model, "backup")
        assertTrue(gone("edit-error"))
        click(model, "restore")
        click(model, "restore-mode-latest")
        onNodeWithTag("restore-mode-latest").assertExists() // still choosing
        assertEquals(listOf("save 2026-12-24-120100.log", "open"), files.asked)
        click(model, "restore-cancel")
        assertTrue(gone("restore-dialog"))

        val damaged = File(dir, "damaged.log").apply { writeBytes(hub.store.log.backupBytes()!!.let { it.copyOf(it.size - 4) }) }
        files.open = damaged
        click(model, "restore")
        click(model, "restore-mode-latest")
        click(model, "restore-ok")
        onNodeWithTag("restore-result").assertTextContains("Not restored", substring = true)
        assertTrue(hub.store.backups().isEmpty()) // refused before the safety backup
        assertEquals("Backup text", hub.store.item(n.id)!!.body)
    }

    /** A restore cut short is offered again on the backup it named, and finishing it clears the offer. */
    @Test
    fun aCutRestoreIsOfferedAgain() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        val n = syncedNote()
        val saved = File(dir, "2026-12-20-090000.log").apply { writeBytes(hub.store.log.backupBytes()!!) }
        assertTrue(hub.store.deleteItem(n.id))
        // As a restore cut by a crash leaves it: the marker names the file.
        assertTrue(hub.files.append("/hub/restore.unfinished", saved.absolutePath.encodeToByteArray()))
        val files = FakeFiles(null, null)
        val model = model()
        show(model, files)

        onNodeWithTag("restore-unfinished").assertExists()
        click(model, "restore-again")
        onNodeWithText("From 2026-12-20-090000.log").assertExists()
        click(model, "restore-mode-latest")
        onNodeWithTag("restore-file").assertTextEquals("2026-12-20-090000.log")
        click(model, "restore-ok")
        assertTrue(files.asked.isEmpty()) // no file dialog: the named backup was used
        onNodeWithTag("restore-result").assertTextContains("Restored.", substring = true)
        click(model, "restore-done")
        assertTrue(gone("restore-unfinished"))
        assertEquals("Backup text", hub.store.item(n.id)?.body)
    }

    /** A cut restore is told in the status bar from the start, and File, Restore again… finishes it from any screen. */
    @Test
    fun aCutRestoreIsToldAtStartupAndInTheFileMenu() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        val n = syncedNote()
        val saved = File(dir, "2026-12-20-090000.log").apply { writeBytes(hub.store.log.backupBytes()!!) }
        assertTrue(hub.store.deleteItem(n.id))
        assertTrue(hub.files.append("/hub/restore.unfinished", saved.absolutePath.encodeToByteArray()))
        val files = FakeFiles(null, null)
        val model = model()
        setContent { HubTheme { HubApp(model, files) {} } }
        settle(model)
        assertEquals(Section.Notes, model.section)
        onNodeWithTag("status-state").assertTextEquals(RESTORE_UNFINISHED_STATUS)
        onNodeWithTag("menu-file").performClick()
        waitForIdle()
        click(model, "menu-file-restore-again")
        onNodeWithText("From 2026-12-20-090000.log").assertExists()
        click(model, "restore-mode-latest")
        click(model, "restore-ok")
        click(model, "restore-done")
        onNodeWithTag("status-state").assertTextEquals("Ready")
        onNodeWithTag("menu-file").performClick()
        waitForIdle()
        assertTrue(gone("menu-file-restore-again"))
    }

    /** An open dialog takes every click: nothing under it changes, and Restore… can't start a second restore. */
    @Test
    fun anOpenDialogBlocksTheWindowUnderIt() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        syncedNote()
        val files = FakeFiles(null, null)
        val model = model()
        show(model, files)
        click(model, "restore")
        click(model, "section-Tasks")
        assertEquals(Section.Sync, model.section)
        click(model, "restore") // under the dialog, and disabled
        click(model, "backup")
        assertTrue(files.asked.isEmpty())
        onNodeWithTag("restore-mode-backup").assertExists() // the dialog is as it was
        click(model, "restore-cancel")
        click(model, "section-Tasks")
        assertEquals(Section.Tasks, model.section)
    }

    /** A backup asked for during a session is taken once it ends (design D12), never from a half-merged store. */
    @Test
    fun aBackupDuringASessionWaitsForIt() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        syncedNote()
        val saved = File(dir, "during.log")
        val model = model()
        show(model, FakeFiles(saved, null))
        val s = hub.sync.session(dev.pairingId)
        s.receive(org.crosspda.hub.sync.Frames.encode(dev.start().single()))
        assertTrue(hub.sync.busy)
        click(model, "backup")
        assertFalse(saved.exists())
        s.connectionLost()
        settle(model)
        assertTrue(saved.exists())
        assertEquals("Backed up to during.log", model.editError)
    }

    /** ".log" is added to a typed name without one; the hub's own folder is refused; a file that can't be read says why. */
    @Test
    fun backupNamesFoldersAndUnreadableFiles() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        syncedNote()
        val files = FakeFiles(File(dir, "mine"), File(dir, "missing.log"))
        val model = model()
        show(model, files)
        click(model, "backup")
        assertTrue(File(dir, "mine.log").isFile)
        assertEquals("Backed up to mine.log", model.editError)

        files.save = File("/hub/backups/inside.log") // the store's folder (HubSide's is /hub)
        click(model, "backup")
        assertEquals("Backup not saved: choose a folder outside the hub's own folder", model.editError)

        click(model, "restore")
        click(model, "restore-mode-latest")
        click(model, "restore-ok")
        onNodeWithTag("restore-result").assertTextContains("Not restored: can't read missing.log", substring = true)

        // A bare name in the marker (as the device writes it) is one of the hub's own backups.
        assertEquals(File("/hub/backups/2026-12-20-090000.log"), model.restoreAgainFile("2026-12-20-090000.log"))
        assertEquals(File(dir, "x.log"), model.restoreAgainFile(File(dir, "x.log").path))
    }

    /** Tab moves only between the dialog's controls: past the last it stays in the dialog. */
    @Test
    fun tabStaysInsideAnOpenDialog() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        syncedNote()
        val model = model()
        show(model, FakeFiles(null, null))
        click(model, "restore")
        repeat(12) {
            onRoot().performKeyInput { pressKey(Key.Tab) }
            waitForIdle()
            val focused = onAllNodes(isFocused()).fetchSemanticsNodes()
            assertEquals(1, focused.size, "tab ${it + 1}")
            onNode(isFocused()).assert(hasTestTag("modal-focus") or hasAnyAncestor(hasTestTag("restore-dialog")))
        }
    }

    /** A typed name without ".log" never replaces an existing "<name>.log" the file dialog didn't ask about. */
    @Test
    fun anAddedExtensionNeverReplacesAFileUnasked() = runSkikoComposeUiTest(size = BACKUP_WINDOW) {
        syncedNote()
        val old = File(dir, "mine.log").apply { writeText("keep me") }
        val model = model()
        show(model, FakeFiles(File(dir, "mine"), null))
        click(model, "backup")
        assertEquals("keep me", old.readText())
        assertEquals("Backup not saved: mine.log already exists; choose it by its full name to replace it", model.editError)
    }

    /** One of the hub's own backups is named bare in the marker, so the restore keeps it until done, as on the device. */
    @Test
    fun ownBackupsAreNamedBareInTheMarker() {
        val folder = File(dir, "store").apply { mkdirs() }
        val store = org.crosspda.hub.store.PimStore(
            org.crosspda.hub.store.JvmFiles(), org.crosspda.hub.store.FakeClock(T_START), org.crosspda.hub.store.CountingRandom(), folder.path,
        )
        store.open()
        val model = AppModel(store, Any(), null, today = { 20261224 }, nowMs = { T_START }).also { models += it }
        val own = File(folder, "backups/2026-12-20-090000.log")
        // Through another path to the same folder: compared as canonical files.
        assertEquals("2026-12-20-090000.log", model.restoreLabel(File(folder, "backups/../backups/2026-12-20-090000.log")))
        assertEquals("2026-12-20-090000.log", model.restoreLabel(own))
        val elsewhere = File(dir, "2026-12-20-090000.log")
        assertEquals(elsewhere.absolutePath, model.restoreLabel(elsewhere))
    }

    /** A refused restore never claims text was kept in conflict notes. */
    @Test
    fun aRefusedRestoreSaysNothingWasReplaced() {
        val refused = restoreResultText(org.crosspda.hub.sync.HubRestoreResult(org.crosspda.hub.store.RestoreStatus.Refused, "2026-12-31-120000.log", 1, 1))
        assertFalse("kept in" in refused, refused)
        assertTrue("so nothing was replaced" in refused, refused)
        val done = restoreResultText(org.crosspda.hub.sync.HubRestoreResult(org.crosspda.hub.store.RestoreStatus.Done, null, 2))
        assertTrue("kept in 2 conflict notes" in done, done)
    }
}
