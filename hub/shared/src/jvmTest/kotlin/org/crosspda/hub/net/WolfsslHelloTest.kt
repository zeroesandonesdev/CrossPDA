package org.crosspda.hub.net

import org.bouncycastle.tls.TlsServerProtocol
import java.security.SecureRandom
import kotlin.test.Test
import kotlin.test.assertTrue

/**
 * The ClientHello the device's wolfSSL 5.7.2 sends (captured from the emulator,
 * 2026-12-25): suite 0xC037, ec_point_formats, encrypt_then_mac, groups x25519 and
 * secp256r1, and no renegotiation_info. The hub must answer it with a ServerHello.
 */
class WolfsslHelloTest {
    private val hello = ("16030300430100003f0303a291eac6aed016bf7959e4eac4a86f9af4ff75f81836ce6f3057cb87" +
        "f46ce617000002c03701000014000b0002010000160000000a00060004001d0017").chunked(2).map { it.toInt(16).toByte() }

    @Test
    fun deviceHelloGetsAServerHello() {
        val protocol = TlsServerProtocol()
        protocol.accept(HubTlsServer(SecureRandom()) { ByteArray(32) })
        protocol.offerInput(hello.toByteArray())
        val out = ByteArray(protocol.availableOutputBytes)
        protocol.readOutput(out, 0, out.size)
        assertTrue(out.size > 5 && out[0] == 0x16.toByte() && out[5] == 0x02.toByte(), "no ServerHello")
    }
}
