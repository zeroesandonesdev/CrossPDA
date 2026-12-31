package org.crosspda.hub.desktop

import java.io.ByteArrayInputStream
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.nio.file.Files
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertTrue

// hub-firmware-update task 3.1: port discovery, the esptool commands, and its
// output (the format of Espressif's esptool v5.3.0 Windows build, with
// ASCII progress bars; recorded by hand in test resources
// esptool/*.txt) turned into steps, percent and messages. Nothing here runs
// esptool or opens a port.

class EsptoolRunnerTest {
    private val dir = kotlin.io.path.createTempDirectory("crosspda-esptool").toFile()
    private val esptool = File(dir, "esptool.exe")

    @AfterTest
    fun cleanUp() {
        dir.deleteRecursively()
    }

    private fun recorded(name: String): ByteArray = javaClass.getResourceAsStream("/esptool/$name")!!.readBytes()

    /** A file of [size] bytes, for the percent sums. */
    private fun sized(name: String, size: Int) = File(dir, name).apply { java.io.RandomAccessFile(this, "rw").use { it.setLength(size.toLong()) } }

    private class Replay(val output: ByteArray, val code: Int) : ToolLauncher {
        var command: List<String>? = null
        var workDir: File? = null
        override fun start(command: List<String>, workDir: File): ToolProcess {
            this.command = command
            this.workDir = workDir
            return object : ToolProcess {
                override val output: InputStream = ByteArrayInputStream(this@Replay.output)
                override fun waitFor() = code
                override fun destroy() {}
            }
        }
    }

    private val update get() = updateFiles(sized("app.bin", 6324224), sized("otadata-blank.bin", OTADATA_SIZE))

    private fun replay(name: String, code: Int, files: List<FlashFile> = update): Pair<FlashOutcome, List<FlashProgress>> {
        val seen = ArrayList<FlashProgress>()
        val outcome = FlashRun(esptool, "COM5", files, dir, Replay(recorded(name), code)).run { seen += it }
        return outcome to seen
    }

    @Test
    fun theUpdateWritesApp0AndClearsOtadataOnly() {
        val app = File(dir, "app.bin")
        val blank = File(dir, "otadata-blank.bin")
        assertEquals(
            listOf("--chip", "esp32s3", "--port", "COM5", "--baud", "921600", "--before", "default-reset", "--after", "hard-reset",
                "write-flash", "0xe000", blank.path, "0x10000", app.path),
            esptoolArgs("COM5", updateFiles(app, blank)),
        )
        // Reinstall: the full image's two parts in one run, NVS (0x9000-0xDFFF) left out.
        val boot = File(dir, "full-boot.bin")
        val rest = File(dir, "full-rest.bin")
        assertEquals(listOf("write-flash", "0x0", boot.path, "0xe000", rest.path), esptoolArgs("COM5", reinstallFiles(boot, 0xE000, rest)).takeLast(5))
        val written = writeBlankOtadata(File(dir, "otadata-blank.bin"))
        assertEquals(OTADATA_SIZE.toLong(), written.length())
        assertTrue(written.readBytes().all { it == 0xFF.toByte() })
        // otadata is 0xE000-0xFFFF; app0 starts right after it (partitions.csv).
        assertEquals(APP0_OFFSET, OTADATA_OFFSET + OTADATA_SIZE)
    }

    @Test
    fun aGoodUpdateGoesThroughTheStepsInOrder() {
        val launcher = Replay(recorded("update-ok.txt"), 0)
        val seen = ArrayList<FlashProgress>()
        val outcome = FlashRun(esptool, "COM5", update, dir, launcher).run { seen += it }
        assertEquals(FlashOutcome.Done, outcome)
        assertEquals(listOf(esptool.path) + esptoolArgs("COM5", update), launcher.command)
        assertEquals(dir, launcher.workDir)
        assertEquals(listOf(FlashStep.Connecting, FlashStep.Writing, FlashStep.Checking, FlashStep.Restarting), seen.map { it.step }.distinct())
        val percents = seen.filter { it.step == FlashStep.Writing }.map { it.percent }
        assertEquals(percents.sorted(), percents) // never goes back, though otadata is written first
        assertEquals(0, percents.first())
        assertEquals(100, percents.last())
        assertTrue(percents.contains(40))
        assertEquals(FlashProgress(FlashStep.Restarting, 100), seen.last())
    }

    @Test
    fun aReinstallWritesTwoPartsAroundNvs() {
        val (outcome, seen) = replay("reinstall-ok.txt", 0, reinstallFiles(sized("full-boot.bin", 0x9000), 0xE000, sized("full-rest.bin", 6389760 - 0xE000)))
        assertEquals(FlashOutcome.Done, outcome)
        assertEquals(listOf(FlashStep.Connecting, FlashStep.Writing, FlashStep.Checking, FlashStep.Restarting), seen.map { it.step }.distinct())
        val percents = seen.filter { it.step == FlashStep.Writing }.map { it.percent }
        assertEquals(percents.sorted(), percents)
        assertEquals(100, percents.last())
    }

