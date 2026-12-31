package org.crosspda.hub.desktop

import androidx.compose.ui.geometry.Size
import androidx.compose.ui.test.ExperimentalTestApi
import androidx.compose.ui.test.assertIsEnabled
import androidx.compose.ui.test.assertIsNotEnabled
import androidx.compose.ui.test.assertTextEquals
import androidx.compose.ui.test.onAllNodesWithTag
import androidx.compose.ui.test.onNodeWithTag
import androidx.compose.ui.test.performClick
import androidx.compose.ui.test.v2.runSkikoComposeUiTest
import androidx.compose.ui.input.key.Key
import androidx.compose.ui.test.assert
import androidx.compose.ui.test.hasAnyAncestor
import androidx.compose.ui.test.hasTestTag
import androidx.compose.ui.test.isFocused
import androidx.compose.ui.test.performKeyInput
import androidx.compose.ui.test.pressKey
import org.crosspda.hub.desktop.ui.panels.FirmwareDialog
import org.crosspda.hub.desktop.ui.skin.HubTheme
import java.io.ByteArrayInputStream
import java.io.File
import java.net.UnknownHostException
import java.util.concurrent.Executor
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

// hub-firmware-update task 4.1: the "Update firmware..." page's state and
// steps (FirmwareController), with the releases page, the ports, esptool and
// sync stood in for. Work runs on the calling thread, so each action has
// finished when it returns. No network, no port, no esptool.

private val FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures", "firmware")
private const val API = "https://api.github.com/repos/zeroesandonesdev/CrossPDA/releases"
private const val APP_URL = "https://github.com/zeroesandonesdev/CrossPDA/releases/download/crosspda-v0.1.0/crosspda-0.1.0-x4pro.bin"
private const val FACTORY_URL = "https://github.com/zeroesandonesdev/CrossPDA/releases/download/crosspda-v0.1.0/crosspda-0.1.0-x4pro-factory.bin"

/** One partition table entry in ESP-IDF's format. */
private fun entry(name: String, type: Int, subtype: Int, offset: Int, size: Int): ByteArray =
    java.nio.ByteBuffer.allocate(32).order(java.nio.ByteOrder.LITTLE_ENDIAN).apply {
        put(0xAA.toByte()); put(0x50); put(type.toByte()); put(subtype.toByte()); putInt(offset); putInt(size)
        put(name.toByteArray().copyOf(16)); putInt(0)
    }.array()

/** The X4 Pro's partition table (partitions.csv) with its MD5 entry, as the build writes it; [nvsOffset] moves NVS. */
internal fun x4proTable(nvsOffset: Int = 0x9000, nvsSize: Int = 0x5000, factoryApp: Boolean = false): ByteArray {
    val entries = entry("nvs", 1, 2, nvsOffset, nvsSize) + entry("otadata", 1, 0, 0xE000, 0x2000) +
        (if (factoryApp) entry("factory", 0, 0, 0x10000, 0x640000) else ByteArray(0)) +
        entry("app0", 0, 0x10, 0x10000, 0x640000) + entry("app1", 0, 0x11, 0x650000, 0x640000) +
        entry("spiffs", 1, 0x82, 0xC90000, 0x360000) + entry("coredump", 1, 3, 0xFF0000, 0x10000)
    val md5 = byteArrayOf(0xEB.toByte(), 0xEB.toByte()) + ByteArray(14) { 0xFF.toByte() } + java.security.MessageDigest.getInstance("MD5").digest(entries)
    return entries + md5
}

/**
 * A full image as firmware.factory.bin lays it out: a bootloader's header
 * (ESP32-S3) at 0, [table] at 0x8000, 0xFF over NVS and otadata, [app] at 0x10000.
 */
internal fun factoryImage(app: ByteArray, table: ByteArray = x4proTable(), chip: Int = 9): ByteArray = ByteArray(FACTORY_APP_OFFSET) { 0xFF.toByte() }.also {
    ByteArray(0x8000).copyInto(it)
    it[0] = 0xE9.toByte()
    it[12] = chip.toByte()
    table.copyInto(it, 0x8000)
} + app

