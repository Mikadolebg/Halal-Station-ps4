#ifndef HALAL_RELEASE_H
#define HALAL_RELEASE_H

#include <stddef.h>
#include <stdint.h>

#include "json.h"
#include "sha256.h"

/* A version of an app that can be installed: where its package is, and how
   to know it when it is there. */

#define RELEASE_VERSION 16
#define RELEASE_URL     512
#define RELEASE_NOTES   2048

struct release
{
    char version[RELEASE_VERSION]; /* "1.1", "0.9.2"; empty: there is none */
    int build;                     /* what versions are compared by */
    char url[RELEASE_URL];
    uint64_t size;
    int has_sha;                   /* GitHub gives the SHA-256 of what was uploaded */
    uint8_t sha[SHA256_SIZE];
    char notes[RELEASE_NOTES];     /* what is new, as plain lines */
};

/* The number versions are compared by: 0.9.2 is 92, 1.1 is 110, as the
   system writes them in a package (00.92, 01.10). A "v" before is passed
   over. 0 when it is not a version. */
int release_build(const char* version);
/* The same for the two numbers of a package's param.sfo: "01.10". */
int release_build_of_package(const char* app_ver);

/* What GitHub answers to repos/<owner>/<name>/releases/latest: its first
   file whose name ends in .pkg. 0, or -1 when there is no such file. */
int release_read(struct release* r, const char* text, size_t len);

/* The release a catalog knows about, at token t: {"version", "url",
   "size", "sha256", "notes"}. 0, or -1. */
int release_from(struct release* r, const struct json* j, uint32_t t);

#endif
