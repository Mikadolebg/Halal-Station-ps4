#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <sys/stat.h>
#include <time.h>
#include <unistd.h>

#include <orbis/Sysmodule.h>
#include <orbis/libkernel.h>

#include "app.h"
#include "archive.h"
#include "bulk.h"
#include "clock.h"
#include "crash.h"
#include "crew.h"
#include "faces.h"
#include "file.h"
#include "font.h"
#include "gallery.h"
#include "hints.h"
#include "i18n.h"
#include "identity.h"
#include "installer.h"
#include "jailbreak.h"
#include "pad.h"
#include "paths.h"
#include "shelf.h"
#include "tell.h"
#include "theme.h"
#include "trace.h"
#include "update.h"
#include "version.h"
#include "video.h"

/* The controller is read every IDLE_US while nothing moves, once per video
   frame while something does (video_flip waits for it), and four times a
   second behind another screen, where nothing is drawn. */
#define IDLE_US        8000
#define BACKGROUND_US  250000
#define FOCUS_CHECK_MS 500
#define FRAME_MAX      0.05f /* seconds: what is late does not jump */

/* The console leaves an app six cores: this thread and its helpers draw
   the screen, the others unpack the images and do the work of the shelf. */
#define HELPERS 4

/* What the images may take: what is left once the rest has its own. A small
   app may be given less than a game. */
#define MEGABYTE     (1u << 20)
#define KEPT         (64 * (size_t)MEGABYTE)
#define IMAGES_LEAST (24 * (size_t)MEGABYTE)
#define IMAGES_MOST  (220 * (size_t)MEGABYTE)
#define IMAGES_BLIND (96 * (size_t)MEGABYTE) /* when the console does not say */

/* The console stands by when nobody touches the controller: not while
   packages are on their way, and not in the first minutes. */
#define AWAKE_TICK_MS (30 * 1000)
#define AWAKE_FOR_MS  (10 * 60 * 1000)

/* How long the images take, for the log: that many times, every so many. */
#define TOLD_FRAMES 20
#define FRAMES_EACH 600

#define SYSMODULE_FREETYPE 0x009A
#define PARAM_LANG         1
#define PARAM_TIME_ZONE    4 /* minutes east of the universal time */
#define PARAM_SUMMER_TIME  5
#define PARAM_ENTER_BUTTON 1000 /* 1: the cross confirms */

int sceSystemServiceParamGetInt(int32_t id, int32_t* value);
int sceSystemServiceGetStatus(void* status);
int sceSystemServiceHideSplashScreen(void);
int sceSystemServicePowerTick(void);
int sceSystemServiceLoadExec(const char* path, const char* const* argv);

/* A version works once it has shown its screen for that long, and what it
   crashed before is forgotten after that much longer. */
#define WORKS_MS   2500
#define LASTS_MS   (5 * 60 * 1000)
#define HELD_MS    250 /* the time the controller takes to say what is held */
#define EXEC_WAIT_US (8 * 1000 * 1000) /* the console ends this program meanwhile */

/* Mozilla's roots (tools/embed.py). */
extern const unsigned char ca_bundle[];
extern const size_t ca_bundle_size;

static struct app g_app;
static struct archive g_art, g_catalog;
static struct install g_install = {.package = HALAL_PACKAGE, .versions = HALAL_VERSIONS, .program = HALAL_PROGRAM, .build = HALAL_BUILD};
static int g_free;    /* the sandbox was left */
static int g_updates; /* the versions beside the package can be read */
static int g_zone;    /* minutes east of the universal time */

static int32_t param(int32_t id, int32_t fallback)
{
    int32_t v = fallback;
    return sceSystemServiceParamGetInt(id, &v) == 0 ? v : fallback;
}

int clock_minutes(void)
{
    long long day = 24 * 60, now = (long long)time(NULL) / 60 + g_zone;
    return (int)((now % day + day) % day);
}

/* The console's own interface fonts, read at run time: SST for Latin,
   Greek and Cyrillic, and a face for each script SST lacks. */
