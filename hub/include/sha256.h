#ifndef SHA256_H
#define SHA256_H
#include <stddef.h>
#include <stdint.h>

#define SHA256_LEN 32

void sha256(const uint8_t *data, size_t len, uint8_t out[SHA256_LEN]);
void hmac_sha256(const uint8_t *key, size_t keylen, const uint8_t *data, size_t len, uint8_t out[SHA256_LEN]);
/* Compares without early exit. Returns 1 if equal. */
int ct_equal(const uint8_t *a, const uint8_t *b, size_t n);

#endif
