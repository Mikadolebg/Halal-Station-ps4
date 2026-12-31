#include "pad.h"

#include "finger.h"

#include <math.h>
#include <string.h>

#include <orbis/Pad.h>
#include <orbis/UserService.h>
#include <orbis/libkernel.h>

/* What is held repeats after REPEAT_DELAY_MS, then every REPEAT_RATE_MS. */
#define REPEAT_DELAY_MS 380
#define REPEAT_RATE_MS  75
#define TURN_RATE_MS    260 /* a stick held sideways: the pages turn one by one */
#define ERASE_RATE_MS   90  /* the square, on the keyboard */
/* Sticks run from 0 to 255, 128 at rest: closer to it than DEAD is rest;
   past PUSHED, a direction. */
#define DEAD   26
#define PUSHED 0.6f
/* The touch pad, in its own units. */
#define TOUCH_W 1920.0f
#define TOUCH_H 942.0f

/* The sticks pushed, as buttons beyond the pad's own. */
#define STICK_UP    0x01000000u
#define STICK_DOWN  0x02000000u
#define STICK_LEFT  0x04000000u
#define STICK_RIGHT 0x08000000u

static int g_pad = -1, g_circle;
static unsigned g_prev;
static unsigned g_repeat; /* the bit that repeats */
static int g_count;
static long long g_repeat_at;
static struct finger_pick g_fingers;

static const struct
{
    unsigned bit;
    enum key key;
    int rate; /* ms between two repeats, 0: it does not repeat */
} kButtons[] = {
    {ORBIS_PAD_BUTTON_UP, KEY_UP, REPEAT_RATE_MS},
    {ORBIS_PAD_BUTTON_DOWN, KEY_DOWN, REPEAT_RATE_MS},
    {ORBIS_PAD_BUTTON_LEFT, KEY_LEFT, REPEAT_RATE_MS},
    {ORBIS_PAD_BUTTON_RIGHT, KEY_RIGHT, REPEAT_RATE_MS},
    {STICK_UP, KEY_UP, REPEAT_RATE_MS},
    {STICK_DOWN, KEY_DOWN, REPEAT_RATE_MS},
    {STICK_LEFT, KEY_LEFT, TURN_RATE_MS},
    {STICK_RIGHT, KEY_RIGHT, TURN_RATE_MS},
    {ORBIS_PAD_BUTTON_L1, KEY_L1, TURN_RATE_MS},
    {ORBIS_PAD_BUTTON_R1, KEY_R1, TURN_RATE_MS},
    {ORBIS_PAD_BUTTON_L2, KEY_L2, TURN_RATE_MS},
    {ORBIS_PAD_BUTTON_R2, KEY_R2, TURN_RATE_MS},
    {ORBIS_PAD_BUTTON_CROSS, KEY_CROSS, TURN_RATE_MS},
    {ORBIS_PAD_BUTTON_CIRCLE, KEY_CIRCLE, 0},
    {ORBIS_PAD_BUTTON_SQUARE, KEY_SQUARE, ERASE_RATE_MS},
    {ORBIS_PAD_BUTTON_TRIANGLE, KEY_TRIANGLE, 0},
    {ORBIS_PAD_BUTTON_L3, KEY_L3, 0},
    {ORBIS_PAD_BUTTON_R3, KEY_R3, 0},
    {ORBIS_PAD_BUTTON_OPTIONS, KEY_OPTIONS, 0},
    {ORBIS_PAD_BUTTON_TOUCH_PAD, KEY_PAD, 0},
};
#define BUTTONS (sizeof(kButtons) / sizeof(kButtons[0]))
#define STICKS  (STICK_UP | STICK_DOWN | STICK_LEFT | STICK_RIGHT)

