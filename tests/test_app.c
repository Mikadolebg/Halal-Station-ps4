/* The app under the controller, without the console: every screen, and all
   that can be done there. TEST ROOT GEN, as build/build.sh runs it. */
#include "app_bench.h"

static void test_views(void)
{
    begin(NULL);
    CHECK(strcmp(i18n_langs[i18n_in_use()].code, "fr") == 0);
    wait_ms(3200); /* it is there, and has settled */
    draw();
    for(int i = 1; i <= VIEW_COUNT; i++)
    {
        press(KEY_R1);
        CHECK_EQ_INT(g.view, i % VIEW_COUNT);
        draw();
    }
    press(KEY_L1);
    CHECK_EQ_INT(g.view, VIEW_MENU);
    press(KEY_CIRCLE);
    CHECK_EQ_INT(g.view, VIEW_HOME);
    press(KEY_OPTIONS);
    CHECK_EQ_INT(g.view, VIEW_MENU);
    press(KEY_OPTIONS);
    CHECK_EQ_INT(g.view, VIEW_HOME);
}

static void test_app_page(void)
{
    begin(NULL);
    int n = shelf_catalog()->napps;
    for(int i = 0; i < n + 2; i++)
        press(KEY_RIGHT);
    CHECK_EQ_INT(g.home.chosen, n - 1);
    for(int i = 0; i < n + 2; i++)
        press(KEY_LEFT);
    CHECK_EQ_INT(g.home.chosen, 0);
    press(KEY_SQUARE);
    CHECK(g.detail.open && detail_covers(&g.detail));
    draw();
    for(int i = 0; i < CATALOG_SCREENS + 2; i++)
        press(KEY_RIGHT);
    CHECK_EQ_INT(g.detail.screen, shelf_catalog()->apps[0].nscreens - 1);
    for(int i = 0; i < 30; i++)
        frame(&(struct input){.right = {0, 1}});
    draw();
    CHECK(g.detail.goal >= 0);
    press(KEY_CIRCLE);
    CHECK(!g.detail.open && g.detail.in <= 0);
    /* Half-way in, and out again. */
    frame(&(struct input){.keys = {{.key = KEY_SQUARE}}, .n = 1});
    wait_ms(120);
    draw();
    CHECK(g.detail.in > 0 && g.detail.in < 1);
    press(KEY_CIRCLE);
    CHECK(g.detail.in <= 0);
    /* From inside, to its companions, then to another part. */
    press(KEY_SQUARE);
    press(KEY_SQUARE);
    CHECK(!g.detail.open && g.view == VIEW_MATES);
    press(KEY_CIRCLE);
    press(KEY_SQUARE);
    press(KEY_R1);
    CHECK(!g.detail.open && g.view == VIEW_MATES);
    press(KEY_CIRCLE);
}

static void test_deeds(void)
{
    struct shelf_app s;
    put_app("QRAN00001", "01.10");
    shelf_scan();
    begin(NULL);
    wait_ms(3200); /* it is there, and has settled */
    shelf_look(0, &s);
    CHECK(s.here && s.build == 110);
    g_opened = 0;
    press(KEY_CROSS);
    CHECK_EQ_INT(g_opened, 1);
    CHECK(!notice_open(&g.notice));
    g_open_refused = 1;
    press(KEY_CROSS);
    CHECK(notice_open(&g.notice) && g.notice.kind == NOTICE_REFUSED);
    draw();
    press(KEY_CROSS);
    CHECK(!notice_open(&g.notice));
    /* The circle, then the button in front, keep it; only the other one
       removes it. */
    press(KEY_SQUARE);
    press(KEY_TRIANGLE);
    CHECK(notice_open(&g.notice) && g.notice.kind == NOTICE_REMOVE);
    draw();
    press(KEY_CIRCLE);
    CHECK(!notice_open(&g.notice) && g.detail.open);
    press(KEY_TRIANGLE);
    press(KEY_CROSS);
    CHECK(!notice_open(&g.notice));
    shelf_look(0, &s);
    CHECK(s.here && s.task == TASK_NONE);
    press(KEY_TRIANGLE);
    press(KEY_RIGHT);
    press(KEY_CROSS);
    for(int i = 0; i < 400 && s.here; i++)
    {
        usleep(5000);
        wait_ms(16);
        shelf_look(0, &s);
    }
    CHECK(!s.here);
    press(KEY_CIRCLE);
}

