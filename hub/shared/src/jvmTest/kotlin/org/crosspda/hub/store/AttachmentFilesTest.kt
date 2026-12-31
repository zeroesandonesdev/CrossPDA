package org.crosspda.hub.store

import java.nio.file.Files
import java.security.MessageDigest
import kotlin.test.Test
import kotlin.test.assertContentEquals
import kotlin.test.assertEquals
import kotlin.test.assertFailsWith
import kotlin.test.assertFalse
import kotlin.test.assertIs
import kotlin.test.assertNotNull
import kotlin.test.assertNull
import kotlin.test.assertTrue

/** The attachment byte store (pim-projects task 5.2, design D8). */
class AttachmentFilesTest {
    private val fs = MemoryBlobFiles()
    private val files = AttachmentFiles(fs, "/CrossPDA", CountingRandom(3))
    private val id = RecordId(hexToBytes("c79085b40d129e5913457b1c7a2d2a4b")!!)

    /** [size] bytes made on the fly, in reads of up to [chunk], without holding them. */
    private class Generated(private val size: Long, private val chunk: Int = 100_003) : ByteSource {
        var at = 0L
        var closed = false
        override fun read(buffer: ByteArray, from: Int, count: Int): Int {
            if (at == size) return ByteSource.END
            val n = minOf(count.toLong(), chunk.toLong(), size - at).toInt()
            for (i in 0 until n) buffer[from + i] = ((at + i) * 31 % 251).toByte()
            at += n
            return n
        }

        override fun close() {
            closed = true
        }
    }

    private fun generatedBytes(size: Int) = ByteArray(size) { (it.toLong() * 31 % 251).toByte() }

    private fun infoOf(c: AttachmentFiles.CopyResult.Copied, name: String) = FileInfo(name, c.size, c.sha256, "", "OFFICE-PC")

    @Test
    fun theStreamingHashMatchesTheJdk() {
        val data = generatedBytes(1000)
        for (split in listOf(0, 1, 63, 64, 65, 500, 1000)) {
            val h = Sha256()
            h.update(data, 0, split)
            h.update(data, split, data.size)
            assertContentEquals(MessageDigest.getInstance("SHA-256").digest(data), h.digest(), "split $split")
        }
        for (n in listOf(0, 55, 56, 64, 119, 120)) {
            val d = data.copyOf(n)
            assertContentEquals(MessageDigest.getInstance("SHA-256").digest(d), Sha256().apply { update(d) }.digest(), "size $n")
            assertContentEquals(sha256(d), Sha256().apply { update(d) }.digest())
        }
    }

    @Test
    fun aLargeFileIsCopiedAndHashedWithProgress() {
        val size = 48L * 1024 * 1024 + 7
        val source = Generated(size)
        val seen = ArrayList<Long>()
        val c = assertIs<AttachmentFiles.CopyResult.Copied>(files.copyIn(source, progress = { seen += it }))
        assertTrue(source.closed)
        assertEquals(size, c.size)
        assertEquals(size, seen.last())
        assertEquals(seen.sorted(), seen)
        assertTrue(seen.size > 700, "a progress call per block")
        val jdk = MessageDigest.getInstance("SHA-256").apply { update(generatedBytes(size.toInt())) }.digest()
        assertContentEquals(jdk, c.sha256)
        val info = infoOf(c, "Site video.MP4")
        assertTrue(files.keep(c, id, info.name))
        assertTrue(files.has(id, info))
        assertEquals(listOf("c79085b40d129e5913457b1c7a2d2a4b-${c.sha256.toHex().take(8)}.mp4"), fs.list("/CrossPDA/files"))
        assertEquals(size, fs.size("/CrossPDA/files/${AttachmentFiles.nameFor(id, c.sha256, info.name)}"))
        // Read back in order.
        val back = files.openRead(id, info)!!
        val hash = Sha256()
        val buf = ByteArray(70_000)
        var total = 0L
        while (true) {
            val n = back.read(buf, 0, buf.size)
            if (n == ByteSource.END) break
            hash.update(buf, 0, n)
            total += n
        }
        assertEquals(size, total)
        assertContentEquals(jdk, hash.digest())
    }

