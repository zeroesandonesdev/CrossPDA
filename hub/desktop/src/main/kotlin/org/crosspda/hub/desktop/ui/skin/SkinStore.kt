package org.crosspda.hub.desktop.ui.skin

import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.runtime.snapshots.Snapshot
import androidx.compose.ui.text.font.FontFamily
import org.crosspda.hub.desktop.ui.skin.windows.SystemLook
import org.crosspda.hub.desktop.ui.skin.windows.readSystemLook
import androidx.compose.ui.text.platform.Font
import androidx.compose.ui.graphics.ImageBitmap
import kotlinx.serialization.json.JsonPrimitive
import org.crosspda.hub.desktop.Options
import org.crosspda.hub.desktop.OptionsClosed
import org.crosspda.hub.desktop.OptionsUnreadable
import org.crosspda.hub.desktop.Republisher
import org.jetbrains.skia.Data
import org.jetbrains.skia.FontMgr
import java.io.File
import java.nio.file.Files
import java.nio.file.LinkOption
import java.nio.file.attribute.BasicFileAttributes
import java.util.concurrent.CountDownLatch
import java.util.concurrent.ExecutorService
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.TimeoutException
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit

// Skin files in the store folder. All reads run on SkinController's own
// worker, never on the UI thread.

/** Most bytes read from one icon SVG. */
const val SKIN_ICON_LIMIT = 256 * 1024

/** Most bytes read from a skin's font file. */
const val SKIN_FONT_LIMIT = 8 * 1024 * 1024

/** Most skin folders listed. */
const val SKIN_LIST_LIMIT = 50

/** A user skin read from its folder, ready to resolve against the system's light or dark setting. */
class LoadedSkin(
    val folder: String, val spec: SkinSpec, val fontBytes: ByteArray?, val icons: SkinIcons, val warnings: List<String>,
    /** The font file's size and change time: a changed file gets a new font identity. */
    private val fontStamp: String = "",
) {
    private val font: FontFamily? by lazy { fontBytes?.let { FontFamily(Font("skin:$folder:${spec.fontFile}:$fontStamp", it)) } }

    fun resolve(systemDark: Boolean, look: SystemLook = SystemLook.None): Skin = resolveSkin(spec.displayName ?: folder, spec, systemDark, font, icons, look)
}

/** `<store>/skins`. */
fun skinsFolder(store: File) = File(store, "skins")

/** Skin folders under [skins] that hold a skin.json, sorted by name. Links are not followed. */
fun listSkinFolders(skins: File): List<String> =
    (skins.listFiles() ?: emptyArray()).asSequence()
        .filter { isSkinFolderName(it.name) && realDir(it) && File(it, "skin.json").let { j -> realFile(j) } }
        .map { it.name }.sortedBy { it.lowercase() }.take(SKIN_LIST_LIMIT).toList()

// A link (or a Windows junction) is never followed: a skin is plain files in its own folder.
private fun realDir(f: File) = Files.isDirectory(f.toPath(), LinkOption.NOFOLLOW_LINKS) && !isLinkLike(f)

private fun realFile(f: File) = Files.isRegularFile(f.toPath(), LinkOption.NOFOLLOW_LINKS) && !isLinkLike(f)

/**
 * A symbolic link, or on Windows a junction or other reparse point, which
 * NOFOLLOW_LINKS alone doesn't catch: then the real path leaves the real
 * parent folder. (The store folder itself may sit behind a link.)
 */
private fun isLinkLike(f: File): Boolean = try {
    val path = f.toPath().toAbsolutePath()
    val a = Files.readAttributes(path, BasicFileAttributes::class.java, LinkOption.NOFOLLOW_LINKS)
    a.isSymbolicLink || a.isOther || path.toRealPath().parent != path.parent.toRealPath()
} catch (_: Exception) {
    true
}

/** [name] inside [dir], or null if it isn't a plain file name, is a link, or isn't a file. */
private fun fileInside(dir: File, name: String): File? {
    if (!isPlainFileName(name)) return null
    return File(dir, name).takeIf { realFile(it) }
}

private fun readLimited(f: File, limit: Int): ByteArray? {
    if (f.length() > limit) return null
    val bytes = f.readBytes()
    return bytes.takeIf { it.size <= limit }
}

/**
 * Reads the skin in `<skins>/<folder>`. Throws [SkinFileException] when the
 * folder or its skin.json can't be used; a bad font or icon is skipped with a warning.
 */
