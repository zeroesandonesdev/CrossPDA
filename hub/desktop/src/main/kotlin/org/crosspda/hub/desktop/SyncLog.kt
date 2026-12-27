package org.crosspda.hub.desktop

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.int
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import org.crosspda.hub.store.RecordId
import java.io.File
import java.io.FileOutputStream
import java.nio.file.AtomicMoveNotSupportedException
import java.nio.file.Files
import java.nio.file.StandardCopyOption
import java.util.concurrent.ExecutorService
import java.util.concurrent.LinkedBlockingQueue
import java.util.concurrent.ThreadPoolExecutor
import java.util.concurrent.TimeUnit

// The sync log (redesign design D12): the last 100 syncs, desktop-only, in
// `<store>/sync-log.json`. One worker owns the file.

/** Entries kept. */
const val SYNC_LOG_MAX = 100

/** Conflict note IDs kept per entry; the count is kept whole. */
const val SYNC_LOG_NOTES_MAX = 200

/** Most bytes read from sync-log.json (100 entries of 200 IDs, pretty-printed, is about 1 MB). */
const val SYNC_LOG_LIMIT = 2 * 1024 * 1024

const val SYNC_LOG_FILE = "sync-log.json"
const val SYNC_LOG_DAMAGED = "sync-log.damaged.json"

/** How a sync started: by the device, Sync now, or Sync automatically (design D14). */
enum class StartedBy(val label: String) { Device("Device"), SyncNow("Sync now"), Automatic("Automatic") }

/** One sync. [result] is "Done" or the error in plain words. */
data class SyncLogEntry(
    val atMs: Long,
    val device: String,
    val startedBy: StartedBy,
    val sent: Int,
    val received: Int,
    val conflicts: Int,
    val restored: Int,
    val ok: Boolean,
    val result: String,
    val conflictNotes: List<RecordId> = emptyList(),
)

/** An entry with a key for this run (not saved): it stays with the entry as newer ones push older ones off. */
data class LoggedSync(val key: Long, val entry: SyncLogEntry)

/** sync-log.json can't be used; nothing in it was read. */
class SyncLogDamaged(message: String) : Exception(message)

/** Reads and writes sync-log.json. Not thread-safe: [SyncLog] calls it from its one worker. */
class SyncLogFile(val file: File) {
    private val json = Json { prettyPrint = true }

    /**
     * The entries, newest first; none if there is no file. A damaged entry is
     * skipped. Throws [SyncLogDamaged] if the file as a whole can't be read.
     */
    fun read(): List<SyncLogEntry> {
        if (!file.exists()) return emptyList()
        if (!file.isFile || file.length() > SYNC_LOG_LIMIT) throw SyncLogDamaged("too large or not a file")
        val root = try {
            json.parseToJsonElement(file.readText()).jsonObject
        } catch (e: Exception) {
            throw SyncLogDamaged("not valid JSON")
        }
        val list = try {
            root["entries"]!!.jsonArray
        } catch (e: Exception) {
            throw SyncLogDamaged("no entries")
        }
        return list.mapNotNull { runCatching { decode(it.jsonObject) }.getOrNull() }.take(SYNC_LOG_MAX)
    }

    /** Replaces the file with [entries]: written beside it, flushed, then moved in. */
    fun write(entries: List<SyncLogEntry>) {
        val root = JsonObject(mapOf("version" to JsonPrimitive(1), "entries" to JsonArray(entries.map(::encode))))
        val text = json.encodeToString(JsonObject.serializer(), root)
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
    }

    /** Moves a damaged file aside (replacing an older one) so a new log can start. False if it can't. */
    fun setAside(): Boolean = try {
        Files.move(file.toPath(), File(file.parentFile, SYNC_LOG_DAMAGED).toPath(), StandardCopyOption.REPLACE_EXISTING)
        true
    } catch (_: Exception) {
        false
    }