    @Test
    fun cancellingOrAFailedWriteLeavesNothing() {
        var calls = 0
        assertEquals(AttachmentFiles.CopyResult.Cancelled, files.copyIn(Generated(10L * 1024 * 1024), cancelled = { ++calls > 3 }))
        assertEquals(emptyList(), fs.list("/CrossPDA/files"))
        fs.makeDirs("/CrossPDA/files")
        val failing = object : ByteSource {
            override fun read(buffer: ByteArray, from: Int, count: Int) = ByteSource.FAILED
            override fun close() {}
        }
        assertEquals(AttachmentFiles.CopyResult.Failed, files.copyIn(failing))
        assertEquals(emptyList(), fs.list("/CrossPDA/files"))
        val c = assertIs<AttachmentFiles.CopyResult.Copied>(files.copyIn(byteSourceOf(byteArrayOf(1, 2, 3))))
        files.discard(c)
        assertEquals(emptyList(), fs.list("/CrossPDA/files"))
    }

    @Test
    fun namesKeepOnlyASimpleExtension() {
        val h = ByteArray(32) { 0xAB.toByte() }
        assertEquals("c79085b40d129e5913457b1c7a2d2a4b-abababab.pdf", AttachmentFiles.nameFor(id, h, "Quote - tiler.PDF"))
        assertEquals("c79085b40d129e5913457b1c7a2d2a4b-abababab", AttachmentFiles.nameFor(id, h, "README"))
        assertEquals("c79085b40d129e5913457b1c7a2d2a4b-abababab", AttachmentFiles.nameFor(id, h, ".profile"))
        assertEquals("c79085b40d129e5913457b1c7a2d2a4b-abababab", AttachmentFiles.nameFor(id, h, "archive.tar-gz"))
        assertEquals("c79085b40d129e5913457b1c7a2d2a4b-abababab", AttachmentFiles.nameFor(id, h, "notes.markdown1"))
        assertEquals("c79085b40d129e5913457b1c7a2d2a4b-abababab.7z", AttachmentFiles.nameFor(id, h, "a.b.7z"))
        assertEquals("a_b_c_.txt", AttachmentFiles.safeName("a/b\\c:.txt"))
        assertEquals("file", AttachmentFiles.safeName(" . "))
        // Windows device names, with or without an extension, and in any case (review of 6.5).
        assertEquals("_CON", AttachmentFiles.safeName("CON"))
        assertEquals("_nul.txt", AttachmentFiles.safeName("nul.txt"))
        assertEquals("_Com1.pdf", AttachmentFiles.safeName("Com1.pdf"))
        assertEquals("Console.pdf", AttachmentFiles.safeName("Console.pdf"))
        assertEquals("_CONIN\$", AttachmentFiles.safeName("CONIN\$"))
        assertEquals("_com\u00B9.txt", AttachmentFiles.safeName("com\u00B9.txt"))
        assertEquals("_con .txt", AttachmentFiles.safeName("con .txt"))
        assertEquals("LPT10.txt", AttachmentFiles.safeName("LPT10.txt"))
        // A long name is cut to 200 UTF-8 bytes on a character, keeping its extension.
        val long = AttachmentFiles.safeName("a".repeat(300) + ".pdf")
        assertEquals(200, long.encodeToByteArray().size)
        assertTrue(long.endsWith("a.pdf"))
        // Four-byte characters (a surrogate pair each) are never split.
        val emoji = AttachmentFiles.safeName("\uD83D\uDCC4".repeat(80) + ".pdf")
        assertTrue(emoji.encodeToByteArray().size <= 200)
        assertEquals(emoji, emoji.encodeToByteArray().decodeToString())
        assertTrue(emoji.removeSuffix(".pdf").chunked(2).all { it == "\uD83D\uDCC4" })
    }

    @Test
    fun deletedBytesWaitInDeletedAndComeBack() {
        val c = assertIs<AttachmentFiles.CopyResult.Copied>(files.copyIn(byteSourceOf("hello".encodeToByteArray())))
        val info = infoOf(c, "hello.txt")
        assertTrue(files.keep(c, id, info.name))
        assertTrue(files.delete(id, info))
        assertFalse(files.has(id, info))
        assertEquals(listOf(true), files.list().map { it.deleted })
        assertTrue(files.bringBack(id, info))
        assertTrue(files.has(id, info))
        assertEquals(listOf(false), files.list().map { it.deleted })
    }

