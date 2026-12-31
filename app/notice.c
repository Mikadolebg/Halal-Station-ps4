#include "notice.h"

#include <stdio.h>
#include <string.h>

#include "i18n.h"
#include "shelf.h"
#include "ui.h"
#include "version.h"

#define RESTART_MS 1600 /* the time to read that it starts again */

enum act
{
    ACT_FETCH = 1,
    ACT_CANCEL,
    ACT_CLOSE,
    ACT_APPS,
    ACT_REMOVE
};

void notice_init(struct notice* n, struct state* state, const struct updates* updates, const char* gave_up)
{
    memset(n, 0, sizeof(*n));
    n->state = state;
    n->updates = updates;
    n->first = !state->known;
    if(gave_up)
        snprintf(n->gave_up, sizeof(n->gave_up), "%s", gave_up);
}

static struct update_status status_of(const struct notice* n)
{
    struct update_status none = {0};
    return n->updates ? n->updates->status() : none;
}

int notice_open(const struct notice* n)
{
    return n->dialog.open;
}

void notice_ask(struct notice* n, int kind, int app, unsigned code, long long now)
{
    if(n->dialog.open)
        return;
    n->kind = kind;
    n->app = app;
    n->code = code;
    dialog_open(&n->dialog, now);
}

/* The apps that can be brought up to date: how many, the names of the
   first ones, and what they weigh. */
static int later_apps(char* names, size_t cap, uint64_t* bytes, int all)
{
    const struct catalog* cat = shelf_catalog();
    int n = 0;
    size_t used = 0;
    *bytes = 0;
    if(names)
        names[0] = 0;
    for(int i = 0; i < cat->napps; i++)
    {
        struct shelf_app s;
        shelf_look(i, &s);
        enum deed d = ui_deed(&cat->apps[i], &s);
        if(d != DEED_UPDATE && !(all && d == DEED_INSTALL))
            continue;
        *bytes += s.offer.size;
        if(names && used < cap)
            used += (size_t)snprintf(names + used, cap - used, "%s%s %s", n ? ", " : "", cat->apps[i].name, s.offer.version);
        n++;
    }
    return n;
}

void notice_look(struct notice* n, int free, long long now)
{
    struct update_status s = status_of(n);
    if(n->dialog.open)
    {
        if(n->kind != NOTICE_STATION)
            return;
        /* One said yes: there is nothing more to ask. */
        if(s.state == UPDATE_READY && !n->restart_at)
            n->restart_at = now + RESTART_MS;
        if(s.state == UPDATE_IDLE || s.state == UPDATE_NONE)
            dialog_close(&n->dialog);
        return;
    }
    if(n->gave_up[0])
    {
        if(free)
            notice_ask(n, NOTICE_BACK, 0, 0, now);
        return;
    }
    int found = s.state == UPDATE_FOUND || (s.state == UPDATE_FAILED && s.why == UPDATE_PACKAGE);
    if(found && !n->put_off && (s.asked || (free && !n->first && !n->state->quiet_station)))
    {
        notice_ask(n, NOTICE_STATION, 0, 0, now);
        return;
    }
    uint64_t bytes;
    if(free && !n->first && !n->apps_put_off && !n->state->quiet_apps && shelf_news() == NEWS_FRESH && later_apps(NULL, 0, &bytes, 0))
        notice_ask(n, NOTICE_APPS, 0, 0, now);
}

/* ------------------------------------------------------------------ */

static void put(struct dialog_words* w, const char* label, int act)
{
    w->buttons[w->nbuttons].label = T(label);
    w->buttons[w->nbuttons++].act = act;
}

static void station_words(const struct notice* n, struct dialog_words* w)
{
    struct update_status s = status_of(n);
    char all[32], done[32];
    ui_size(s.bytes, all, sizeof(all));
    ui_size(s.done, done, sizeof(done));
    w->title = T("update.title_found");
    if(s.state == UPDATE_FOUND || (s.state == UPDATE_FAILED && s.why == UPDATE_PACKAGE))
    {
        w->tick = T("update.quiet");
        w->tick_what = T("update.quiet_what");
        w->ticked = n->state->quiet_station;
    }
    switch(s.state)
    {
    case UPDATE_LOADING:
        w->title = T("update.title_loading");
        snprintf(w->text, sizeof(w->text), T("update.progress"), s.version, done, all);
        put(w, "app.cancel", ACT_CANCEL);
        w->bar = 1;
        w->part = s.bytes ? (float)((double)s.done / (double)s.bytes) : 0;
        break;
    case UPDATE_READY:
        w->title = T("update.title_restarting");
        snprintf(w->text, sizeof(w->text), "%s", T("update.restarting"));
        w->bar = 1;
        w->part = 1;
        break;
    case UPDATE_FAILED:
        if(s.why == UPDATE_PACKAGE)
            snprintf(w->text, sizeof(w->text), T("update.package"), s.version);
        else
        {
            w->title = T("update.title_failed");
            snprintf(w->text, sizeof(w->text), "%s", T(s.why == UPDATE_DISK ? "trouble.disk" : s.why == UPDATE_DAMAGED ? "trouble.damaged" : "trouble.no_answer"));
            put(w, "app.again", ACT_FETCH);
        }
        put(w, "notice.close", ACT_CLOSE);
        break;
    default:
        if(s.bytes)
            snprintf(w->text, sizeof(w->text), T("update.found"), s.version, all);
        else
            snprintf(w->text, sizeof(w->text), T("update.found_here"), s.version);
        put(w, "update.yes", ACT_FETCH);
        put(w, "notice.later", ACT_CLOSE);
        break;
    }
}

