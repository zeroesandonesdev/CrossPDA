package org.crosspda.hub.store

import kotlinx.serialization.json.Json
import kotlinx.serialization.json.JsonArray
import kotlinx.serialization.json.JsonElement
import kotlinx.serialization.json.JsonObject
import kotlinx.serialization.json.JsonPrimitive
import kotlinx.serialization.json.jsonArray
import kotlinx.serialization.json.jsonObject
import kotlinx.serialization.json.jsonPrimitive
import kotlinx.serialization.json.long
import java.io.File

/** The repository's shared fixtures, read in place (design D1). */
val FIXTURES: File = File(System.getProperty("pimFixtures") ?: "../../test/pim_fixtures")

fun fixture(path: String): File = File(FIXTURES, path)
fun fixtureJson(path: String): JsonObject = Json.parseToJsonElement(fixture(path).readText()).jsonObject

val JsonElement.obj: JsonObject get() = jsonObject
val JsonElement.arr: JsonArray get() = jsonArray
val JsonElement.str: String get() = jsonPrimitive.content
val JsonElement.num: Long get() = jsonPrimitive.long

/** An entry fixture: {"hex": ..., "summary": ...} or a bare hex string. */
fun entryOf(j: JsonElement): Entry {
    val hex = if (j is JsonPrimitive) j.content else j.obj["hex"]!!.str
    return EntryCodec.decode(hexToBytes(hex)!!) ?: error("bad fixture entry $hex")
}

fun vectorOf(j: JsonElement): KnowledgeVector =
    KnowledgeVector(j.arr.associate { CopyId.parse(it.obj["copyId"]!!.str)!! to it.obj["version"]!!.num })

class FakeClock(var now: Long) : WallClock {
    override fun nowMs() = now
}

/** Deterministic "random" bytes. */
class CountingRandom(private var seed: Int = 1) : RandomSource {
    override fun bytes(n: Int): ByteArray = ByteArray(n) { ((seed++ * 151 + 7) and 0xFF).toByte() }.also {
        if (it.all { b -> b.toInt() == 0 }) it[0] = 1
    }
}

/** Files whose appends or reads fail on demand. */
class FailingFiles(val inner: MemoryFiles = MemoryFiles()) : StoreFiles by inner {
    var fail = false
    /** Appends left before every append fails. */
    var appendsLeft = Int.MAX_VALUE
    var failAppendTo: (String) -> Boolean = { false }
    var failRead: (String) -> Boolean = { false }
    override fun append(path: String, data: ByteArray): Boolean {
        if (fail || failAppendTo(path) || appendsLeft <= 0) return false
        appendsLeft--
        return inner.append(path, data)
    }
    override fun readAll(path: String): ByteArray? = if (failRead(path)) null else inner.readAll(path)
}

val DEV: CopyId = CopyId.parse("1122334455667788")!!
val HUB: CopyId = CopyId.parse("99aabbccddeeff00")!!

/** A log made of a header with [origin] then [entries] as stored bytes, at /CrossPDA/records-1.log. */
fun logWith(origin: CopyId, entries: List<Entry>, headerVersion: Long = 1L shl 16): ByteArray {
    val w = ByteWriter()
    w.bytes(Entry(TYPE_LOG_HEADER, origin = origin, version = headerVersion,
        fields = listOf(uintField(1, 1, 2), uintField(2, 1, 4))).encode())
    for (e in entries) w.bytes(e.encode())
    return w.toByteArray()
}

class TestStore(val clock: FakeClock = FakeClock(1_798_804_800_000), val files: MemoryFiles = MemoryFiles()) {
    val store = PimStore(files, clock, CountingRandom(), "/CrossPDA")
    fun open(): PimStore.OpenResult = store.open()

    companion object {
        fun withLog(bytes: ByteArray, now: Long): TestStore {
            val t = TestStore(FakeClock(now))
            t.files.makeDirs("/CrossPDA")
            t.files.append("/CrossPDA/records-1.log", bytes)
            return t
        }
    }
}
