#include "sha256.h"

#include <fcntl.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <unistd.h>

#include "file.h"

#define READ_BYTES (256u << 10)

static const uint32_t K[64] = {
    0x428a2f98, 0x71374491, 0xb5c0fbcf, 0xe9b5dba5, 0x3956c25b, 0x59f111f1, 0x923f82a4, 0xab1c5ed5, 0xd807aa98, 0x12835b01, 0x243185be,
    0x550c7dc3, 0x72be5d74, 0x80deb1fe, 0x9bdc06a7, 0xc19bf174, 0xe49b69c1, 0xefbe4786, 0x0fc19dc6, 0x240ca1cc, 0x2de92c6f, 0x4a7484aa,
    0x5cb0a9dc, 0x76f988da, 0x983e5152, 0xa831c66d, 0xb00327c8, 0xbf597fc7, 0xc6e00bf3, 0xd5a79147, 0x06ca6351, 0x14292967, 0x27b70a85,
    0x2e1b2138, 0x4d2c6dfc, 0x53380d13, 0x650a7354, 0x766a0abb, 0x81c2c92e, 0x92722c85, 0xa2bfe8a1, 0xa81a664b, 0xc24b8b70, 0xc76c51a3,
    0xd192e819, 0xd6990624, 0xf40e3585, 0x106aa070, 0x19a4c116, 0x1e376c08, 0x2748774c, 0x34b0bcb5, 0x391c0cb3, 0x4ed8aa4a, 0x5b9cca4f,
    0x682e6ff3, 0x748f82ee, 0x78a5636f, 0x84c87814, 0x8cc70208, 0x90befffa, 0xa4506ceb, 0xbef9a3f7, 0xc67178f2};

static inline uint32_t turned(uint32_t v, int by)
{
    return v >> by | v << (32 - by);
}

static void add_block(uint32_t state[8], const uint8_t* p)
{
    uint32_t w[64], a = state[0], b = state[1], c = state[2], d = state[3], e = state[4], f = state[5], g = state[6], h = state[7];
    for(int i = 0; i < 16; i++)
        w[i] = be32(p + 4 * i);
    for(int i = 16; i < 64; i++)
        w[i] = w[i - 16] + w[i - 7] + (turned(w[i - 15], 7) ^ turned(w[i - 15], 18) ^ w[i - 15] >> 3) +
               (turned(w[i - 2], 17) ^ turned(w[i - 2], 19) ^ w[i - 2] >> 10);
    for(int i = 0; i < 64; i++)
    {
        uint32_t t1 = h + (turned(e, 6) ^ turned(e, 11) ^ turned(e, 25)) + ((e & f) ^ (~e & g)) + K[i] + w[i];
        uint32_t t2 = (turned(a, 2) ^ turned(a, 13) ^ turned(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
        h = g, g = f, f = e, e = d + t1;
        d = c, c = b, b = a, a = t1 + t2;
    }
    state[0] += a, state[1] += b, state[2] += c, state[3] += d;
    state[4] += e, state[5] += f, state[6] += g, state[7] += h;
}

void sha256_begin(struct sha256* s)
{
    static const uint32_t start[8] = {0x6a09e667, 0xbb67ae85, 0x3c6ef372, 0xa54ff53a, 0x510e527f, 0x9b05688c, 0x1f83d9ab, 0x5be0cd19};
    memcpy(s->state, start, sizeof(start));
    s->len = 0;
}

void sha256_add(struct sha256* s, const void* data, size_t len)
{
    const uint8_t* p = data;
    size_t held = (size_t)(s->len % 64);
    s->len += len;
    if(held)
    {
        size_t n = 64 - held < len ? 64 - held : len;
        memcpy(s->block + held, p, n);
        p += n;
        len -= n;
        if(held + n < 64)
            return;
        add_block(s->state, s->block);
    }
    for(; len >= 64; p += 64, len -= 64)
        add_block(s->state, p);
    if(len)
        memcpy(s->block, p, len);
}

void sha256_end(struct sha256* s, uint8_t out[SHA256_SIZE])
{
    uint64_t bits = s->len * 8;
    static const uint8_t pad[64] = {0x80};
    size_t held = (size_t)(s->len % 64);
    sha256_add(s, pad, held < 56 ? 56 - held : 120 - held);
    uint8_t length[8];
    for(int i = 0; i < 8; i++)
        length[i] = (uint8_t)(bits >> (56 - 8 * i));
    sha256_add(s, length, sizeof(length));
    for(int i = 0; i < SHA256_SIZE; i++)
        out[i] = (uint8_t)(s->state[i / 4] >> (24 - 8 * (i % 4)));
}

void sha256_of(const void* data, size_t len, uint8_t out[SHA256_SIZE])
{
    struct sha256 s;
    sha256_begin(&s);
    sha256_add(&s, data, len);
    sha256_end(&s, out);
}

int sha256_file(const char* path, uint64_t size, uint8_t out[SHA256_SIZE])
{
    int fd = open(path, O_RDONLY);
    uint8_t* buf = fd >= 0 ? malloc(READ_BYTES) : NULL;
    struct stat st;
    uint64_t at = 0;
    if(buf && fstat(fd, &st) == 0 && (uint64_t)st.st_size == size)
    {
        struct sha256 s;
        sha256_begin(&s);
        size_t got;
        while(at < size && (got = file_pread(fd, buf, READ_BYTES, at)) > 0)
        {
            sha256_add(&s, buf, got);
            at += got;
        }
        sha256_end(&s, out);
    }
    else
        at = size + 1;
    free(buf);
    if(fd >= 0)
        close(fd);
    return at == size ? 0 : -1;
}
