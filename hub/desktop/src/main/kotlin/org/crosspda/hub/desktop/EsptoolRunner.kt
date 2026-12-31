package org.crosspda.hub.desktop

import java.io.File
import java.io.IOException
import java.io.InputStream
import java.io.InputStreamReader
import java.nio.charset.Charset

// hub-firmware-update task 3.1 (design D1, D2): writes firmware with
// Espressif's esptool (written against the v5.3.0 Windows build's output) over the X4 Pro's
// USB-Serial/JTAG port, and turns its output into the page's steps and
// messages.

/** partitions.csv: otadata (the boot choice) and the first app slot. */
const val OTADATA_OFFSET = 0xE000L
const val OTADATA_SIZE = 0x2000
const val APP0_OFFSET = 0x10000L

const val FLASH_DONE = "The X4 Pro has the new firmware and is restarting."
const val FLASH_CANCELLED = "Cancelled. Nothing was written."
const val FLASH_NOT_REACHED = "Can't reach the X4 Pro."
const val FLASH_PORT_BUSY = "Another program is using the X4 Pro's port. Close it and try again."
const val FLASH_NOT_X4PRO = "The device on this port is not an X4 Pro."
const val FLASH_STOPPED = "Writing stopped. Plug the X4 Pro back in and try again; it may not start until firmware is written."
const val FLASH_TOOL_MISSING = "The hub's firmware tool is missing or won't start. Reinstall the hub."
const val FLASH_NOT_STARTED = "Writing didn't start, so nothing was written."

/**
 * The esptool the Windows packages carry (task 3.2): `esptool/esptool.exe`
 * in the app's resources folder, beside its licence, source, notices and
 * esptool.cfg. Null when there is none (Linux packages, a checkout, an MSI
 * built with -Phub.noEsptool=true). The "Update firmware..." page
 * ([FirmwareController]) runs it in [esptoolWorkDir].
 */
fun bundledEsptool(resourcesDir: String? = System.getProperty("compose.application.resources.dir")): File? =
    resourcesDir?.let { File(it, "esptool/esptool.exe") }?.takeIf { it.isFile }

/** The charset esptool writes piped output in: on Windows the ANSI code page (`native.encoding`). */
fun esptoolOutputCharset(nativeEncoding: String? = System.getProperty("native.encoding")): Charset =
    nativeEncoding?.let { runCatching { Charset.forName(it) }.getOrNull() } ?: Charsets.UTF_8

private const val ESPTOOL_CFG = "[esptool]"

/**
 * Where to run [esptool]. esptool prints the path of the esptool.cfg it
 * loads, and the packaged esptool.exe crashes if [charset] (the Windows code
 * page) can't encode that path, as for a profile folder in another script
 * (checked on 2026-12-30 with `%TEMP%\测试`). So: esptool's own folder (with
 * its esptool.cfg) when its path can be encoded; otherwise `CrossPDA Hub\esptool`
 * under [programData] (C:\ProgramData, never localised), holding only an
 * esptool.cfg the hub writes. Null when neither works.
 */
fun esptoolWorkDir(esptool: File, charset: Charset = esptoolOutputCharset(), programData: String? = System.getenv("ProgramData")): File? {
    val own = esptool.absoluteFile.parentFile
    if (canPrint(own, charset) && hasOnlyEmptyConfig(File(own, "esptool.cfg"))) return own
    val dir = sharedFolder(programData, charset, "esptool") ?: return null
    val cfg = File(dir, "esptool.cfg")
    return try {
        if (!hasOnlyEmptyConfig(cfg)) {
            dir.mkdirs()
            cfg.writeText(ESPTOOL_CFG + "\n")
        }
        dir.takeIf { hasOnlyEmptyConfig(cfg) }
    } catch (e: IOException) {
        null
    }
}

/**
 * Where the files esptool writes go. With more than one file esptool prints
 * each one's path ("Writing '<path>' at 0x...", cmds.py write_flash in the
 * v5.3.0 source) and crashes as above when [charset] can't encode it. So:
 * [preferred] when its path can be encoded, else `CrossPDA Hub\firmware`
 * under [programData]; null when neither works.
 */
fun esptoolFileFolder(preferred: File, charset: Charset = esptoolOutputCharset(), programData: String? = System.getenv("ProgramData")): File? =
    preferred.absoluteFile.takeIf { canPrint(it, charset) } ?: sharedFolder(programData, charset, "firmware")

