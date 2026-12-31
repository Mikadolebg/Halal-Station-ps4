#ifndef HALAL_QR_H
#define HALAL_QR_H

#include <stdint.h>

#include "canvas.h"

/* A QR code (ISO/IEC 18004) of a text: bytes, versions 1 to 10, the error
   correction of level M. */
#define QR_SIDE_MOST 57
#define QR_TEXT_MOST 213

struct qr
{
    int side; /* modules on a side; 0: none */
    uint8_t dark[QR_SIDE_MOST][QR_SIDE_MOST];
};

/* 0, or -1 when the text is too long. */
int qr_make(struct qr* q, const char* text);
/* Draws it in a square of that size, its quiet zone included: black on
   white whatever the theme, for every phone to read it. */
void qr_draw(const struct qr* q, struct canvas* c, float x, float y, float size, int alpha);

#endif
