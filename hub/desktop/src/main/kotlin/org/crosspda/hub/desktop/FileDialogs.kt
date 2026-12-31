package org.crosspda.hub.desktop

import org.crosspda.hub.desktop.ui.skin.windows.useBundledJnaDispatch
import java.awt.EventQueue
import java.awt.Frame
import java.awt.Toolkit
import java.io.File
import kotlin.concurrent.thread

// The file dialogs (design D17, task 14.4): on Windows the modern Common Item
// Dialog (ComFileDialog), with java.awt.FileDialog whenever that fails;
// elsewhere java.awt.FileDialog only.

/** One line of a dialog's file-type list: "Backup files (*.log)" and "*.log". */
data class FileType(val name: String, val pattern: String)

/** What a file dialog is asked for. [defaultExtension] has no dot. */
data class FileRequest(
    val save: Boolean,
    val title: String,
    val defaultName: String? = null,
    val types: List<FileType> = emptyList(),
    val defaultExtension: String? = null,
)

val BACKUP_FILES = FileType("Backup files (*.log)", "*.log")
val ALL_FILES = FileType("All files (*.*)", "*.*")
val FIRMWARE_FILES = FileType("Firmware images (*.bin)", "*.bin")

const val FIRMWARE_DIALOG_TITLE = "Choose firmware"
const val ATTACH_DIALOG_TITLE = "Attach file"
const val SAVE_COPY_DIALOG_TITLE = "Save a copy"

/** File > Back up…: the same title and suggested name as the AWT dialog, with the .log type. */
fun backupSaveRequest(defaultName: String) = FileRequest(save = true, title = "Save backup", defaultName = defaultName, types = listOf(BACKUP_FILES), defaultExtension = "log")

/** File > Restore…: backups first, everything else on request. */
fun backupOpenRequest() = FileRequest(save = false, title = "Choose a backup", types = listOf(BACKUP_FILES, ALL_FILES))

/** "Update firmware...": Choose a file... */
fun firmwareOpenRequest() = FileRequest(save = false, title = FIRMWARE_DIALOG_TITLE, types = listOf(FIRMWARE_FILES, ALL_FILES))

/**
 * [primary], and [fallback] whenever it throws; after one failure the
 * fallback is used from then on. A cancelled dialog (null) is not a failure.
 */
class FallbackFileChooser(private val primary: FileChooser, private val fallback: FileChooser) : FileChooser {
    @Volatile private var broken = false

    override fun saveFile(defaultName: String): File? = pick({ it.saveFile(defaultName) })

    override fun openFile(): File? = pick({ it.openFile() })

    override fun openFirmware(): File? = pick({ it.openFirmware() })

    override fun attachFile(replacing: String?): File? = pick({ it.attachFile(replacing) })

    override fun saveCopy(defaultName: String): File? = pick({ it.saveCopy(defaultName) })

    override fun locateFile(name: String): File? = pick({ it.locateFile(name) })

    private fun pick(ask: (FileChooser) -> File?): File? {
        if (!broken) {
            try {
                return ask(primary)
            } catch (e: Throwable) {
                if (e is VirtualMachineError) throw e
                broken = true
            }
        }
        return ask(fallback)
    }
}

/**
 * Windows' Common Item Dialog. [show] returns the chosen path, null if
 * cancelled, and throws on any failure. [owner] gives the window handle the
 * dialog is modal to; [wait] runs the dialog off the UI thread.
 */
class WindowsFileChooser(
    private val owner: () -> Long,
    private val show: (FileRequest, Long) -> String? = { r, hwnd -> ComFileDialog.show(r, hwnd) },
    private val wait: (() -> String?) -> String? = ::waitWhilePainting,
) : FileChooser {
    override fun saveFile(defaultName: String): File? = ask(backupSaveRequest(defaultName))

    override fun openFile(): File? = ask(backupOpenRequest())

    override fun openFirmware(): File? = ask(firmwareOpenRequest())

    override fun attachFile(replacing: String?): File? =
        ask(FileRequest(save = false, title = if (replacing != null) "Replace \"$replacing\"" else ATTACH_DIALOG_TITLE, types = listOf(ALL_FILES)))

    override fun saveCopy(defaultName: String): File? = ask(FileRequest(save = true, title = SAVE_COPY_DIALOG_TITLE, defaultName = defaultName, types = listOf(ALL_FILES)))

    override fun locateFile(name: String): File? = ask(FileRequest(save = false, title = "Locate \"$name\"", defaultName = name, types = listOf(ALL_FILES)))

    private fun ask(r: FileRequest): File? {
        val hwnd = owner()
        return wait { show(r, hwnd) }?.let(::File)
    }
}

/**
 * Runs [work] on its own thread. On the AWT thread a secondary loop keeps
 * events (and so painting) going until it is done, as a modal dialog does.
 */
fun <T> waitWhilePainting(work: () -> T): T {
    // Always a fresh thread, so COM can start apartment-threaded whatever the caller's thread is.
    val loop = if (EventQueue.isDispatchThread()) Toolkit.getDefaultToolkit().systemEventQueue.createSecondaryLoop() else null
    var result: Result<T>? = null
    val t = thread(name = "hub-file-dialog", isDaemon = true) {
        result = runCatching(work)
        loop?.exit()
    }
    // enter() returns at once if exit() came first.
    loop?.enter()
    t.join()
    return result!!.getOrThrow()
}

/** The file dialogs for [frame] on [osName]: Windows' own with the AWT ones behind it, else the AWT ones. */
fun systemFileChooser(frame: Frame?, osName: String = System.getProperty("os.name").orEmpty()): FileChooser {
    val awt = AwtFileChooser(frame)
    if (!osName.startsWith("Windows")) return awt
    useBundledJnaDispatch()
    return FallbackFileChooser(WindowsFileChooser({ ComFileDialog.windowHandle(frame) }), awt)
}
