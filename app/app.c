#include "app_parts.h"

#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "bulk.h"
#include "font.h"
#include "gallery.h"
#include "i18n.h"
#include "maker.h"
#include "plates.h"
#include "theme.h"
#include "trace.h"
#include "ui.h"

#define PASS_S     0.55f /* from a background to the next, */
#define CALM_S     0.24f /* and to or from the calm ones, which go behind words */
#define OPEN_S     0.45f /* from a theme to the next, */
#define REST_S     0.13f /* once one stops there */
#define WAIT_S     2.5f  /* what does not come is done without */
#define HOLD_S     0.7f  /* the same, from a view to another */
#define TOAST_MS   3800
#define FLOW_MS    32    /* from an image of a background that moves by itself to the next, */
#define ALONE_MS   (5 * 60 * 1000) /* until nobody has touched anything for that long */
#define SETTLE_MS  1500  /* the first screen is there that long before anything is asked */

/* From a view to the next. */
#define LEAVE_S    0.11f
#define COME_S     0.36f
#define CROSS_S    0.42f /* where they do not fade */
#define FAR        96    /* pixels */

static const float kFingerStep[2] = {300, 190}; /* pixels of the touch pad for an arrow */

static void use_language(struct app* a, int console_lang)
{
    static int console = -1;
    if(console_lang >= 0)
        console = console_lang;
    i18n_use(i18n_from_sony(a->state.lang >= 0 ? a->state.lang : console));
    font_prefer(i18n_langs[i18n_in_use()].code);
    shelf_language(i18n_langs[i18n_in_use()].code);
}

static struct canvas new_canvas(void)
{
    return (struct canvas){bulk_get((size_t)SCREEN_W * SCREEN_H * 4), SCREEN_W, SCREEN_H, SCREEN_W};
}

/* The layer: what is on its way in or out is drawn there beside its place. */
static int new_layer(struct app* a)
{
    int wide = SCREEN_W + 2 * FAR;
    a->layer_px = bulk_get((size_t)wide * SCREEN_H * 4);
    if(a->layer_px)
        a->layer = (struct canvas){a->layer_px + FAR, SCREEN_W, SCREEN_H, wide};
    return a->layer_px ? 0 : -1;
}

void app_free(struct app* a)
{
    bulk_free(a->still.px);
    bulk_free(a->layer_px);
    bulk_free(a->old.px);
    bulk_free(a->over.px);
    a->still.px = a->layer_px = a->layer.px = a->old.px = a->over.px = NULL;
    plates_close();
}

int app_init(struct app* a, const struct app_setup* setup)
{
    memset(a, 0, sizeof(*a));
    a->still = new_canvas();
    a->old = new_canvas();
    a->over = new_canvas();
    int layer = new_layer(a);
    state_load(&a->state, setup->stopped ? NULL : setup->state);
    a->state.path = setup->state;
    int theme = theme_find(a->state.theme);
    theme_use(theme);
    int plates = plates_open();
    use_language(a, setup->console_lang);
    a->updates = setup->updates;
    a->opened = 1;
    a->turn = (struct turn){.from = -1, .side = 1, .came = 1};
    home_init(&a->home);
    mates_init(&a->mates);
    chooser_init(&a->chooser, theme);
    menu_init(&a->menu, &a->state, setup->carried, setup->stopped);
    notice_init(&a->notice, &a->state, setup->updates, setup->gave_up);
    a->moved = 1;
    if(!a->state.known) /* the next time is not the first */
        state_save(&a->state);
    return plates == 0 && layer == 0 && a->still.px && a->old.px && a->over.px ? 0 : -1;
}

int app_ready(const struct app* a)
{
    return a->begun;
}

void app_back(struct app* a)
{
    a->touched = 0; /* somebody is there */
    shelf_scan();
}

static void say(struct app* a, const char* text, long long now)
{
    snprintf(a->toast, sizeof(a->toast), "%s", text);
    a->toast_until = now + TOAST_MS;
}

