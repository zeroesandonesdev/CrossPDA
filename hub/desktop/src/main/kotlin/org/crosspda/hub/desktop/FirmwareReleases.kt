package org.crosspda.hub.desktop

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.booleanOrNull
import kotlinx.serialization.json.longOrNull
import org.crosspda.hub.firmware.FirmwareImage
import org.crosspda.hub.firmware.ImageProblem
import org.crosspda.hub.store.toHex
import java.io.Closeable
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.net.HttpURLConnection
import java.net.URI
import java.net.URISyntaxException
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.security.MessageDigest
import java.util.Properties

// hub-firmware-update task 2.1 (design D4): the newest release on the
// project's releases page with an X4 Pro app image, downloaded into the
// hub's cache folder and checked before it is offered.

const val RELEASES_UNREACHABLE = "Can't reach the releases page."
const val RELEASES_NONE = "No release has firmware for the X4 Pro yet."
const val RELEASES_UNREADABLE = "The releases page sent something the hub can't read."
const val DOWNLOAD_INCOMPLETE = "The download was incomplete."

/** Sent with every request: names the program only, nothing about the user or the computer. */
const val HUB_USER_AGENT = "CrossPDA-Hub"

/** Release app images: `crosspda-<version>-x4pro.bin` (.github/workflows/release.yml). Not the `-factory` image. */
private val ASSET_NAME = Regex("""crosspda-([0-9A-Za-z.+-]+)-x4pro\.bin""")

/** The same release's full image, `crosspda-<version>-x4pro-factory.bin`, for Reinstall everything. */
private val FACTORY_NAME = Regex("""crosspda-([0-9A-Za-z.+-]+)-x4pro-factory\.bin""")

/** GitHub's asset digest, "sha256:<hex>". */
private val DIGEST = Regex("""sha256:([0-9a-f]{64})""")

/**
 * The releases API address the hub was built with (`hub.releasesUrl` in
 * gradle.properties, like the firmware's CROSSPDA_RELEASES_URL); null when
 * none was set, and then only "Choose a file..." shows.
 */
fun configuredReleasesUrl(): String? {
    val props = Properties()
    object {}.javaClass.getResourceAsStream("/hub-settings.properties")?.use { props.load(it) } ?: return null
    return props.getProperty("releasesUrl")?.trim()?.takeIf { it.isNotEmpty() }
}

/**
 * A release's X4 Pro app image ([kind] App) or full image (Factory).
 * [digest] is the SHA-256 in hex that GitHub gives for newer uploads, else
 * null; [assetId] and [updatedAt] identify the upload when there is none.
 * [factory] is the same release's full image, if it has one.
 */
data class FirmwareRelease(
    val version: String,
    val assetName: String,
    val url: String,
    val size: Long,
    val assetId: Long = 0,
    val updatedAt: String? = null,
    val digest: String? = null,
    val kind: FirmwareKind = FirmwareKind.App,
    val factory: FirmwareRelease? = null,
)

sealed interface ReleaseLookup {
    /** The hub was built with no releases page. */
    data object NotConfigured : ReleaseLookup
    data class Found(val release: FirmwareRelease) : ReleaseLookup
    data class Failed(val message: String) : ReleaseLookup
}

sealed interface DownloadResult {
    /** The image in the cache folder, checked; it may still carry a warning. */
    data class Ready(val firmware: CheckedFirmware) : DownloadResult
    data object Cancelled : DownloadResult
    data class Failed(val message: String) : DownloadResult
}

/**
 * An HTTP answer. [length] is -1 when unknown. [close] ends the connection;
 * it may be called from another thread, and a blocked read then fails.
 */
class HttpResponse(val status: Int, val length: Long, val body: InputStream, private val disconnect: () -> Unit = { body.close() }) : Closeable {
    override fun close() = disconnect()
}

/** One GET. Throws IOException when the server can't be reached or the URL is malformed. */
fun interface HttpGet {
    fun get(url: String, accept: String): HttpResponse
}

/** The real one: HttpURLConnection (in java.base, so no extra runtime module), redirects followed. */
object UrlConnectionGet : HttpGet {
    override fun get(url: String, accept: String): HttpResponse {
        val c = try {
            URI(url).toURL().openConnection() as HttpURLConnection
        } catch (e: URISyntaxException) {
            throw IOException("malformed URL", e)
        } catch (e: IllegalArgumentException) {
            throw IOException("malformed URL", e)
        }
        c.connectTimeout = 15_000
        c.readTimeout = 30_000
        c.instanceFollowRedirects = true
        c.useCaches = false
        c.setRequestProperty("User-Agent", HUB_USER_AGENT)
        c.setRequestProperty("Accept", accept)
        try {
            val status = c.responseCode
            val body = (if (status in 200..299) c.inputStream else c.errorStream) ?: InputStream.nullInputStream()
            // disconnect() closes the socket, so it also ends a read blocked on another thread.
            return HttpResponse(status, c.contentLengthLong, body) { c.disconnect() }
        } catch (e: IOException) {
            c.disconnect()
            throw e
        }
    }
}

