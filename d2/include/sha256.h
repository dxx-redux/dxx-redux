/*
 * SHA-256 (FIPS 180-4), used to identify a mission's HOG so a joining player can fetch the
 * exact mission a netgame is using.
 */

#ifndef _SHA256_H
#define _SHA256_H

#include <stddef.h>

#define SHA256_DIGEST_LEN 32

typedef struct sha256_ctx
{
	unsigned int state[8];
	unsigned long long bitlen;
	unsigned char buf[64];
	unsigned int buflen;
} sha256_ctx;

// Starts a new digest.
void sha256_init(sha256_ctx *ctx);
// Adds data; call as often as needed.
void sha256_update(sha256_ctx *ctx, const void *data, size_t len);
// Writes the digest to out. Call sha256_init before reusing ctx.
void sha256_final(sha256_ctx *ctx, unsigned char out[SHA256_DIGEST_LEN]);

// Lower-case hex of a digest: out must hold 2*SHA256_DIGEST_LEN+1 chars.
void sha256_hex(const unsigned char digest[SHA256_DIGEST_LEN], char *out);

// 1 if every byte of the digest is zero (no digest known).
int sha256_is_zero(const unsigned char digest[SHA256_DIGEST_LEN]);

#endif
