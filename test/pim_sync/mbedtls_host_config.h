// mbedTLS for the PimSync host tests: only what lib/PimSync's crypto needs
// (SHA-256, HMAC, X25519). The firmware uses ESP-IDF's own mbedTLS config.
#pragma once

#define MBEDTLS_BIGNUM_C
#define MBEDTLS_ECP_C
#define MBEDTLS_ECP_DP_CURVE25519_ENABLED
#define MBEDTLS_MD_C
#define MBEDTLS_SHA256_C
