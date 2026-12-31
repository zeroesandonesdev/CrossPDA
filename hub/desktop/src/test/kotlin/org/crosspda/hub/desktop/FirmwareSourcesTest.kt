package org.crosspda.hub.desktop

import org.crosspda.hub.store.toHex
import java.io.ByteArrayInputStream
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.net.UnknownHostException
import java.security.MessageDigest
import java.util.concurrent.CountDownLatch
import java.util.concurrent.TimeUnit
import kotlin.concurrent.thread
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNull
import kotlin.test.assertTrue

// hub-firmware-update tasks 2.1 and 2.2: the releases client against an API
// answer in GitHub's shape, and "Choose a file..." with the image checks.
// No test touches the network.

private val FIRMWARE_FIXTURES = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures", "firmware")
private const val API = "https://api.github.com/repos/zeroesandonesdev/CrossPDA/releases"
private const val ASSET_URL = "https://github.com/zeroesandonesdev/CrossPDA/releases/download/crosspda-v0.1.0/crosspda-0.1.0-x4pro.bin"

class FirmwareSourcesTest {
    private val dir = kotlin.io.path.createTempDirectory("crosspda-firmware").toFile()
    private val cache = File(dir, "cache")

    @AfterTest
    fun cleanUp() {
        dir.deleteRecursively()
    }

    private fun fixture(name: String) = File(FIRMWARE_FIXTURES, name)

    /** Serves [pages] by URL and records each request with its Accept header. */
    private class FakeHttp(val pages: Map<String, () -> HttpResponse>) : HttpGet {
        val requests = ArrayList<String>()
        override fun get(url: String, accept: String): HttpResponse {
            requests += "$url $accept"
            return (pages[url] ?: throw UnknownHostException(url))()
        }
    }

    private fun ok(bytes: ByteArray) = { HttpResponse(200, bytes.size.toLong(), ByteArrayInputStream(bytes)) }

    private fun api(extra: Map<String, () -> HttpResponse> = emptyMap()) =
        FakeHttp(mapOf(API to ok(fixture("releases.json").readBytes())) + extra)

    private val image get() = fixture("x4pro.bin").readBytes()

    private val release
        get() = FirmwareRelease(
            "0.1.0", "crosspda-0.1.0-x4pro.bin", ASSET_URL, image.size.toLong(),
            assetId = 12, updatedAt = "2026-12-30T12:05:00Z",
            digest = MessageDigest.getInstance("SHA-256").digest(image).toHex(),
        )