/** Cancels a download: [cancel] from any thread also ends a read that is waiting on the network. */
class DownloadCancel {
    @Volatile
    var cancelled = false
        private set
    private var open: HttpResponse? = null

    fun cancel() {
        val r = synchronized(this) {
            cancelled = true
            open
        }
        r?.close()
    }

    /** False if already cancelled; the response is then closed. */
    internal fun attach(r: HttpResponse): Boolean {
        synchronized(this) {
            if (!cancelled) {
                open = r
                return true
            }
        }
        r.close()
        return false
    }

    internal fun detach() = synchronized(this) { open = null }
}

/**
 * The newest release in a GitHub releases API answer (a list, newest first,
 * or one release) that is published, not a pre-release, and has an X4 Pro
 * app image. Null when there is none; throws IllegalArgumentException when
 * the answer can't be read.
 */
fun newestFirmwareRelease(json: String): FirmwareRelease? {
    val root = try {
        Json.parseToJsonElement(json)
    } catch (e: IllegalArgumentException) {
        throw IllegalArgumentException("not JSON", e)
    }
    val releases = when (root) {
        is JsonArray -> root
        is JsonObject -> listOf(root)
        else -> throw IllegalArgumentException("not a release list")
    }
    for (release in releases) {
        if (release !is JsonObject) throw IllegalArgumentException("not a release")
        if (release.flag("draft") || release.flag("prerelease")) continue
        val assets = (release["assets"] as? JsonArray)?.filterIsInstance<JsonObject>() ?: continue
        val app = assets.firstNotNullOfOrNull { releaseAsset(it, ASSET_NAME, FirmwareKind.App) } ?: continue
        val factory = assets.firstNotNullOfOrNull { releaseAsset(it, FACTORY_NAME, FirmwareKind.Factory) }?.takeIf { it.version == app.version }
        return app.copy(factory = factory)
    }
    return null
}

/** [asset] as a [kind] image if its name matches [name] and it is complete. */
private fun releaseAsset(asset: JsonObject, name: Regex, kind: FirmwareKind): FirmwareRelease? {
    if (asset.text("state").let { it != null && it != "uploaded" }) return null // still uploading
    val assetName = asset.text("name") ?: return null
    val version = name.matchEntire(assetName)?.groupValues?.get(1) ?: return null
    val url = asset.text("browser_download_url") ?: return null
    val size = asset.number("size")?.takeIf { it > 0 } ?: return null
    val digest = asset.text("digest")?.let { DIGEST.matchEntire(it.lowercase())?.groupValues?.get(1) }
    return FirmwareRelease(version, assetName, url, size, asset.number("id") ?: 0, asset.text("updated_at"), digest, kind)
}

private fun JsonObject.flag(key: String) = (this[key] as? JsonPrimitive)?.booleanOrNull == true

private fun JsonObject.text(key: String): String? = (this[key] as? JsonPrimitive)?.takeIf { it.isString }?.content

private fun JsonObject.number(key: String): Long? = (this[key] as? JsonPrimitive)?.takeIf { !it.isString }?.longOrNull

/**
 * Finds and downloads release firmware. [releasesUrl] null: not configured.
 * Downloads go to [cacheDir] and stay there until a newer one replaces them.
 */