@OptIn(ExperimentalTestApi::class)
class FirmwarePageTest {
    private val dir = kotlin.io.path.createTempDirectory("crosspda-firmware-page").toFile()
    private val cache = File(dir, "cache")
    private val tool = File(dir, "esptool.exe")
    private val app = File(FIXTURES, "x4pro.bin").readBytes()

    @AfterTest
    fun cleanUp() {
        dir.deleteRecursively()
    }

    private val now = Executor { it.run() }

    /** Each written file's bytes as esptool would have read them (the page deletes its own files after the run). */
    private val contents = HashMap<File, ByteArray>()

    private class FakeHttp(val pages: Map<String, () -> ByteArray>) : HttpGet {
        val asked = ArrayList<String>()
        override fun get(url: String, accept: String): HttpResponse {
            asked += url
            val bytes = (pages[url] ?: throw UnknownHostException(url))()
            return HttpResponse(200, bytes.size.toLong(), ByteArrayInputStream(bytes))
        }
    }

    private fun online(appBytes: ByteArray = app) = FakeHttp(
        mapOf(API to { File(FIXTURES, "releases.json").readBytes() }, APP_URL to { appBytes }, FACTORY_URL to { factoryImage(app) }),
    )

    /** Records what would be written and answers with [outcome]. */
    private class FakeFlash(val outcome: FlashOutcome = FlashOutcome.Done, val during: (FakeFlash) -> Unit = {}) : Flasher {
        val runs = ArrayList<Pair<String, List<Pair<Long, String>>>>()
        var cancelled = 0
        var files: List<FlashFile> = emptyList()
        var progress: (FlashProgress) -> Unit = {}

        override fun run(progress: (FlashProgress) -> Unit): FlashOutcome {
            this.progress = progress
            progress(FlashProgress(FlashStep.Connecting))
            during(this)
            progress(FlashProgress(FlashStep.Writing, 40))
            return outcome
        }

        override fun cancel(): Boolean {
            cancelled++
            return true
        }
    }

    private class FakeSync(var busyFor: Int = 0, val whileBusy: () -> Unit = {}) : SyncHold {
        val calls = ArrayList<String>()
        var phaseOf: () -> FlashPhase? = { null }
        val phases = ArrayList<FlashPhase?>()
        override fun hold() { calls += "hold" }
        override fun release() { calls += "release" }
        override fun idle(): Boolean {
            calls += "idle"
            phases += phaseOf()
            if (busyFor == 0) return true
            busyFor--
            whileBusy()
            return false
        }
    }

    private fun page(
        http: HttpGet = online(),
        ports: () -> List<String> = { listOf("COM5") },
        flash: Flasher = FakeFlash(),
        sync: SyncHold = NoSyncHold,
        esptool: File? = tool,
        url: String? = API,
        written: MutableList<Pair<String, List<FlashFile>>> = ArrayList(),
        work: File = File(dir, "work"),
        checkFile: (File) -> ChosenFirmware = ::checkChosenFirmware,
    ) = FirmwareController(
        FirmwareReleases(url, cache, http), work,
        esptool = { esptool }, esptoolDir = { dir }, findPorts = ports, checkFile = checkFile,
        flasher = { _, port, files, _ ->
            written += port to files
            files.forEach { contents[it.file] = it.file.readBytes() }
            flash
        },
        sync = sync, worker = now, syncPollMs = 0,
        charset = charset("windows-1252"), programData = File(dir, "ProgramData").path,
    )

    private fun file(name: String, bytes: ByteArray) = File(dir, name).apply { writeBytes(bytes) }

    @Test
    fun withNoDeviceThePageAsksForTheCable() {
        val fw = page(ports = { emptyList() })
        fw.open()
        assertTrue(fw.isOpen)
        assertEquals(FirmwareSource.Release, fw.source)
        assertEquals(FIRMWARE_PLUG_IN, fw.updateBlocker)
        assertFalse(fw.canUpdate)
        assertFalse(fw.showSteps)
        // "It is plugged in": the download-mode steps (D5).
        fw.pluggedIn()
        assertTrue(fw.showSteps)
        assertEquals(emptyList(), fw.ports)
    }