/* ------------------------------------------------------------------ */
/* Keys                                                                */

static void do_deed(struct app* a, int app, long long now)
{
    const struct catalog* cat = shelf_catalog();
    struct shelf_app s;
    unsigned code;
    if(app >= cat->napps)
        return;
    shelf_look(app, &s);
    switch(ui_deed(&cat->apps[app], &s))
    {
    case DEED_INSTALL:
    case DEED_UPDATE: shelf_install(app); break;
    case DEED_CANCEL: shelf_cancel(app); break;
    case DEED_OPEN:
        if(shelf_start(app, &code) != 0)
            notice_ask(&a->notice, NOTICE_REFUSED, app, code, now);
        break;
    default: break;
    }
}

static void look_for_new(struct app* a)
{
    shelf_refresh(1);
    if(a->updates)
        a->updates->check(1);
}

int turn_done(const struct turn* t)
{
    return t->from < 0 && t->came >= 1;
}

float turn_at(const struct turn* t)
{
    float left = 1 - t->came;
    return (float)t->side * FAR * left * left * left;
}

float turn_part(const struct turn* t)
{
    return ui_ease(t->came * 1.3f);
}

/* What the screen shows now stays while the other theme gets ready, then
   gives way to it, wherever that change is when it comes. */
static void change_theme(struct app* a, int id)
{
    screen_keep(a);
    a->turn = (struct turn){.from = -1, .side = 1, .came = 1};
    a->opened = a->waited = 0;
    theme_use(id);
    gallery_forget();
    snprintf(a->state.theme, sizeof(a->state.theme), "%s", theme.id);
    state_save(&a->state);
}

static void show_at_once(struct app* a, int view)
{
    a->turn = (struct turn){.from = -1, .side = 1, .came = 1};
    a->detail.open = 0;
    a->detail.in = 0;
    a->view = view;
}

/* side: where the new one comes from. */
static void go_to(struct app* a, int view, int side)
{
    struct turn* t = &a->turn;
    if(view == a->view)
        return;
    int looks = screen_looks_apart(a); /* what is kept is without them */
    if(a->chooser.chosen != theme_used())
        change_theme(a, a->chooser.chosen);
    if(a->opened < 1) /* the other theme comes with that view */
    {
        screen_keep(a);
        if(looks)
            chooser_draw_looks(&a->chooser, &a->old);
        a->opened = a->waited = 0;
        show_at_once(a, view);
        return;
    }
    if(theme.passage != PASSAGE_FADE)
    {
        screen_keep_view(a);
        t->from = -1;
    }
    else if(t->from < 0) /* what was going away already goes on */
    {
        int inside = a->detail.open && a->detail.in > 0.5f;
        t->at = turn_at(t);
        t->part = turn_part(t);
        t->from = inside ? VIEW_APP : a->view;
        t->app = a->detail;
        t->app.in = 1;
        t->gone = 0;
    }
    t->came = t->held = 0;
    t->side = side;
    a->detail.open = 0;
    a->detail.in = 0;
    a->view = view;
}

static int side_of(const struct app* a, int view)
{
    return view > a->view ? 1 : -1;
}

static int step_turn(struct app* a, float dt, int calm)
{
    struct turn* t = &a->turn;
    if(turn_done(t))
        return 0;
    if(t->from >= 0)
    {
        t->gone += calm ? 1 : dt / LEAVE_S;
        t->from = t->gone >= 1 ? -1 : t->from;
    }
    if(t->from >= 0)
        return 1;
    /* Nothing is laid over the picture of an app: it goes first. */
    int covered = a->view != VIEW_HOME && !plates_ready();
    if(t->came <= 0 && t->held < HOLD_S && (covered || !screen_ready(a)))
    {
        t->held += dt;
        return 1;
    }
    t->came += calm ? 1 : dt / (theme.passage == PASSAGE_FADE ? COME_S : CROSS_S);
    t->came = t->came > 1 ? 1 : t->came;
    return 1;
}