static void test_new_apps(void)
{
    struct shelf_app s;
    put_app("QRAN00001", "01.00");
    shelf_scan();
    begin(NULL);
    pthread_mutex_lock(&g_shelf.lock);
    g_shelf.news = NEWS_FRESH;
    pthread_mutex_unlock(&g_shelf.lock);
    wait_ms(3200); /* it is there, and has settled */
    shelf_look(0, &s);
    CHECK(s.newer);
    CHECK(notice_open(&g.notice) && g.notice.kind == NOTICE_APPS);
    draw();
    press(KEY_DOWN);
    press(KEY_CROSS); /* no more of that */
    CHECK(g.state.quiet_apps && notice_open(&g.notice));
    press(KEY_CIRCLE);
    CHECK(!notice_open(&g.notice));
    begin(NULL);
    wait_ms(3200); /* it is there, and has settled */
    CHECK(g.state.quiet_apps && !notice_open(&g.notice));
    g.state.quiet_apps = 0;
    state_save(&g.state);
    pthread_mutex_lock(&g_shelf.lock);
    g_shelf.news = NEWS_NONE;
    pthread_mutex_unlock(&g_shelf.lock);
}

/* Nothing moves, and nothing is drawn; what an update finds is told in the
   settings all the same. */
static void test_at_rest(void)
{
    begin(NULL);
    press(KEY_OPTIONS);
    wait_ms(3200); /* it is there, and has settled */
    draw();
    wait_ms(3200); /* it is there, and has settled */
    draw();
    struct input none = {.now = g_now += 16, .dt = 0.016f};
    CHECK_EQ_INT(app_frame(&g, &none), 0);
    g_update.state = UPDATE_NONE;
    none.now = g_now += 16;
    CHECK(app_frame(&g, &none));
}

static void test_update(void)
{
    begin("0.9.5");
    wait_ms(3200); /* it is there, and has settled */
    CHECK(notice_open(&g.notice) && g.notice.kind == NOTICE_BACK);
    draw();
    press(KEY_CROSS);
    CHECK(!notice_open(&g.notice));
    g_update = (struct update_status){.state = UPDATE_FOUND, .version = "0.9.6", .bytes = 1000000};
    wait_ms(600);
    CHECK(notice_open(&g.notice) && g.notice.kind == NOTICE_STATION);
    g_fetched = g_restarted = 0;
    press(KEY_CROSS);
    CHECK_EQ_INT(g_fetched, 1);
    draw();
    press(KEY_CROSS); /* cancel */
    CHECK_EQ_INT(g_update.state, UPDATE_FOUND);
    press(KEY_CROSS);
    g_update.state = UPDATE_READY;
    wait_ms(2500);
    CHECK_EQ_INT(g_restarted, 1);
    CHECK_EQ_INT(g.notice.kind, NOTICE_LOST); /* it came back: the console did not start it */
    draw();
    press(KEY_CROSS);
    /* Later is later: not twice in the same evening. */
    begin(NULL);
    g_update = (struct update_status){.state = UPDATE_FOUND, .version = "0.9.6", .bytes = 1000000};
    wait_ms(3200); /* it is there, and has settled */
    CHECK(notice_open(&g.notice));
    press(KEY_CIRCLE);
    wait_ms(3200); /* it is there, and has settled */
    CHECK(!notice_open(&g.notice));
}

static void test_settings(void)
{
    begin(NULL);
    press(KEY_OPTIONS);
    for(size_t i = 0; i < i18n_lang_count; i++)
    {
        press(KEY_RIGHT);
        draw();
    }
    CHECK(strcmp(i18n_langs[i18n_in_use()].code, "fr") == 0);
    press(KEY_RIGHT);
    press(KEY_L1);
    CHECK_EQ_INT(g.view, VIEW_THEMES);
    for(int i = 0; i < THEME_COUNT; i++)
    {
        press(KEY_RIGHT);
        draw();
    }
    wait_ms(1200);
    CHECK_EQ_INT(theme_used(), THEME_COUNT - 1);
    /* They are there the next time. */
    int lang = i18n_in_use();
    begin(NULL);
    CHECK_EQ_INT(i18n_in_use(), lang);
    CHECK_EQ_INT(theme_used(), THEME_COUNT - 1);
    CHECK_EQ_INT(g.state.calm, 0);
}

