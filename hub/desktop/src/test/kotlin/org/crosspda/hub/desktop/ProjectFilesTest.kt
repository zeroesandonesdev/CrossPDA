package org.crosspda.hub.desktop

import androidx.compose.ui.geometry.Size
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertContentDescriptionEquals
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.pressKey
import androidx.compose.ui.test.onRoot
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.store.AttachmentFiles
import org.crosspda.hub.store.BlobFiles
import org.crosspda.hub.store.ByteSource
import org.crosspda.hub.store.FileInfo
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.JvmFiles
import org.crosspda.hub.store.Log
import org.crosspda.hub.store.MemoryBlobFiles
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.Role
import org.crosspda.hub.store.SecureRandomSource
import org.crosspda.hub.store.Sha256
import org.crosspda.hub.store.WallClock
import org.crosspda.hub.store.fileFields
import org.crosspda.hub.store.fileInfo
import java.io.File
import java.nio.file.Files
import java.time.ZoneId
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertNotEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

private class FilesClock(var now: Long = 1_798_804_800_000) : WallClock {
    override fun nowMs() = now
}

private const val F_TODAY = 20270105
private val F_ZONE: ZoneId = ZoneId.of("UTC")
private val F_WINDOW = Size(1200f, 800f)

/** The PC's files with hooks: [onRead] runs as a picked file is first read; [failMove] makes a move fail (keep, Save a copy). */
private class HookBlobs(val inner: MemoryBlobFiles) : BlobFiles by inner {
    var onRead: ((String) -> Unit)? = null
    var failMove: ((String) -> Boolean)? = null
    var failRemove: ((String) -> Boolean)? = null
    override fun remove(path: String): Boolean = if (failRemove?.invoke(path) == true) false else inner.remove(path)
    override fun openRead(path: String): ByteSource? {
        val source = inner.openRead(path) ?: return null
        val hook = onRead ?: return source
        return object : ByteSource {
            var first = true
            override fun read(buffer: ByteArray, offset: Int, length: Int): Int {
                if (first) {
                    first = false
                    hook(path)
                }
                return source.read(buffer, offset, length)
            }
            override fun close() = source.close()
        }
    }
    override fun move(from: String, to: String): Boolean = if (failMove?.invoke(to) == true) false else inner.move(from, to)
}

/** The file dialogs as tests answer them: each gives its set path, or null (cancelled). */
private class FakeChooser : FileChooser {
    var attach: String? = null
    var save: String? = null
    var locate: String? = null
    override fun saveFile(defaultName: String): File? = null
    override fun openFile(): File? = null
    override fun attachFile(replacing: String?): File? = attach?.let(::File)
    override fun saveCopy(defaultName: String): File? = save?.let(::File)
    override fun locateFile(name: String): File? = locate?.let(::File)
}

/**
 * pim-projects 6.5 (attachments on notes, over an in-memory file system for
 * the bytes and the PC's files) and 6.6 (target markers in the Agenda and
 * the Calendar).
 */
@OptIn(ExperimentalTestApi::class)
class ProjectFilesTest {
    private val folders = ArrayList<File>()
    private val models = ArrayList<AppModel>()
    private lateinit var store: PimStore
    private val clock = FilesClock()
    private val blobs = MemoryBlobFiles()
    private val hooks = HookBlobs(blobs)
    private val chooser = FakeChooser()
    private val opened = ArrayList<String>()
    private lateinit var files: AttachmentFiles

    @AfterTest
    fun cleanUp() {
        models.forEach(::closeModel)
        deleteFolders(folders)
    }

    private fun model(start: Section = Section.Notes): AppModel {
        val dir = Files.createTempDirectory("hub-files").toFile().also { folders += it }
        store = PimStore(JvmFiles(), clock, SecureRandomSource, dir.path).also {
            assertNotEquals(Log.OpenStatus.Failed, it.open().log.status)
        }
        files = AttachmentFiles(hooks, dir.path, SecureRandomSource)
        return AppModel(
            store, Any(), null, today = { F_TODAY }, nowMs = { clock.now }, zone = { F_ZONE }, start = start,
            attachments = files, outside = hooks, computerName = "TEST-PC", openPath = { opened += it },
        ).also { models += it }
    }

    private fun make(item: Item): RecordId {
        assertTrue(store.createItem(item), "${store.lastError}")
        return item.id
    }

