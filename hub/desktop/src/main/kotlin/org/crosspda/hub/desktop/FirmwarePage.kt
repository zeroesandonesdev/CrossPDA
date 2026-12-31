package org.crosspda.hub.desktop

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import java.io.File
import java.nio.charset.Charset
import java.util.concurrent.Executor
import java.util.concurrent.Executors

// hub-firmware-update task 4.1 (spec "Firmware page", design D4-D6): the
// "Update firmware..." page's state and steps, kept out of the UI so they
// can be tested; ui/panels/FirmwareDialog.kt draws it.

const val FIRMWARE_PLUG_IN = "Plug the X4 Pro into this computer with a USB cable."
const val FIRMWARE_NO_TOOL = "This copy of the hub can't write firmware: its firmware tool isn't included. The Windows installer includes it."
const val FIRMWARE_NO_TOOL_FOLDER = "The hub can't prepare its firmware tool: no folder it can use was found."
const val FIRMWARE_NO_FILE_FOLDER = "The hub can't prepare the firmware files: no folder it can use was found."
const val FIRMWARE_WAITING_FOR_SYNC = "Waiting for the sync to end\u2026"
const val FIRMWARE_PREPARING = "Preparing\u2026"
const val FIRMWARE_UPDATE_NEEDS_APP = "This is a full image, for Reinstall everything. To update, choose the app image (firmware.bin)."
const val FIRMWARE_REINSTALL_NEEDS_FULL = "Reinstall everything needs a full image (a file ending in factory.bin)."
const val FIRMWARE_RELEASE_NO_FULL = "This release has no full image, so Reinstall everything needs a file."
const val FIRMWARE_REINSTALL_QUESTION = "Reinstall everything?"
const val FIRMWARE_REINSTALL_TEXT = "This reinstalls the X4 Pro's firmware from the start. Your books, settings, Wi-Fi and pairings are kept."
const val FIRMWARE_REINSTALL_WHEN = "Use it when an update doesn't fix a problem."
const val FIRMWARE_SYNC_HELD = "Sync waits until this ends."
const val FIRMWARE_DONT_EXIT = "Firmware is being written. Wait for it to finish."

/**
 * How to put the X4 Pro into download mode when esptool can't reset it (D5).
 * The left button is GPIO0, the ESP32-S3's boot strap pin, read at reset
 * (freeink-sdk docs, xteink-x4pro-support.md). To be confirmed on hardware
 * in task 4.2.
 */
val DOWNLOAD_MODE_STEPS = listOf(
    "Hold the X4 Pro's left button while you press Power, or while you plug the cable in.",
    "Let go after two seconds. The screen doesn't change.",
    "Press Look again, then start again.",
)

/** Where the firmware comes from. */
enum class FirmwareSource { Release, File }

/** What the page writes: the app image (Update) or the full image (Reinstall everything). */
enum class FlashAction { Update, Reinstall }

/** How a write ended. */
enum class FinishKind { Done, Cancelled, Failed }

/** What the page is doing. */
sealed interface FlashPhase {
    data object Idle : FlashPhase
    data class Downloading(val received: Long, val total: Long) : FlashPhase
    /** Checking the file and preparing what esptool writes. */
    data object Preparing : FlashPhase
    /** Sync is held and a running session is finishing (D6). */
    data object WaitingForSync : FlashPhase
    data class Writing(val progress: FlashProgress) : FlashPhase
    /** [detail]: esptool's own text, for Details. */
    data class Finished(val kind: FinishKind, val message: String, val detail: String = "") : FlashPhase
}

/** Holding sync while firmware is written (D6). */
interface SyncHold {
    fun hold()
    fun release()
    /** No session is running. */
    fun idle(): Boolean
}

/** The page with no sync to hold (tests, or before the hub runs). */
object NoSyncHold : SyncHold {
    override fun hold() {}
    override fun release() {}
    override fun idle() = true
}

/**
 * The "Update firmware..." page (task 4.1). The UI calls the actions on its
 * thread; lookups, checks, downloads and writes run on [worker], and every
 * change is published in one snapshot. Results of a lookup that a newer one
 * replaced are dropped.
 */