/** Whether esptool can print [file]'s path in [charset]. */
fun canPrint(file: File, charset: Charset): Boolean = charset.newEncoder().canEncode(file.absolutePath)

/** `CrossPDA Hub\<name>` under [programData] (C:\ProgramData, never localised), if [charset] can encode it. */
private fun sharedFolder(programData: String?, charset: Charset, name: String): File? =
    programData?.let { File(File(it, "CrossPDA Hub"), name) }?.takeIf { canPrint(it, charset) }

private fun hasOnlyEmptyConfig(cfg: File) = try {
    cfg.isFile && cfg.readText().trim() == ESPTOOL_CFG
} catch (e: IOException) {
    false
}

/** One file and where it goes in the X4 Pro's flash. */
data class FlashFile(val offset: Long, val file: File)

/**
 * Update (D2): the app image into the first app slot, and otadata cleared so
 * the bootloader starts that slot. otadata is cleared by writing it blank
 * (all 0xFF, as erased flash reads) from [blankOtadata] in the same esptool
 * run, so there is one connection, one check and one restart.
 */
fun updateFiles(app: File, blankOtadata: File) = listOf(FlashFile(OTADATA_OFFSET, blankOtadata), FlashFile(APP0_OFFSET, app))

/** Writes the blank otadata image (8 KB of 0xFF) for [updateFiles] to [file]. */
fun writeBlankOtadata(file: File): File = file.apply { writeBytes(ByteArray(OTADATA_SIZE) { 0xFF.toByte() }) }

/**
 * Reinstall everything (D2): the full image in two parts in one run, [boot]
 * (bootloader and partition table) at 0 and [rest] (otadata and the app)
 * from [restOffset], the end of NVS. NVS, which holds the protected-book
 * keys, the plugin device ID and the trusted-time floor, is not written
 * (owner, 2026-12-30).
 */
fun reinstallFiles(boot: File, restOffset: Long, rest: File) = listOf(FlashFile(0, boot), FlashFile(restOffset, rest))

/** Splits the full image [bytes] around NVS ([layout]) into [boot] and [rest], for [reinstallFiles]. */
fun writeReinstallParts(bytes: ByteArray, layout: FactoryLayout, boot: File, rest: File): List<FlashFile> {
    boot.writeBytes(bytes.copyOfRange(0, layout.nvsOffset.toInt()))
    rest.writeBytes(bytes.copyOfRange(layout.nvsEnd.toInt(), bytes.size))
    return reinstallFiles(boot, layout.nvsEnd, rest)
}

/** The esptool arguments for writing [files] through [port]. */
fun esptoolArgs(port: String, files: List<FlashFile>): List<String> =
    listOf("--chip", "esp32s3", "--port", port, "--baud", "921600", "--before", "default-reset", "--after", "hard-reset", "write-flash") +
        files.sortedBy { it.offset }.flatMap { listOf("0x" + it.offset.toString(16), it.file.path) }

enum class FlashStep { Connecting, Writing, Checking, Restarting }

/** Where a run is; [percent] (0-100) while writing, over all files. */
data class FlashProgress(val step: FlashStep, val percent: Int = 0)

enum class FlashFailure { NOT_REACHED, PORT_BUSY, NOT_X4PRO, STOPPED_WHILE_WRITING, TOOL_MISSING, NOT_STARTED }

sealed interface FlashOutcome {
    data object Done : FlashOutcome
    data object Cancelled : FlashOutcome

    /** [detail] is esptool's own error text, for a "Details" view; empty when there is none. */
    data class Failed(val failure: FlashFailure, val message: String, val detail: String) : FlashOutcome
}

/** A started esptool: its output (stdout and stderr together), its exit code, and a way to stop it. */
interface ToolProcess {
    val output: InputStream
    fun waitFor(): Int
    fun destroy()
}

fun interface ToolLauncher {
    /** Starts [command] in [workDir]; throws IOException when it can't. */
    fun start(command: List<String>, workDir: File): ToolProcess
}

/**
 * The real launcher. The environment drops TERM and ESPTOOL_* (they would
 * change esptool's output and defaults) and turns colour off. The PYTHON*
 * settings (UTF-8, unbuffered) help an esptool run by Python; the packaged
 * one-file esptool.exe ignores them and writes the Windows code page, so
 * [FlashRun] decodes with [esptoolOutputCharset]. [workDir] comes from
 * [esptoolWorkDir]: esptool reads esptool.cfg from it.
 */