class FirmwareReleases(
    private val releasesUrl: String?,
    private val cacheDir: File,
    private val http: HttpGet = UrlConnectionGet,
) {
    /** The newest release with X4 Pro firmware. Blocks: call off the UI thread. */
    fun latest(): ReleaseLookup {
        val url = releasesUrl ?: return ReleaseLookup.NotConfigured
        if (!url.startsWith("https://")) return ReleaseLookup.Failed(RELEASES_UNREACHABLE)
        val json = try {
            http.get(url, "application/vnd.github+json").use { r ->
                if (r.status != 200) return ReleaseLookup.Failed(RELEASES_UNREACHABLE)
                String(readLimited(r.body, JSON_LIMIT) ?: return ReleaseLookup.Failed(RELEASES_UNREADABLE), Charsets.UTF_8)
            }
        } catch (e: IOException) {
            return ReleaseLookup.Failed(RELEASES_UNREACHABLE)
        }
        val release = try {
            newestFirmwareRelease(json)
        } catch (e: IllegalArgumentException) {
            return ReleaseLookup.Failed(RELEASES_UNREADABLE)
        }
        return release?.let { ReleaseLookup.Found(it) } ?: ReleaseLookup.Failed(RELEASES_NONE)
    }

    /**
     * Downloads [release] (an app or a full image) into the cache, or uses
     * the copy already there if it is the same upload, then checks its size,
     * its digest and the image (task 1.1). [progress] gets bytes received
     * and the total. Blocks: call off the UI thread, and cancel from another
     * with [cancel].
     */
    fun download(release: FirmwareRelease, progress: (Long, Long) -> Unit = { _, _ -> }, cancel: DownloadCancel = DownloadCancel()): DownloadResult {
        val factory = release.kind == FirmwareKind.Factory
        if (release.size > (if (factory) FACTORY_MAX_SIZE else FirmwareImage.APP_SLOT_SIZE)) return DownloadResult.Failed(imageProblemMessage(ImageProblem.TOO_LARGE)!!)
        val check = { file: File, bytes: ByteArray -> if (factory) checkFactoryImage(file, bytes) else checkedFirmware(file, FirmwareImage.check(bytes)) }
        val target = File(cacheDir, release.assetName)
        val key = File(cacheDir, release.assetName + KEY_SUFFIX)
        if (isKept(release, target, key)) {
            val kept = try {
                check(target, target.readBytes())
            } catch (e: IOException) {
                null
            }
            if (kept != null && kept.usable) return DownloadResult.Ready(kept.copy(version = kept.version ?: release.version))
        }
        if (!release.url.startsWith("https://")) return DownloadResult.Failed(RELEASES_UNREACHABLE)
        val bytes = try {
            fetch(release, progress, cancel)
        } catch (e: IOException) {
            if (cancel.cancelled) return DownloadResult.Cancelled
            return DownloadResult.Failed(if (e is NothingReceived) RELEASES_UNREACHABLE else DOWNLOAD_INCOMPLETE)
        } ?: return DownloadResult.Cancelled
        if (bytes.size.toLong() != release.size) return DownloadResult.Failed(DOWNLOAD_INCOMPLETE)
        if (release.digest != null && sha256Hex(bytes) != release.digest) return DownloadResult.Failed(DOWNLOAD_INCOMPLETE)
        val checked = check(target, bytes)
        if (!checked.usable) return DownloadResult.Failed(checked.problem!!)
        val part = File(cacheDir, release.assetName + ".part")
        try {
            cacheDir.mkdirs()
            key.delete()
            part.writeBytes(bytes)
            try {
                Files.move(part.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
            } catch (e: AtomicMoveNotSupportedException) {
                Files.move(part.toPath(), target.toPath(), StandardCopyOption.REPLACE_EXISTING)
            }
            key.writeText(uploadKey(release))
        } catch (e: IOException) {
            part.delete()
            return DownloadResult.Failed(FIRMWARE_UNREADABLE)
        }
        removeOlder(target, if (factory) FACTORY_NAME else ASSET_NAME)
        return DownloadResult.Ready(checked.copy(version = checked.version ?: release.version))
    }

    /** The kept copy is this upload: the same digest, or with none the same asset ID and upload time. */
    private fun isKept(release: FirmwareRelease, target: File, key: File): Boolean {
        if (!target.isFile || target.length() != release.size) return false
        return try {
            if (release.digest != null) sha256Hex(target.readBytes()) == release.digest
            else key.isFile && key.readText() == uploadKey(release)
        } catch (e: IOException) {
            false
        }
    }

    private fun uploadKey(r: FirmwareRelease) = "${r.assetId} ${r.updatedAt.orEmpty()}"

    /** The image's bytes; null if cancelled. At most [FirmwareRelease.size] bytes are read. */
    private fun fetch(release: FirmwareRelease, progress: (Long, Long) -> Unit, cancel: DownloadCancel): ByteArray? {
        if (cancel.cancelled) return null
        val response = try {
            http.get(release.url, "application/octet-stream")
        } catch (e: IOException) {
            throw NothingReceived()
        }
        if (!cancel.attach(response)) return null
        try {
            response.use { r ->
                if (r.status != 200) throw NothingReceived()
                val out = ByteArray(release.size.toInt())
                var got = 0
                val buf = ByteArray(CHUNK)
                progress(0, release.size)
                while (true) {
                    if (cancel.cancelled) return null
                    val n = r.body.read(buf)
                    if (n < 0) break
                    if (got + n > out.size) throw IOException("longer than the release said")
                    buf.copyInto(out, got, 0, n)
                    got += n
                    progress(got.toLong(), release.size)
                }
                return if (got == out.size) out else out.copyOf(got)
            }
        } finally {
            cancel.detach()
        }
    }

    /** Older downloads of the same kind ([names]), their keys and leftover parts, once [kept] has replaced them. */
    private fun removeOlder(kept: File, names: Regex) {
        val keep = setOf(kept.name, kept.name + KEY_SUFFIX)
        cacheDir.listFiles()?.forEach { f ->
            val base = f.name.removeSuffix(KEY_SUFFIX).removeSuffix(".part")
            if (f.name !in keep && names.matches(base)) f.delete()
        }
    }

    private class NothingReceived : IOException()

    private companion object {
        const val CHUNK = 64 * 1024
        const val JSON_LIMIT = 4 * 1024 * 1024
        const val KEY_SUFFIX = ".upload"
    }
}

private fun sha256Hex(bytes: ByteArray) = MessageDigest.getInstance("SHA-256").digest(bytes).toHex()

/** All of [input], or null if it is longer than [limit]. */
private fun readLimited(input: InputStream, limit: Int): ByteArray? {
    val bytes = input.readNBytes(limit + 1)
    return if (bytes.size > limit) null else bytes
}
