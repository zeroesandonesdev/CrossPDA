package org.crosspda.hub.desktop

import androidx.compose.runtime.staticCompositionLocalOf
import org.crosspda.hub.store.AttachmentFiles
import org.crosspda.hub.store.FileInfo
import org.crosspda.hub.store.Item
import org.crosspda.hub.store.PimStore
import org.crosspda.hub.store.RecordId
import org.crosspda.hub.store.fileInfo
import java.util.Locale

// A note's attachments as the hub shows them (pim-projects D6, D8): one
// chip per file item, named by its title with the file's extension, with
// its size; dimmed when its bytes are not on this computer.

/** The file dialogs, for the panes that attach, save and locate files (AppWindow provides them). */
val LocalFileChooser = staticCompositionLocalOf<FileChooser?> { null }

/** One attachment of the selected note. [here]: its bytes are on this computer. */
data class AttachmentLine(val id: RecordId, val title: String, val name: String, val size: Long, val here: Boolean, val addedOn: String) {
    /** The chip's text: "Quote - tiler.pdf 1.2 MB". */
    val chipText: String get() = "$name ${sizeText(size)}"
}

/** A copy in progress: [name], [done] of [total] bytes (total null when unknown). */
data class FileCopy(val name: String, val done: Long, val total: Long?, val batch: Int = 0)

/** The extension of [fileName] with its dot (".pdf"), or "". */
fun extensionOf(fileName: String): String {
    val dot = fileName.lastIndexOf('.')
    return if (dot > 0 && dot < fileName.length - 1) fileName.substring(dot) else ""
}

/** A new file item's title: the file name without its extension (D6). */
fun fileTitle(fileName: String): String = fileName.removeSuffix(extensionOf(fileName)).ifBlank { fileName }

/** The name a file shows and saves as: its title, with the original extension unless the title already ends with it. */
fun shownFileName(title: String, info: FileInfo): String {
    val ext = extensionOf(info.name)
    val base = title.ifBlank { fileTitle(info.name) }
    return if (ext.isEmpty() || base.endsWith(ext, ignoreCase = true)) base else base + ext
}

/** A size as the chips show it: "512 bytes", "14 KB", "1.2 MB", "3.4 GB". */
fun sizeText(bytes: Long): String {
    val kb = 1024.0
    return when {
        bytes < 1024 -> if (bytes == 1L) "1 byte" else "$bytes bytes"
        bytes < 1024 * 1024 -> "${Math.round(bytes / kb)} KB"
        bytes < 1024L * 1024 * 1024 -> String.format(Locale.ROOT, "%.1f MB", bytes / (kb * kb))
        else -> String.format(Locale.ROOT, "%.1f GB", bytes / (kb * kb * kb))
    }
}

/** The file name in a path ("C:\\a\\Quote.pdf" or "/a/Quote.pdf" give "Quote.pdf"). */
fun fileNameOf(path: String): String = path.substringAfterLast('/').substringAfterLast('\\')

/** [note]'s attachments in the store's order (by ID), with whether [files] has each one's bytes. Reads only. */
fun attachmentLines(store: PimStore, files: AttachmentFiles?, note: Item): List<AttachmentLine> =
    store.attachmentsOf(note.id).mapNotNull { id ->
        val item = store.item(id) ?: return@mapNotNull null
        val info = fileInfo(item) ?: return@mapNotNull null
        AttachmentLine(id, item.title, shownFileName(item.title, info), info.size, files?.has(id, info) == true, info.addedOn)
    }

/**
 * A java.io.File [dest] that is, or would be, inside [folder]: the real path
 * of [dest]'s nearest existing folder against [folder]'s real path, so links
 * and other spellings of the same folder are caught. Throws if either can't
 * be worked out; the caller refuses then.
 */
fun insideFolder(dest: java.io.File, folder: String): Boolean {
    // A folder not on the disk (yet) has no real path: its spelling is compared.
    if (!java.io.File(folder).exists()) {
        return dest.toPath().toAbsolutePath().normalize().startsWith(java.io.File(folder).toPath().toAbsolutePath().normalize())
    }
    val root = java.io.File(folder).toPath().toRealPath()
    var at: java.io.File? = dest.absoluteFile.parentFile
    while (at != null && !at.exists()) at = at.parentFile
    val real = (at ?: throw java.io.IOException("no folder of ${dest.path} exists")).toPath().toRealPath()
    // A file there that is a link into the folder counts too.
    return real.startsWith(root) || (dest.exists() && dest.toPath().toRealPath().startsWith(root))
}
