#ifndef HALAL_PATHS_H
#define HALAL_PATHS_H

#define HALAL_APP_ID "HLST00001"

/* Host tests put the files below a folder of theirs:
   -DHALAL_ROOT='"/tmp/x"'. */
#ifndef HALAL_ROOT
#define HALAL_ROOT ""
#endif

/* What the app keeps, outside its sandbox: an update or a removal of the
   package leaves it. */
#define HALAL_HOME  HALAL_ROOT "/user/home/halal-station"
#define HALAL_LOG   HALAL_HOME "/app.log"
#define HALAL_STATE HALAL_HOME "/state"
/* How far a start went: there until the screen has shown for a while. */
#define HALAL_START HALAL_HOME "/starting"
/* The last catalog, the last releases and the images that are not in the
   package. All of it can be deleted. */
#define HALAL_CACHE HALAL_HOME "/cache"

/* Packages on their way to the console's installer, which reads them by
   that path. */
#define HALAL_DOWNLOADS HALAL_ROOT "/user/data/halal-station"
/* Where the console puts the apps: on its own disk, or on another one. */
#define HALAL_APPS     HALAL_ROOT "/user/app"
#define HALAL_APPS_EXT HALAL_ROOT "/mnt/ext0/user/app"

/* The files of a version of the app, and the folder of the package's, from
   the sandbox and out of it. */
#define HALAL_ART_FILE     "art.bin"
#define HALAL_CATALOG_FILE "catalog.bin"
#define HALAL_SANDBOX      "/app0"
#define HALAL_PACKAGE      "/mnt/sandbox/" HALAL_APP_ID "_000/app0"
/* The packages the complete edition carries (tools/packages.py). */
#define HALAL_CARRIED      "packages"

/* The later versions of the app (update/install.h), and where the console
   runs a program that is not in a package. */
#define HALAL_VERSIONS HALAL_HOME "/versions"
#define HALAL_PROGRAM  HALAL_ROOT "/data/self/HalalStation.self"
/* One line, an address: updates come from there rather than from GitHub
   (to try one before it is released, docs/building.md). */
#define HALAL_RELEASES HALAL_HOME "/releases"
/* The same for the catalog. */
#define HALAL_SOURCE   HALAL_HOME "/source"

#endif