class FirmwareController(
    private val releases: FirmwareReleases,
    /** Where the blank otadata image and the full image's parts are written (or the printable fallback, [esptoolFileFolder]). */
    private val workFolder: File,
    private val esptool: () -> File? = { bundledEsptool() },
    private val esptoolDir: (File) -> File? = { esptoolWorkDir(it) },
    private val findPorts: () -> List<String> = { findDevicePorts() },
    private val checkFile: (File) -> ChosenFirmware = ::checkChosenFirmware,
    private val flasher: (esptool: File, port: String, files: List<FlashFile>, workDir: File) -> Flasher = { e, p, f, w -> FlashRun(e, p, f, w) },
    private val sync: SyncHold = NoSyncHold,
    private val worker: Executor = Executors.newCachedThreadPool { r -> Thread(r, "hub-firmware").apply { isDaemon = true } },
    /** How often a held sync is checked for its end. */
    private val syncPollMs: Long = 250,
    /** What esptool prints in: the paths it prints must be encodable. */
    private val charset: Charset = esptoolOutputCharset(),
    private val programData: String? = System.getenv("ProgramData"),
) {
    var isOpen by mutableStateOf(false)
        private set
    /** The newest release; null while looking. */
    var release by mutableStateOf<ReleaseLookup?>(null)
        private set
    var source by mutableStateOf(FirmwareSource.File)
        private set
    /** The file the owner chose, checked; null before one is chosen. */
    var chosen by mutableStateOf<ChosenFirmware?>(null)
        private set
    var checkingFile by mutableStateOf(false)
        private set
    /** X4 Pro ports found; null while looking. */
    var ports by mutableStateOf<List<String>?>(null)
        private set
    var port by mutableStateOf<String?>(null)
        private set
    /** The download-mode steps show (D5): the owner says it is plugged in, or the device couldn't be reached. */
    var showSteps by mutableStateOf(false)
        private set
    /** esptool is being looked for. */
    var checkingTool by mutableStateOf(true)
        private set
    /** Why firmware can't be written at all (no esptool, as in a run from Gradle or on Linux); null when it can. */
    var toolProblem by mutableStateOf<String?>(null)
        private set
    var phase by mutableStateOf<FlashPhase>(FlashPhase.Idle)
        private set
    /** "Reinstall everything?" is asked. */
    var askingReinstall by mutableStateOf(false)
        private set
    /** What Try again repeats. */
    var lastAction by mutableStateOf<FlashAction?>(null)
        private set
    /** Closing the hub was refused while writing. */
    var exitRefused by mutableStateOf(false)
        private set
    /** Counts each time the Reinstall question closes, so the page takes the focus back. */
    var questionClosed by mutableStateOf(0)
        private set
    /** What the last write was of: the source and its file or asset, so Try again knows if it changed. */
    private var lastTarget: Any? = null

    private val lock = Any()
    private var releaseSeq = 0
    private var portsSeq = 0
    private var fileSeq = 0
    private var tool: Pair<File, File>? = null
    private var download: DownloadCancel? = null
    private var run: Flasher? = null
    private var cancelAsked = false

    val busy: Boolean get() = phase.let {
        it is FlashPhase.Downloading || it == FlashPhase.Preparing || it == FlashPhase.WaitingForSync || it is FlashPhase.Writing
    }

    /** Cancel works before writing starts: while downloading, preparing, waiting for sync, or connecting. */
    val canCancel: Boolean get() = phase.let {
        it is FlashPhase.Downloading || it == FlashPhase.Preparing || it == FlashPhase.WaitingForSync ||
            (it is FlashPhase.Writing && it.progress.step == FlashStep.Connecting)
    }

    val canClose: Boolean get() = !busy

    /** Why Update is greyed; null when it can start, "" while something is still being looked up. */
    val updateBlocker: String? get() = blocker(FlashAction.Update)

    /** Why Reinstall everything is greyed, as [updateBlocker]. */
    val reinstallBlocker: String? get() = blocker(FlashAction.Reinstall)

    val canUpdate: Boolean get() = !busy && updateBlocker == null
    val canReinstall: Boolean get() = !busy && reinstallBlocker == null

    /** The greyed buttons' reasons that the page doesn't already show elsewhere (the tool, the cable, the file's problem, the release's). */
    val otherReasons: List<String>
        get() {
            val shown = setOfNotNull("", toolProblem, FIRMWARE_PLUG_IN, chosen?.checked?.problem, (release as? ReleaseLookup.Failed)?.message)
            return listOfNotNull(updateBlocker, reinstallBlocker).filter { it !in shown }.distinct()
        }

    private fun blocker(action: FlashAction): String? {
        if (checkingTool) return ""
        toolProblem?.let { return it }
        val firmware = when (source) {
            FirmwareSource.Release -> when (val r = release) {
                is ReleaseLookup.Found -> if (action == FlashAction.Reinstall && r.release.factory == null) FIRMWARE_RELEASE_NO_FULL else null
                is ReleaseLookup.Failed -> r.message
                else -> ""
            }
            FirmwareSource.File -> {
                val c = chosen
                when {
                    checkingFile || c == null -> ""
                    !c.checked.usable -> c.checked.problem
                    action == FlashAction.Update && c.kind != FirmwareKind.App -> FIRMWARE_UPDATE_NEEDS_APP
                    action == FlashAction.Reinstall && c.kind != FirmwareKind.Factory -> FIRMWARE_REINSTALL_NEEDS_FULL
                    else -> null
                }
            }
        }
        if (firmware != null) return firmware
        return if (port == null) FIRMWARE_PLUG_IN else null
    }

    /** Opens the page: finds esptool and the ports, and looks for the newest release unless one was found. */
    fun open() {
        if (isOpen) return
        publish {
            isOpen = true
            if (!busy) phase = FlashPhase.Idle
            askingReinstall = false
            exitRefused = false
        }
        findTool()
        if (release !is ReleaseLookup.Found) lookForRelease()
        lookForPorts()
    }

    /** Closes the page; not while busy. */
    fun close() {
        if (busy) return
        publish {
            isOpen = false
            askingReinstall = false
            showSteps = false
        }
    }

    /**
     * Whether the hub may close now. While writing, no: the page says to
     * wait. Before writing, what is under way is cancelled first.
     */
    fun mayExit(): Boolean {
        if (!busy) return true
        if (canCancel && cancel()) return true
        publish { exitRefused = true }
        return false
    }

    /** Finds esptool and the folder to run it in, off the UI thread. */
    private fun findTool() {
        publish { checkingTool = true }
        worker.execute {
            val (exe, dir) = try {
                val e = esptool()
                e to e?.let(esptoolDir)
            } catch (e: Exception) {
                null to null
            }
            synchronized(lock) { tool = if (exe != null && dir != null) exe to dir else null }
            publish {
                toolProblem = when {
                    exe == null -> FIRMWARE_NO_TOOL
                    dir == null -> FIRMWARE_NO_TOOL_FOLDER
                    else -> null
                }
                checkingTool = false
            }
        }
    }

    /** Looks for the newest release (again, after "Can't reach the releases page"). */
    fun lookForRelease() {
        val seq = synchronized(lock) { ++releaseSeq }
        publish { release = null }
        worker.execute {
            val found = try {
                releases.latest()
            } catch (e: Exception) {
                ReleaseLookup.Failed(RELEASES_UNREACHABLE)
            }
            publish {
                if (seq != releaseSeq) return@publish
                release = found
                // The release is the default until the owner chooses a file.
                if (found is ReleaseLookup.Found && chosen == null && !checkingFile) source = FirmwareSource.Release
            }
        }
    }

    /** Lists the X4 Pro ports again, keeping the chosen one if it is still there. */
    fun lookForPorts() {
        val seq = synchronized(lock) { ++portsSeq }
        publish { ports = null }
        worker.execute {
            val found = try {
                findPorts()
            } catch (e: Exception) {
                emptyList()
            }
            publish {
                if (seq != portsSeq) return@publish
                ports = found
                port = port?.takeIf { it in found } ?: found.firstOrNull()
                if (found.isNotEmpty() && phase !is FlashPhase.Finished) showSteps = false
            }
        }
    }

    /** "It is plugged in": shows the download-mode steps and looks again. */
    fun pluggedIn() {
        publish { showSteps = true }
        lookForPorts()
    }

    fun choosePort(p: String) = publish { if (!busy && ports?.contains(p) == true) port = p }

    fun chooseSource(s: FirmwareSource) = publish { if (!busy) source = s }

    /** A file from "Choose a file...": checked off the UI thread, then shown. */
    fun fileChosen(file: File) {
        if (busy) return
        val seq = synchronized(lock) { ++fileSeq }
        publish {
            source = FirmwareSource.File
            checkingFile = true
            if (phase is FlashPhase.Finished) phase = FlashPhase.Idle
        }
        worker.execute {
            val checked = safeCheck(file)
            publish {
                if (seq != fileSeq) return@publish
                chosen = checked
                checkingFile = false
            }
        }
    }

    private fun safeCheck(file: File): ChosenFirmware = try {
        checkFile(file)
    } catch (e: Exception) {
        ChosenFirmware(FirmwareKind.App, CheckedFirmware(file, file.length(), problem = FIRMWARE_UNREADABLE))
    }

    fun update() = start(FlashAction.Update)

    fun askReinstall() = publish { if (canReinstall) askingReinstall = true }

    fun cancelReinstall() = publish { closeQuestion() }

    fun confirmReinstall() {
        publish { closeQuestion() }
        start(FlashAction.Reinstall)
    }

    /** Call inside [publish]. */
    private fun closeQuestion() {
        if (!askingReinstall) return
        askingReinstall = false
        questionClosed++
    }

    /** Try again: the last action, from the start; Reinstall asks again if the firmware changed since. */
    fun tryAgain() {
        val action = lastAction ?: return
        if (action == FlashAction.Reinstall && target() != lastTarget) askReinstall() else start(action)
    }

    /** The firmware a write would use now. */
    private fun target(): Any? = when (source) {
        FirmwareSource.Release -> (release as? ReleaseLookup.Found)?.release
        FirmwareSource.File -> chosen?.checked?.file
    }

    /**
     * Stops the download, the preparing, the wait for sync or the connecting.
     * False when it can't: writing has started (esptool may say so a moment
     * after it does), and the page then shows writing.
     */
    fun cancel(): Boolean {
        val (d, r) = synchronized(lock) {
            if (!canCancel) return false
            cancelAsked = true
            download to run
        }
        d?.cancel()
        if (r == null || r.cancel()) return true
        publish {
            synchronized(lock) { cancelAsked = false }
            val now = phase
            if (now is FlashPhase.Writing && now.progress.step == FlashStep.Connecting) phase = FlashPhase.Writing(FlashProgress(FlashStep.Writing))
        }
        return false
    }

    private fun start(action: FlashAction) {
        var job: Job? = null
        publish {
            if (busy || blocker(action) != null) return@publish
            val (exe, dir) = synchronized(lock) { tool } ?: return@publish
            val p = port ?: return@publish
            val j = when (source) {
                FirmwareSource.Release -> {
                    val rel = (release as ReleaseLookup.Found).release
                    Job(action, exe, dir, p, if (action == FlashAction.Update) rel else rel.factory!!, null)
                }
                FirmwareSource.File -> Job(action, exe, dir, p, null, chosen!!.checked.file)
            }
            phase = j.release?.let { FlashPhase.Downloading(0, it.size) } ?: FlashPhase.Preparing
            lastAction = action
            lastTarget = target()
            askingReinstall = false
            exitRefused = false
            job = j
        }
        val j = job ?: return
        val cancel = DownloadCancel()
        synchronized(lock) {
            cancelAsked = false
            download = cancel
            run = null
        }
        worker.execute {
            val end = try {
                runJob(j, cancel)
            } catch (t: Throwable) {
                val wrote = phase.let { it is FlashPhase.Writing && it.progress.step != FlashStep.Connecting }
                FlashPhase.Finished(FinishKind.Failed, if (wrote) FLASH_STOPPED else FLASH_NOT_STARTED, t.toString())
            }
            finish(end)
        }
    }

    private class Job(val action: FlashAction, val esptool: File, val workDir: File, val port: String, val release: FirmwareRelease?, val file: File?)

    /** The whole write; anything unexpected ends it as failed, and sync is always released. */
    private fun runJob(j: Job, cancel: DownloadCancel): FlashPhase.Finished {
        var held = false
        var writing = false
        val made = ArrayList<File>()
        try {
            val file = if (j.release != null) {
                val r = releases.download(j.release, { got, total -> publish { if (phase is FlashPhase.Downloading) phase = FlashPhase.Downloading(got, total) } }, cancel)
                when (r) {
                    is DownloadResult.Ready -> r.firmware.file
                    DownloadResult.Cancelled -> return cancelled()
                    is DownloadResult.Failed -> return FlashPhase.Finished(FinishKind.Failed, r.message)
                }
            } else {
                j.file!!
            }
            publish { phase = FlashPhase.Preparing }
            val folder = esptoolFileFolder(workFolder, charset, programData) ?: return FlashPhase.Finished(FinishKind.Failed, FIRMWARE_NO_FILE_FOLDER)
            folder.mkdirs()
            // Each run's own files, so two runs (or two users of the shared folder) never meet; deleted below.
            fun fresh(prefix: String) = File.createTempFile(prefix, ".bin", folder).also { made += it }
            val files = if (j.action == FlashAction.Reinstall) {
                // Read once: what is checked is what is written.
                val bytes = file.readBytes()
                val checked = checkFactoryImage(file, bytes)
                if (!checked.usable) return FlashPhase.Finished(FinishKind.Failed, checked.problem!!)
                writeReinstallParts(bytes, factoryLayout(bytes)!!, fresh("full-boot-"), fresh("full-rest-"))
            } else {
                // Checked again: a chosen file may have changed since it was chosen.
                val again = safeCheck(file)
                if (!again.checked.usable) return FlashPhase.Finished(FinishKind.Failed, again.checked.problem!!)
                if (again.kind != FirmwareKind.App) return FlashPhase.Finished(FinishKind.Failed, FIRMWARE_UPDATE_NEEDS_APP)
                // esptool prints the path: an app image elsewhere is copied in.
                val app = if (canPrint(file, charset)) file else fresh("app-").also { file.copyTo(it, overwrite = true) }
                updateFiles(app, writeBlankOtadata(fresh("otadata-blank-")))
            }
            if (cancelRequested()) return cancelled()
            sync.hold()
            held = true
            if (!sync.idle()) publish { phase = FlashPhase.WaitingForSync }
            while (!sync.idle()) {
                if (cancelRequested()) return cancelled()
                Thread.sleep(syncPollMs)
            }
            val flash = flasher(j.esptool, j.port, files, j.workDir)
            synchronized(lock) {
                if (cancelAsked) return cancelled()
                run = flash
            }
            publish { phase = FlashPhase.Writing(FlashProgress(FlashStep.Connecting)) }
            val outcome = flash.run { p ->
                if (p.step != FlashStep.Connecting) writing = true
                publish { phase = FlashPhase.Writing(p) }
            }
            return when (outcome) {
                FlashOutcome.Done -> FlashPhase.Finished(FinishKind.Done, FLASH_DONE)
                FlashOutcome.Cancelled -> cancelled()
                is FlashOutcome.Failed -> {
                    if (outcome.failure == FlashFailure.NOT_REACHED) publish { showSteps = true }
                    FlashPhase.Finished(FinishKind.Failed, outcome.message, outcome.detail)
                }
            }
        } catch (e: InterruptedException) {
            Thread.currentThread().interrupt()
            return if (writing) FlashPhase.Finished(FinishKind.Failed, FLASH_STOPPED) else cancelled()
        } catch (e: Exception) {
            return FlashPhase.Finished(FinishKind.Failed, if (writing) FLASH_STOPPED else FLASH_NOT_STARTED, e.toString())
        } finally {
            if (held) sync.release()
            made.forEach { it.delete() }
        }
    }

    private fun cancelRequested() = synchronized(lock) { cancelAsked }

    private fun cancelled() = FlashPhase.Finished(FinishKind.Cancelled, FLASH_CANCELLED)

    private fun finish(end: FlashPhase.Finished) {
        synchronized(lock) {
            download = null
            run = null
            cancelAsked = false
        }
        publish {
            phase = end
            exitRefused = false
        }
        // It may have been unplugged, or come back on another port. Not after Done: it is restarting.
        if (end.kind == FinishKind.Failed) lookForPorts()
    }

    private fun publish(block: () -> Unit) {
        synchronized(lock) { Snapshot.withMutableSnapshot(block) }
    }
}