/* The pictures of an app follow each other while nothing is done, and not
   when nothing is to move. */
static void test_slides(void)
{
    begin(NULL);
    snprintf(g.state.theme, sizeof(g.state.theme), "day"); /* it shows some */
    state_save(&g.state);
    begin(NULL);
    wait_ms(1000);
    draw();
    wait_ms(12000);
    CHECK_EQ_INT(g.home.slide[0], 1);
    CHECK_EQ_INT(g.home.chosen, 0);
    g.state.calm = 1;
    wait_ms(12000);
    CHECK_EQ_INT(g.home.slide[0], 1);
    g.state.calm = 0;
}

/* A theme takes the place of another before that one has settled; the
   themes of the first versions are gone. */
static void test_themes(void)
{
    struct app_setup setup = {.state = HALAL_STATE, .console_lang = 1, .now = g_now};
    begin(NULL);
    snprintf(g.state.theme, sizeof(g.state.theme), "madinah");
    CHECK_EQ_INT(state_save(&g.state), 0);
    begin(NULL);
    CHECK_EQ_INT(theme_used(), THEME_DAY);
    press(KEY_R1);
    press(KEY_R1);
    CHECK_EQ_INT(g.view, VIEW_THEMES);
    for(int i = 0; i < 2 * THEME_COUNT; i++)
    {
        frame(&(struct input){.keys = {{.key = i % 5 == 4 ? KEY_DOWN : i % 7 == 6 ? KEY_UP : KEY_RIGHT}}, .n = 1});
        wait_ms(48);
        draw();
    }
    CHECK_EQ_INT(theme_used(), g.chooser.chosen);
    for(int i = 0; i < 100 && g.opened < 1; i++)
    {
        wait_ms(48);
        draw();
    }
    CHECK(g.opened >= 1);
    /* After a start that did not end, what was chosen is left aside. */
    app_free(&g);
    setup.stopped = "video";
    CHECK_EQ_INT(app_init(&g, &setup), 0);
    CHECK_EQ_INT(theme_used(), THEME_DAY);
    press(KEY_OPTIONS);
    draw();
}

/* A catalog takes the place of another while something is open. */
static void show_catalog(const char* date, const char* first, const char* second)
{
    char text[1024];
    int n = snprintf(text, sizeof(text), "{\"format\":\"halal-station/1\",\"date\":\"%s\",\"apps\":[%s%s%s]}", date, first, *second ? "," : "", second);
    pthread_mutex_lock(&g_shelf.lock);
    free(g_shelf.next);
    g_shelf.next = strdup(text);
    g_shelf.next_len = (size_t)n;
    pthread_mutex_unlock(&g_shelf.lock);
    wait_ms(64);
}

static void test_another_catalog(void)
{
    static const char quran[] = "{\"id\":\"quran\",\"title_id\":\"QRAN00001\",\"repo\":\"a/b\",\"name\":\"Quran\",\"screens\":[{\"image\":\"a.webp\"}]}";
    static const char other[] = "{\"id\":\"a\",\"title_id\":\"ABCD00001\",\"repo\":\"a/b\",\"name\":\"A\"}";
    put_app("QRAN00001", "01.10");
    shelf_scan();
    begin(NULL);
    wait_ms(3200); /* it is there, and has settled */
    press(KEY_SQUARE);
    for(int i = 0; i < 5; i++)
        press(KEY_RIGHT);
    press(KEY_TRIANGLE);
    CHECK(notice_open(&g.notice) && g.detail.screen == 5);
    show_catalog("2030-01-01", other, quran);
    CHECK(shelf_catalog()->napps == 2 && g.home.chosen == 1 && g.detail.app == 1 && g.detail.screen == 0 && g.notice.app == 1);
    CHECK(notice_open(&g.notice));
    draw();
    show_catalog("2030-01-02", other, "");
    CHECK(shelf_catalog()->napps == 1 && !g.detail.open && !notice_open(&g.notice) && g.home.chosen == 0);
    draw();
    wait_ms(500);
    draw();
}

int main(int argc, char** argv)
{
    if(argc < 3)
        return 2;
    bench_open(argv[2], ROOMY);
    test_views();
    test_app_page();
    test_deeds();
    test_new_apps();
    test_at_rest();
    test_update();
    test_settings();
    test_slides();
    test_themes();
    test_another_catalog();
    bench_close();
    return check_report("test_app");
}