int pad_init(int circle)
{
    g_circle = circle;
    OrbisUserServiceInitializeParams param;
    memset(&param, 0, sizeof(param));
    param.priority = ORBIS_KERNEL_PRIO_FIFO_LOWEST;
    sceUserServiceInitialize(&param);
    int user = 0;
    sceUserServiceGetInitialUser(&user);
    int rc = scePadInit();
    if(rc < 0)
        return rc;
    g_pad = scePadOpen(user, 0, 0, NULL);
    return g_pad < 0 ? g_pad : 0;
}

void pad_light(int r, int g, int b)
{
    OrbisPadColor c = {(uint8_t)r, (uint8_t)g, (uint8_t)b, 255};
    if(g_pad >= 0)
        scePadSetLightBar(g_pad, &c);
}

/* -1 to 1, 0 all around the middle. */
static float axis(uint8_t v)
{
    int d = (int)v - 128;
    if(d > -DEAD && d < DEAD)
        return 0.0f;
    float out = (float)(d > 0 ? d - DEAD : d + DEAD) / (float)(127 - DEAD);
    return out > 1.0f ? 1.0f : out < -1.0f ? -1.0f : out;
}

/* The left stick pushed, the way it leans most. */
static unsigned stick_bits(const float s[2])
{
    if(fabsf(s[0]) > fabsf(s[1]))
        return s[0] < -PUSHED ? STICK_LEFT : s[0] > PUSHED ? STICK_RIGHT : 0;
    return s[1] < -PUSHED ? STICK_UP : s[1] > PUSHED ? STICK_DOWN : 0;
}

static enum key key_of(size_t i)
{
    enum key k = kButtons[i].key;
    if(g_circle && (k == KEY_CROSS || k == KEY_CIRCLE))
        return k == KEY_CROSS ? KEY_CIRCLE : KEY_CROSS;
    return k;
}

static void add_press(struct input* in, size_t i, int repeat)
{
    if(in->n < MAX_PRESSES)
        in->keys[in->n++] = (struct press){.key = key_of(i), .repeat = repeat, .stick = (kButtons[i].bit & STICKS) != 0};
}

static void read_buttons(struct input* in, unsigned b, long long now)
{
    unsigned pressed = b & ~g_prev;
    for(size_t i = 0; i < BUTTONS; i++)
    {
        if((b & kButtons[i].bit) && !(kButtons[i].bit & STICKS))
            in->held[key_of(i)] = 1;
        if(pressed & kButtons[i].bit)
        {
            add_press(in, i, 0);
            g_repeat = kButtons[i].rate ? kButtons[i].bit : 0;
            g_repeat_at = now + REPEAT_DELAY_MS;
            g_count = 0;
        }
        else if(kButtons[i].bit == g_repeat && (b & g_repeat) && now >= g_repeat_at)
        {
            add_press(in, i, ++g_count);
            g_repeat_at = now + kButtons[i].rate;
        }
    }
    if(!(b & g_repeat))
        g_repeat = 0;
    g_prev = b;
}

static void read_touch(struct input* in, const OrbisPadTouchData* d, long long now)
{
    struct touch t[FINGERS];
    int n = 0;
    for(int i = 0; i < d->fingers && i < ORBIS_PAD_MAX_TOUCH_NUM && n < FINGERS; i++)
        t[n++] = (struct touch){d->touch[i].finger, {(float)d->touch[i].x * SCREEN_W / TOUCH_W, (float)d->touch[i].y * SCREEN_H / TOUCH_H}};
    finger_pick(&g_fingers, t, n, now, in);
}

void pad_read(struct input* in, long long now)
{
    memset(in, 0, sizeof(*in));
    OrbisPadData d;
    if(g_pad < 0 || scePadReadState(g_pad, &d) != 0 || !d.connected)
    {
        g_prev = g_repeat = 0;
        memset(&g_fingers, 0, sizeof(g_fingers));
        return;
    }
    in->left[0] = axis(d.leftStick.x);
    in->left[1] = axis(d.leftStick.y);
    in->right[0] = axis(d.rightStick.x);
    in->right[1] = axis(d.rightStick.y);
    read_buttons(in, d.buttons | stick_bits(in->left), now);
    read_touch(in, &d.touch, now);
}