    private fun ComposeUiTest.settle(model: AppModel) {
        repeat(2) {
            model.awaitIdle()
            waitForIdle()
        }
    }

    private fun ComposeUiTest.press(model: AppModel, tag: String) {
        onNodeWithTag(tag).performClick()
        settle(model)
    }

    private fun ComposeUiTest.show(model: AppModel) {
        setContent { HubTheme { HubApp(model, files = chooser) {} } }
        settle(model)
    }

    private fun sha(data: ByteArray) = Sha256().apply { update(data, 0, data.size) }.digest()

    // --- Attachments (6.5) ---

    // Attach file... copies the bytes in and makes a file item on the note; Open, Save a copy..., Rename, Replace and Remove.
    @Test
    fun aNotesAttachmentsAreAddedOpenedRenamedReplacedAndRemoved() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val note = make(Item(title = "Tile sizes", roles = Role.NOTE))
        val quote = ByteArray(1_258_291) { (it % 251).toByte() }
        blobs.put("/pc/Quote - tiler.pdf", quote)
        show(model)
        model.openItem(note)
        settle(model)
        chooser.attach = "/pc/Quote - tiler.pdf"
        onNodeWithTag("note-files").assertDoesNotExist() // no row until there is a file
        press(model, "note-more")
        press(model, "file-attach")
        val file = store.attachmentsOf(note).single()
        onNodeWithTag("file-$file").assertTextContains("Quote - tiler.pdf 1.2 MB", substring = true)
        val item = store.item(file)!!
        assertEquals("Quote - tiler", item.title)
        val info = fileInfo(item)!!
        assertEquals(Triple("Quote - tiler.pdf", quote.size.toLong(), "TEST-PC"), Triple(info.name, info.size, info.addedOn))
        assertEquals("application/pdf", info.mediaType)
        assertTrue(files.has(file, info))

        // Open: a copy in open/<id>/ under its name, which the system opens.
        press(model, "file-$file")
        press(model, "file-open")
        assertEquals(files.openPath(file, "Quote - tiler.pdf"), opened.single())
        assertContentEquals(quote, blobs.bytes(opened.single()))

        chooser.save = "/pc/copy.pdf"
        press(model, "file-$file")
        val check = controlProblems("file-$file-menu")
        assertTrue(check.visited >= 5 && check.problems.isEmpty(), "file menu (${check.visited}): " + check.problems.joinToString())
        press(model, "file-save")
        assertContentEquals(quote, blobs.bytes("/pc/copy.pdf"))

        // Rename changes the title only; the chip keeps the extension.
        press(model, "file-$file")
        press(model, "file-rename")
        onNodeWithTag("file-rename-box").performTextReplacement("Tiler quote")
        press(model, "file-rename-ok")
        assertEquals("Tiler quote", store.item(file)!!.title)
        onNodeWithTag("file-$file").assertTextContains("Tiler quote.pdf", substring = true)
        // A rename shows in the opened copy's name.
        press(model, "file-$file")
        press(model, "file-open")
        assertEquals(files.openPath(file, "Tiler quote.pdf"), opened.last())

        // Replace: a new file item on the note with the title kept; the old one is deleted and its bytes kept aside.
        val v2 = "second".encodeToByteArray()
        blobs.put("/pc/Quote v2.pdf", v2)
        chooser.attach = "/pc/Quote v2.pdf"
        press(model, "file-$file")
        press(model, "file-replace")
        val replaced = store.attachmentsOf(note).single()
        assertNotEquals(file, replaced)
        assertNull(store.item(file))
        assertEquals("Tiler quote", store.item(replaced)!!.title)
        assertTrue(blobs.exists("${files.deletedDir}/${AttachmentFiles.nameFor(file, info.sha256, info.name)}"))

