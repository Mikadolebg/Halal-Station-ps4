#ifndef HALAL_MENU_H
#define HALAL_MENU_H

#include "canvas.h"
#include "input.h"
#include "notice.h"
#include "qr.h"
#include "state.h"
#include "ui.h"

/* The settings, and what there is to know about Halal Station. */
enum menu_row
{
    MENU_LANGUAGE,
    MENU_CALM,
    MENU_QUIET_APPS,
    MENU_QUIET_STATION,
    MENU_CHECK,
    MENU_ROWS
};

enum menu_wish
{
    MENU_NOTHING,
    MENU_CHANGED, /* the settings: they are to be used, and kept */
    MENU_LOOK     /* for new versions, now */
};

struct menu
{
    int row;
    float at;
    struct state* state;
    int carried; /* the packages came with this one */
    const char* stopped; /* what the last start stopped at, or NULL */
    struct spring knob[MENU_ROWS]; /* the switches: 0 off, 1 on */
    struct qr site;
};

#define HALAL_SITE "https://mikadolebg.github.io/Halal-Station-website/"

void menu_init(struct menu* m, struct state* state, int carried, const char* stopped);
enum menu_wish menu_press(struct menu* m, const struct press* p);
int menu_step(struct menu* m, float dt, int calm);
void menu_draw(const struct menu* m, const struct notice* n, struct canvas* c);

#endif