fun loadSkinFolder(skins: File, folder: String): LoadedSkin {
    if (!isSkinFolderName(folder)) throw SkinFileException("\"$folder\" is not a skin folder name")
    val dir = File(skins, folder)
    if (!realDir(dir)) throw SkinFileException("skin \"$folder\" was not found")
    val jsonFile = fileInside(dir, "skin.json") ?: throw SkinFileException("skin \"$folder\" has no skin.json")
    val bytes = readLimited(jsonFile, SKIN_JSON_LIMIT) ?: throw SkinFileException("skin.json is larger than ${SKIN_JSON_LIMIT / 1024} KB")
    val spec = parseSkinJson(bytes.toString(Charsets.UTF_8))
    val warnings = spec.warnings.toMutableList()

    var fontStamp = ""
    val fontBytes = spec.fontFile?.let { name ->
        val f = fileInside(dir, name)
        f?.let { fontStamp = "${it.length()}:${it.lastModified()}" }
        val b = f?.let { readLimited(it, SKIN_FONT_LIMIT) }
        when {
            f == null -> null.also { warnings += "font file $name was not found in the skin's folder" }
            b == null -> null.also { warnings += "font file $name is larger than ${SKIN_FONT_LIMIT / 1024 / 1024} MB" }
            !fontReadable(b) -> null.also { warnings += "font file $name could not be read" }
            else -> b
        }
    }

    // Each icon is checked and drawn once here; a bad one keeps the built-in icon.
    val icons = LinkedHashMap<IconId, ImageBitmap>()
    for (id in IconId.entries) {
        val f = fileInside(dir, id.fileName) ?: continue
        val b = readLimited(f, SKIN_ICON_LIMIT)
        if (b == null) {
            warnings += "${id.fileName} is larger than ${SKIN_ICON_LIMIT / 1024} KB"
            continue
        }
        val problem = svgProblem(b)
        if (problem != null) {
            warnings += "${id.fileName} $problem"
            continue
        }
        try {
            icons[id] = drawSvgIcon(b)
        } catch (_: TimeoutException) {
            warnings += "${id.fileName} took too long to draw"
            break // another slow file would only add another stuck thread
        } catch (_: Exception) {
            warnings += "${id.fileName} could not be drawn"
        }
    }
    return LoadedSkin(folder, spec, fontBytes, SkinIcons(icons), warnings, fontStamp)
}

private fun fontReadable(bytes: ByteArray): Boolean =
    runCatching { FontMgr.default.makeFromData(Data.makeFromBytes(bytes)) != null }.getOrDefault(false)

/** The `options.json` key for the chosen skin. */
const val OPTION_SKIN = "skin"

/** In the store folder while a user skin is drawing its first frame; left behind if that crashed. */
const val SKIN_START_MARKER = "skin-starting"

/**
 * The skin state for one window: the choice, the loaded user skin, the list
 * of skin folders and a notice for the status bar. File work runs on its own
 * worker; results are published in one snapshot. The choice is kept in
 * options.json through [options], which owns that file.
 */
