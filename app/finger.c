#include "finger.h"

#include <math.h>
#include <string.h>

#include "trace.h"

#define MOVED     30.0f   /* a finger that goes that far moves; less is a hand that breathes */
#define RESTED_MS 120     /* and it rests after that long without */
#define DRIFT     0.0025f /* a ms: how fast where it rests comes along with a finger that creeps */
#define SPEED_MS  100     /* the end of a slide its speed is taken from */
#define TAP_MS    250     /* a tap is no longer than that, */
#define TAP_FAR   55.0f   /* and goes less far than what moves a page (app/reader_touch.c) */
#define TAPS_MS   350     /* from one to the next */
#define TAPS_FAR  450.0f  /* a centimetre */
#define TOLD_MOST 200     /* taps told in the log, in a launch */
#define WALK_FAST 1400.0f /* pixels a second: twice as many steps at that speed, */
#define WALK_MOST 4.0f    /* that many times at most */

static float apart(const float a[2], const float b[2])
{
    return hypotf(a[0] - b[0], a[1] - b[1]);
}

/* The slot of that finger, a free one for a new finger. */
static int slot_of(struct finger_pick* p, const struct touch* t, long long now)
{
    int free = 0;
    for(int k = 0; k < FINGERS; k++)
    {
        if(p->known[k].here && p->known[k].rest.id == t->id)
            return k;
        if(!p->known[k].here)
            free = k;
    }
    p->known[free].rest = *t;
    p->known[free].landed = now;
    p->known[free].moved = 0;
    p->known[free].here = 1;
    return free;
}

void finger_pick(struct finger_pick* p, const struct touch* t, int n, long long now, struct input* in)
{
    n = n > FINGERS ? FINGERS : n;
    for(int k = 0; k < FINGERS; k++)
    {
        int still_here = 0;
        for(int i = 0; i < n; i++)
            still_here |= t[i].id == p->known[k].rest.id;
        p->known[k].here &= still_here;
    }
    float creep = p->last ? (float)(now - p->last) * DRIFT : 0;
    creep = creep > 1 ? 1 : creep;
    p->last = now;
    int at = -1, mover = -1;
    long long followed_moved = 0, mover_before = 0;
    in->nfingers = n;
    for(int i = 0; i < n; i++)
        in->fingers[i] = t[i];
    for(int i = 0; i < n; i++)
    {
        int k = slot_of(p, &t[i], now);
        float* rest = p->known[k].rest.at;
        for(int d = 0; d < 2; d++)
            rest[d] += (t[i].at[d] - rest[d]) * creep;
        if(apart(t[i].at, rest) > MOVED)
        {
            if(!p->held || t[i].id != p->followed)
            {
                mover = i;
                mover_before = p->known[k].moved ? p->known[k].moved : p->known[k].landed;
            }
            p->known[k].rest = t[i];
            p->known[k].moved = now;
        }
        if(p->held && t[i].id == p->followed)
        {
            at = i;
            followed_moved = p->known[k].moved;
        }
    }
    if(at < 0)
        at = mover >= 0 ? mover : n ? 0 : -1;
    /* Two that go slowly, side by side, move in turns: none of them rests. */
    else if(mover >= 0 && (!followed_moved || (now - followed_moved > RESTED_MS && followed_moved <= mover_before)))
        at = mover;
    p->held = in->touching = at >= 0;
    if(at < 0)
        return;
    p->followed = in->finger = t[at].id;
    memcpy(in->touch, t[at].at, sizeof(in->touch));
}

/* ------------------------------------------------------------------ */

void finger_trail_add(struct finger_trail* t, const float at[2], long long now)
{
    if(t->n == TRAIL)
    {
        memmove(t->at, t->at + 1, sizeof(t->at) - sizeof(t->at[0]));
        memmove(t->when, t->when + 1, sizeof(t->when) - sizeof(t->when[0]));
        t->n--;
    }
    memcpy(t->at[t->n], at, sizeof(t->at[0]));
    t->when[t->n++] = now;
}

