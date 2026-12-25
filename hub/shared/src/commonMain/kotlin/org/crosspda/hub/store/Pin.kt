package org.crosspda.hub.store

/**
 * The organiser's PIN as the device keeps it (lib/PimUi PimPin, design
 * D13): a salted PBKDF2-HMAC-SHA256 hash, never the digits. Stored form, as
 * area 13 tag 1: iterations (u32 LE), 16 salt bytes, 32 hash bytes.
 */
object Pin {
    const val MIN_DIGITS = 4
    const val MAX_DIGITS = 8
    const val SALT_SIZE = 16
    const val HASH_SIZE = 32
    const val STORED_SIZE = 4 + SALT_SIZE + HASH_SIZE
    const val ITERATIONS = 10_000
    const val MAX_ITERATIONS = 100_000 // a stored count above this is unreadable
    const val FREE_TRIES = 5

    /** [MIN_DIGITS] to [MAX_DIGITS] of '0'-'9'. */
    fun valid(pin: String): Boolean = pin.length in MIN_DIGITS..MAX_DIGITS && pin.all { it in '0'..'9' }

    /** The stored form of a valid [pin] with [salt] (fresh random bytes for each new PIN), or null. */
    fun make(pin: String, salt: ByteArray, iterations: Int = ITERATIONS): ByteArray? {
        if (!valid(pin) || salt.size != SALT_SIZE || iterations <= 0 || iterations > MAX_ITERATIONS) return null
        val hash = pbkdf2Sha256(pin.encodeToByteArray(), salt, iterations, HASH_SIZE)
        val out = ByteArray(STORED_SIZE)
        for (i in 0 until 4) out[i] = (iterations ushr (8 * i)).toByte()
        salt.copyInto(out, 4)
        hash.copyInto(out, 4 + SALT_SIZE)
        return out
    }

    /** The iteration count of a readable stored PIN, or 0 (unreadable: matches nothing, as on the device). */
    fun iterations(stored: ByteArray): Int {
        if (stored.size != STORED_SIZE) return 0
        var n = 0L
        for (i in 0 until 4) n = n or ((stored[i].toLong() and 0xFF) shl (8 * i))
        return if (n == 0L || n > MAX_ITERATIONS) 0 else n.toInt()
    }

    /**
     * True if [pin] matches the device's choice among [values] (the area's PIN
     * fields in stored order): the first readable one. Compared in constant time.
     */
    fun check(values: List<ByteArray>, pin: String): Boolean {
        val stored = values.firstOrNull { iterations(it) != 0 } ?: return false
        if (!valid(pin)) return false
        val hash = pbkdf2Sha256(pin.encodeToByteArray(), stored.copyOfRange(4, 4 + SALT_SIZE), iterations(stored), HASH_SIZE)
        var difference = 0
        for (i in 0 until HASH_SIZE) difference = difference or (hash[i].toInt() xor stored[4 + SALT_SIZE + i].toInt())
        return difference == 0
    }

    /** How long to wait after [failures] wrong tries in a row: free tries, then 30 s doubling to 5 minutes. */
    fun waitMs(failures: Int): Long {
        if (failures < FREE_TRIES) return 0
        val doublings = failures - FREE_TRIES
        if (doublings >= 4) return 5 * 60_000L
        return minOf(30_000L shl doublings, 5 * 60_000L)
    }

    /** PBKDF2 with HMAC-SHA256 (RFC 8018), [outSize] bytes. */
    fun pbkdf2Sha256(password: ByteArray, salt: ByteArray, iterations: Int, outSize: Int): ByteArray {
        require(iterations > 0)
        val key = if (password.size > 64) sha256(password) else password
        val ipad = ByteArray(64) { i -> ((if (i < key.size) key[i].toInt() else 0) xor 0x36).toByte() }
        val opad = ByteArray(64) { i -> ((if (i < key.size) key[i].toInt() else 0) xor 0x5c).toByte() }
        fun mac(vararg data: ByteArray) = sha256(opad, sha256(ipad, *data))
        val out = ByteArray(outSize)
        var done = 0
        var block = 1
        while (done < outSize) {
            val index = byteArrayOf((block ushr 24).toByte(), (block ushr 16).toByte(), (block ushr 8).toByte(), block.toByte())
            var u = mac(salt, index)
            val t = u.copyOf()
            for (i in 1 until iterations) {
                u = mac(u)
                for (j in 0 until 32) t[j] = (t[j].toInt() xor u[j].toInt()).toByte()
            }
            val take = minOf(32, outSize - done)
            t.copyInto(out, done, 0, take)
            done += take
            block++
        }
        return out
    }
}
