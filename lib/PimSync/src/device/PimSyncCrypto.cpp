// mbedTLS for the pairing primitives: ESP-IDF's on the firmware, a pinned
// 3.6.6 in the host tests (PIM_SYNC_MBEDTLS).
#if (defined(ARDUINO) || defined(PIM_SYNC_MBEDTLS)) && __has_include(<mbedtls/ecp.h>)

#include "PimSyncCrypto.h"

#include <mbedtls/ecp.h>
#include <mbedtls/md.h>
#include <mbedtls/platform_util.h>

#include <cstring>

#ifdef ARDUINO
#include <esp_random.h>
#else
#include <random>
#endif

namespace pim {
namespace sync {

namespace {

bool digest(const uint8_t* key, size_t keyLen, bool mac, const Span* parts, size_t count, uint8_t out[32]) {
  mbedtls_md_context_t ctx;
  mbedtls_md_init(&ctx);
  const mbedtls_md_info_t* info = mbedtls_md_info_from_type(MBEDTLS_MD_SHA256);
  bool ok = info != nullptr && mbedtls_md_setup(&ctx, info, mac ? 1 : 0) == 0 &&
            (mac ? mbedtls_md_hmac_starts(&ctx, key, keyLen) : mbedtls_md_starts(&ctx)) == 0;
  for (size_t i = 0; ok && i < count; ++i) {
    if (parts[i].size == 0) continue;
    ok = (mac ? mbedtls_md_hmac_update(&ctx, parts[i].data, parts[i].size)
              : mbedtls_md_update(&ctx, parts[i].data, parts[i].size)) == 0;
  }
  ok = ok && (mac ? mbedtls_md_hmac_finish(&ctx, out) : mbedtls_md_finish(&ctx, out)) == 0;
  mbedtls_md_free(&ctx);  // also clears the HMAC pads
  if (!ok) mbedtls_platform_zeroize(out, 32);
  return ok;
}

// Only blinds the scalar multiplication; keys come from the caller's RandomSource.
int randomBytes(void*, unsigned char* out, size_t len) {
#ifdef ARDUINO
  esp_fill_random(out, len);
#else
  static std::random_device device;
  for (size_t i = 0; i < len; ++i) out[i] = static_cast<unsigned char>(device());
#endif
  return 0;
}

}  // namespace

bool sha256(const Span* parts, size_t count, uint8_t out[32]) { return digest(nullptr, 0, false, parts, count, out); }

bool hmacSha256(const uint8_t* key, size_t keyLen, const Span* parts, size_t count, uint8_t out[32]) {
  return digest(key, keyLen, true, parts, count, out);
}

void wipe(void* data, size_t len) { mbedtls_platform_zeroize(data, len); }

bool x25519(const uint8_t scalar[32], const uint8_t point[32], uint8_t out[32]) {
  uint8_t k[32];
  std::memcpy(k, scalar, 32);
  k[0] &= 248;  // RFC 7748 clamping; mbedTLS refuses unclamped scalars
  k[31] = static_cast<uint8_t>((k[31] & 127) | 64);
  uint8_t u[32];
  std::memcpy(u, point, 32);
  u[31] &= 127;  // RFC 7748: the top bit of u is ignored
  mbedtls_ecp_group grp;
  mbedtls_ecp_point q;
  mbedtls_ecp_point r;
  mbedtls_mpi d;
  mbedtls_ecp_group_init(&grp);
  mbedtls_ecp_point_init(&q);
  mbedtls_ecp_point_init(&r);
  mbedtls_mpi_init(&d);
  bool ok =
      mbedtls_ecp_group_load(&grp, MBEDTLS_ECP_DP_CURVE25519) == 0 && mbedtls_mpi_read_binary_le(&d, k, 32) == 0 &&
      mbedtls_mpi_read_binary_le(&q.MBEDTLS_PRIVATE(X), u, 32) == 0 &&
      mbedtls_mpi_lset(&q.MBEDTLS_PRIVATE(Z), 1) == 0 && mbedtls_ecp_mul(&grp, &r, &d, &q, randomBytes, nullptr) == 0 &&
      mbedtls_mpi_write_binary_le(&r.MBEDTLS_PRIVATE(X), out, 32) == 0;
  mbedtls_mpi_free(&d);
  mbedtls_ecp_point_free(&r);
  mbedtls_ecp_point_free(&q);
  mbedtls_ecp_group_free(&grp);
  mbedtls_platform_zeroize(k, sizeof(k));
  return ok;
}

}  // namespace sync
}  // namespace pim

#endif