/* The theme the cursor stops at is taken; those it goes past are not. */
static int step_theme(struct app* a, float dt, int calm)
{
    if(a->chooser.chosen != theme_used())
    {
        a->rest -= dt;
        if(a->rest <= 0 && turn_done(&a->turn))
            change_theme(a, a->chooser.chosen);
        return 1;
    }
    if(a->opened >= 1)
        return 0;
    if((a->waited > 0 && plates_ready() && !gallery_missing()) || a->waited > WAIT_S)
        a->opened = calm || a->opened + dt / OPEN_S > 1 ? 1 : a->opened + dt / OPEN_S;
    a->waited += dt;
    return 1;
}

static void press_view(struct app* a, const struct press* p, long long now)
{
    switch(a->view)
    {
    case VIEW_HOME:
        switch(home_press(&a->home, p))
        {
        case HOME_DEED: do_deed(a, a->home.chosen, now); break;
        case HOME_ENTER:
            detail_enter(&a->detail, a->home.chosen, a->home.slide[a->home.chosen], home_picture_box());
            break;
        case HOME_ALL:
            if(home_missing())
                notice_ask(&a->notice, NOTICE_ALL, 0, 0, now);
            break;
        default: break;
        }
        break;
    case VIEW_MATES: mates_press(&a->mates, p); break;
    case VIEW_THEMES:
        if(chooser_press(&a->chooser, p))
            a->rest = REST_S;
        break;
    default:
        switch(menu_press(&a->menu, p))
        {
        case MENU_CHANGED:
            use_language(a, -1);
            state_save(&a->state);
            break;
        case MENU_LOOK: look_for_new(a); break;
        default: break;
        }
        break;
    }
}

static void press(struct app* a, const struct press* p, long long now)
{
    int turns = p->key == KEY_L1 || p->key == KEY_R1 || p->key == KEY_OPTIONS; /* to another part of the station */
    if(a->detail.open && !turns)
    {
        switch(detail_press(&a->detail, p))
        {
        case DETAIL_DEED: do_deed(a, a->detail.app, now); break;
        case DETAIL_REMOVE: notice_ask(&a->notice, NOTICE_REMOVE, a->detail.app, 0, now); break;
        case DETAIL_COMPANIONS:
            mates_choose(&a->mates, a->detail.app);
            go_to(a, VIEW_MATES, 1);
            break;
        default: break;
        }
        return;
    }
    if(p->key == KEY_L1 || p->key == KEY_R1)
        go_to(a, (a->view + (p->key == KEY_R1 ? 1 : VIEW_COUNT - 1)) % VIEW_COUNT, p->key == KEY_R1 ? 1 : -1);
    else if(p->key == KEY_OPTIONS)
    {
        int to = a->view == VIEW_MENU ? VIEW_HOME : VIEW_MENU;
        go_to(a, to, side_of(a, to));
    }
    else if(p->key == KEY_CIRCLE && !p->repeat)
        go_to(a, VIEW_HOME, -1);
    else
        press_view(a, p, now);
}

/* ------------------------------------------------------------------ */

/* Tells what the shelf has finished, once. */
static void hear_shelf(struct app* a, long long now)
{
    const struct catalog* cat = shelf_catalog();
    for(int i = 0; i < cat->napps; i++)
    {
        struct shelf_app s;
        char text[200];
        shelf_look(i, &s);
        if(s.task != TASK_DONE)
            continue;
        snprintf(text, sizeof(text), T("toast.installed"), cat->apps[i].name);
        say(a, text, now);
        shelf_seen(i);
    }
}

void app_plate(const struct app* a, int app, int slide, int calm, char* recipe)
{
    const struct catalog_app* it = &shelf_catalog()->apps[app];
    (void)a;
    plates_of_app(recipe, it->nscreens ? it->screens[slide % it->nscreens].image : NULL, it->color, app, calm);
}