static void load_fonts(void)
{
    static const char* const files[FONT_KOREAN + 1] = {
        [FONT_REGULAR] = "SST-Roman.otf",
        [FONT_MEDIUM] = "SST-Medium.otf",
        [FONT_ARABIC] = "SSTArabic-Roman.otf",
        [FONT_ARABIC_MEDIUM] = "SSTArabic-Medium.otf",
        [FONT_JAPANESE] = "SSTJpPro-Regular.otf",
        [FONT_CHINESE] = "DFHEI5-SONY.ttf",
        [FONT_KOREAN] = "SCEPS4Yoongd-Medium.otf",
    };
    int rc = font_init();
    trace("FreeType init 0x%x", (unsigned)rc);
    for(int i = 0; i <= FONT_KOREAN && rc == 0; i++)
    {
        char path[128];
        snprintf(path, sizeof(path), "/preinst/common/font/%s", files[i]);
        int missing = font_add(i, path);
        if(missing)
        {
            /* Where the sandbox shows them, when it was not left. */
            snprintf(path, sizeof(path), "/%s/common/font/%s", sceKernelGetFsSandboxRandomWord(), files[i]);
            missing = font_add(i, path);
        }
        if(missing)
            trace("font %s: 0x%x", files[i], (unsigned)missing);
    }
    if(g_free)
        faces_load(&g_art, HALAL_CACHE);
}

/* SceSystemServiceStatus: an int, then isSystemUiOverlaid and
   isInBackgroundExecution. */
static int in_background(void)
{
    unsigned char status[256];
    memset(status, 0, sizeof(status));
    return sceSystemServiceGetStatus(status) == 0 && status[5];
}

static size_t room_for_images(void)
{
    struct bulk_left left = bulk_left();
    size_t room = !left.heap ? IMAGES_BLIND : left.heap < KEPT + IMAGES_LEAST ? IMAGES_LEAST : left.heap - KEPT;
    room = room > IMAGES_MOST ? IMAGES_MOST : room;
    trace("memory: %zu MB and %zu MB direct, %zu MB for the images; processors in mode %d", left.heap / MEGABYTE, left.direct / MEGABYTE, room / MEGABYTE,
          sceKernelGetCpumode());
    return room;
}

static void count_frame(long long ms, int whole)
{
    static long long total[2], worst;
    static int n[2], told, holes;
    holes += gallery_missing() > 0;
    total[whole] += ms;
    n[whole]++;
    worst = ms > worst ? ms : worst;
    if(n[0] + n[1] < FRAMES_EACH || told++ >= TOLD_FRAMES)
        return;
    trace("images: %d at rest, %lld ms each; %d whole, %lld ms each; %lld at worst; %d with something missing", n[0], n[0] ? total[0] / n[0] : 0, n[1],
          n[1] ? total[1] / n[1] : 0, worst, holes);
    memset(total, 0, sizeof(total));
    memset(n, 0, sizeof(n));
    worst = holes = 0;
}

static void present(void)
{
    struct canvas screen = {video_buffer(), VIDEO_WIDTH, VIDEO_HEIGHT, VIDEO_WIDTH};
    long long began = clock_now_ms();
    int whole = g_app.moved != 0;
    app_draw(&g_app, &screen);
    count_frame(clock_now_ms() - began, whole);
    video_flip();
}

/* The controller's light, soft, of the colour of the theme. */
static void light_up(void)
{
    static int shown = -1;
    if(theme_used() == shown)
        return;
    shown = theme_used();
    pad_light(theme.lamp[0], theme.lamp[1], theme.lamp[2]);
}

static void keep_awake(const struct input* in, long long now)
{
    static long long touched, ticked;
    if(in->n || in->touching || !touched || shelf_busy())
        touched = now;
    if(now - ticked < AWAKE_TICK_MS || now - touched > AWAKE_FOR_MS)
        return;
    ticked = now;
    sceSystemServicePowerTick();
}

/* Where the start is, for the next one to know when this one stops
   there. "" once it went well. */
static void starting(const char* what)
{
    if(!g_free)
        return;
    if(what[0])
        file_replace(HALAL_START, what, strlen(what), 0666);
    else
        unlink(HALAL_START);
}