static struct dialog_words words_of(const struct notice* n)
{
    struct dialog_words w = {0};
    const struct catalog* cat = shelf_catalog();
    const char* name = n->app < cat->napps ? cat->apps[n->app].name : "";
    char names[400], size[32];
    uint64_t bytes;
    switch(n->kind)
    {
    case NOTICE_BACK:
        w.title = T("update.title_back");
        snprintf(w.text, sizeof(w.text), T("update.back"), n->gave_up);
        put(&w, "notice.close", ACT_CLOSE);
        break;
    case NOTICE_LOST:
        w.title = T("update.title_restarting");
        snprintf(w.text, sizeof(w.text), "%s", T("update.by_hand"));
        put(&w, "notice.close", ACT_CLOSE);
        break;
    case NOTICE_APPS:
    case NOTICE_ALL:
        later_apps(names, sizeof(names), &bytes, n->kind == NOTICE_ALL);
        ui_size(bytes, size, sizeof(size));
        w.title = T(n->kind == NOTICE_ALL ? "all.title" : "apps.title");
        snprintf(w.text, sizeof(w.text), T(n->kind == NOTICE_ALL ? "all.what" : "apps.what"), names, size);
        put(&w, n->kind == NOTICE_ALL ? "all.yes" : "apps.yes", ACT_APPS);
        put(&w, "notice.later", ACT_CLOSE);
        if(n->kind == NOTICE_APPS)
        {
            w.tick = T("apps.quiet");
            w.tick_what = T("update.quiet_what");
            w.ticked = n->state->quiet_apps;
        }
        break;
    case NOTICE_REMOVE:
        snprintf(w.text, sizeof(w.text), T("remove.what"), name);
        w.title = T("remove.title");
        put(&w, "remove.no", ACT_CLOSE);
        put(&w, "remove.yes", ACT_REMOVE);
        break;
    case NOTICE_REFUSED:
        w.title = T("open.title");
        snprintf(w.text, sizeof(w.text), T("open.what"), name, n->code);
        put(&w, "notice.close", ACT_CLOSE);
        break;
    default: station_words(n, &w); break;
    }
    return w;
}

static void bring_apps(int all)
{
    const struct catalog* cat = shelf_catalog();
    for(int i = 0; i < cat->napps; i++)
    {
        struct shelf_app s;
        shelf_look(i, &s);
        enum deed d = ui_deed(&cat->apps[i], &s);
        if(d == DEED_UPDATE || (all && d == DEED_INSTALL))
            shelf_install(i);
    }
}

static void act(struct notice* n, int what)
{
    switch(what)
    {
    case ACT_FETCH: n->updates->fetch(); return;
    case ACT_CANCEL: n->updates->cancel(); return;
    case DIALOG_TICK:
        if(n->kind == NOTICE_APPS)
            n->state->quiet_apps = !n->state->quiet_apps;
        else
            n->state->quiet_station = !n->state->quiet_station;
        state_save(n->state);
        return;
    case ACT_APPS: bring_apps(n->kind == NOTICE_ALL); break;
    case ACT_REMOVE: shelf_remove(n->app); break;
    default: break;
    }
    if(n->kind == NOTICE_BACK)
        n->gave_up[0] = 0;
    n->put_off |= n->kind == NOTICE_STATION;
    n->apps_put_off |= n->kind == NOTICE_APPS;
    dialog_close(&n->dialog);
}

void notice_input(struct notice* n, const struct input* in)
{
    struct dialog_words w = words_of(n);
    /* The circle never removes anything: the last button does what it
       says, and here it is not the one that goes back. */
    int back = 0;
    for(int i = 0; i < in->n; i++)
        back |= in->keys[i].key == KEY_CIRCLE && !in->keys[i].repeat;
    int what = n->kind == NOTICE_REMOVE && back ? ACT_CLOSE : dialog_input(&n->dialog, &w, in);
    if(what != DIALOG_NONE)
        act(n, what);
    if(!n->restart_at || in->now < n->restart_at)
        return;
    n->restart_at = 0;
    if(n->updates->restart() != 0 || status_of(n).state == UPDATE_READY)
        n->kind = NOTICE_LOST;
}

int notice_step(struct notice* n, float dt)
{
    struct update_status s = status_of(n);
    uint64_t drawn = (uint64_t)s.state << 56 ^ s.done;
    int moved = drawn != n->drawn; /* the settings tell it too */
    n->drawn = drawn;
    return dialog_step(&n->dialog, dt) | moved;
}

void notice_draw(struct notice* n, struct canvas* c)
{
    if(n->dialog.shown <= 0)
        return;
    struct dialog_words w = words_of(n);
    dialog_draw(&n->dialog, n->dialog.open ? &w : NULL, c);
}

void notice_told(const struct notice* n, char* out, size_t cap)
{
    struct update_status s = status_of(n);
    switch(s.state)
    {
    case UPDATE_CHECKING: snprintf(out, cap, "%s", T("update.checking")); break;
    case UPDATE_NONE: snprintf(out, cap, T("update.latest"), HALAL_VERSION); break;
    case UPDATE_FOUND:
    case UPDATE_LOADING:
    case UPDATE_READY: snprintf(out, cap, T("update.there"), s.version); break;
    case UPDATE_FAILED: snprintf(out, cap, "%s", s.why == UPDATE_PACKAGE ? s.version : T("trouble.no_answer")); break;
    default: snprintf(out, cap, "%s", HALAL_VERSION); break;
    }
}