    private fun encode(e: SyncLogEntry) = JsonObject(
        mapOf(
            "at" to JsonPrimitive(e.atMs),
            "device" to JsonPrimitive(e.device),
            "started" to JsonPrimitive(e.startedBy.name),
            "sent" to JsonPrimitive(e.sent),
            "received" to JsonPrimitive(e.received),
            "conflicts" to JsonPrimitive(e.conflicts),
            "restored" to JsonPrimitive(e.restored),
            "ok" to JsonPrimitive(e.ok),
            "result" to JsonPrimitive(e.result),
            "conflictNotes" to JsonArray(e.conflictNotes.map { JsonPrimitive(it.toString()) }),
        ),
    )

    private fun decode(o: JsonObject): SyncLogEntry {
        fun str(k: String) = o[k]!!.jsonPrimitive.also { require(it.isString) }.content
        fun num(k: String) = o[k]!!.jsonPrimitive.int.also { require(it >= 0) }
        return SyncLogEntry(
            atMs = o["at"]!!.jsonPrimitive.long,
            device = str("device"),
            startedBy = StartedBy.valueOf(str("started")),
            sent = num("sent"),
            received = num("received"),
            conflicts = num("conflicts"),
            restored = num("restored"),
            ok = o["ok"]!!.jsonPrimitive.content.toBooleanStrict(),
            result = str("result"),
            conflictNotes = o["conflictNotes"]?.jsonArray.orEmpty().mapNotNull { RecordId.parse(it.jsonPrimitive.content) }.take(SYNC_LOG_NOTES_MAX),
        )
    }
}

/**
 * The sync log's single writer: reads the file once and adds entries, in
 * order, on its own worker. [onChange] gets the entries (newest first) and a
 * notice for the Sync page, or null; it runs on the worker. Open it only
 * while this hub holds the store folder's lock.
 */
class SyncLog(folder: File, private val onChange: (List<LoggedSync>, String?) -> Unit = { _, _ -> }) : AutoCloseable {
    private val file = SyncLogFile(File(folder, SYNC_LOG_FILE))
    private var entries = emptyList<LoggedSync>()
    /** The newest entry's key; each new entry takes the next. */
    private var top = 0L
    private var notice: String? = null
    // Work handed over after close() is dropped, not thrown at the caller (a network thread).
    private val worker: ExecutorService = ThreadPoolExecutor(
        1, 1, 0, TimeUnit.MILLISECONDS, LinkedBlockingQueue(),
        { r -> Thread(r, "hub-sync-log").apply { isDaemon = true } }, ThreadPoolExecutor.DiscardPolicy(),
    )

    /** Reads the file. A damaged one is kept as sync-log.damaged.json and a new log starts; never throws. */
    fun load() = worker.execute {
        val read = try {
            file.read()
        } catch (e: SyncLogDamaged) {
            notice = if (file.setAside()) {
                "The sync log couldn't be read (${e.message}). It was kept as $SYNC_LOG_DAMAGED and a new log started."
            } else {
                "The sync log couldn't be read (${e.message}). A new log starts with the next sync."
            }
            emptyList()
        } catch (e: Exception) {
            notice = "The sync log couldn't be read: ${e.message}"
            emptyList()
        }
        top = read.size.toLong()
        entries = read.mapIndexed { i, e -> LoggedSync(top - i, e) }
        onChange(entries, notice)
    }

    /** Adds [entry] first and drops the oldest past [SYNC_LOG_MAX]. A failed write keeps the entry in this run. */
    fun add(entry: SyncLogEntry) = worker.execute {
        val e = entry.copy(conflictNotes = entry.conflictNotes.take(SYNC_LOG_NOTES_MAX))
        entries = (listOf(LoggedSync(++top, e)) + entries).take(SYNC_LOG_MAX)
        notice = try {
            file.write(entries.map { it.entry })
            notice?.takeIf { it.startsWith("The sync log couldn't be read") }
        } catch (ex: Exception) {
            "The sync log can't be saved: ${ex.message}"
        }
        onChange(entries, notice)
    }

    /** Waits for work asked for so far (tests). */
    fun awaitIdle() {
        if (!worker.isShutdown) worker.submit {}.get()
    }

    /** Lets an entry being written finish; later ones are dropped. */
    override fun close() {
        worker.shutdown()
        worker.awaitTermination(2, TimeUnit.SECONDS)
    }
}