class SkinController(
    private val store: File,
    private val options: Options,
    /** Reads a skin folder; tests replace it. */
    private val load: (skins: File, folder: String) -> LoadedSkin = ::loadSkinFolder,
    /** Reads Windows' accent, light or dark and font (design D17); tests replace it. */
    private val readLook: () -> SystemLook = { readSystemLook() },
    /** Offers Native and makes it the default; tests replace it. */
    val windows: Boolean = onWindows(),
) {
    // Declared before the states that use it.
    private val rp = Republisher()

    var choice by mutableStateOf(SkinChoice.default(windows), rp.policy())
        private set

    /** The user skin in use, or null for a built-in one. */
    var loaded by mutableStateOf<LoadedSkin?>(null, rp.policy())
        private set

    /** Skin folders found under `<store>/skins`. */
    var available by mutableStateOf<List<String>>(emptyList(), rp.policy())
        private set

    /** Why the chosen skin isn't fully in use (unreadable file, skipped values); null when all is well. */
    var notice by mutableStateOf<String?>(null, rp.policy())
        private set

    /** What Windows gives the Native skin; [SystemLook.None] elsewhere. */
    var look by mutableStateOf(SystemLook.None, rp.policy())
        private set

    /** The look last published; only the worker reads and writes it. */
    private var currentLook = SystemLook.None

    /** The user skin last published; only the worker reads and writes it. */
    private var current: LoadedSkin? = null

    @Volatile private var closed = false

    // Work posted after close() is dropped (DiscardPolicy).
    private val worker: ExecutorService = ThreadPoolExecutor(
        1, 1, 0, TimeUnit.MILLISECONDS, LinkedBlockingQueue(),
        { r -> Thread(r, "hub-skin").apply { isDaemon = true } }, ThreadPoolExecutor.DiscardPolicy(),
    )

    private val marker = File(store, SKIN_START_MARKER)

    /** Reads the saved choice and loads it. A user skin whose last start never drew is not loaded. */
    fun start() = worker.execute {
        if (closed) return@execute
        readLookNow()
        val saved = try {
            SkinChoice.parse((options.get(OPTION_SKIN) as? JsonPrimitive)?.takeIf { it.isString }?.content, windows)
        } catch (_: OptionsClosed) {
            return@execute
        } catch (e: Exception) {
            apply(SkinChoice.default(windows), "${e.message}; settings won't be saved until it is fixed or removed")
            return@execute
        }
        if (saved is SkinChoice.User && marker.exists()) {
            marker.delete()
            apply(saved, "Skin \"${saved.folder}\" stopped the last start before it drew; using the built-in skin this time", load = false)
            return@execute
        }
        apply(saved)
    }

    /** Lists the skin folders again. */
    fun refresh() = worker.execute {
        val list = runCatching { listSkinFolders(skinsFolder(store)) }.getOrDefault(emptyList())
        Snapshot.withMutableSnapshot { available = list }
    }

    /** Uses [newChoice] and saves it in options.json (left alone if it can't be read). */
    fun select(newChoice: SkinChoice) = worker.execute {
        if (closed) return@execute
        val saveError = runCatching { options.set(OPTION_SKIN, JsonPrimitive(newChoice.key)) }.exceptionOrNull()
        if (saveError is OptionsClosed) return@execute
        apply(newChoice, saveError?.let { e -> if (e is OptionsUnreadable) "${e.message}; the skin choice wasn't saved" else "The skin choice couldn't be saved: ${e.message}" })
    }

    /**
     * The window drew a frame with [drawn]. If that is the user skin in use, it
     * is safe to load at the next start. A frame drawn with anything else (the
     * built-in skin while a user skin was still loading) leaves the mark.
     */
    fun frameDrawn(drawn: LoadedSkin?) = worker.execute {
        if (drawn != null && drawn === current) marker.delete()
    }

    /** The window was activated: Windows' accent or light or dark may have changed while away. */
    fun windowActivated() = worker.execute {
        if (!closed) readLookNow()
    }

    private fun readLookNow() {
        val l = runCatching { readLook() }.getOrDefault(SystemLook.None)
        if (l == currentLook) return
        currentLook = l
        Snapshot.withMutableSnapshot { look = l }
    }

    /** Writes every value again once the window is composed (see [Republisher]). */
    fun windowShown() = worker.execute {
        Snapshot.withMutableSnapshot {
            rp.all {
                choice = choice; loaded = loaded; available = available; notice = notice; look = look
            }
        }
    }

    /** Hides the notice until the next change. UI thread. */
    fun dismissNotice() {
        notice = null
    }

    private fun apply(c: SkinChoice, firstNotice: String? = null, load: Boolean = true) {
        if (closed) return
        val list = runCatching { listSkinFolders(skinsFolder(store)) }.getOrDefault(emptyList())
        var skin: LoadedSkin? = null
        var message: String? = null
        if (c is SkinChoice.User && load) {
            // Written before loading: reading the font and drawing the icons is native code
            // that could take the process down. Cleared by frameDrawn(), or below if nothing loads.
            runCatching { marker.writeText("") }
            try {
                skin = this.load(skinsFolder(store), c.folder)
                if (skin.warnings.isNotEmpty()) message = "Skin \"${c.folder}\": ${skin.warnings.first()}" +
                    if (skin.warnings.size > 1) " (and ${skin.warnings.size - 1} more)" else ""
            } catch (e: SkinFileException) {
                message = "Skin \"${c.folder}\" can't be used (${e.message}); using the built-in skin"
            } catch (e: Exception) {
                message = "Skin \"${c.folder}\" can't be read; using the built-in skin"
            }
        }
        if (skin == null) marker.delete()
        current = skin
        Snapshot.withMutableSnapshot {
            choice = c
            loaded = skin
            available = list
            notice = firstNotice ?: message
        }
    }

    /** The skin to draw with when the system is [systemDark]. */
    fun skin(systemDark: Boolean): Skin = loaded?.resolve(systemDark, look) ?: builtInSkin(choice, systemDark, look)

    /** Waits up to [timeoutMs] for queued file work; returns at once once closed. */
    fun awaitIdle(timeoutMs: Long = 5000) {
        val done = CountDownLatch(1)
        worker.execute { done.countDown() }
        if (!worker.isShutdown) done.await(timeoutMs, TimeUnit.MILLISECONDS)
    }

    fun close() {
        closed = true
        worker.shutdown()
    }
}
