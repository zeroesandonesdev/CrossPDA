package org.crosspda.hub.store

import java.io.File
import java.io.IOException
import java.io.RandomAccessFile
import java.nio.ByteBuffer
import java.nio.channels.FileChannel
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.nio.file.StandardOpenOption
import java.security.SecureRandom

/** The desktop's files: appends are forced to the disk before they return. */
class JvmFiles : StoreFiles {
    override fun makeDirs(dir: String): Boolean = File(dir).let { it.isDirectory || it.mkdirs() }

    override fun list(dir: String): List<String>? = File(dir).listFiles()?.filter { it.isFile }?.map { it.name }

    override fun exists(path: String) = File(path).exists()

    override fun size(path: String): Long? = File(path).takeIf { it.isFile }?.length()

    override fun readAll(path: String): ByteArray? = try {
        File(path).readBytes()
    } catch (_: IOException) {
        null
    }

    override fun append(path: String, data: ByteArray): Boolean = try {
        FileChannel.open(File(path).toPath(), StandardOpenOption.CREATE, StandardOpenOption.WRITE, StandardOpenOption.APPEND).use { ch ->
            val buf = ByteBuffer.wrap(data)
            while (buf.hasRemaining()) ch.write(buf)
            ch.force(true)
        }
        true
    } catch (_: IOException) {
        false
    }

    override fun truncate(path: String, size: Long): Boolean = try {
        RandomAccessFile(path, "rw").use { f ->
            f.setLength(size)
            f.fd.sync()
        }
        true
    } catch (_: IOException) {
        false
    }

    override fun remove(path: String): Boolean = File(path).delete()

    override fun copy(from: String, to: String): Boolean = try {
        Files.copy(File(from).toPath(), File(to).toPath(), StandardCopyOption.COPY_ATTRIBUTES)
        true
    } catch (_: IOException) {
        false
    }
}

object SystemWallClock : WallClock {
    override fun nowMs(): Long = System.currentTimeMillis()
}

object SecureRandomSource : RandomSource {
    private val random = SecureRandom()
    override fun bytes(n: Int): ByteArray = ByteArray(n).also { random.nextBytes(it) }
}
