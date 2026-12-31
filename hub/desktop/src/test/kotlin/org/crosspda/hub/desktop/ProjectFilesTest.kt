package org.crosspda.hub.desktop

import androidx.compose.ui.geometry.Size
import androidx.compose.ui.test.ComposeUiTest
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertTextContains
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.doubleClick
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.onNodeWithText
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.performMouseInput
import androidx.compose.ui.test.performTextReplacement
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import org.crosspda.hub.desktop.ui.skin.HubTheme
import org.crosspda.hub.store.AttachmentFiles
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
        files = AttachmentFiles(blobs, dir.path, SecureRandomSource)
        return AppModel(
            store, Any(), null, today = { F_TODAY }, nowMs = { clock.now }, zone = { F_ZONE }, start = start,
            attachments = files, outside = blobs, computerName = "TEST-PC", openPath = { opened += it },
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
        onNodeWithTag("file-Quote - tiler.pdf").assertTextContains("Quote - tiler.pdf 1.2 MB", substring = true)
        val file = store.attachmentsOf(note).single()
        val item = store.item(file)!!
        assertEquals("Quote - tiler", item.title)
        val info = fileInfo(item)!!
        assertEquals(Triple("Quote - tiler.pdf", quote.size.toLong(), "TEST-PC"), Triple(info.name, info.size, info.addedOn))
        assertEquals("application/pdf", info.mediaType)
        assertTrue(files.has(file, info))

        // Open: a copy in open/ under its name, which the system opens.
        press(model, "file-Quote - tiler.pdf")
        press(model, "file-open")
        assertEquals("${files.openDir}/Quote - tiler.pdf", opened.single())
        assertContentEquals(quote, blobs.bytes(opened.single()))

        chooser.save = "/pc/copy.pdf"
        press(model, "file-Quote - tiler.pdf")
        press(model, "file-save")
        assertContentEquals(quote, blobs.bytes("/pc/copy.pdf"))

        // Rename changes the title only; the chip keeps the extension.
        press(model, "file-Quote - tiler.pdf")
        press(model, "file-rename")
        onNodeWithTag("file-rename-box").performTextReplacement("Tiler quote")
        press(model, "file-rename-ok")
        assertEquals("Tiler quote", store.item(file)!!.title)
        onNodeWithTag("file-Tiler quote.pdf").assertExists()

        // Replace: a new file item on the note with the title kept; the old one is deleted and its bytes kept aside.
        val v2 = "second".encodeToByteArray()
        blobs.put("/pc/Quote v2.pdf", v2)
        chooser.attach = "/pc/Quote v2.pdf"
        press(model, "file-Tiler quote.pdf")
        press(model, "file-replace")
        val replaced = store.attachmentsOf(note).single()
        assertNotEquals(file, replaced)
        assertNull(store.item(file))
        assertEquals("Tiler quote", store.item(replaced)!!.title)
        assertTrue(blobs.exists("${files.deletedDir}/${AttachmentFiles.nameFor(file, info.sha256, info.name)}"))

        // Remove asks, then deletes it for good.
        press(model, "file-Tiler quote.pdf")
        press(model, "file-remove")
        onNodeWithTag("file-remove-ask").assertExists()
        press(model, "file-remove-yes")
        assertTrue(store.attachmentsOf(note).isEmpty())
        assertNull(store.item(replaced))
    }

    // D8: a file record whose bytes are elsewhere: a dimmed chip, the reason, and Locate file... with the hash check.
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
        onNodeWithTag("file-Quote.pdf").assertTextContains("not on this computer", substring = true)
        press(model, "file-Quote.pdf")
        onNodeWithTag("file-missing").assertTextContains("It was added on OTHER-PC.", substring = true)
        onNodeWithTag("file-open").assertDoesNotExist()
        blobs.put("/pc/wrong.pdf", "other bytes".encodeToByteArray())
        chooser.locate = "/pc/wrong.pdf"
        press(model, "file-locate")
        assertEquals("That isn't the same file: its contents are different", model.editError)
        assertTrue(!files.has(f.id, info))
        blobs.put("/pc/Quote.pdf", bytes)
        chooser.locate = "/pc/Quote.pdf"
        press(model, "file-Quote.pdf")
        press(model, "file-locate")
        assertTrue(files.has(f.id, info))
        onNodeWithTag("file-Quote.pdf").assertTextEquals("Quote.pdf 9 bytes")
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
        onNodeWithTag(tag).assertExists()
        onNodeWithText("Bathroom renovation", useUnmergedTree = true).assertExists()
        onNodeWithText("Target: Bathroom renovation", useUnmergedTree = true).assertDoesNotExist()
        model.showCalendar(view = CalendarView.Day, date = 20270129)
        settle(model)
        onNodeWithText("Target: Bathroom renovation", useUnmergedTree = true).assertExists()
        onNodeWithTag(tag).performMouseInput { doubleClick() }
        settle(model)
        assertEquals(Section.Projects, model.section)
    }
}
