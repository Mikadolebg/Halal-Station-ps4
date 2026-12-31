/* The app under a controller that does anything. TEST ROOT GEN. */
#include "app_bench.h"

#include <sys/stat.h>
#include <sys/wait.h>

/* Anything, in any order: nothing breaks, and the way home is always
   there. */
static void test_at_random(unsigned seed)
{
    static const enum key keys[] = {KEY_UP, KEY_DOWN, KEY_LEFT, KEY_RIGHT, KEY_CROSS, KEY_CIRCLE, KEY_SQUARE, KEY_TRIANGLE, KEY_L1, KEY_R1, KEY_OPTIONS, KEY_PAD};
    put_app("QRAN00001", "01.00");
    shelf_scan();
    begin(NULL);
    for(int i = 0; i < 2000; i++)
    {
        struct input in = {.right = {0, (float)(rand_r(&seed) % 3) - 1}};
        for(int k = rand_r(&seed) % 4; k < 2; k++)
            in.keys[in.n++] = (struct press){.key = keys[(size_t)rand_r(&seed) % (sizeof(keys) / sizeof(keys[0]))], .repeat = rand_r(&seed) % 3 == 0};
        if(rand_r(&seed) % 300 == 0)
            g_update = (struct update_status){.state = rand_r(&seed) % 7, .why = 1 + rand_r(&seed) % 4, .version = "1.0.0", .bytes = 5000, .done = 100};
        frame(&in);
        if(i % 60 == 0)
            draw();
        CHECK(g.view >= 0 && g.view < VIEW_COUNT && g.home.chosen >= 0 && g.home.chosen < shelf_catalog()->napps);
        CHECK(g.menu.row >= 0 && g.menu.row < MENU_ROWS && g.chooser.chosen >= 0 && g.chooser.chosen < THEME_COUNT);
    }
    memset(&g_update, 0, sizeof(g_update));
    for(int i = 0; i < 6; i++)
        press(KEY_CIRCLE);
    CHECK(g.view == VIEW_HOME && !g.detail.open && !notice_open(&g.notice));
}

#define HANDS_AT_ONCE 3

/* Each in a folder of its own, at the same time. */
static int play(const char* gen, int hand)
{
    char folder[32];
    snprintf(folder, sizeof(folder), "hand-%d", hand);
    mkdir(folder, 0777);
    if(chdir(folder) != 0)
        return 1;
    bench_open(gen, TIGHT); /* as a small app may have */
    test_at_random(5 + (unsigned)hand);
    bench_close();
    return check_report("test_random");
}

int main(int argc, char** argv)
{
    pid_t hands[HANDS_AT_ONCE];
    int bad = 0;
    if(argc < 3)
        return 2;
    for(int i = 0; i < HANDS_AT_ONCE; i++)
        if((hands[i] = fork()) == 0)
            exit(play(argv[2], i));
    for(int i = 0; i < HANDS_AT_ONCE; i++)
    {
        int status = 1;
        bad |= hands[i] < 0 || waitpid(hands[i], &status, 0) != hands[i] || status != 0;
    }
    return bad;
}
