#ifndef HALAL_INSTALL_H
#define HALAL_INSTALL_H

#include "manifest.h"

/* The versions of the app on the console.

   The package that was installed is never touched. A later version is a
   folder beside it, versions/<build>/, with its manifest and the only
   files that differ from the package's. The file versions/list names the
   ones that are whole, the latest first; it is replaced in one step, once
   everything it names is on the disk and checked: a power cut leaves the
   version there was.

   The package starts first. It looks for a later version, checks it again,
   and has the console run it. A version that does not live long enough to
   say it works, INSTALL_TRIES times, or that crashes INSTALL_CRASHES times
   without lasting in between, is given up, and the one before is back. */

#define INSTALL_PATH    256
#define INSTALL_TRIES   3
#define INSTALL_CRASHES 3
/* In the folder of the versions: a line with the build of each one that
   crashed (common/crash.h writes it). */
#define INSTALL_CRASHED "crashes"

struct install
{
    const char* package;  /* the folder of the package's files */
    const char* versions; /* the folder of the later ones */
    const char* program;  /* where the console agrees to run a program that is not in a package */
    int build;            /* of the version that is running */
    struct manifest packed;  /* what the package brings; no file when it cannot be read */
    struct manifest running; /* what this version is made of, the same for the package */
};

/* Reads both manifests. Without the package's, nothing can be updated: -1. */
int install_open(struct install* in);
void install_close(struct install* in);

/* Where this version's file is: the package's unless it has its own. */
void install_path(const struct install* in, const char* name, char out[INSTALL_PATH]);

/* The latest version there is after the running one, whole or not: its
   build, or 0. */
int install_latest(const struct install* in);
/* A version later than the running one is there, whole, and may be
   started: puts its program in place, counts the try, and gives its build,
   or 0. Versions that are not whole any more are forgotten on the way. */
int install_pick(struct install* in);
/* The running version works: its tries are forgotten, and the versions
   nobody needs any more are removed. */
void install_works(struct install* in);
/* It has run for long: its crashes are forgotten too. */
void install_lasts(struct install* in);
/* Gives up that version: the one before starts from now on. */
void install_refuse(struct install* in, int build);
/* 1, once, when a version was given up: which. */
int install_gave_up(struct install* in, char version[VERSION_BYTES]);
/* 1 when that build was given up here. */
int install_refused(const struct install* in, int build);
/* 1 when the version m is there already, ready to start. */
int install_ready(const struct install* in, const struct manifest* m, const char* text, size_t len);

/* ------------------------------------------------------------------ */
/* Putting a version together                                           */

/* What a piece that is to be downloaded goes to. */
struct missing
{
    const struct piece* piece;
    int file; /* in the manifest */
};

struct assembly
{
    const struct install* in;
    const struct manifest* m;
    const char* text; /* the manifest as it came */
    size_t len;
    char folder[INSTALL_PATH];
    int fds[MANIFEST_FILES]; /* -1: the package has the same file */
    struct missing* missing; /* in the order of the pack */
    int nmissing;
    uint64_t bytes; /* they hold */
};

/* The bytes that would have to be downloaded for m. */
uint64_t install_missing(const struct install* in, const struct manifest* m);

/* Begins, or goes on with what an earlier try left: every piece that is
   here already is put in its place, whatever file it is in now. 0, or -1.
   text is what m was read from. */
int assembly_open(struct assembly* a, const struct install* in, const struct manifest* m, const char* text, size_t len);
/* A piece that came: checked, then written. 0, or -1. */
int assembly_put(struct assembly* a, const struct missing* to, const void* data);
/* All of them came: every file is read again and checked, then the version
   takes its place. 0, or -1. */
int assembly_finish(struct assembly* a);
/* Lets go of it; what is there stays for the next try. */
void assembly_close(struct assembly* a);

#endif
