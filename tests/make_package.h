#ifndef HALAL_MAKE_PACKAGE_H
#define HALAL_MAKE_PACKAGE_H

#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

/* A package made up for the tests: a header, one entry, its param.sfo, and
   noise up to size bytes (0x1400 at least). */

static inline void put_be32(uint8_t* p, uint32_t v)
{
    p[0] = (uint8_t)(v >> 24), p[1] = (uint8_t)(v >> 16), p[2] = (uint8_t)(v >> 8), p[3] = (uint8_t)v;
}

static inline void put_le(uint8_t* p, uint32_t v, int n)
{
    for(int i = 0; i < n; i++)
        p[i] = (uint8_t)(v >> (8 * i));
}

static inline uint8_t* make_package(const char* title_id, const char* version, size_t size, unsigned seed, size_t* len)
{
    enum { TABLE = 0x1000, SFO = 0x1100, KEYS = 20 + 3 * 16 };
    size = size < 0x1400 ? 0x1400 : size;
    uint8_t* p = malloc(size);
    for(size_t i = 0; i < size; i++)
        p[i] = (uint8_t)(rand_r(&seed) >> 7);
    memset(p, 0, 0x1200);
    put_be32(p, 0x7f434e54);
    put_be32(p + 0x10, 1);
    put_be32(p + 0x18, TABLE);
    snprintf((char*)p + 0x40, 40, "IV0000-%s_00-HALALSTATIONTEST", title_id);
    put_be32(p + 0x434, (uint32_t)size);
    put_be32(p + TABLE, 0x1000);
    put_be32(p + TABLE + 16, SFO);
    static const char keys[] = "APP_VER\0TITLE\0TITLE_ID";
    const char* values[3] = {version, "Made up", title_id};
    int at[3] = {0, 8, 14}, room = 16;
    uint8_t* s = p + SFO;
    memcpy(s, "\0PSF", 4);
    put_le(s + 4, 0x101, 4);
    put_le(s + 8, KEYS, 4);
    put_le(s + 12, KEYS + 24, 4);
    put_le(s + 16, 3, 4);
    for(int i = 0; i < 3; i++)
    {
        uint8_t* e = s + 20 + i * 16;
        put_le(e, (uint32_t)at[i], 2);
        put_le(e + 2, 0x204, 2);
        put_le(e + 4, (uint32_t)strlen(values[i]) + 1, 4);
        put_le(e + 8, (uint32_t)room, 4);
        put_le(e + 12, (uint32_t)(i * room), 4);
        snprintf((char*)s + KEYS + 24 + i * room, (size_t)room, "%s", values[i]);
    }
    memcpy(s + KEYS, keys, sizeof(keys));
    put_be32(p + TABLE + 20, KEYS + 24 + 3 * 16);
    *len = size;
    return p;
}

#endif