object ProcessToolLauncher : ToolLauncher {
    override fun start(command: List<String>, workDir: File): ToolProcess {
        val pb = ProcessBuilder(command).directory(workDir).redirectErrorStream(true)
        pb.environment().keys.removeIf { it == "TERM" || it.startsWith("ESPTOOL_") }
        pb.environment()["NO_COLOR"] = "1"
        pb.environment()["PYTHONUNBUFFERED"] = "1"
        pb.environment()["PYTHONIOENCODING"] = "utf-8"
        pb.environment()["PYTHONUTF8"] = "1"
        val p = pb.start()
        p.outputStream.close()
        return object : ToolProcess {
            override val output: InputStream = p.inputStream
            override fun waitFor() = p.waitFor()
            override fun destroy() {
                // A one-file build runs esptool as a child of its launcher: stop that first.
                p.toHandle().descendants().forEach { it.destroyForcibly() }
                p.destroyForcibly()
            }
        }
    }
}

/** A firmware write: [FlashRun], or a stand-in in tests. */
interface Flasher {
    /** Blocks until the write ends; [progress] hears each step and percent. */
    fun run(progress: (FlashProgress) -> Unit = {}): FlashOutcome

    /** Stops the write if nothing has been written yet; false once writing has started. */
    fun cancel(): Boolean
}

/**
 * One esptool run. [run] blocks (call off the UI thread); [cancel] from any
 * thread stops it, but only before writing starts.
 */
class FlashRun(
    private val esptool: File,
    private val port: String,
    private val files: List<FlashFile>,
    private val workDir: File,
    private val launcher: ToolLauncher = ProcessToolLauncher,
    private val outputCharset: Charset = esptoolOutputCharset(),
) : Flasher {
    private val lock = Any()
    private var process: ToolProcess? = null
    private var writing = false
    private var cancelled = false

    /**
     * Stops the run if nothing has been written yet; returns false once
     * writing has started. esptool says it starts a moment after it does, so
     * a cancel in that moment can land a few ms into erasing otadata, the
     * first file. The device then still starts, possibly from app0 when it
     * last ran app1, and can be updated again.
     */
    override fun cancel(): Boolean {
        val p = synchronized(lock) {
            if (writing) return false
            cancelled = true
            process
        }
        p?.destroy()
        return true
    }

    override fun run(progress: (FlashProgress) -> Unit): FlashOutcome {
        val parser = EsptoolOutput(files.sortedBy { it.offset }.map { it.offset to it.file.length() })
        val p = try {
            synchronized(lock) {
                if (cancelled) return FlashOutcome.Cancelled
                launcher.start(listOf(esptool.path) + esptoolArgs(port, files), workDir).also { process = it }
            }
        } catch (e: IOException) {
            return FlashOutcome.Failed(FlashFailure.TOOL_MISSING, FLASH_TOOL_MISSING, e.message.orEmpty())
        }
        try {
            progress(FlashProgress(FlashStep.Connecting))
        } catch (e: Exception) {
            // As below.
        }
        var last = FlashProgress(FlashStep.Connecting)
        try {
            forEachLine(p.output, outputCharset) { line ->
                synchronized(lock) {
                    parser.feed(line)
                    if (parser.writingStarted) writing = true
                }
                val now = parser.progress
                if (now != last) {
                    last = now
                    // A failing listener must not stop the reading: esptool would block on a full pipe.
                    try {
                        progress(now)
                    } catch (e: Exception) {
                        // Shown again with the next step.
                    }
                }
            }
        } catch (e: IOException) {
            // The output closed early (the process was stopped); the exit code says the rest.
        } finally {
            try {
                p.output.close()
            } catch (e: IOException) {
                // Already closed.
            }
        }
        val code = p.waitFor()
        return synchronized(lock) {
            if (cancelled && !writing) FlashOutcome.Cancelled else parser.outcome(code)
        }
    }
}