    @Test
    fun unpluggedWhileWritingSaysTheDeviceMayNotStart() {
        val (outcome, seen) = replay("unplugged.txt", 1)
        val failed = assertIs<FlashOutcome.Failed>(outcome)
        assertEquals(FlashFailure.STOPPED_WHILE_WRITING, failed.failure)
        assertEquals(FLASH_STOPPED, failed.message)
        assertTrue(failed.detail.startsWith("A serial exception error occurred: ClearCommError failed"))
        assertEquals(39, seen.last().percent)
    }

    @Test
    fun failuresBeforeWritingAreNamed() {
        val none = assertIs<FlashOutcome.Failed>(replay("no-device.txt", 2).first)
        assertEquals(FlashFailure.NOT_REACHED, none.failure)
        assertEquals(FLASH_NOT_REACHED, none.message)
        assertTrue(none.detail.startsWith("A fatal error occurred: Failed to connect to ESP32-S3: No serial data received."))
        val busy = assertIs<FlashOutcome.Failed>(replay("port-busy.txt", 2).first)
        assertEquals(FlashFailure.PORT_BUSY, busy.failure)
        assertEquals(FLASH_PORT_BUSY, busy.message)
        val chip = assertIs<FlashOutcome.Failed>(replay("wrong-chip.txt", 2).first)
        assertEquals(FlashFailure.NOT_X4PRO, chip.failure)
        assertEquals(FLASH_NOT_X4PRO, chip.message)
        val gone = "esptool v5.3.0\n\nA fatal error occurred: Could not open COM9, the port is busy or doesn't exist.\n(could not open port 'COM9': FileNotFoundError(2, 'The system cannot find the file specified.', None, 2))\n"
        assertEquals(FlashFailure.NOT_REACHED, assertIs<FlashOutcome.Failed>(FlashRun(esptool, "COM9", update, dir, Replay(gone.toByteArray(), 2)).run()).failure)
        val odd = assertIs<FlashOutcome.Failed>(FlashRun(esptool, "COM5", update, dir, Replay("Error: No such option: --bogus\n".toByteArray(), 2)).run())
        assertEquals(FlashFailure.NOT_STARTED, odd.failure)
        assertEquals(FLASH_NOT_STARTED, odd.message)
        assertEquals("Error: No such option: --bogus", odd.detail)
        val linuxBusy = "esptool v5.3.0\n\nA fatal error occurred: Could not open /dev/ttyACM0, the port is busy or doesn't exist.\n" +
            "([Errno 16] could not open port /dev/ttyACM0: [Errno 16] Device or resource busy: '/dev/ttyACM0')\n"
        assertEquals(FlashFailure.PORT_BUSY, assertIs<FlashOutcome.Failed>(FlashRun(esptool, "/dev/ttyACM0", update, dir, Replay(linuxBusy.toByteArray(), 2)).run()).failure)
    }

    @Test
    fun withNoErrorLineTheDetailIsTheLastLines() {
        val text = (1..30).joinToString("\n") { "line $it" } + "\n\rWriting at 0x00010000 [    ]   0.0% 0/10 bytes... \n"
        val failed = assertIs<FlashOutcome.Failed>(FlashRun(esptool, "COM5", update, dir, Replay(text.toByteArray(), 2)).run())
        assertEquals((11..30).joinToString("\n") { "line $it" }, failed.detail)
    }

    @Test
    fun aMissingToolIsReported() {
        val outcome = FlashRun(esptool, "COM5", update, dir, { _, _ -> throw IOException("Cannot run program") }).run()
        val failed = assertIs<FlashOutcome.Failed>(outcome)
        assertEquals(FlashFailure.TOOL_MISSING, failed.failure)
        assertEquals(FLASH_TOOL_MISSING, failed.message)
    }

    /** Sends [head], then waits until destroyed, as esptool does while it connects. */
    private class Stalling(val head: String, val rest: String = "") : ToolLauncher {
        val started = CountDownLatch(1)
        val destroyed = CountDownLatch(1)
        val release = CountDownLatch(1)
        override fun start(command: List<String>, workDir: File): ToolProcess = object : ToolProcess {
            init {
                started.countDown()
            }

            private var sent = false
            private val tail = ByteArrayInputStream(rest.toByteArray())
            override val output = object : InputStream() {
                val first = ByteArrayInputStream(head.toByteArray())
                override fun read(): Int {
                    val b = first.read()
                    if (b >= 0) return b
                    if (!sent) {
                        sent = true
                        // Wait for a cancel (destroy) or the test's go-ahead.
                        while (destroyed.count > 0 && release.count > 0) Thread.sleep(5)
                    }
                    return if (destroyed.count == 0L) throw IOException("Stream closed") else tail.read()
                }
                override fun read(b: ByteArray, off: Int, len: Int): Int {
                    val c = read()
                    if (c < 0) return -1
                    b[off] = c.toByte()
                    return 1
                }
            }
            override fun waitFor() = if (destroyed.count == 0L) 1 else 0
            override fun destroy() = destroyed.countDown()
        }
    }