    @Test
    fun tidyAtStart() {
        fun put(dir: String, rid: String, h8: String, ext: String = ".pdf") = fs.put("/CrossPDA/$dir/$rid-$h8$ext", byteArrayOf(1))
        val live = "11111111111111111111111111111111"
        val liveOldName = "22222222222222222222222222222222"
        val deleted = "33333333333333333333333333333333"
        val gone = "44444444444444444444444444444444"
        val otherHash = "55555555555555555555555555555555"
        val restored = "66666666666666666666666666666666"
        val hash = ByteArray(32) { 0x12 }
        put("files", live, "12121212")
        put("files", liveOldName, "12121212", ".bin")
        put("files", deleted, "12121212")
        put("files", gone, "12121212")
        put("files", otherHash, "99999999")
        put("files/deleted", restored, "12121212")
        put("files/deleted", gone, "abcdefab")
        fs.put("/CrossPDA/files/00112233445566ff.part", byteArrayOf(1))
        fs.put("/CrossPDA/files/mine.part", byteArrayOf(1))
        fs.put("/CrossPDA/files/notes.txt", byteArrayOf(1))
        fs.put("/CrossPDA/open/Quote.pdf", byteArrayOf(1))
        fs.put("/CrossPDA/open/$live/Quote.pdf", byteArrayOf(1))
        val info = FileInfo("Quote.pdf", 1, hash, "", "")
        val records = mapOf(
            live to FileRecord.Live(info), liveOldName to FileRecord.Live(info), deleted to FileRecord.Deleted,
            otherHash to FileRecord.Live(info), restored to FileRecord.Live(info),
        )
        files.tidy { records[it.bytes().toHex()] ?: FileRecord.None }
        assertEquals(
            listOf("$live-12121212.pdf", "$liveOldName-12121212.pdf", "$restored-12121212.pdf", "notes.txt", "mine.part").sorted(),
            fs.list("/CrossPDA/files")!!.sorted(),
        )
        assertEquals(listOf("$deleted-12121212.pdf"), fs.list("/CrossPDA/files/deleted"))
        assertEquals(emptyList(), fs.list("/CrossPDA/open"))
        assertEquals(emptyList(), fs.listDirs("/CrossPDA/open")) // an opened copy's folder goes too
        // No readable record: kept aside in stray/, never deleted (a damaged log may have lost it).
        assertEquals(listOf("$gone-12121212.pdf", "$gone-abcdefab.pdf"), fs.list("/CrossPDA/files/stray")!!.sorted())
        // Once the marker is gone, the bytes are kept aside too.
        files.tidy { if (it.bytes().toHex() == deleted) FileRecord.None else records[it.bytes().toHex()] ?: FileRecord.None }
        assertEquals(emptyList(), fs.list("/CrossPDA/files/deleted"))
        assertTrue("$deleted-12121212.pdf" in fs.list("/CrossPDA/files/stray")!!)
    }

    @Test
    fun tidyRunsOnlyAfterACleanOpen() {
        val t = TestStore()
        val opened = t.open()
        fs.put("/CrossPDA/files/c79085b40d129e5913457b1c7a2d2a4b-12121212.pdf", byteArrayOf(1))
        val damaged = opened.copy(log = opened.log.copy(damagedRegions = 1))
        assertNull(files.tidyAfterOpen(t.store, damaged))
        assertNull(files.tidyAfterOpen(t.store, opened.copy(log = opened.log.copy(status = Log.OpenStatus.ReadOnlyNewer))))
        assertEquals(listOf("c79085b40d129e5913457b1c7a2d2a4b-12121212.pdf"), fs.list("/CrossPDA/files"))
        assertEquals(1, files.tidyAfterOpen(t.store, opened))
        assertEquals(1, fs.list("/CrossPDA/files/stray")!!.size)
    }

    @Test
    fun aThrowingProgressLeavesNothing() {
        assertFailsWith<IllegalStateException> { files.copyIn(Generated(1_000_000), progress = { error("listener") }) }
        assertEquals(emptyList(), fs.list("/CrossPDA/files"))
    }