/* The background that goes with what is shown, and those that may come
   next, made ahead. */
static void want_plate(struct app* a)
{
    char recipe[RECIPE_MOST];
    const struct catalog* cat = shelf_catalog();
    int i = a->home.chosen, calm = a->view != VIEW_HOME || a->detail.open || notice_open(&a->notice);
    if(!calm && a->turn.from >= 0) /* a picture comes back once no word is over its place */
        return;
    app_plate(a, i, a->home.slide[i], calm, recipe);
    plates_want(recipe, theme.passage, calm || a->calm ? CALM_S : PASS_S);
    a->calm = calm;
    if(a->state.calm || a->opened < 1)
        plates_at_once();
    if(calm)
        return;
    for(int k = i - 1; k <= i + 1; k += 2)
        if(k >= 0 && k < cat->napps)
        {
            app_plate(a, k, a->home.slide[k], 0, recipe);
            plates_expect(recipe);
        }
    app_plate(a, i, a->home.slide[i] + 1, 0, recipe);
    plates_expect(recipe);
}

/* The app comes up once all it begins with is there. */
static void step_start(struct app* a, long long now)
{
    if(a->begun)
        return;
    a->started = a->started ? a->started : now;
    a->begun = (screen_ready(a) && plates_ready()) || now - a->started > (long long)(WAIT_S * 1000);
    if(a->begun)
        ahead_begin(a);
}

/* The page of an app opens once its picture is there. */
static int step_detail(struct app* a, float stick, float dt, int calm)
{
    struct detail* d = &a->detail;
    if(d->open && d->in <= 0 && d->held < HOLD_S && !screen_ready(a))
    {
        d->held += dt;
        return 1;
    }
    return detail_step(d, stick, dt, calm);
}

static int step(struct app* a, const struct input* in)
{
    float dt = in->dt;
    int calm = a->state.calm;
    step_start(a, in->now);
    int moved = step_turn(a, dt, calm) | step_theme(a, dt, calm);
    if(calm)
        a->tab = (struct spring){(float)a->view, 0};
    moved |= ui_spring(&a->tab, (float)a->view, dt);
    if(a->begun)
        moved |= home_step(&a->home, dt, calm, a->view == VIEW_HOME && !a->detail.open && !notice_open(&a->notice) && plates_ready() && theme_used() != THEME_WAVES);
    if(a->view == VIEW_MATES)
        moved |= mates_step(&a->mates, dt, calm);
    if(a->view == VIEW_THEMES)
        moved |= chooser_step(&a->chooser, dt, calm);
    moved |= menu_step(&a->menu, dt, calm);
    moved |= step_detail(a, in->right[1], dt, calm);
    moved |= notice_step(&a->notice, dt);
    want_plate(a);
    moved |= plates_step(dt);
    return moved | ui_approach(&a->toast_shown, a->toast_until > in->now, dt * 0.7f);
}

/* All that is shown of the shelf, as a number. */
static uint64_t shelf_mark(void)
{
    uint64_t mark = (uint64_t)shelf_news();
    for(int i = 0; i < shelf_catalog()->napps; i++)
    {
        struct shelf_app s;
        shelf_look(i, &s);
        uint64_t one = (((((uint64_t)s.task * 8 + (uint64_t)s.trouble) * 2 + (uint64_t)s.here) * 1000 + (uint64_t)s.build) * 1000 + (uint64_t)s.offer.build) * 100000 +
                       s.done / 100000;
        mark = mark * 1099511628211u ^ one;
    }
    return mark;
}

/* The apps the screen is about, by what stays the same when a catalog takes
   the place of another. */
struct about
{
    char home[ARCHIVE_NAME], detail[ARCHIVE_NAME], notice[ARCHIVE_NAME];
};

