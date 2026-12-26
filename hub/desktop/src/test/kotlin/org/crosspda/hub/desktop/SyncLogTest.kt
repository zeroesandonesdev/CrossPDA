package org.crosspda.hub.desktop

import org.crosspda.hub.store.RecordId
import org.crosspda.hub.sync.ABORT_BUSY
import org.crosspda.hub.sync.SessionResult
import java.io.File
import kotlin.test.AfterTest
import kotlin.test.Test
import kotlin.test.assertEquals
import kotlin.test.assertFalse
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** Redesign task 8.2: the sync log file and its one writer. */
class SyncLogTest {
    private val dir = kotlin.io.path.createTempDirectory("crosspda-synclog").toFile()
    private val logs = ArrayList<SyncLog>()

    @AfterTest
    fun cleanUp() {
        logs.forEach { it.close() }
        dir.deleteRecursively()
    }

    private fun id(n: Int) = RecordId(ByteArray(16) { (n + it).toByte() })

    private fun entry(n: Int, notes: List<RecordId> = emptyList()) =
        SyncLogEntry(1_000L * n, "X4 Pro", StartedBy.Device, n, 1, notes.size, 0, true, "Done", notes)

    /** A log over [dir]; what it last reported. */
    private class Seen {
        @Volatile var logged = emptyList<LoggedSync>()
        @Volatile var notice: String? = null
        val entries get() = logged.map { it.entry }
        val keys get() = logged.map { it.key }
    }

    private fun open(): Pair<SyncLog, Seen> {
        val seen = Seen()
        val log = SyncLog(dir) { e, n -> seen.logged = e; seen.notice = n }.also { logs += it }
        log.load()
        log.awaitIdle()
        return log to seen
    }

    @Test
    fun entriesAreKeptNewestFirstAcrossRestarts() {
        val (log, seen) = open()
        assertTrue(seen.entries.isEmpty())
        log.add(entry(1, listOf(id(1), id(2))))
        log.add(entry(2))
        log.awaitIdle()
        assertEquals(listOf(entry(2), entry(1, listOf(id(1), id(2)))), seen.entries)
        assertNull(seen.notice)
        assertFalse(File(dir, "$SYNC_LOG_FILE.part").exists())
        val (_, again) = open()
        assertEquals(seen.entries, again.entries)
    }

    /** hub-app "Log keeps 100 entries": the oldest goes and the new one is first. */
    @Test
    fun theLogKeepsTheNewest100() {
        val (log, seen) = open()
        for (n in 1..SYNC_LOG_MAX) log.add(entry(n))
        log.awaitIdle()
        assertEquals(SYNC_LOG_MAX, seen.entries.size)
        assertEquals(1, seen.entries.last().sent)
        log.add(entry(101))
        log.awaitIdle()
        assertEquals(SYNC_LOG_MAX, seen.entries.size)
        assertEquals(101, seen.entries.first().sent)
        assertEquals(2, seen.entries.last().sent)
        assertEquals(seen.entries, SyncLogFile(File(dir, SYNC_LOG_FILE)).read())
    }

    /** Keys stay with their entries as new ones come and old ones drop off (the Sync page keeps its selection by them). */
    @Test
    fun keysStayWithTheirEntries() {
        val (log, seen) = open()
        for (n in 1..SYNC_LOG_MAX) log.add(entry(n))
        log.awaitIdle()
        val keyOf50 = seen.logged.single { it.entry.sent == 50 }.key
        log.add(entry(101))
        log.awaitIdle()
        assertEquals(keyOf50, seen.logged.single { it.entry.sent == 50 }.key)
        assertEquals(seen.keys.toSet().size, seen.keys.size)
        // Read again at the next start: newest has the highest key, and new ones go above it.
        val (again, reread) = open()
        assertEquals((SYNC_LOG_MAX.toLong() downTo 1L).toList(), reread.keys)
        again.add(entry(102))
        again.awaitIdle()
        assertEquals(SYNC_LOG_MAX + 1L, reread.keys.first())
    }

    @Test
    fun aDamagedFileIsKeptAsideAndANewLogStarts() {
        File(dir, SYNC_LOG_FILE).writeText("{ not json")
        val (log, seen) = open()
        assertTrue(seen.entries.isEmpty())
        assertTrue(assertNotNull(seen.notice).contains(SYNC_LOG_DAMAGED), seen.notice)
        assertEquals("{ not json", File(dir, SYNC_LOG_DAMAGED).readText())
        log.add(entry(1))
        log.awaitIdle()
        assertEquals(listOf(entry(1)), SyncLogFile(File(dir, SYNC_LOG_FILE)).read())
    }

    @Test
    fun aDamagedEntryIsSkipped() {
        val file = SyncLogFile(File(dir, SYNC_LOG_FILE))
        file.write(listOf(entry(2), entry(1)))
        file.file.writeText(file.file.readText().replaceFirst("\"Device\"", "\"Nobody\""))
        assertEquals(listOf(entry(1)), file.read())
    }

    @Test
    fun aFailedWriteKeepsTheEntryAndSaysSo() {
        val (log, seen) = open()
        File(dir, "$SYNC_LOG_FILE.part").mkdirs() // the write can't open its temporary file
        log.add(entry(1))
        log.awaitIdle()
        assertEquals(listOf(entry(1)), seen.entries)
        assertTrue(assertNotNull(seen.notice).startsWith("The sync log can't be saved"), seen.notice)
    }

    @Test
    fun conflictNotesAreCappedButCountedWhole() {
        val (log, seen) = open()
        val many = (0 until SYNC_LOG_NOTES_MAX + 5).map { id(it) }
        log.add(entry(1, many))
        log.awaitIdle()
        assertEquals(SYNC_LOG_NOTES_MAX, seen.entries.single().conflictNotes.size)
        assertEquals(many.size, seen.entries.single().conflicts)
    }

    @Test
    fun entriesSayDoneOrTheErrorInPlainWords() {
        val ok = logEntryFor(SessionResult(ok = true, sent = 3, merged = 1, conflicts = 1, restored = 2, conflictNoteIds = listOf(id(1))), "X4 Pro", 5)
        assertEquals(SyncLogEntry(5, "X4 Pro", StartedBy.Device, 3, 1, 1, 2, true, "Done", listOf(id(1))), ok)
        assertEquals("The connection was lost. Sync again to finish.", logEntryFor(SessionResult(ok = false), "X4 Pro", 5).result)
        assertEquals("Another device was syncing. Sync again.", logEntryFor(SessionResult(ok = false, abort = ABORT_BUSY), "X4 Pro", 5).result)
    }
}