    @Test
    fun theStoreSaysHowItHoldsAFile() {
        val t = TestStore()
        t.open()
        t.store.ensureDefaultNotebook("Inbox")
        val info = FileInfo("Quote.pdf", 3, ByteArray(32) { 7 }, "application/pdf", "OFFICE-PC")
        val f = Item(title = "Quote", roles = Role.FILE, unknown = fileFields(info).toMutableList())
        assertTrue(t.store.createItem(f))
        val n = Item(title = "Note", roles = Role.NOTE)
        assertTrue(t.store.createItem(n))
        assertEquals(FileRecord.Live(info), t.store.fileRecord(f.id))
        assertEquals(FileRecord.None, t.store.fileRecord(n.id))
        assertEquals(FileRecord.None, t.store.fileRecord(RecordId(ByteArray(16) { 9 })))
        assertTrue(t.store.deleteItem(f.id))
        assertEquals(FileRecord.Deleted, t.store.fileRecord(f.id))
    }

    @Test
    fun onTheDiskAndOpenedAsACopy() {
        val dir = Files.createTempDirectory("crosspda-files").toFile()
        try {
            val disk = AttachmentFiles(JvmBlobFiles(), dir.path, CountingRandom(5))
            val data = generatedBytes(300_001)
            val c = assertIs<AttachmentFiles.CopyResult.Copied>(disk.copyIn(byteSourceOf(data)))
            val info = FileInfo("Quote: tiler.pdf", c.size, c.sha256, "", "")
            assertTrue(disk.keep(c, id, info.name))
            assertTrue(disk.has(id, info))
            val opened = assertIs<AttachmentFiles.OpenCopy.Ready>(disk.copyToOpen(id, info)).path
            assertEquals("Quote_ tiler.pdf", java.io.File(opened).name)
            assertEquals(id.bytes().toHex(), java.io.File(opened).parentFile.name)
            assertContentEquals(data, java.io.File(opened).readBytes())
            // Read-only, and opened again as it is rather than rewritten.
            assertTrue(!java.io.File(opened).canWrite())
            val stamp = java.io.File(opened).lastModified()
            assertEquals(AttachmentFiles.OpenCopy.Ready(opened), disk.copyToOpen(id, info))
            assertEquals(stamp, java.io.File(opened).lastModified())
            assertTrue(disk.delete(id, info))
            assertNull(disk.openRead(id, info))
            assertEquals(1, disk.list().count { it.deleted })
            disk.tidy { FileRecord.None }
            assertEquals(emptyList(), disk.list())
            assertEquals(1, java.io.File(dir, "files/stray").list()!!.size)
            assertEquals(emptyList(), java.io.File(dir, "open").list()!!.toList())
        } finally {
            dir.deleteRecursively()
        }
    }

    // On the disk: a move replaces the file there in one step and leaves no source; a read-only copy is removed; an
    // opened copy that was made writable or changed is written again, not used as it is.
    @Test
    fun theDisksMovesAndOpenedCopies() {
        val dir = Files.createTempDirectory("crosspda-moves").toFile()
        try {
            val disk = JvmBlobFiles()
            val a = java.io.File(dir, "a.part").apply { writeText("new") }
            val b = java.io.File(dir, "b.pdf").apply { writeText("old") }
            assertTrue(disk.move(a.path, b.path))
            assertEquals("new", b.readText())
            assertTrue(!a.exists())
            // A move that can't happen (no such folder) leaves the source where it was.
            val c = java.io.File(dir, "c.part").apply { writeText("kept") }
            assertTrue(!disk.move(c.path, java.io.File(dir, "none/c.pdf").path))
            assertEquals("kept", c.readText())
            assertTrue(disk.setReadOnly(c.path))
            assertTrue(disk.remove(c.path))
            assertTrue(!c.exists())

            val files = AttachmentFiles(disk, dir.path, CountingRandom(9))
            val data = generatedBytes(5_000)
            val copied = assertIs<AttachmentFiles.CopyResult.Copied>(files.copyIn(byteSourceOf(data)))
            val info = FileInfo("Plan.pdf", copied.size, copied.sha256, "", "")
            assertTrue(files.keep(copied, id, info.name))
            val path = assertIs<AttachmentFiles.OpenCopy.Ready>(files.copyToOpen(id, info)).path
            val f = java.io.File(path)
            assertTrue(f.setWritable(true))
            f.writeBytes(ByteArray(5_000))
            assertEquals(AttachmentFiles.OpenCopy.Ready(path), files.copyToOpen(id, info))
            assertContentEquals(data, f.readBytes())
            assertTrue(!f.canWrite())
        } finally {
            dir.setWritable(true)
            dir.walkBottomUp().forEach { it.setWritable(true) }
            dir.deleteRecursively()
        }
    }
}