void finger_speed(const struct finger_trail* t, float speed[2])
{
    speed[0] = speed[1] = 0;
    int last = t->n - 1, from = last;
    while(from > 0 && t->when[last] - t->when[from - 1] <= SPEED_MS)
        from--;
    if(from == last && last > 0) /* the frames are far apart */
        from--;
    if(last < 1 || t->when[last] <= t->when[from])
        return;
    float seconds = (float)(t->when[last] - t->when[from]) / 1000.0f;
    for(int k = 0; k < 2; k++)
        speed[k] = (t->at[last][k] - t->at[from][k]) / seconds;
}

/* ------------------------------------------------------------------ */

void finger_walk(struct finger_walk* w, struct input* in, const float step[2], float sense)
{
    if(!in->touching || !w->walking || w->finger != in->finger)
    {
        w->walking = in->touching;
        w->finger = in->finger;
        w->trail.n = 0;
        memcpy(w->from, in->touch, sizeof(w->from));
        if(in->touching)
            finger_trail_add(&w->trail, in->touch, in->now);
        return;
    }
    finger_trail_add(&w->trail, in->touch, in->now);
    float speed[2];
    finger_speed(&w->trail, speed);
    float more = 1.0f + hypotf(speed[0], speed[1]) / WALK_FAST;
    more = more > WALK_MOST ? WALK_MOST : more;
    more *= sense;
    float x = (in->touch[0] - w->from[0]) * more / step[0], y = (in->touch[1] - w->from[1]) * more / step[1];
    int sideways = fabsf(x) > fabsf(y), steps = (int)fabsf(sideways ? x : y);
    if(!steps)
        return;
    enum key way = sideways ? (x > 0 ? KEY_RIGHT : KEY_LEFT) : y > 0 ? KEY_DOWN : KEY_UP;
    for(int i = 0; i < steps && in->n < MAX_PRESSES; i++)
        in->keys[in->n++] = (struct press){.key = way, .repeat = 1, .finger = 1};
    memcpy(w->from, in->touch, sizeof(w->from));
}

/* ------------------------------------------------------------------ */

static const struct touch* finger_of(const struct input* in, int id)
{
    for(int i = 0; i < in->nfingers; i++)
        if(in->fingers[i].id == id)
            return &in->fingers[i];
    return NULL;
}

/* A finger left: 1 when that was the second tap. */
static int tapped(struct finger_taps* t, int k, long long now)
{
    static int told;
    const float* at = t->known[k].landed.at;
    long long landed = t->known[k].when, since = t->left ? landed - t->left : -1;
    int tap = !t->known[k].spoilt && now - landed <= TAP_MS;
    int twice = tap && since >= 0 && since <= TAPS_MS && apart(at, t->last) < TAPS_FAR;
    if(tap && told++ < TOLD_MOST)
        trace("finger: tap, %lld ms, %lld after the one before%s", now - landed, since, twice ? ": twice" : "");
    t->left = tap && !twice ? now : 0;
    memcpy(t->last, at, sizeof(t->last));
    return twice;
}

int finger_tapped_twice(struct finger_taps* t, const struct input* in)
{
    int pressed = 0, twice = 0;
    for(int i = 0; i < in->n; i++)
        pressed |= in->keys[i].key == KEY_PAD;
    for(int k = 0; k < FINGERS; k++)
    {
        if(!t->known[k].here)
            continue;
        const struct touch* f = finger_of(in, t->known[k].landed.id);
        t->known[k].spoilt |= pressed || (f && apart(f->at, t->known[k].landed.at) > TAP_FAR);
        t->known[k].here = f != NULL;
        twice |= !f && tapped(t, k, in->now);
    }
    for(int i = 0; i < in->nfingers; i++)
    {
        int free = -1, known = 0;
        for(int k = 0; k < FINGERS; k++)
        {
            known |= t->known[k].here && t->known[k].landed.id == in->fingers[i].id;
            free = t->known[k].here ? free : k;
        }
        if(known || free < 0)
            continue;
        t->known[free].landed = in->fingers[i];
        t->known[free].when = in->now;
        t->known[free].here = 1;
        t->known[free].spoilt = pressed;
    }
    return twice;
}
