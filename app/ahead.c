/* What may be shown next, drawn out of sight while nothing moves. */
#include "app_parts.h"

#include "gallery.h"
#include "i18n.h"
#include "maker.h"
#include "plates.h"
#include "theme.h"

/* In the order one is likely to go there. */
enum rehearsal
{
    THE_HOME,
    THE_NEXT,     /* the home, on the app after this one, */
    THE_PREVIOUS, /* on the one before, */
    THE_NEXT_2,   /* and further on each side */
    THE_PREVIOUS_2,
    THE_PAGE,
    THE_MATES,
    THE_LOOKS,
    THE_MENU,
    THE_THEMES    /* and those after: each of the other themes, where one chooses them */
};

/* What it all depends on. */
static uint64_t key_of(const struct app* a)
{
    uint64_t key = (uint64_t)theme_used() * 64 + (uint64_t)i18n_in_use();
    key = (key * CATALOG_APPS + (uint64_t)a->home.chosen) * (CATALOG_APPS + 1) + (uint64_t)shelf_catalog()->napps;
    return key * 2 + (a->view == VIEW_THEMES) + 1;
}

static void expect_plates(const struct app* a, int app)
{
    char recipe[RECIPE_MOST];
    for(int calm = 0; calm < 2; calm++)
    {
        app_plate(a, app, a->home.slide[app], calm, recipe);
        plates_expect(recipe);
    }
}

static void draw_home(struct app* a, int app)
{
    struct home h = a->home;
    if(app < 0 || app >= shelf_catalog()->napps)
        return;
    home_look_at(&h, app);
    h.risen = 1;
    expect_plates(a, app);
    home_draw(&h, &a->layer, 1);
}

static void draw_page(struct app* a)
{
    struct detail d;
    int app = a->home.chosen;
    detail_enter(&d, app, a->home.slide[app], home_picture_box());
    d.in = 1;
    detail_draw(&d, &a->layer);
}

static void draw_theme(struct app* a, int id)
{
    char recipe[RECIPE_MOST];
    int used = theme_used();
    theme_use(id);
    app_plate(a, a->home.chosen, a->home.slide[a->home.chosen], 1, recipe);
    plates_expect(recipe);
    chooser_draw(&a->chooser, &a->layer);
    theme_use(used);
}

/* The one of that number: 0 when there is none, and nothing after it. */
static int rehearse(struct app* a, int step)
{
    int near = step < THE_THEMES ? -1 : a->view == VIEW_THEMES ? chooser_near(&a->chooser, step - THE_THEMES) : -1;
    switch(step)
    {
    case THE_HOME: draw_home(a, a->home.chosen); break;
    case THE_NEXT: draw_home(a, a->home.chosen + 1); break;
    case THE_PREVIOUS: draw_home(a, a->home.chosen - 1); break;
    case THE_NEXT_2: draw_home(a, a->home.chosen + 2); break;
    case THE_PREVIOUS_2: draw_home(a, a->home.chosen - 2); break;
    case THE_PAGE: draw_page(a); break;
    case THE_MATES: mates_draw(&a->mates, &a->layer); break;
    case THE_LOOKS:
        chooser_draw(&a->chooser, &a->layer);
        chooser_draw_looks(&a->chooser, &a->layer);
        break;
    case THE_MENU: menu_draw(&a->menu, &a->notice, &a->layer); break;
    default:
        if(near >= 0)
            draw_theme(a, near);
        return step < THE_THEMES + 2 * THEME_COUNT;
    }
    return 1;
}

static void draw_step(struct app* a)
{
    gallery_ahead(1);
    a->ahead_step = rehearse(a, a->ahead_step) ? a->ahead_step + 1 : -1;
    gallery_ahead(0);
}

void ahead_begin(struct app* a)
{
    a->ahead = key_of(a);
    for(a->ahead_step = 0; a->ahead_step >= 0 && a->ahead_step <= THE_PAGE;)
        draw_step(a);
}

void ahead_draw(struct app* a)
{
    uint64_t key = key_of(a);
    if(a->ahead != key)
    {
        a->ahead = key;
        a->ahead_step = 0;
        gallery_forget();
    }
    if(a->ahead_step >= THE_PAGE && gallery_full())
        a->ahead_step = -1;
    if(a->ahead_step >= 0 && gallery_idle())
        draw_step(a);
}
