package org.crosspda.hub.desktop

import java.awt.EventQueue
import java.io.File
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNotEquals
import kotlin.test.assertNull
import kotlin.test.assertTrue

// Task 14.4: the Windows file dialog's pure parts and the fallback, on Linux.

class FileDialogsTest {
    private class Recording(val result: () -> File?) : FileChooser {
        val calls = ArrayList<String>()
        override fun saveFile(defaultName: String): File? = result().also { calls += "save $defaultName" }
        override fun openFile(): File? = result().also { calls += "open" }
    }

    @Test
    fun guidsAreLaidOutAsWindowsStoresThem() {
        assertContentEquals(
            byteArrayOf(0, 0, 0, 0, 0, 0, 0, 0, 0xC0.toByte(), 0, 0, 0, 0, 0, 0, 0x46),
            guidBytes("00000000-0000-0000-C000-000000000046"),
        )
        val open = guidBytes(ComIds.CLSID_FILE_OPEN_DIALOG)
        assertContentEquals(
            intArrayOf(0x9C, 0x5A, 0x1C, 0xDC, 0x8A, 0xE8, 0xDE, 0x4D, 0xA5, 0xA1, 0x60, 0xF8, 0x2A, 0x20, 0xAE, 0xF7).map { it.toByte() }.toByteArray(),
            open,
        )
        for (g in listOf(ComIds.CLSID_FILE_SAVE_DIALOG, ComIds.IID_IFILE_OPEN_DIALOG, ComIds.IID_IFILE_SAVE_DIALOG)) assertEquals(16, guidBytes(g).size)
        assertFailsWith<IllegalArgumentException> { guidBytes("not-a-guid") }
        assertFailsWith<IllegalArgumentException> { guidBytes("ZC1C5A9C-E88A-4DDE-A5A1-60F82A20AEF7") }
    }

    @Test
    fun optionsKeepTheDialogsOwnAndAddTheChecks() {
        assertEquals(0x1 or 0x40 or 0x8 or 0x2, dialogOptions(save = true, current = 0x1))
        assertEquals(0x40 or 0x8 or 0x1000 or 0x800, dialogOptions(save = false, current = 0))
    }

    @Test
    fun hresultsAreChecked() {
        assertTrue(checkHr("x", ComFlags.S_OK))
        assertTrue(checkHr("x", ComFlags.S_FALSE))
        assertFalse(checkHr("Show", 0x800704C7.toInt(), cancelOk = true))
        val e = assertFailsWith<ComFailure> { checkHr("Show", 0x800704C7.toInt()) }
        assertEquals(0x800704C7.toInt(), e.hr)
        assertTrue("0x800704C7" in e.message!!)
        assertFailsWith<ComFailure> { checkHr("CoCreateInstance", 0x80004005.toInt(), cancelOk = true) }
    }

    @Test
    fun theRequestsMatchTheBackupDialogs() {
        val save = backupSaveRequest("crosspda-backup.log")
        assertTrue(save.save)
        assertEquals("Save backup", save.title)
        assertEquals("crosspda-backup.log", save.defaultName)
        assertEquals(listOf(FileType("Backup files (*.log)", "*.log")), save.types)
        assertEquals("log", save.defaultExtension)
        val open = backupOpenRequest()
        assertFalse(open.save)
        assertEquals("Choose a backup", open.title)
        assertEquals(listOf("*.log", "*.*"), open.types.map { it.pattern })
        assertNull(open.defaultName)
    }

    @Test
    fun aFailingWindowsDialogFallsBackToTheAwtOne() {
        val windows = Recording { throw IllegalStateException("ole32 not available") }
        val awt = Recording { File("/b/x.log") }
        val chooser = FallbackFileChooser(windows, awt)
        assertEquals(File("/b/x.log"), chooser.saveFile("n.log"))
        assertEquals(File("/b/x.log"), chooser.openFile())
        // After the first failure the Windows dialog isn't tried again.
        assertEquals(emptyList(), windows.calls)
        assertEquals(listOf("save n.log", "open"), awt.calls)
    }

    @Test
    fun cancellingTheWindowsDialogIsNotAFailure() {
        val windows = Recording { null }
        val awt = Recording { File("/b/x.log") }
        val chooser = FallbackFileChooser(windows, awt)
        assertNull(chooser.openFile())
        assertEquals(listOf("open"), windows.calls)
        assertEquals(emptyList(), awt.calls)
    }

    @Test
    fun theWindowsChooserAsksWithTheOwnerAndRequest() {
        val seen = ArrayList<Pair<FileRequest, Long>>()
        val chooser = WindowsFileChooser({ 42L }, show = { r, hwnd -> seen += r to hwnd; "C:\\b\\x.log" }, wait = { it() })
        assertEquals(File("C:\\b\\x.log"), chooser.saveFile("n.log"))
        assertNull(WindowsFileChooser({ 0L }, show = { _, _ -> null }, wait = { it() }).openFile())
        assertEquals(listOf(backupSaveRequest("n.log") to 42L), seen)
        // A COM failure reaches the fallback.
        val failing = WindowsFileChooser({ 1L }, show = { _, _ -> throw ComFailure("Show", 0x80004005.toInt()) }, wait = { it() })
        assertEquals(File("/a.log"), FallbackFileChooser(failing, Recording { File("/a.log") }).openFile())
    }

    @Test
    fun onlyWindowsGetsTheWindowsDialog() {
        assertIs<AwtFileChooser>(systemFileChooser(null, "Linux"))
        assertIs<FallbackFileChooser>(systemFileChooser(null, "Windows 11"))
    }

    @Test
    fun theDialogRunsOffTheUiThreadWhileItWaits() {
        assertEquals("hub-file-dialog", waitWhilePainting { Thread.currentThread().name })
        var where = ""
        var failure: Throwable? = null
        EventQueue.invokeAndWait {
            where = waitWhilePainting { Thread.currentThread().name }
            failure = runCatching { waitWhilePainting<String> { throw ComFailure("Show", 1) } }.exceptionOrNull()
        }
        assertEquals("hub-file-dialog", where)
        assertNotEquals(null, failure)
        assertIs<ComFailure>(failure)
    }
}