    @Test
    fun cancelWhileConnectingStopsEsptool() {
        val launcher = Stalling("esptool v5.3.0\nConnecting....")
        val run = FlashRun(esptool, "COM5", update, dir, launcher)
        var outcome: FlashOutcome? = null
        val worker = Thread { outcome = run.run() }.apply { start() }
        assertTrue(launcher.started.await(5, TimeUnit.SECONDS))
        assertTrue(run.cancel())
        assertTrue(launcher.destroyed.await(5, TimeUnit.SECONDS))
        worker.join(10_000)
        assertFalse(worker.isAlive)
        assertEquals(FlashOutcome.Cancelled, outcome)
        // Cancelled before it started: esptool is never run.
        val never = Replay(recorded("update-ok.txt"), 0)
        val early = FlashRun(esptool, "COM5", update, dir, never)
        assertTrue(early.cancel())
        assertEquals(FlashOutcome.Cancelled, early.run())
        assertEquals(null, never.command)
    }

    @Test
    fun cancelIsRefusedOnceWritingStarts() {
        val text = String(recorded("update-ok.txt"), Charsets.UTF_8)
        val split = text.indexOf("Compressed 6324224")
        val launcher = Stalling(text.substring(0, split), text.substring(split))
        val run = FlashRun(esptool, "COM5", update, dir, launcher)
        var outcome: FlashOutcome? = null
        val writing = CountDownLatch(1)
        val worker = Thread { outcome = run.run { if (it.step == FlashStep.Writing) writing.countDown() } }.apply { start() }
        assertTrue(writing.await(5, TimeUnit.SECONDS))
        assertFalse(run.cancel())
        launcher.release.countDown()
        worker.join(10_000)
        assertEquals(FlashOutcome.Done, outcome)
        assertEquals(1L, launcher.destroyed.count)
    }

    @Test
    fun theBundledEsptoolIsInTheResourcesFolder() {
        val resources = File(dir, "resources")
        assertEquals(null, bundledEsptool(resources.path))
        assertEquals(null, bundledEsptool(null))
        val exe = File(resources, "esptool/esptool.exe").apply { parentFile.mkdirs(); writeText("x") }
        assertEquals(exe, bundledEsptool(resources.path))
        File(resources, "esptool/esptool.exe").delete()
        File(resources, "esptool/esptool.exe").mkdirs() // a folder is not the program
        assertEquals(null, bundledEsptool(resources.path))
    }

    @Test
    fun aListenerThatThrowsDoesNotStopTheReading() {
        val (outcome, _) = replay("update-ok.txt", 0)
        assertEquals(FlashOutcome.Done, outcome)
        val thrown = FlashRun(esptool, "COM5", update, dir, Replay(recorded("update-ok.txt"), 0)).run { throw IllegalStateException("listener") }
        assertEquals(FlashOutcome.Done, thrown)
    }

    @Test
    fun theFilesEsptoolWritesLiveWhereItCanPrintTheirPaths() {
        val cp1252 = charset("windows-1252")
        val plain = File(dir, "firmware")
        assertEquals(plain.absoluteFile, esptoolFileFolder(plain, cp1252, File(dir, "ProgramData").path))
        val far = File(dir, "\u6d4b\u8bd5/firmware")
        assertEquals(File(dir, "ProgramData/CrossPDA Hub/firmware"), esptoolFileFolder(far, cp1252, File(dir, "ProgramData").path))
        assertEquals(null, esptoolFileFolder(far, cp1252, null))
        assertEquals(far.absoluteFile, esptoolFileFolder(far, Charsets.UTF_8, null))
    }

