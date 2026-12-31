#ifndef HALAL_MANIFEST_H
#define HALAL_MANIFEST_H

#include <stddef.h>
#include <stdint.h>

#include "sha256.h"

/* What a version of the app is made of, as tools/update.py writes it: its
   files, and the pieces of each one. A file or a piece is known by its
   SHA-256, as in Git: what two versions have in common is found wherever
   it is, moved or not, and only the rest is downloaded.

     halal-station-update 1
     version 0.9.4
     build 94             what versions are compared by
     package 93           the package that can start it, or a later one
     pack 103222514       the size of the file that holds all the pieces
     file eboot.bin 684048 <SHA-256>
     65536 0 <SHA-256>    its pieces in order: size, place in the pack
     ...
     end */

#define MANIFEST_BYTES (1u << 20) /* of text, at most */
#define MANIFEST_FILES 16
#define MANIFEST_NAME  32
#define VERSION_BYTES  16
#define PIECE_BYTES    (1u << 20) /* the largest piece */

struct piece
{
    uint8_t sha[SHA256_SIZE];
    uint32_t size;
    uint64_t at;    /* in the pack */
    uint64_t place; /* in its file */
};

struct manifest_file
{
    char name[MANIFEST_NAME]; /* letters, digits, dots, - and _: no folder */
    uint8_t sha[SHA256_SIZE];
    uint64_t size;
    int first, count; /* its pieces */
};

struct manifest
{
    char version[VERSION_BYTES];
    int build, package;
    uint64_t pack;
    struct manifest_file files[MANIFEST_FILES];
    int nfiles;
    struct piece* pieces;
    int npieces;
};

/* 0, or -1 when the text is not exactly that, m left empty. */
int manifest_parse(struct manifest* m, const char* text, size_t len);
void manifest_free(struct manifest* m);
/* NULL when it has none of that name. */
const struct manifest_file* manifest_find(const struct manifest* m, const char* name);

/* The 64 digits of a SHA-256. */
void sha256_text(const uint8_t sha[SHA256_SIZE], char out[2 * SHA256_SIZE + 1]);
int sha256_read(const char* text, uint8_t sha[SHA256_SIZE]); /* 0, or -1 */

#endif