/* Has the console run the latest version there is in the place of this
   one. Comes back with 0 when there is none, 1 when the console refuses. */
static int run_latest(void)
{
    int build = g_updates ? install_pick(&g_install) : 0;
    if(!build)
        return 0;
    trace("starting the version %d", build);
    installer_ps4_leave();
    starting(""); /* the other version tells its own start */
    int rc = sceSystemServiceLoadExec(HALAL_PROGRAM, NULL);
    if(rc == 0)
        sceKernelUsleep(EXEC_WAIT_US);
    trace("still here: the console did not start it (0x%x)", (unsigned)rc);
    return 1;
}

/* L1 and R1 held while the app starts give up the latest version: a way
   back from one that starts, and cannot be used. */
static void give_up_when_held(void)
{
    int build = g_updates ? install_latest(&g_install) : 0;
    struct input in;
    for(long long now = clock_now_ms(), end = now + HELD_MS; build && now < end; now = clock_now_ms())
    {
        pad_read(&in, now);
        if(in.held[KEY_L1] && in.held[KEY_R1])
        {
            trace("L1 and R1: the version %d is given up", build);
            install_refuse(&g_install, build);
            return;
        }
        sceKernelUsleep(IDLE_US);
    }
}

/* A file of this version: the package's, or its own. */
static int open_archive(struct archive* a, const char* name)
{
    char path[INSTALL_PATH];
    if(g_updates)
        install_path(&g_install, name, path);
    else
        snprintf(path, sizeof(path), "%s/%s", g_free ? HALAL_PACKAGE : HALAL_SANDBOX, name);
    int rc = archive_open(a, path);
    if(rc != 0)
        trace("%s cannot be read", path);
    return rc;
}

/* The address in that file, without its end of line, or what there is by
   default. */
static const char* address(const char* path, const char* usual)
{
    char* line = file_load(path, 400, NULL);
    if(line)
        line[strcspn(line, "\r\n")] = 0;
    if(!line || !line[0])
    {
        free(line);
        return usual;
    }
    trace("%s: %s", path, line);
    return line; /* for as long as the app runs */
}

static int open_shelf(void)
{
    struct shelf_setup setup = {.bundle = &g_catalog, .source = address(HALAL_SOURCE, SHELF_SOURCE), .releases = SHELF_RELEASES,
                                .roots = (const char*)ca_bundle, .roots_len = ca_bundle_size, .lang = "en",
                                .carried = g_free ? HALAL_PACKAGE "/" HALAL_CARRIED : NULL, .installer = g_free ? installer_ps4() : NULL};
    return shelf_open(&setup);
}

static int is_complete(void)
{
    struct stat st;
    return stat(HALAL_PACKAGE "/" HALAL_CARRIED "/list", &st) == 0;
}

/* The updates, and what a version that did not start left. */
static void set_updates(struct app_setup* setup)
{
    static const struct updates updates = {update_status, update_check, update_fetch, update_cancel, run_latest};
    static char gave_up[VERSION_BYTES];
    if(!g_updates)
        return;
    update_setup(&g_install, address(HALAL_RELEASES, UPDATE_RELEASES), (const char*)ca_bundle, ca_bundle_size);
    setup->updates = &updates;
    setup->gave_up = install_gave_up(&g_install, gave_up) ? gave_up : NULL;
}

/* What the last start stopped at, or NULL. */
static const char* stopped_at(void)
{
    char* what = g_free ? file_load(HALAL_START, 80, NULL) : NULL;
    if(what)
        trace("the last start stopped at: %s", what);
    return what; /* for as long as the app runs */
}

/* The app cannot go on: the console says why in its place. */
static int cannot(const char* what, int code)
{
    tell_console("Halal Station " HALAL_VERSION " cannot start: %s (0x%08x)", what, (unsigned)code);
    return -1;
}

