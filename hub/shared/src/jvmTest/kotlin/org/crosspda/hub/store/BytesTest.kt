package org.crosspda.hub.store

import kotlin.test.Test
import kotlin.test.assertEquals

class BytesTest {
    @Test
    fun crc32MatchesTheIeeeCheckValue() {
        assertEquals(0xCBF43926L, crc32("123456789".encodeToByteArray()))
        val data = "123456789".encodeToByteArray()
        assertEquals(0xCBF43926L, crc32(data, 4, 9, crc32(data, 0, 4)))
    }
}