    @Test
    fun anAppDownloadKeepsTheCachedFullImage() {
        cache.mkdirs()
        val full = File(cache, "crosspda-0.0.9-x4pro-factory.bin").apply { writeBytes(ByteArray(10)) }
        val oldApp = File(cache, "crosspda-0.0.9-x4pro.bin").apply { writeBytes(image) }
        val r = FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(image)))).download(release)
        assertIs<DownloadResult.Ready>(r)
        // Only an older app image is replaced; a full image is kept until a full image replaces it.
        assertTrue(full.isFile)
        assertFalse(oldApp.exists())
    }

    @Test
    fun theNewestPublishedReleaseWithAnX4ProImageIsFound() {
        val http = api()
        val found = assertIs<ReleaseLookup.Found>(FirmwareReleases(API, cache, http).latest())
        // The draft, the pre-release and the release with no X4 Pro image are passed over; the factory image is not the app image.
        assertEquals(release, found.release.copy(factory = null))
        // The same release's full image, for Reinstall everything.
        val factory = found.release.factory!!
        assertEquals(FirmwareKind.Factory, factory.kind)
        assertEquals("crosspda-0.1.0-x4pro-factory.bin", factory.assetName)
        assertEquals(ASSET_URL.replace("x4pro.bin", "x4pro-factory.bin"), factory.url)
        assertEquals(0x10000L + image.size, factory.size)
        assertEquals(listOf("$API application/vnd.github+json"), http.requests)
    }

    @Test
    fun oneReleaseObjectIsReadToo() {
        val json = """{"tag_name":"crosspda-v0.4.0","draft":false,"prerelease":false,"assets":[
            {"id":7,"name":"crosspda-0.4.0-x4pro.bin","state":"uploaded","size":123,"browser_download_url":"https://example.org/a.bin"}]}"""
        assertEquals(FirmwareRelease("0.4.0", "crosspda-0.4.0-x4pro.bin", "https://example.org/a.bin", 123, assetId = 7), newestFirmwareRelease(json))
        assertNull(newestFirmwareRelease("""[{"draft":false,"assets":[{"name":"crosspda-0.4.0-x4pro.bin","state":"open","size":1,"browser_download_url":"https://e/a"}]}]"""))
        assertNull(newestFirmwareRelease("[]"))
    }

    @Test
    fun assetsWithNoSizeAreSkipped() {
        for (size in listOf("-1", "0", "\"960\"", "null")) {
            val json = """[{"draft":false,"assets":[{"name":"crosspda-0.4.0-x4pro.bin","size":$size,"browser_download_url":"https://e/a"}]}]"""
            assertNull(newestFirmwareRelease(json), size)
        }
        // An unknown digest form is ignored, not trusted.
        val json = """[{"assets":[{"name":"crosspda-0.4.0-x4pro.bin","size":5,"digest":"md5:abc","browser_download_url":"https://e/a"}]}]"""
        assertNull(newestFirmwareRelease(json)!!.digest)
    }

    @Test
    fun noUrlOfflineAndBadAnswers() {
        assertEquals(ReleaseLookup.NotConfigured, FirmwareReleases(null, cache, api()).latest())
        assertEquals(ReleaseLookup.Failed(RELEASES_UNREACHABLE), FirmwareReleases(API, cache, FakeHttp(emptyMap())).latest())
        assertEquals(ReleaseLookup.Failed(RELEASES_UNREACHABLE), FirmwareReleases("http://insecure.example/releases", cache, api()).latest())
        val forbidden = FakeHttp(mapOf(API to { HttpResponse(403, 0, InputStream.nullInputStream()) }))
        assertEquals(ReleaseLookup.Failed(RELEASES_UNREACHABLE), FirmwareReleases(API, cache, forbidden).latest())
        val garbage = FakeHttp(mapOf(API to ok("<html>".toByteArray())))
        assertEquals(ReleaseLookup.Failed(RELEASES_UNREADABLE), FirmwareReleases(API, cache, garbage).latest())
        val empty = FakeHttp(mapOf(API to ok("[]".toByteArray())))
        assertEquals(ReleaseLookup.Failed(RELEASES_NONE), FirmwareReleases(API, cache, empty).latest())
    }

    @Test
    fun aMalformedUrlIsAnIoFailure() {
        // These fail while parsing the URL, before any connection.
        assertFailsWith<IOException> { UrlConnectionGet.get("https://bad host/releases", "*/*") }
        assertFailsWith<IOException> { UrlConnectionGet.get("https://", "*/*") }
        assertEquals(ReleaseLookup.Failed(RELEASES_UNREACHABLE), FirmwareReleases("https://bad host/releases", cache).latest())
    }

    @Test
    fun theBuildCarriesTheReleasesUrl() {
        // A build may set hub.releasesUrl empty (no release check); otherwise it is the project's.
        val url = configuredReleasesUrl()
        assertTrue(url == null || url.startsWith("https://"), "$url")
    }

    @Test
    fun aDownloadIsCheckedAndKeptInTheCache() {
        val image = image
        val http = api(mapOf(ASSET_URL to ok(image)))
        val releases = FirmwareReleases(API, cache, http)
        val seen = ArrayList<Long>()
        val ready = assertIs<DownloadResult.Ready>(releases.download(release, { got, total -> assertEquals(image.size.toLong(), total); seen += got }))
        assertEquals(File(cache, "crosspda-0.1.0-x4pro.bin"), ready.firmware.file)
        assertTrue(ready.firmware.usable)
        assertEquals("0.1.0", ready.firmware.version)
        assertNull(ready.firmware.warning)
        assertTrue(image.contentEquals(ready.firmware.file.readBytes()))
        assertEquals(0L, seen.first())
        assertEquals(image.size.toLong(), seen.last())
        assertEquals("$ASSET_URL application/octet-stream", http.requests.single())
        assertFalse(File(cache, "crosspda-0.1.0-x4pro.bin.part").exists())

        // The kept copy is used again without a download: its digest matches.
        assertIs<DownloadResult.Ready>(releases.download(release))
        assertEquals(1, http.requests.size)
        // A new upload under the same name (another digest) is downloaded again.
        releases.download(release.copy(digest = "0".repeat(64)))
        assertEquals(2, http.requests.size)
    }

    @Test
    fun withNoDigestTheKeptCopyIsKeyedOnTheUpload() {
        val http = api(mapOf(ASSET_URL to ok(image)))
        val releases = FirmwareReleases(API, cache, http)
        val plain = release.copy(digest = null)
        assertIs<DownloadResult.Ready>(releases.download(plain))
        assertIs<DownloadResult.Ready>(releases.download(plain))
        assertEquals(1, http.requests.size)
        assertIs<DownloadResult.Ready>(releases.download(plain.copy(updatedAt = "2026-12-31T09:00:00Z")))
        assertEquals(2, http.requests.size)
        assertIs<DownloadResult.Ready>(releases.download(plain.copy(updatedAt = "2026-12-31T09:00:00Z", assetId = 99)))
        assertEquals(3, http.requests.size)
    }

    @Test
    fun aDownloadThatDoesntMatchItsDigestIsIncomplete() {
        val releases = FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(image))))
        assertEquals(DownloadResult.Failed(DOWNLOAD_INCOMPLETE), releases.download(release.copy(digest = "0".repeat(64))))
        assertTrue(cache.list().orEmpty().isEmpty())
    }

    @Test
    fun aDownloadWithNoVersionTagTakesTheReleasesVersion() {
        val bytes = fixture("no-version.bin").readBytes()
        val r = release.copy(size = bytes.size.toLong(), digest = null)
        val ready = assertIs<DownloadResult.Ready>(FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(bytes)))).download(r))
        assertEquals("0.1.0", ready.firmware.version)
    }

    @Test
    fun aNewerDownloadReplacesTheOlder() {
        cache.mkdirs()
        File(cache, "crosspda-0.0.9-x4pro.bin").writeBytes(image)
        File(cache, "crosspda-0.0.9-x4pro.bin.upload").writeText("1 x")
        File(cache, "crosspda-0.0.8-x4pro.bin.part").writeBytes(image.copyOf(10))
        File(cache, "notes.txt").writeText("not ours")
        assertIs<DownloadResult.Ready>(FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(image)))).download(release))
        assertEquals(listOf("crosspda-0.1.0-x4pro.bin", "crosspda-0.1.0-x4pro.bin.upload", "notes.txt"), cache.list()!!.sorted())
    }

    @Test
    fun aCutDownloadIsIncomplete() {
        val image = image
        val short = FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(fixture("x4pro-truncated.bin").readBytes()))))
        assertEquals(DownloadResult.Failed(DOWNLOAD_INCOMPLETE), short.download(release))
        // The connection drops halfway.
        val dropping = object : InputStream() {
            var at = 0
            override fun read(): Int = if (at < image.size / 2) image[at++].toInt() and 0xFF else throw IOException("reset")
        }
        val cut = FirmwareReleases(API, cache, api(mapOf(ASSET_URL to { HttpResponse(200, -1, dropping) })))
        assertEquals(DownloadResult.Failed(DOWNLOAD_INCOMPLETE), cut.download(release))
        val longer = FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(image + ByteArray(5)))))
        assertEquals(DownloadResult.Failed(DOWNLOAD_INCOMPLETE), longer.download(release))
        assertTrue(cache.list().orEmpty().isEmpty())
    }

    @Test
    fun aDownloadThatCantStartOrFailsItsChecks() {
        assertEquals(DownloadResult.Failed(RELEASES_UNREACHABLE), FirmwareReleases(API, cache, api()).download(release))
        val wrong = fixture("other-board.bin").readBytes()
        val other = FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(wrong))))
        assertEquals(DownloadResult.Failed(FIRMWARE_WRONG_DEVICE), other.download(release.copy(size = wrong.size.toLong(), digest = null)))
        val huge = release.copy(size = 7_000_000)
        assertEquals(DownloadResult.Failed("This file is too large to be firmware for the X4 Pro."), FirmwareReleases(API, cache, api()).download(huge))
        assertEquals(DownloadResult.Failed(RELEASES_UNREACHABLE), FirmwareReleases(API, cache, api()).download(release.copy(url = "http://example.org/a.bin")))
        assertTrue(cache.list().orEmpty().isEmpty())
    }

    @Test
    fun aDownloadCanBeCancelledBetweenChunks() {
        val cancel = DownloadCancel()
        val result = FirmwareReleases(API, cache, api(mapOf(ASSET_URL to ok(image)))).download(release, { got, _ -> if (got > 0) cancel.cancel() }, cancel)
        assertEquals(DownloadResult.Cancelled, result)
        assertTrue(cache.list().orEmpty().isEmpty())
        val before = DownloadCancel().apply { cancel() }
        val http = api(mapOf(ASSET_URL to ok(image)))
        assertEquals(DownloadResult.Cancelled, FirmwareReleases(API, cache, http).download(release, cancel = before))
        assertTrue(http.requests.isEmpty())
    }

    @Test
    fun cancelEndsAReadWaitingOnTheNetwork() {
        val reading = CountDownLatch(1)
        val closed = CountDownLatch(1)
        // A server that sends nothing more: read() waits until the connection is closed.
        val stalled = object : InputStream() {
            override fun read(): Int {
                reading.countDown()
                closed.await()
                throw IOException("socket closed")
            }
        }
        val http = api(mapOf(ASSET_URL to { HttpResponse(200, -1, stalled) { closed.countDown() } }))
        val cancel = DownloadCancel()
        var result: DownloadResult? = null
        val worker = thread { result = FirmwareReleases(API, cache, http).download(release, cancel = cancel) }
        assertTrue(reading.await(10, TimeUnit.SECONDS))
        cancel.cancel()
        worker.join(10_000)
        assertFalse(worker.isAlive)
        assertEquals(DownloadResult.Cancelled, result)
    }

    @Test
    fun aChosenFileShowsItsNameSizeAndVersion() {
        val chosen = checkFirmwareFile(fixture("x4pro.bin"))
        assertTrue(chosen.usable)
        assertNull(chosen.problem)
        assertNull(chosen.warning)
        assertEquals("x4pro.bin, 0.1 MB, version 0.1.0", chosen.summary)
        assertEquals("5.5 MB", formatMegabytes(5_454_797))
        // With no version tag, no version is shown.
        val noVersion = checkFirmwareFile(fixture("no-version.bin"))
        assertTrue(noVersion.usable)
        assertNull(noVersion.version)
        assertEquals("no-version.bin, 0.1 MB", noVersion.summary)
    }

    @Test
    fun aChosenFileIsRefusedWithAMessage() {
        assertEquals(FIRMWARE_WRONG_DEVICE, checkFirmwareFile(fixture("other-board.bin")).problem)
        assertEquals("This file is incomplete or damaged.", checkFirmwareFile(fixture("x4pro-truncated.bin")).problem)
        // Under the device's 64 KB minimum: refused as a cut-off file.
        assertEquals("This file is incomplete or damaged.", checkFirmwareFile(fixture("releases.json")).problem)
        val notImage = File(dir, "zeros.bin").apply { writeBytes(ByteArray(70_000)) }
        assertEquals("This file is not a firmware image.", checkFirmwareFile(notImage).problem)
        assertEquals(FIRMWARE_UNREADABLE, checkFirmwareFile(File(dir, "missing.bin")).problem)
        assertEquals(FIRMWARE_UNREADABLE, checkFirmwareFile(dir).problem)
        val damaged = File(dir, "damaged.bin").apply { writeBytes(image.also { it[it.size - 1] = (it[it.size - 1] + 1).toByte() }) }
        assertEquals("This file is damaged: its checksum doesn't match.", checkFirmwareFile(damaged).problem)
        val big = File(dir, "big.bin").apply { java.io.RandomAccessFile(this, "rw").use { it.setLength(6_553_601) } }
        val tooLarge = checkFirmwareFile(big)
        assertFalse(tooLarge.usable)
        assertEquals("This file is too large to be firmware for the X4 Pro.", tooLarge.problem)
    }

    @Test
    fun aChosenFileWithNoTagIsAllowedWithAWarning() {
        val chosen = checkFirmwareFile(fixture("no-tag.bin"))
        assertTrue(chosen.usable)
        assertEquals(FIRMWARE_NO_TAG, chosen.warning)
        assertNull(chosen.version)
    }
}