static int start(void)
{
    trace_init("app", 1);
    int freetype = sceSysmoduleLoadModule(SYSMODULE_FREETYPE);
    g_free = jailbreak() == 0;
    mkdir(HALAL_HOME, 0777);
    trace_console();
    crash_report_install("app");
    g_updates = g_free && install_open(&g_install) == 0;
    trace("version " HALAL_VERSION " (%d), jailbroken %d, FreeType module 0x%x, updates %s", HALAL_BUILD, g_free, (unsigned)freetype,
          g_updates ? "possible" : "not possible");
    if(!g_free)
        tell_console("Halal Station needs GoldHEN: without it, it can't install or start the apps.");
    const char* stopped = stopped_at();
    starting("controller");
    int circle = param(PARAM_ENTER_BUTTON, 1) != 1, pad = pad_init(circle);
    trace("controller 0x%x", (unsigned)pad);
    give_up_when_held();
    run_latest();
    if(g_updates && g_install.build != g_install.packed.build)
    {
        static char build[12];
        snprintf(build, sizeof(build), "%d", g_install.build);
        crash_note(HALAL_VERSIONS "/" INSTALL_CRASHED, build);
    }
    starting("files");
    int rc = open_archive(&g_art, HALAL_ART_FILE);
    rc = rc ? rc : open_archive(&g_catalog, HALAL_CATALOG_FILE);
    if(rc != 0)
        return cannot("its files can't be read", rc);
    starting("fonts");
    load_fonts();
    starting("video");
    rc = video_init();
    trace("video 0x%x", (unsigned)rc);
    if(rc != 0)
        return cannot("no video", rc);
    starting("catalog");
    if((rc = open_shelf()) != 0)
        return cannot("no catalog", rc);
    if(crew_start(HELPERS) != 0)
        trace("no helper: one thread draws the screen");
    starting("images");
    if((rc = gallery_open(&g_art, room_for_images())) != 0)
        return cannot("no memory for the images", rc);
    hints_confirm_with_circle(circle);
    g_zone = param(PARAM_TIME_ZONE, 0) + (param(PARAM_SUMMER_TIME, 0) ? 60 : 0);
    struct app_setup setup = {.state = g_free ? HALAL_STATE : NULL, .console_lang = param(PARAM_LANG, 1), .carried = g_free && is_complete(),
                              .now = clock_now_ms()};
    setup.stopped = stopped;
    set_updates(&setup);
    starting("screen");
    return app_init(&g_app, &setup) == 0 ? 0 : cannot("no memory for the screen", 0);
}

/* A version proves itself by lasting. */
static void prove(long long now, long long began)
{
    static int proved;
    if(proved > 1 || now - began < (proved ? LASTS_MS : WORKS_MS))
        return;
    if(!proved)
        starting("");
    if(!g_updates)
    {
        proved = 2;
        return;
    }
    if(proved++)
        install_lasts(&g_install);
    else
        install_works(&g_install);
}

int main(void)
{
    if(start() != 0)
        return 1;
    trace("%d apps, theme %s, language %s", shelf_catalog()->napps, themes[theme_used()].id, i18n_langs[i18n_in_use()].code);
    long long began = clock_now_ms(), last = began, focus_at = 0;
    int background = 0, first = 1;
    for(;;)
    {
        long long now = clock_now_ms();
        if(now >= focus_at)
        {
            int behind = in_background();
            if(background && !behind)
            {
                struct input meanwhile;
                pad_read(&meanwhile, now); /* was not for the app */
                app_back(&g_app);
            }
            background = behind;
            focus_at = now + FOCUS_CHECK_MS;
        }
        if(background)
        {
            if(shelf_busy())
                keep_awake(&(struct input){0}, now);
            sceKernelUsleep(BACKGROUND_US);
            last = clock_now_ms();
            continue;
        }
        struct input in;
        pad_read(&in, now);
        in.now = now;
        in.dt = (float)(now - last) / 1000.0f;
        in.dt = in.dt > FRAME_MAX ? FRAME_MAX : in.dt;
        last = now;
        keep_awake(&in, now);
        int moved = app_frame(&g_app, &in);
        prove(now, began);
        light_up();
        if(first && !app_ready(&g_app))
        {
            sceKernelUsleep(IDLE_US); /* the console's own picture stays until then */
            continue;
        }
        if(moved || first)
            present();
        else
            sceKernelUsleep(IDLE_US);
        if(first)
            sceSystemServiceHideSplashScreen();
        first = 0;
    }
}
