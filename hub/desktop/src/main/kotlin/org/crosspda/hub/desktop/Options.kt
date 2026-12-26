package org.crosspda.hub.desktop

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import java.io.File
import java.io.FileOutputStream
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.util.concurrent.Callable
import java.util.concurrent.ExecutionException
import java.util.concurrent.ExecutorService
import java.util.concurrent.Executors
import java.util.concurrent.Future
import java.util.concurrent.RejectedExecutionException
import java.nio.channels.FileChannel
import java.nio.file.StandardOpenOption

// The desktop's own settings (`<store>/options.json`): desktop-only, never
// synced. One worker owns the file, so two settings saved at once can't undo
// each other; every value this version doesn't know is kept as it was.

/** Most bytes read from options.json. */
const val OPTIONS_LIMIT = 64 * 1024

/** The [Options] owner was closed (the window is going away); nothing was read or saved. */
class OptionsClosed : Exception("options closed")

/** options.json exists but can't be read, so it is left alone rather than replaced. */
class OptionsUnreadable(message: String) : Exception(message)

/** Reads and writes options.json. Not thread-safe: [Options] calls it from its one worker. */
class OptionsFile(private val file: File) {
    private val json = Json { prettyPrint = true }

    /** The whole file; empty if there is none. Throws [OptionsUnreadable] if it exists but can't be used. */
    fun read(): JsonObject {
        if (!file.exists()) return JsonObject(emptyMap())
        if (!file.isFile || file.length() > OPTIONS_LIMIT) throw OptionsUnreadable("options.json is too large or not a file")
        val text = try {
            file.readText()
        } catch (e: Exception) {
            throw OptionsUnreadable("options.json can't be read (${e.message})")
        }
        return try {
            json.parseToJsonElement(text) as? JsonObject ?: throw OptionsUnreadable("options.json is not a JSON object")
        } catch (e: OptionsUnreadable) {
            throw e
        } catch (_: Exception) {
            throw OptionsUnreadable("options.json is not valid JSON")
        }
    }

    /** Sets [key] to [value], keeping every other key and value as read. Refuses if the file can't be read. */
    fun write(key: String, value: JsonElement) {
        val all = LinkedHashMap(read())
        all[key] = value
        val text = json.encodeToString(JsonObject.serializer(), JsonObject(all))
        file.parentFile?.mkdirs()
        val part = File(file.parentFile, file.name + ".part")
        FileOutputStream(part).use { out ->
            out.write(text.toByteArray(Charsets.UTF_8))
            out.fd.sync()
        }
        try {
            Files.move(part.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING, StandardCopyOption.ATOMIC_MOVE)
        } catch (_: AtomicMoveNotSupportedException) {
            Files.move(part.toPath(), file.toPath(), StandardCopyOption.REPLACE_EXISTING)
        }
        syncFolder(file.absoluteFile.parentFile)
    }

    /** Flushes the move itself to disk where the system allows it (not on Windows, which refuses to open a folder). */
    private fun syncFolder(dir: File) {
        try {
            FileChannel.open(dir.toPath(), StandardOpenOption.READ).use { it.force(true) }
        } catch (_: Exception) {
            // Windows, or a file system that can't: the file itself is already on disk.
        }
    }
}

/** The one owner of options.json: reads and writes run in order on its own worker. */
class Options(folder: File) : AutoCloseable {
    private val file = OptionsFile(File(folder, "options.json"))
    private val worker: ExecutorService = Executors.newSingleThreadExecutor { r -> Thread(r, "hub-options").apply { isDaemon = true } }

    /** The value of [key], or null if unset; throws [OptionsUnreadable] or [OptionsClosed]. Blocks: call it off the UI thread. */
    fun get(key: String): JsonElement? = run { file.read()[key] }

    /** Saves [key]; throws [OptionsUnreadable] (file left alone) or the write's IOException. Blocks: call it off the UI thread. */
    fun set(key: String, value: JsonElement) = run { file.write(key, value) }

    private fun <T> run(work: () -> T): T {
        val f: Future<T> = try {
            worker.submit(Callable { work() })
        } catch (_: RejectedExecutionException) {
            throw OptionsClosed()
        }
        try {
            return f.get()
        } catch (e: ExecutionException) {
            throw e.cause ?: e
        }
    }

    override fun close() {
        worker.shutdown()
    }
}
