package org.crosspda.hub.store

import java.io.File
import java.io.FileInputStream
import java.io.FileOutputStream
import java.io.IOException
import java.nio.channels.FileChannel
import java.nio.file.Files
import java.nio.file.StandardOpenOption
import java.nio.file.StandardCopyOption

/** The desktop's [BlobFiles]: a finished file is forced to the disk. */
class JvmBlobFiles : BlobFiles {
    override fun makeDirs(dir: String): Boolean = File(dir).let { it.isDirectory || it.mkdirs() }

    override fun list(dir: String): List<String>? = File(dir).listFiles()?.filter { it.isFile }?.map { it.name }

    override fun exists(path: String) = File(path).isFile

    override fun size(path: String): Long? = File(path).takeIf { it.isFile }?.length()

    override fun openRead(path: String): ByteSource? {
        val input = try {
            FileInputStream(path)
        } catch (_: IOException) {
            return null
        }
        return object : ByteSource {
            override fun read(buffer: ByteArray, from: Int, count: Int): Int = try {
                input.read(buffer, from, count).let { if (it < 0) ByteSource.END else it }
            } catch (_: IOException) {
                ByteSource.FAILED
            }

            override fun close() {
                try {
                    input.close()
                } catch (_: IOException) {
                }
            }
        }
    }

    override fun create(path: String): ByteSink? {
        val target = File(path)
        val out = try {
            FileOutputStream(target)
        } catch (_: IOException) {
            return null
        }
        return object : ByteSink {
            override fun write(buffer: ByteArray, from: Int, count: Int): Boolean = try {
                out.write(buffer, from, count)
                true
            } catch (_: IOException) {
                false
            }

            override fun finish(): Boolean = try {
                out.flush()
                out.fd.sync()
                out.close()
                true
            } catch (_: IOException) {
                abandon()
                false
            }

            override fun abandon() {
                try {
                    out.close()
                } catch (_: IOException) {
                }
                target.delete()
            }
        }
    }

    override fun move(from: String, to: String): Boolean = try {
        val target = File(to).toPath()
        replaceFile(File(from).toPath(), target)
        syncDir(target.parent)
        true
    } catch (_: IOException) {
        false
    }

    /**
     * Forces the folder's entries (the rename) to the disk where the JVM can:
     * on Linux opening a folder works; on Windows it throws, and a power cut
     * just after a move can leave the file under its old name (a `.part`
     * copy, then removed at start, so an attachment added just before the
     * cut may need adding again).
     */
    private fun syncDir(dir: java.nio.file.Path?) {
        if (dir == null) return
        try {
            FileChannel.open(dir, StandardOpenOption.READ).use { it.force(true) }
        } catch (_: IOException) {
        } catch (_: UnsupportedOperationException) {
        }
    }

    // An opened copy is read-only; on Windows a read-only file can't be deleted until that is cleared.
    override fun remove(path: String): Boolean {
        val f = File(path)
        if (f.delete()) return true
        // A read-only file (an opened copy) can't be deleted on Windows until that is cleared.
        if (!f.isFile || f.canWrite() || !f.setWritable(true)) return false
        if (f.delete()) return true
        f.setReadOnly() // still there (another program has it open): read-only again
        return false
    }

    override fun listDirs(dir: String): List<String>? = File(dir).listFiles()?.filter { it.isDirectory }?.map { it.name }

    override fun removeDir(dir: String): Boolean = File(dir).delete()

    override fun setReadOnly(path: String): Boolean = File(path).setReadOnly()

    override fun state(path: String): FileState? = File(path).takeIf { it.isFile }?.let { FileState(it.length(), it.lastModified(), !it.canWrite()) }
}

/**
 * Moves [from] over [to] in one step where the file system can (ATOMIC_MOVE:
 * a rename, MoveFileEx with replace on Windows), so [to] is either the old
 * file or the new one; a plain replacing move only where an atomic one isn't
 * supported (another drive). Throws on failure, leaving [from] where it was.
 */
fun replaceFile(from: java.nio.file.Path, to: java.nio.file.Path) {
    try {
        Files.move(from, to, StandardCopyOption.ATOMIC_MOVE, StandardCopyOption.REPLACE_EXISTING)
    } catch (_: java.nio.file.AtomicMoveNotSupportedException) {
        Files.move(from, to, StandardCopyOption.REPLACE_EXISTING)
    }
}