static void note_app(int i, char out[ARCHIVE_NAME])
{
    const struct catalog* cat = shelf_catalog();
    snprintf(out, ARCHIVE_NAME, "%s", i >= 0 && i < cat->napps ? cat->apps[i].id : "");
}

/* Where it is now, or -1. */
static int find_app(const char* id)
{
    const struct catalog_app* found = catalog_find(shelf_catalog(), id);
    return found ? (int)(found - shelf_catalog()->apps) : -1;
}

static void follow_apps(struct app* a, const struct about* was)
{
    int home = find_app(was->home), detail = find_app(was->detail), notice = find_app(was->notice);
    home_moved(&a->home, home);
    a->mates.coded = -1;
    if(a->turn.from == VIEW_APP) /* the page that goes away was of another catalog */
        a->turn.from = -1;
    if(detail >= 0)
        detail_moved(&a->detail, detail);
    else
        a->detail.open = 0, a->detail.in = 0;
    if(notice >= 0)
        a->notice.app = notice;
    else if(a->notice.kind == NOTICE_REMOVE || a->notice.kind == NOTICE_REFUSED)
        dialog_close(&a->notice.dialog);
}

/* Something large goes from a place to another. */
static int in_passage(const struct app* a)
{
    return !turn_done(&a->turn) || a->opened < 1 || (a->detail.in > 0 && a->detail.in < 1) || a->home.at.speed != 0 || a->home.risen < 1 || !plates_ready();
}

/* Time passes for a background that moves by itself, thirty times a
   second: 1 when it is to be shown. It waits while something large moves,
   which has the console for itself, and rests when nobody is there. */
static int flow(struct app* a, const struct input* in)
{
    if(in->n || in->touching || !a->touched)
        a->touched = in->now;
    long long gone = in->now - a->flowed;
    if(!theme.live || a->state.calm || !a->begun || in->now - a->touched > ALONE_MS || in_passage(a) || (gone >= 0 && gone < FLOW_MS))
        return 0;
    plates_move(a->flowed && gone < 4 * FLOW_MS ? (float)gone / 1000.0f : FLOW_MS / 1000.0f);
    a->flowed = in->now;
    a->flows = 1;
    return 1;
}

int app_frame(struct app* a, const struct input* pressed)
{
    struct input in = *pressed;
    struct about was;
    note_app(a->home.chosen, was.home);
    note_app(a->detail.app, was.detail);
    note_app(a->notice.app, was.notice);
    int moved = shelf_step();
    if(moved == SHELF_CATALOG)
        follow_apps(a, &was);
    if(moved)
        gallery_retry();
    if(!a->refreshed && in.now && a->home.risen > 0.98f)
    {
        a->refreshed = 1;
        shelf_refresh(0);
        if(a->updates && !a->state.quiet_station)
            a->updates->check(0);
    }
    hear_shelf(a, in.now);
    if(!a->arrived && a->home.risen >= 1)
        a->arrived = in.now;
    int free = a->arrived && in.now - a->arrived > SETTLE_MS && a->view == VIEW_HOME && turn_done(&a->turn) && !a->detail.open;
    notice_look(&a->notice, free && !shelf_busy() && !in.n, in.now);
    finger_walk(&a->walk, &in, kFingerStep, 1.0f);
    if(notice_open(&a->notice))
        notice_input(&a->notice, &in);
    else
        for(int i = 0; i < in.n; i++)
            press(a, &in.keys[i], in.now);
    moved |= in.n > 0;
    moved |= step(a, &in);
    moved |= gallery_step(in.dt);
    int minute = clock_minutes();
    uint64_t shelf = shelf_mark();
    moved |= minute != a->minute || shelf != a->shelf;
    a->minute = minute;
    a->shelf = shelf;
    a->moved |= moved;
    if(!moved && a->begun)
        ahead_draw(a);
    return moved | flow(a, &in);
}
