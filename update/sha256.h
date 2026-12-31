#ifndef HALAL_SHA256_H
#define HALAL_SHA256_H

#include <stddef.h>
#include <stdint.h>

/* SHA-256 (FIPS 180-4): what a file or a piece of one is known by. */

#define SHA256_SIZE 32

struct sha256
{
    uint32_t state[8];
    uint8_t block[64];
    uint64_t len;
};

void sha256_begin(struct sha256* s);
void sha256_add(struct sha256* s, const void* data, size_t len);
void sha256_end(struct sha256* s, uint8_t out[SHA256_SIZE]);

void sha256_of(const void* data, size_t len, uint8_t out[SHA256_SIZE]);
/* The whole of a file: 0, or -1 when it cannot be read or is not of that
   size. */
int sha256_file(const char* path, uint64_t size, uint8_t out[SHA256_SIZE]);

#endif