    @Test
    fun offlineTheFileStillWorks() {
        val fw = page(http = FakeHttp(emptyMap()))
        fw.open()
        assertEquals(ReleaseLookup.Failed(RELEASES_UNREACHABLE), fw.release)
        assertEquals(FirmwareSource.File, fw.source)
        assertEquals("", fw.updateBlocker)
        fw.fileChosen(file("firmware.bin", app))
        assertEquals(FirmwareKind.App, fw.chosen!!.kind)
        assertEquals("firmware.bin, 0.1 MB, version 0.1.0", fw.chosen!!.checked.summary)
        assertTrue(fw.canUpdate)
        // Switching to the release that wasn't found greys Update with its reason.
        fw.chooseSource(FirmwareSource.Release)
        assertEquals(RELEASES_UNREACHABLE, fw.updateBlocker)
    }

    @Test
    fun anUpdateFromTheReleaseHoldsSyncAndWritesOtadataAndTheApp() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val sync = FakeSync()
        val fw = page(sync = sync, written = written)
        fw.open()
        val found = assertIs<ReleaseLookup.Found>(fw.release)
        assertEquals("0.1.0", found.release.version)
        assertTrue(fw.canUpdate)
        fw.update()
        assertEquals(FlashPhase.Finished(FinishKind.Done, FLASH_DONE), fw.phase)
        assertEquals(FlashAction.Update, fw.lastAction)
        val (port, files) = written.single()
        assertEquals("COM5", port)
        assertEquals(listOf(OTADATA_OFFSET, APP0_OFFSET), files.map { it.offset })
        assertTrue(contents[files[0].file]!!.all { it == 0xFF.toByte() })
        assertEquals(File(cache, "crosspda-0.1.0-x4pro.bin"), files[1].file)
        assertEquals(listOf("hold", "idle", "idle", "release"), sync.calls)
        assertFalse(fw.busy)
    }

    @Test
    fun aRunningSyncIsWaitedFor() {
        val sync = FakeSync(busyFor = 2)
        val flash = FakeFlash()
        val fw = page(sync = sync, flash = flash)
        fw.open()
        fw.update()
        assertEquals(listOf("hold", "idle", "idle", "idle", "release"), sync.calls)
        assertEquals(FinishKind.Done, (fw.phase as FlashPhase.Finished).kind)
    }

    @Test
    fun cancelWhileWaitingForSyncWritesNothing() {
        lateinit var fw: FirmwareController
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val sync = FakeSync(busyFor = 5) {
            assertTrue(fw.canCancel)
            fw.cancel()
        }
        fw = page(sync = sync, written = written)
        fw.open()
        fw.update()
        assertEquals(FlashPhase.Finished(FinishKind.Cancelled, FLASH_CANCELLED), fw.phase)
        assertEquals(emptyList(), written)
        assertEquals("release", sync.calls.last())
    }

    @Test
    fun cancelOnlyWorksBeforeWriting() {
        lateinit var fw: FirmwareController
        val flash = FakeFlash { f ->
            // Connecting: Cancel works and reaches esptool.
            assertTrue(fw.canCancel)
            f.progress(FlashProgress(FlashStep.Writing, 10))
            assertEquals(FlashPhase.Writing(FlashProgress(FlashStep.Writing, 10)), fw.phase)
            assertFalse(fw.canCancel)
            assertFalse(fw.canClose)
            fw.cancel()
            fw.close()
        }
        fw = page(flash = flash)
        fw.open()
        fw.update()
        assertEquals(0, flash.cancelled)
        assertTrue(fw.isOpen)
        assertEquals(FinishKind.Done, (fw.phase as FlashPhase.Finished).kind)
    }

    @Test
    fun aChosenAppImageUpdatesButCantReinstall() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val fw = page(written = written)
        fw.open()
        val chosen = file("firmware.bin", app)
        fw.fileChosen(chosen)
        assertEquals(FirmwareSource.File, fw.source)
        assertEquals(FIRMWARE_REINSTALL_NEEDS_FULL, fw.reinstallBlocker)
        fw.askReinstall()
        assertFalse(fw.askingReinstall)
        fw.update()
        assertEquals(chosen, written.single().second.last().file)
    }

    @Test
    fun reinstallAsksFirstAndWritesTheFullImageFromZero() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val fw = page(written = written)
        fw.open()
        val full = file("firmware.factory.bin", factoryImage(app))
        fw.fileChosen(full)
        assertEquals(FirmwareKind.Factory, fw.chosen!!.kind)
        assertEquals(FIRMWARE_UPDATE_NEEDS_APP, fw.updateBlocker)
        fw.askReinstall()
        assertTrue(fw.askingReinstall)
        fw.cancelReinstall()
        assertFalse(fw.askingReinstall)
        assertEquals(emptyList(), written)
        fw.askReinstall()
        fw.confirmReinstall()
        assertFalse(fw.askingReinstall)
        // Two parts in one run, around NVS (0x9000-0xDFFF), which keeps the protected-book keys.
        val image = factoryImage(app)
        val parts = written.single().second
        assertEquals(listOf(0L, 0xE000L), parts.map { it.offset })
        assertTrue(image.copyOfRange(0, 0x9000).contentEquals(contents[parts[0].file]))
        assertTrue(image.copyOfRange(0xE000, image.size).contentEquals(contents[parts[1].file]))
        assertEquals(File(dir, "work").absoluteFile, parts[0].file.parentFile)
        // Each run's own parts, gone once it ends.
        assertTrue(parts[0].file.name.startsWith("full-boot-"))
        assertFalse(parts[0].file.exists())
        assertFalse(parts[1].file.exists())
        assertEquals(FlashAction.Reinstall, fw.lastAction)
    }

    @Test
    fun reinstallFromTheReleaseDownloadsItsFullImage() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val fw = page(written = written)
        fw.open()
        assertNull(fw.reinstallBlocker)
        fw.askReinstall()
        fw.confirmReinstall()
        assertEquals(listOf(0L, 0xE000L), written.single().second.map { it.offset })
        assertEquals(0x10000 + app.size - 0xE000, contents[written.single().second[1].file]!!.size)
        // The full image doesn't push the app image out of the cache, and the other way round.
        fw.update()
        assertTrue(File(cache, "crosspda-0.1.0-x4pro-factory.bin").isFile)
        assertTrue(File(cache, "crosspda-0.1.0-x4pro.bin").isFile)
    }

    @Test
    fun aFullImageWhoseAppIsDamagedIsRefused() {
        val fw = page()
        fw.open()
        val bad = factoryImage(app).also { it[it.size - 1] = (it[it.size - 1] + 1).toByte() }
        fw.fileChosen(file("broken.factory.bin", bad))
        assertEquals(FirmwareKind.Factory, fw.chosen!!.kind)
        assertEquals("This file is damaged: its checksum doesn't match.", fw.reinstallBlocker)
        assertFalse(fw.canReinstall)
        assertFalse(fw.canUpdate)
    }

    @Test
    fun anotherBoardsFileKeepsUpdateGreyed() {
        val fw = page()
        fw.open()
        fw.fileChosen(File(FIXTURES, "other-board.bin"))
        assertEquals(FIRMWARE_WRONG_DEVICE, fw.updateBlocker)
        assertFalse(fw.canUpdate)
    }

    @Test
    fun aCutDownloadOffersTryAgain() {
        val fw = page(http = online(appBytes = app.copyOf(app.size / 2)))
        fw.open()
        fw.update()
        assertEquals(FlashPhase.Finished(FinishKind.Failed, DOWNLOAD_INCOMPLETE), fw.phase)
        assertEquals(FlashAction.Update, fw.lastAction)
        assertTrue(fw.canUpdate)
    }

    @Test
    fun tryAgainRepeatsTheLastAction() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val fail = FlashOutcome.Failed(FlashFailure.STOPPED_WHILE_WRITING, FLASH_STOPPED, "A serial exception error occurred")
        val fw = page(written = written, flash = FakeFlash(fail))
        fw.open()
        fw.update()
        assertEquals(FlashPhase.Finished(FinishKind.Failed, FLASH_STOPPED, "A serial exception error occurred"), fw.phase)
        fw.tryAgain()
        assertEquals(2, written.size)
    }

    @Test
    fun anUnreachableDeviceShowsTheDownloadModeSteps() {
        var looked = 0
        val fail = FlashOutcome.Failed(FlashFailure.NOT_REACHED, FLASH_NOT_REACHED, "No serial data received.")
        val fw = page(flash = FakeFlash(fail), ports = { looked++; listOf("COM5") })
        fw.open()
        fw.update()
        assertTrue(fw.showSteps)
        // The ports are listed again after a failure.
        assertEquals(2, looked)
    }

    @Test
    fun withoutEsptoolNothingCanBeWritten() {
        val fw = page(esptool = null)
        fw.open()
        assertEquals(FIRMWARE_NO_TOOL, fw.toolProblem)
        assertEquals(FIRMWARE_NO_TOOL, fw.updateBlocker)
        assertEquals(FIRMWARE_NO_TOOL, fw.reinstallBlocker)
        fw.update()
        assertEquals(FlashPhase.Idle, fw.phase)
    }

    @Test
    fun withNoReleasesPageOnlyAFileIsOffered() {
        val fw = page(url = null)
        fw.open()
        assertEquals(ReleaseLookup.NotConfigured, fw.release)
        assertEquals(FirmwareSource.File, fw.source)
    }

    @Test
    fun theChosenPortStaysWhileItIsThere() {
        var found = listOf("COM3", "COM5")
        val fw = page(ports = { found })
        fw.open()
        assertEquals("COM3", fw.port)
        fw.choosePort("COM5")
        assertEquals("COM5", fw.port)
        fw.choosePort("COM9")
        assertEquals("COM5", fw.port)
        fw.lookForPorts()
        assertEquals("COM5", fw.port)
        found = listOf("COM3")
        fw.lookForPorts()
        assertEquals("COM3", fw.port)
    }

    @Test
    fun aFileChangedAfterItWasChosenIsCheckedAgain() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val fw = page(written = written)
        fw.open()
        val chosen = file("firmware.bin", app)
        fw.fileChosen(chosen)
        chosen.writeBytes(app.copyOf(app.size - 100))
        fw.update()
        assertEquals(FinishKind.Failed, (fw.phase as FlashPhase.Finished).kind)
        assertEquals(emptyList(), written)
    }

    @Test
    fun theChosenFileIsReadAsAnAppOrAFullImage() {
        assertEquals(FirmwareKind.App, checkChosenFirmware(File(FIXTURES, "x4pro.bin")).kind)
        val full = checkChosenFirmware(file("full.bin", factoryImage(app)))
        assertEquals(FirmwareKind.Factory, full.kind)
        assertTrue(full.checked.usable)
        assertEquals(0x10000L + app.size, full.checked.size)
        assertEquals("0.1.0", full.checked.version)
        // Not an image at all: an app image's problem, not a full image's.
        val junk = checkChosenFirmware(File(FIXTURES, "releases.json"))
        assertEquals(FirmwareKind.App, junk.kind)
        assertEquals("This file is incomplete or damaged.", junk.checked.problem)
        assertEquals(FIRMWARE_NOT_FULL, checkFactoryImage(File("x"), ByteArray(FACTORY_APP_OFFSET) + app).problem)
        assertEquals("This file is too large to be firmware for the X4 Pro.", checkFactoryImage(File("x"), ByteArray(FACTORY_MAX_SIZE + 1)).problem)
    }

    @Test
    fun theSyncPageHoldsSyncForTheUpdate() {
        val sync = SyncController()
        try {
            val hold = sync.firmwareHold
            assertTrue(hold.idle())
            sync.onEvent(org.crosspda.hub.net.HubEvent.SessionStarted())
            assertFalse(hold.idle())
            sync.onEvent(org.crosspda.hub.net.HubEvent.SessionEnded)
            assertTrue(hold.idle())
            hold.hold()
            assertTrue(sync.held)
            hold.release()
            assertFalse(sync.held)
        } finally {
            sync.close()
        }
    }

    @Test
    fun theWaitForSyncShowsOnlyWhileASyncRuns() {
        lateinit var fw: FirmwareController
        val idle = FakeSync().apply { phaseOf = { fw.phase } }
        fw = page(sync = idle)
        fw.open()
        fw.update()
        assertTrue(idle.phases.all { it == FlashPhase.Preparing }, idle.phases.toString())
        val busy = FakeSync(busyFor = 1).apply { phaseOf = { fw.phase } }
        fw = page(sync = busy)
        fw.open()
        fw.update()
        assertEquals<List<FlashPhase?>>(listOf(FlashPhase.Preparing, FlashPhase.WaitingForSync), busy.phases)
    }

    @Test
    fun thePartitionTableIsReadFromTheImage() {
        val image = factoryImage(app)
        val table = readPartitionTable(image)!!
        assertEquals(listOf("nvs", "otadata", "app0", "app1", "spiffs", "coredump"), table.map { it.name })
        assertEquals(Partition("nvs", 1, 2, 0x9000, 0x5000), table[0])
        assertEquals(FactoryLayout(0x9000, 0x5000), factoryLayout(image))
        // A changed entry no longer matches the MD5 entry.
        val tampered = image.copyOf().also { it[0x8004] = 0x00; it[0x8005] = 0xA0.toByte() }
        assertNull(readPartitionTable(tampered))
        assertEquals(FIRMWARE_LAYOUT_DIFFERS, checkFactoryImage(File("x"), tampered).problem)
        // NVS running into otadata: not the X4 Pro's layout.
        val moved = factoryImage(app, x4proTable(nvsOffset = 0xA000))
        assertNull(factoryLayout(moved))
        assertEquals(FIRMWARE_LAYOUT_DIFFERS, checkFactoryImage(File("x"), moved).problem)
        // NVS not in whole sectors, or a factory app partition.
        assertNull(factoryLayout(factoryImage(app, x4proTable(nvsSize = 0x4800))))
        assertNull(factoryLayout(factoryImage(app, x4proTable(factoryApp = true))))
        // Another chip's bootloader.
        assertEquals(FIRMWARE_WRONG_DEVICE, checkFactoryImage(File("x"), factoryImage(app, chip = 5)).problem)
        assertTrue(checkFactoryImage(File("x"), image).usable)
    }

    @Test
    fun theFullImageIsSlicedAroundNvs() {
        val image = factoryImage(app)
        val parts = writeReinstallParts(image, factoryLayout(image)!!, File(dir, "boot.bin"), File(dir, "rest.bin"))
        assertEquals(listOf(0L, 0xE000L), parts.map { it.offset })
        assertEquals(0x9000L, parts[0].file.length())
        assertEquals(image.size - 0xE000L, parts[1].file.length())
        assertEquals(listOf("write-flash", "0x0", parts[0].file.path, "0xe000", parts[1].file.path), esptoolArgs("COM5", parts).takeLast(5))
    }

    @Test
    fun filesEsptoolCantPrintAreMovedToAPrintableFolder() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val far = File(dir, "\u6d4b\u8bd5").apply { mkdirs() }
        val fw = page(written = written, work = File(far, "work"))
        fw.open()
        fw.fileChosen(File(far, "firmware.bin").apply { writeBytes(app) })
        fw.update()
        val shared = File(dir, "ProgramData/CrossPDA Hub/firmware")
        val files = written.single().second.map { it.file }
        assertEquals(listOf(shared, shared), files.map { it.parentFile })
        assertEquals(listOf(true, true), listOf(files[0].name.startsWith("otadata-blank-"), files[1].name.startsWith("app-")))
        assertTrue(app.contentEquals(contents[files[1]]))
        assertFalse(files[1].exists())
    }

    @Test
    fun closingTheHubWaitsWhileWritingAndCancelsBefore() {
        lateinit var fw: FirmwareController
        var connecting: Boolean? = null
        var writing: Boolean? = null
        val flash = object : Flasher {
            var cancels = 0
            override fun run(progress: (FlashProgress) -> Unit): FlashOutcome {
                progress(FlashProgress(FlashStep.Writing, 5))
                writing = fw.mayExit()
                return FlashOutcome.Done
            }
            override fun cancel(): Boolean { cancels++; return true }
        }
        fw = page(flash = flash)
        assertTrue(fw.mayExit())
        fw.open()
        fw.update()
        assertEquals(false, writing)
        // The refusal shows until the write ends.
        assertFalse(fw.exitRefused)
        val early = object : Flasher {
            var cancels = 0
            override fun run(progress: (FlashProgress) -> Unit): FlashOutcome {
                connecting = fw.mayExit()
                return FlashOutcome.Cancelled
            }
            override fun cancel(): Boolean { cancels++; return true }
        }
        fw = page(flash = early)
        fw.open()
        fw.update()
        assertEquals(true, connecting)
        assertEquals(1, early.cancels)
        assertEquals(0, flash.cancels)
    }

    @Test
    fun theGreyedButtonsReasonsShowWhenNothingElseSaysThem() {
        val fw = page(ports = { emptyList() })
        fw.open()
        fw.fileChosen(file("firmware.bin", app))
        // The cable is said in the device section; Reinstall's need for a full image is not said elsewhere.
        assertEquals(listOf(FIRMWARE_REINSTALL_NEEDS_FULL), fw.otherReasons)
        fw.fileChosen(File(FIXTURES, "other-board.bin"))
        assertEquals(emptyList(), fw.otherReasons)
    }

    @Test
    fun anythingUnexpectedEndsAsAFailure() {
        val thrown = object : Flasher {
            override fun run(progress: (FlashProgress) -> Unit): FlashOutcome = throw IllegalStateException("boom")
            override fun cancel() = true
        }
        val fw = page(flash = thrown)
        fw.open()
        fw.update()
        assertEquals(FlashPhase.Finished(FinishKind.Failed, FLASH_NOT_STARTED, "java.lang.IllegalStateException: boom"), fw.phase)
        val midWrite = object : Flasher {
            override fun run(progress: (FlashProgress) -> Unit): FlashOutcome {
                progress(FlashProgress(FlashStep.Writing, 20))
                throw IllegalStateException("boom")
            }
            override fun cancel() = true
        }
        val sync = FakeSync()
        val fw2 = page(flash = midWrite, sync = sync)
        fw2.open()
        fw2.update()
        assertEquals(FLASH_STOPPED, (fw2.phase as FlashPhase.Finished).message)
        assertEquals("release", sync.calls.last())
        // A check or a lookup that throws.
        val fw3 = page(http = HttpGet { _, _ -> throw IllegalStateException("odd") }, checkFile = { throw IllegalStateException("odd") })
        fw3.open()
        assertEquals(ReleaseLookup.Failed(RELEASES_UNREACHABLE), fw3.release)
        fw3.fileChosen(file("firmware.bin", app))
        assertEquals(FIRMWARE_UNREADABLE, fw3.chosen!!.checked.problem)
    }

    @Test
    fun aCancelAfterWritingStartedKeepsGoing() {
        lateinit var fw: FirmwareController
        var cancelled: Boolean? = null
        var exit: Boolean? = null
        val late = object : Flasher {
            override fun run(progress: (FlashProgress) -> Unit): FlashOutcome {
                progress(FlashProgress(FlashStep.Connecting))
                // esptool started writing a moment before it said so.
                cancelled = fw.cancel()
                assertEquals(FlashStep.Writing, (fw.phase as FlashPhase.Writing).progress.step)
                assertFalse(fw.canCancel)
                exit = fw.mayExit()
                return FlashOutcome.Done
            }
            override fun cancel() = false
        }
        fw = page(flash = late)
        fw.open()
        fw.update()
        assertEquals(false, cancelled)
        assertEquals(false, exit)
        assertEquals(FlashPhase.Finished(FinishKind.Done, FLASH_DONE), fw.phase)
    }

    @Test
    fun tryAgainAsksAgainForAReinstallOfOtherFirmware() {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val fail = FlashOutcome.Failed(FlashFailure.NOT_REACHED, FLASH_NOT_REACHED, "")
        val fw = page(written = written, flash = FakeFlash(fail))
        fw.open()
        fw.fileChosen(file("a.factory.bin", factoryImage(app)))
        fw.askReinstall()
        fw.confirmReinstall()
        // The same file: straight away.
        fw.tryAgain()
        assertEquals(2, written.size)
        assertFalse(fw.askingReinstall)
        // Another file: asked again.
        fw.fileChosen(file("b.factory.bin", factoryImage(app)))
        fw.tryAgain()
        assertTrue(fw.askingReinstall)
        assertEquals(2, written.size)
    }

    @Test
    fun anErrorOnTheWorkerEndsAsAFailure() {
        val thrown = object : Flasher {
            override fun run(progress: (FlashProgress) -> Unit): FlashOutcome = throw OutOfMemoryError("test")
            override fun cancel() = true
        }
        val fw = page(flash = thrown)
        fw.open()
        fw.update()
        assertEquals(FlashPhase.Finished(FinishKind.Failed, FLASH_NOT_STARTED, "java.lang.OutOfMemoryError: test"), fw.phase)
    }

    @Test
    fun closingTheQuestionGivesThePageTheFocusBack() = runSkikoComposeUiTest(size = Size(1000f, 900f)) {
        val fw = page()
        fw.open()
        setContent { HubTheme { FirmwareDialog(fw, FirmwareFiles(file("firmware.factory.bin", factoryImage(app)))) } }
        onNodeWithTag("firmware-choose").performClick()
        waitForIdle()
        onNodeWithTag("firmware-reinstall").performClick()
        waitForIdle()
        // The question has the focus, on Cancel.
        onNode(isFocused()).assert(hasAnyAncestor(hasTestTag("reinstall-confirm")))
        onNode(isFocused()).performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        assertFalse(fw.askingReinstall)
        assertTrue(fw.isOpen)
        // The page has it back: Escape now closes the page.
        onNode(isFocused()).performKeyInput { pressKey(Key.Escape) }
        waitForIdle()
        assertFalse(fw.isOpen)
    }

    @Test
    fun closingIsRefusedWhileBusyAndForgetsTheSteps() {
        val fw = page(ports = { emptyList() })
        fw.open()
        fw.pluggedIn()
        fw.close()
        assertFalse(fw.isOpen)
        fw.open()
        assertFalse(fw.showSteps)
    }

    /** Answers "Choose a file..." with [file]. */
    private class FirmwareFiles(var file: File?) : FileChooser {
        override fun saveFile(defaultName: String): File? = null
        override fun openFile(): File? = null
        override fun openFirmware(): File? = file
    }

    @Test
    fun thePageShowsThePlugInMessageAndTheSteps() = runSkikoComposeUiTest(size = Size(1000f, 900f)) {
        val fw = page(ports = { emptyList() })
        fw.open()
        setContent { HubTheme { FirmwareDialog(fw, FirmwareFiles(file("firmware.bin", app))) } }
        onNodeWithTag("firmware-plug-in").assertTextEquals(FIRMWARE_PLUG_IN)
        onNodeWithTag("firmware-update").assertIsNotEnabled()
        onNodeWithTag("firmware-choose").performClick()
        waitForIdle()
        assertEquals(FirmwareSource.File, fw.source)
        onNodeWithTag("firmware-update").assertIsNotEnabled()
        onNodeWithTag("firmware-plugged-in").performClick()
        waitForIdle()
        assertTrue(onAllNodesWithTag("firmware-steps").fetchSemanticsNodes().isNotEmpty())
    }

    @Test
    fun reinstallIsConfirmedOnItsOwnCard() = runSkikoComposeUiTest(size = Size(1000f, 900f)) {
        val written = ArrayList<Pair<String, List<FlashFile>>>()
        val fw = page(written = written)
        fw.open()
        setContent { HubTheme { FirmwareDialog(fw, FirmwareFiles(file("firmware.factory.bin", factoryImage(app)))) } }
        onNodeWithTag("firmware-port").assertTextEquals("Connected on COM5")
        onNodeWithTag("firmware-choose").performClick()
        waitForIdle()
        onNodeWithTag("firmware-update").assertIsNotEnabled()
        onNodeWithTag("firmware-reinstall").assertIsEnabled().performClick()
        waitForIdle()
        onNodeWithTag("reinstall-confirm-text").assertTextEquals(FIRMWARE_REINSTALL_TEXT)
        onNodeWithTag("reinstall-yes").performClick()
        waitForIdle()
        onNodeWithTag("firmware-result").assertTextEquals(FLASH_DONE)
        assertEquals(listOf(0L, 0xE000L), written.single().second.map { it.offset })
        assertTrue(onAllNodesWithTag("reinstall-confirm").fetchSemanticsNodes().isEmpty())
    }
}