        // Remove asks, then deletes it for good.
        press(model, "file-$replaced")
        press(model, "file-remove")
        onNodeWithTag("file-remove-ask").assertExists()
        press(model, "file-remove-yes")
        assertTrue(store.attachmentsOf(note).isEmpty())
        assertNull(store.item(replaced))
    }

    // D8: a file record whose bytes are elsewhere: a chip marked "not on this computer", the reason, and Locate file... with the hash check.
    @Test
    fun aFileNotOnThisComputerIsLocatedByItsHash() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val note = make(Item(title = "Tile sizes", roles = Role.NOTE))
        val bytes = "the quote".encodeToByteArray()
        val info = FileInfo("Quote.pdf", bytes.size.toLong(), sha(bytes), "application/pdf", "OTHER-PC")
        val f = Item(title = "Quote", roles = Role.FILE, unknown = fileFields(info).toMutableList())
        assertTrue(store.createAttachedFile(f, note))
        show(model)
        model.openItem(note)
        settle(model)
        onNodeWithTag("file-${f.id}").assertTextContains("not on this computer", substring = true)
        press(model, "file-${f.id}")
        onNodeWithTag("file-missing").assertTextContains("It was added on OTHER-PC.", substring = true)
        // 6.7: every control in the menu has a role and a name.
        val check = controlProblems("file-${f.id}-menu")
        assertTrue(check.visited >= 2 && check.problems.isEmpty(), "file menu (${check.visited}): " + check.problems.joinToString())
        onNodeWithTag("file-open").assertDoesNotExist()
        blobs.put("/pc/wrong.pdf", "other bytes".encodeToByteArray())
        chooser.locate = "/pc/wrong.pdf"
        press(model, "file-locate")
        assertEquals("That isn't the same file: its contents are different", model.editError)
        assertTrue(!files.has(f.id, info))
        blobs.put("/pc/Quote.pdf", bytes)
        chooser.locate = "/pc/Quote.pdf"
        press(model, "file-${f.id}")
        press(model, "file-locate")
        assertTrue(files.has(f.id, info))
        onNodeWithTag("file-${f.id}").assertTextEquals("Quote.pdf 9 bytes")
    }

    // --- Target markers (6.6) ---

    // D10, D18: a target marker on its day in the Agenda (all day) and every Calendar mode, for every project not in the trash.
    @Test
    fun targetMarkersShowForProjectsNotInTheTrash() {
        model()
        val bath = make(Item(title = "Bathroom renovation", roles = Role.PROJECT, projectTarget = 20270129))
        val old = make(Item(title = "Old", roles = Role.PROJECT, projectTarget = 20270129))
        assertTrue(store.trashItem(old))
        val day = buildAgendaDay(store, AgendaFilter(), 20270129, F_TODAY, 0, F_ZONE)
        assertEquals(listOf(AgendaEntry.Kind.Target to bath), day.map { it.kind to it.item })
        for (mode in CalendarMode.entries) {
            val days = calendarDays(store, 20270125, 20270131, F_TODAY, mode, F_ZONE) { displayTitle(store.item(it)!!) }
            val entries = days.flatMap { d -> d.entries.map { d.date to it } }
            assertEquals(listOf(20270129 to "Target: Bathroom renovation"), entries.map { it.first to it.second.text }, "$mode")
        }
    }

    // The Agenda's row opens the project with a double-click; Delete on it says the date belongs to the project.
    @Test
    fun theAgendaMarkerOpensItsProject() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model(Section.Agenda)
        val bath = make(Item(title = "Bathroom renovation", roles = Role.PROJECT, projectTarget = F_TODAY))
        show(model)
        val tag = "agenda-row-$F_TODAY-Target: Bathroom renovation"
        onNodeWithTag(tag).performClick()
        settle(model)
        val row = model.agendaDays.first { it.date == F_TODAY }.rows!!.single { it.kind == AgendaEntry.Kind.Target }
        assertEquals("all day", row.time)
        model.deleteFromAgenda(row)
        settle(model)
        assertEquals(TARGET_DELETE, model.editError)
        assertNull(store.item(bath)!!.trashedAt)
        onNodeWithTag(tag).performMouseInput { doubleClick() }
        settle(model)
        assertEquals(Section.Projects, model.section)
        onNodeWithTag("project-title").assertTextEquals("Bathroom renovation")
    }

    // The Month box (narrow) shows the flag and the project's name; the Day view says "Target: ..."; a double-click opens it.
    @Test
    fun theCalendarMarkerIsAFlagAndNameWhereNarrow() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        make(Item(title = "Bathroom renovation", roles = Role.PROJECT, projectTarget = 20270129))
        show(model)
        model.showCalendar(view = CalendarView.Month, date = 20270129)
        press(model, "section-Calendar")
        val tag = "entry-20270129-Target: Bathroom renovation"
        // Read once, as "Target: ..."; the name drawn beside the flag is not read again.
        onNodeWithTag(tag).assertContentDescriptionEquals("Target: Bathroom renovation")
        onNodeWithText("Bathroom renovation", useUnmergedTree = true).assertDoesNotExist()
        onNodeWithText("Target: Bathroom renovation", useUnmergedTree = true).assertDoesNotExist()
        model.showCalendar(view = CalendarView.Day, date = 20270129)
        settle(model)
        onNodeWithText("Target: Bathroom renovation", useUnmergedTree = true).assertExists()
        onNodeWithTag(tag).performMouseInput { doubleClick() }
        settle(model)
        assertEquals(Section.Projects, model.section)
    }

    // --- Review of 6.5 ---

    /** A note with an attachment "Quote.pdf" (bytes [data]) made through the model; the note and the file. */
    private fun ComposeUiTest.noteWithFile(model: AppModel, data: ByteArray = "quote".encodeToByteArray(), name: String = "Quote.pdf"): Pair<RecordId, RecordId> {
        val note = make(Item(title = "Tile sizes", roles = Role.NOTE))
        blobs.put("/pc/$name", data)
        model.attachFiles(note, listOf("/pc/$name"))
        settle(model)
        return note to store.attachmentsOf(note).last()
    }

    // Cancel during the first of three files stops the whole batch: nothing is attached and one notice names all three.
    @Test
    fun cancelStopsTheWholeBatch() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val note = make(Item(title = "Tile sizes", roles = Role.NOTE))
        for (n in listOf("a", "b", "c")) blobs.put("/pc/$n.pdf", ByteArray(200_000) { 1 })
        hooks.onRead = { model.cancelFileCopy() }
        model.attachFiles(note, listOf("/pc/a.pdf", "/pc/b.pdf", "/pc/c.pdf"))
        settle(model)
        assertTrue(store.attachmentsOf(note).isEmpty())
        assertEquals("Not attached: a.pdf (cancelled); b.pdf (cancelled); c.pdf (cancelled)", model.editError)
        assertTrue(blobs.list(files.filesDir).orEmpty().none { it.endsWith(".part") })
        // The next batch starts afresh.
        hooks.onRead = null
        model.attachFiles(note, listOf("/pc/a.pdf"))
        settle(model)
        assertEquals(1, store.attachmentsOf(note).size)
    }

    // Closing during a copy stops it and the rest of the batch; nothing is attached.
    @Test
    fun closingDuringACopyStopsTheBatch() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val note = make(Item(title = "Tile sizes", roles = Role.NOTE))
        for (n in listOf("a", "b")) blobs.put("/pc/$n.pdf", ByteArray(200_000) { 1 })
        hooks.onRead = { model.close() }
        model.attachFiles(note, listOf("/pc/a.pdf", "/pc/b.pdf"))
        val deadline = System.currentTimeMillis() + 10_000
        while (model.fileCopy != null || blobs.list(files.filesDir).orEmpty().any { it.endsWith(".part") }) {
            assertTrue(System.currentTimeMillis() < deadline, "the copy stopped")
            Thread.sleep(20)
        }
        Thread.sleep(100)
        assertTrue(store.attachmentsOf(note).isEmpty())
    }

    // The record is written but the bytes can't be moved into files/: the file is attached and the notice says how to fix it.
    @Test
    fun aCopyThatCantBeKeptIsSaidSo() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        hooks.failMove = { it.startsWith(files.filesDir) }
        val (_, file) = noteWithFile(model)
        assertEquals("\"Quote.pdf\" attached, but its copy couldn't be kept: Locate file... adds it", model.editError)
        assertTrue(!files.has(file, fileInfo(store.item(file)!!)!!))
    }

    // A note trashed while its file is copied: no file item, the copy dropped, and the reason shown.
    @Test
    fun aNoteTrashedDuringACopyGetsNoFile() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val note = make(Item(title = "Tile sizes", roles = Role.NOTE))
        blobs.put("/pc/Quote.pdf", "quote".encodeToByteArray())
        hooks.onRead = { assertTrue(store.trashItem(note)) }
        model.attachFiles(note, listOf("/pc/Quote.pdf"))
        settle(model)
        assertTrue(store.attachmentsOf(note).isEmpty())
        assertTrue(store.itemsWithRole(Role.FILE).isEmpty())
        assertTrue(model.editError.orEmpty().contains("the note was deleted"), "${model.editError}")
        assertTrue(blobs.list(files.filesDir).orEmpty().none { it.endsWith(".part") })
    }

    // Replace when the old file went meanwhile: refused, nothing attached.
    @Test
    fun replacingAFileThatWentIsRefused() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val (note, file) = noteWithFile(model)
        assertTrue(store.deleteItem(file))
        blobs.put("/pc/v2.pdf", "second".encodeToByteArray())
        model.replaceAttachment(file, "/pc/v2.pdf")
        settle(model)
        assertTrue(model.editError.orEmpty().contains("the file it replaces was removed"), "${model.editError}")
        assertTrue(store.attachmentsOf(note).isEmpty())
    }

    // A drop's URIs: a local path, a Windows share keeping its server, and no web links; a folder and a missing file
    // are named in one notice.
    @Test
    fun dropsReadSharesAndRefuseFolders() = runSkikoComposeUiTest(size = F_WINDOW) {
        // Compared as paths, so the test reads the same on Windows (where a share is \\\\server\\share).
        assertEquals(
            listOf("/home/me/a b.pdf", "//server/share/q.pdf", "/home/me/c.pdf").map { java.nio.file.Paths.get(it) },
            dropPaths(listOf(
                "file:///home/me/a%20b.pdf", "file://server/share/q.pdf", "https://example.com/x.pdf", "not a uri ::",
                "file://localhost/home/me/c.pdf",
            )).map { java.nio.file.Paths.get(it) },
        )
        val model = model()
        val note = make(Item(title = "Tile sizes", roles = Role.NOTE))
        val folder = Files.createTempDirectory("hub-drop").toFile().also { folders += it }
        blobs.put("/pc/ok.pdf", "ok".encodeToByteArray())
        model.attachFiles(note, listOf(folder.path, "/pc/ok.pdf", "/pc/gone.pdf"))
        settle(model)
        assertEquals(1, store.attachmentsOf(note).size)
        assertEquals("Not attached: ${folder.name} (folders can't be attached); gone.pdf (it can't be read)", model.editError)
    }

    // Save a copy... over a file there: a failed move leaves it as it was, with no temporary file; the store's folder is refused.
    @Test
    fun saveACopyNeverHarmsTheFileThere() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val (_, file) = noteWithFile(model)
        blobs.put("/pc/old.pdf", "keep me".encodeToByteArray())
        hooks.failMove = { it == "/pc/old.pdf" }
        model.saveAttachmentCopy(file, "/pc/old.pdf")
        settle(model)
        assertEquals("Copy of \"Quote\" not saved", model.editError)
        assertContentEquals("keep me".encodeToByteArray(), blobs.bytes("/pc/old.pdf"))
        assertEquals(listOf("Quote.pdf", "old.pdf"), blobs.list("/pc").orEmpty().sorted())
        // The move fails and the old file is gone: the copy is kept under its temporary name, which the notice gives.
        hooks.failMove = { it == "/pc/new.pdf" }
        model.saveAttachmentCopy(file, "/pc/new.pdf")
        settle(model)
        val kept = blobs.list("/pc").orEmpty().single { it.startsWith("new.pdf.") && it.endsWith(".part") }
        assertEquals("Copy of \"Quote\" not put in place: it is kept as $kept", model.editError)
        assertContentEquals("quote".encodeToByteArray(), blobs.bytes("/pc/$kept"))
        blobs.remove("/pc/$kept")
        hooks.failMove = null
        model.saveAttachmentCopy(file, "${store.dir}/files/x.pdf")
        settle(model)
        assertEquals("Copy of \"Quote\" not saved: pick a folder outside the hub's own", model.editError)
        model.saveAttachmentCopy(file, "/pc/old.pdf")
        settle(model)
        assertContentEquals("quote".encodeToByteArray(), blobs.bytes("/pc/old.pdf"))
    }

    // Two files of one name open as two copies; Open, Save a copy and Locate wait while a copy runs.
    @Test
    fun twoFilesOfOneNameOpenApart() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val (note, first) = noteWithFile(model, "one".encodeToByteArray())
        blobs.put("/pc/other/Quote.pdf", "two".encodeToByteArray())
        model.attachFiles(note, listOf("/pc/other/Quote.pdf"))
        settle(model)
        val second = store.attachmentsOf(note).single { it != first }
        model.openAttachment(first)
        model.openAttachment(second)
        settle(model)
        assertEquals(2, opened.toSet().size)
        assertContentEquals("one".encodeToByteArray(), blobs.bytes(opened[0]))
        assertContentEquals("two".encodeToByteArray(), blobs.bytes(opened[1]))
        // Opened again: the same copy.
        model.openAttachment(first)
        settle(model)
        assertEquals(opened[0], opened[2])

        show(model)
        model.openItem(note)
        settle(model)
        val gate = java.util.concurrent.CountDownLatch(1)
        blobs.put("/pc/big.pdf", ByteArray(100_000) { 2 })
        hooks.onRead = { gate.await(10, java.util.concurrent.TimeUnit.SECONDS) }
        model.attachFiles(note, listOf("/pc/big.pdf"))
        val deadline = System.currentTimeMillis() + 10_000
        while (model.fileCopy == null) {
            assertTrue(System.currentTimeMillis() < deadline)
            Thread.sleep(10)
        }
        waitForIdle()
        onNodeWithTag("file-$first").performClick()
        waitForIdle()
        onNodeWithTag("file-open").assertIsNotEnabled()
        onNodeWithTag("file-save").assertIsNotEnabled()
        gate.countDown()
        settle(model)
    }

    // A file brought back (by a sync) finds its bytes in deleted/: they move back on the file thread, not while the
    // screen is read, and the chip then shows the file as here.
    @Test
    fun aFileBroughtBackFindsItsBytes() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val (note, file) = noteWithFile(model)
        val info = fileInfo(store.item(file)!!)!!
        show(model)
        model.openItem(note)
        settle(model)
        assertTrue(files.delete(file, info))
        assertTrue(!attachmentLines(store, files, store.item(note)!!).single().here) // reading moves nothing
        assertTrue(!files.has(file, info))
        model.reload()
        settle(model)
        settle(model)
        assertTrue(files.has(file, info))
        assertTrue(model.noteFiles.single().here)
    }

    // A private project's target is hidden with private items.
    @Test
    fun aPrivateProjectsMarkerHidesWithIt() {
        model()
        make(Item(title = "Surprise", roles = Role.PROJECT, projectTarget = 20270129, isPrivate = true))
        store.privateShown = false
        assertTrue(buildAgendaDay(store, AgendaFilter(), 20270129, F_TODAY, 0, F_ZONE).isEmpty())
        assertTrue(calendarDays(store, 20270125, 20270131, F_TODAY, CalendarMode.Events, F_ZONE) { "" }.all { it.entries.isEmpty() })
        store.privateShown = true
        assertEquals(1, buildAgendaDay(store, AgendaFilter(), 20270129, F_TODAY, 0, F_ZONE).size)
    }

    // In the Week grid the marker is the flag and the name (read out as "Target: ..."); Delete on it says to open the project.
    @Test
    fun theWeekMarkerIsNarrowAndDeleteIsRefused() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val bath = make(Item(title = "Bathroom renovation", roles = Role.PROJECT, projectTarget = 20270129))
        show(model)
        model.showCalendar(view = CalendarView.Week, date = 20270129)
        press(model, "section-Calendar")
        val tag = "entry-20270129-Target: Bathroom renovation"
        onNodeWithTag(tag).assertContentDescriptionEquals("Target: Bathroom renovation")
        onNodeWithText("Target: Bathroom renovation", useUnmergedTree = true).assertDoesNotExist()
        press(model, tag)
        onRoot().performKeyInput { pressKey(Key.Delete) }
        settle(model)
        assertEquals(TARGET_DELETE, model.editError)
        assertNull(store.item(bath)!!.trashedAt)
    }

    // Open when the last copy was changed and can't be replaced (another program holds it): the notice says so.
    @Test
    fun openSaysWhenTheLastCopyIsHeld() = runSkikoComposeUiTest(size = F_WINDOW) {
        val model = model()
        val (_, file) = noteWithFile(model)
        model.openAttachment(file)
        settle(model)
        val path = opened.single()
        blobs.remove(path)
        blobs.put(path, "edited elsewhere".encodeToByteArray())
        hooks.failRemove = { it == path }
        model.openAttachment(file)
        settle(model)
        assertEquals(1, opened.size)
        assertEquals("\"Quote\" not opened: its last copy is still open in another program; close it and try again", model.editError)
        hooks.failRemove = null
        model.openAttachment(file)
        settle(model)
        assertContentEquals("quote".encodeToByteArray(), blobs.bytes(path))
    }
}