/** Calls [line] for each line of [input], split at '\n' or '\r' (progress lines start with '\r'), blank lines skipped. */
private fun forEachLine(input: InputStream, charset: Charset, line: (String) -> Unit) {
    val reader = InputStreamReader(input, charset)
    val sb = StringBuilder()
    val buf = CharArray(4096)
    while (true) {
        val n = reader.read(buf)
        if (n < 0) break
        for (i in 0 until n) {
            val c = buf[i]
            if (c == '\n' || c == '\r') {
                if (sb.isNotBlank()) line(sb.toString())
                sb.setLength(0)
            } else {
                sb.append(c)
            }
        }
    }
    if (sb.isNotBlank()) line(sb.toString())
}

private val ANSI = Regex("""\u001B\[[0-9;]*[A-Za-z]""")
private val WRITING = Regex("""^Writing at 0x[0-9a-fA-F]+ \[.*]\s+([0-9.]+)%""")
private val ERASE_FROM = Regex("""^Flash will be erased from 0x([0-9a-fA-F]+)""")

/**
 * Reads esptool's lines. [files] are the (offset, size) pairs being written,
 * in address order, as esptool writes them.
 */
internal class EsptoolOutput(private val files: List<Pair<Long, Long>>) {
    var progress = FlashProgress(FlashStep.Connecting)
        private set
    var writingStarted = false
        private set
    private var current = 0
    private val error = ArrayList<String>()

    /** The last lines other than progress, for the detail when no error line was seen. */
    private val recent = ArrayDeque<String>()
    private val total = files.sumOf { it.second }.coerceAtLeast(1)

    fun feed(raw: String) {
        val line = raw.replace(ANSI, "").trim()
        if (error.isNotEmpty() || line.startsWith("A fatal error occurred:") || line.startsWith("A serial exception error occurred:")) {
            error += line
            return
        }
        if (line.isNotEmpty() && !line.startsWith("Writing at ")) {
            recent.addLast(line)
            if (recent.size > RECENT_LINES) recent.removeFirst()
        }
        when {
            line.startsWith("Flash will be erased from") || line.startsWith("Compressed ") || line.startsWith("Erasing flash") -> {
                // Each file starts with "Flash will be erased from <its address>". The "Writing at"
                // address can't say which file: at 100% it is the end, the next file's start.
                ERASE_FROM.find(line)?.let { m -> current = files.indexOfLast { it.first <= m.groupValues[1].toLong(16) }.coerceAtLeast(0) }
                writingStarted = true
                if (progress.step != FlashStep.Writing) progress = FlashProgress(FlashStep.Writing, progress.percent)
            }
            line.startsWith("Writing at ") -> {
                writingStarted = true
                val m = WRITING.find(line) ?: return
                val done = files.take(current).sumOf { it.second }
                val pct = m.groupValues[1].toDoubleOrNull() ?: return
                val overall = ((done + files[current].second * pct / 100) * 100 / total).toInt().coerceIn(0, 100)
                progress = FlashProgress(FlashStep.Writing, maxOf(overall, progress.percent))
            }
            line.startsWith("Verifying written data") || line.startsWith("Hash of data verified") ->
                if (current == files.lastIndex && writingStarted) progress = FlashProgress(FlashStep.Checking, 100)
            line.startsWith("Hard resetting") -> progress = FlashProgress(FlashStep.Restarting, 100)
        }
    }

    private companion object {
        const val RECENT_LINES = 20
    }

    /** The run's outcome from its exit [code]. */
    fun outcome(code: Int): FlashOutcome {
        if (code == 0) return FlashOutcome.Done
        val detail = (error.ifEmpty { recent }).filter { it.isNotEmpty() }.joinToString("\n")
        fun failed(f: FlashFailure, message: String) = FlashOutcome.Failed(f, message, detail)
        return when {
            writingStarted -> failed(FlashFailure.STOPPED_WHILE_WRITING, FLASH_STOPPED)
            "Wrong chip argument" in detail -> failed(FlashFailure.NOT_X4PRO, FLASH_NOT_X4PRO)
            "the port is busy or doesn't exist" in detail && ("Access is denied" in detail || "Errno 16" in detail) ->
                failed(FlashFailure.PORT_BUSY, FLASH_PORT_BUSY)
            "Failed to connect to" in detail || "Could not connect to an Espressif device" in detail ||
                "the port is busy or doesn't exist" in detail || "A serial exception error occurred" in detail ->
                failed(FlashFailure.NOT_REACHED, FLASH_NOT_REACHED)
            else -> failed(FlashFailure.NOT_STARTED, FLASH_NOT_STARTED)
        }
    }
}