    @Test
    fun esptoolRunsWhereItsConfigPathCanBePrinted() {
        val cp1252 = charset("windows-1252")
        val own = File(dir, "app/resources/esptool").apply { mkdirs() }
        File(own, "esptool.cfg").writeText("[esptool]\r\n")
        val exe = File(own, "esptool.exe").apply { writeText("x") }
        val programData = File(dir, "ProgramData")
        assertEquals(own, esptoolWorkDir(exe, cp1252, programData.path))
        assertFalse(programData.exists())

        // A profile folder the code page can't encode: esptool would crash printing it.
        val far = File(dir, "\u6d4b\u8bd5/esptool").apply { mkdirs() }
        File(far, "esptool.cfg").writeText("[esptool]\n")
        val farExe = File(far, "esptool.exe").apply { writeText("x") }
        val fallback = File(programData, "CrossPDA Hub/esptool")
        assertEquals(fallback, esptoolWorkDir(farExe, cp1252, programData.path))
        assertEquals("[esptool]", File(fallback, "esptool.cfg").readText().trim())
        // A config with settings in it is replaced; one already right is kept.
        File(fallback, "esptool.cfg").writeText("[esptool]\nconnect_attempts = 1\n")
        assertEquals(fallback, esptoolWorkDir(farExe, cp1252, programData.path))
        assertEquals("[esptool]", File(fallback, "esptool.cfg").readText().trim())
        assertEquals(null, esptoolWorkDir(farExe, cp1252, null))
        // UTF-8 encodes anything.
        assertEquals(far, esptoolWorkDir(farExe, Charsets.UTF_8, null))
        // Its own folder needs its esptool.cfg.
        File(own, "esptool.cfg").delete()
        assertEquals(fallback, esptoolWorkDir(exe, cp1252, programData.path))
    }

    @Test
    fun outputIsReadInTheWindowsCodePage() {
        assertEquals(charset("windows-1252"), esptoolOutputCharset("Cp1252"))
        assertEquals(Charsets.UTF_8, esptoolOutputCharset(null))
        assertEquals(Charsets.UTF_8, esptoolOutputCharset("no-such-charset"))
        // "…" as esptool.exe writes it in code page 1252.
        val bytes = "esptool v5.3.0\n\nA fatal error occurred: Could not open COM5, the port is busy or doesn't exist.\n".toByteArray() +
            byteArrayOf(0x28, 0x85.toByte(), 0x29, 0x0A)
        val failed = assertIs<FlashOutcome.Failed>(FlashRun(esptool, "COM5", update, dir, Replay(bytes, 2), charset("windows-1252")).run())
        assertTrue(failed.detail.endsWith("(\u2026)"), failed.detail)
    }

    @Test
    fun linuxPortsAreFoundByUsbId() {
        val sys = File(dir, "sys")
        fun usbDevice(name: String, vid: String, pid: String): File {
            val dev = File(sys, "devices/$name").apply { mkdirs() }
            File(dev, "idVendor").writeText("$vid\n")
            File(dev, "idProduct").writeText("$pid\n")
            return File(dev, "$name:1.0").apply { mkdirs() }
        }
        val tty = File(sys, "class/tty").apply { mkdirs() }
        fun link(name: String, target: File?) {
            val t = File(tty, name).apply { mkdirs() }
            if (target != null) Files.createSymbolicLink(File(t, "device").toPath(), target.toPath())
        }
        link("ttyACM1", usbDevice("1-2", "303a", "1001"))
        link("ttyACM0", usbDevice("1-1", "303a", "1001"))
        link("ttyUSB0", usbDevice("1-3", "1a86", "7523")) // a USB serial adapter
        link("ttyACM2", usbDevice("1-4", "303a", "0002")) // Espressif, but USB-OTG
        link("ttyS0", null) // no device
        assertEquals(listOf("/dev/ttyACM0", "/dev/ttyACM1"), linuxDevicePorts(tty))
        assertEquals(emptyList(), linuxDevicePorts(File(dir, "missing")))
        assertEquals(emptyList(), findDevicePorts("Mac OS X"))
    }

    @Test
    fun theWindowsQueryHasNoQuotesToMangle() {
        assertTrue(WINDOWS_PORTS_QUERY.none { '"' in it })
        assertEquals("-EncodedCommand", WINDOWS_PORTS_QUERY[WINDOWS_PORTS_QUERY.size - 2])
        val script = String(java.util.Base64.getDecoder().decode(WINDOWS_PORTS_QUERY.last()), Charsets.UTF_16LE)
        assertEquals(WINDOWS_PORTS_SCRIPT, script)
        assertTrue("ClassGuid='{4d36e978-e325-11ce-bfc1-08002be10318}'" in script)
    }

    @Test
    fun windowsPortsAreFoundByUsbId() {
        val output = """
            USB\VID_303A&PID_1001&MI_00\6&2B4F1B56&0&0000|USB Serial Device (COM12)
            USB\VID_303A&PID_1001&MI_00\6&11111111&0&0000|USB Serial Device (COM5)
            USB\VID_1A86&PID_7523\5&2C6D0B1&0&2|USB-SERIAL CH340 (COM3)
            ACPI\PNP0501\0|Communications Port (COM1)
            #< CLIXML
            usb\vid_303a&pid_1001&mi_00\7&abc|USB JTAG/serial debug unit
        """.trimIndent()
        assertEquals(listOf("COM5", "COM12"), parseWindowsPorts(output))
        assertEquals(emptyList(), parseWindowsPorts(""))
    }
}
