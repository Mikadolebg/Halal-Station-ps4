#ifndef HALAL_INPUT_H
#define HALAL_INPUT_H

/* What the controller did since the last frame. */

#define SCREEN_W 1920
#define SCREEN_H 1080

enum key
{
    KEY_NONE,
    KEY_UP,
    KEY_DOWN,
    KEY_LEFT,
    KEY_RIGHT,
    KEY_CROSS, /* confirms: the circle on the consoles where it does */
    KEY_CIRCLE,
    KEY_SQUARE,
    KEY_TRIANGLE,
    KEY_L1,
    KEY_R1,
    KEY_L2,
    KEY_R2,
    KEY_L3,
    KEY_R3,
    KEY_OPTIONS,
    KEY_PAD, /* the touch pad pressed */
    KEY_COUNT
};

struct press
{
    enum key key;
    int repeat; /* 0: just pressed; then 1, 2... while it is held */
    int stick;  /* a stick pushed that way */
    int finger; /* a finger that slid that way (app/finger.h) */
};

#define MAX_PRESSES 16
#define FINGERS     2 /* the touch pad follows two */

/* A finger on the touch pad, in pixels of the screen, the pad being as
   large as it: a millimetre of finger is about 45 of them. */
struct touch
{
    int id; /* another one each time a finger lands */
    float at[2];
};

struct input
{
    struct press keys[MAX_PRESSES];
    int n;
    int held[KEY_COUNT];          /* the buttons down, not the sticks */
    float left[2], right[2];      /* the sticks: x and y, -1 to 1, 0 at rest */
    int touching;                 /* a finger on the touch pad, */
    int finger;                   /* which one: the one that counts (app/finger.h), */
    float touch[2];               /* there */
    struct touch fingers[FINGERS]; /* and all of them */
    int nfingers;
    float dt;                     /* seconds since the last frame */
    long long now;                /* ms, of a clock that only goes forward */
};

#endif
