#include "qr.h"

#include <stdlib.h>
#include <string.h>

#include "theme.h"

#define VERSIONS 10
#define CODEWORDS_MOST 346
#define PARITY_MOST 26
#define QUIET 4 /* modules around it */

/* By version: all the codewords, those of parity in a block, the blocks. */
static const short kAll[VERSIONS] = {26, 44, 70, 100, 134, 172, 196, 242, 292, 346};
static const uint8_t kParity[VERSIONS] = {10, 16, 26, 18, 24, 16, 18, 22, 22, 26};
static const uint8_t kBlocks[VERSIONS] = {1, 1, 1, 2, 2, 4, 4, 4, 5, 5};
/* Where the middles of the small squares are, after 6. */
static const uint8_t kAlign[VERSIONS][2] = {{0}, {18}, {22}, {26}, {30}, {34}, {22, 38}, {24, 42}, {26, 46}, {28, 50}};

/* ------------------------------------------------------------------ */
/* Reed-Solomon, in the field of 256 with 0x11d                        */

static uint8_t times(uint8_t a, uint8_t b)
{
    unsigned r = 0;
    for(int i = 7; i >= 0; i--)
    {
        r = r << 1 ^ (r >> 7) * 0x11d;
        r ^= (unsigned)(b >> i & 1) * a;
    }
    return (uint8_t)r;
}

static void parity_of(const uint8_t* data, int n, int degree, uint8_t* out)
{
    uint8_t by[PARITY_MOST] = {0}, root = 1;
    by[degree - 1] = 1;
    for(int i = 0; i < degree; i++, root = times(root, 2))
        for(int k = 0; k < degree; k++)
            by[k] = (uint8_t)(times(by[k], root) ^ (k + 1 < degree ? by[k + 1] : 0));
    memset(out, 0, (size_t)degree);
    for(int i = 0; i < n; i++)
    {
        uint8_t f = data[i] ^ out[0];
        memmove(out, out + 1, (size_t)degree - 1);
        out[degree - 1] = 0;
        for(int k = 0; k < degree; k++)
            out[k] ^= times(by[k], f);
    }
}

/* ------------------------------------------------------------------ */
/* The codewords                                                       */

struct bits
{
    uint8_t bytes[CODEWORDS_MOST];
    int n;
};

static void add(struct bits* b, unsigned v, int count)
{
    for(int i = count - 1; i >= 0; i--, b->n++)
        b->bytes[b->n >> 3] |= (uint8_t)((v >> i & 1) << (7 - (b->n & 7)));
}

static int room_of(int version)
{
    return kAll[version - 1] - kParity[version - 1] * kBlocks[version - 1];
}

/* The blocks with their parity, one codeword of each in turn. */
static void weave(const uint8_t* data, int version, uint8_t out[CODEWORDS_MOST])
{
    int blocks = kBlocks[version - 1], parity = kParity[version - 1], all = kAll[version - 1], small = all / blocks, longer = all % blocks;
    int at = 0, from = 0;
    uint8_t ends[5][PARITY_MOST];
    int starts[5], sizes[5];
    for(int i = 0; i < blocks; i++)
    {
        sizes[i] = small - parity + (i >= blocks - longer);
        starts[i] = from;
        parity_of(data + from, sizes[i], parity, ends[i]);
        from += sizes[i];
    }
    for(int k = 0; k <= small - parity; k++)
        for(int i = 0; i < blocks; i++)
            if(k < sizes[i])
                out[at++] = data[starts[i] + k];
    for(int k = 0; k < parity; k++)
        for(int i = 0; i < blocks; i++)
            out[at++] = ends[i][k];
}

/* ------------------------------------------------------------------ */
/* The modules: bit 0 dark, bit 1 not for the data                     */

#define FIXED 2

static void set(struct qr* q, int x, int y, int dark)
{
    if(x >= 0 && y >= 0 && x < q->side && y < q->side)
        q->dark[y][x] = (uint8_t)(FIXED | (dark != 0));
}

static void eye(struct qr* q, int cx, int cy)
{
    for(int y = -4; y <= 4; y++)
        for(int x = -4; x <= 4; x++)
        {
            int d = abs(x) > abs(y) ? abs(x) : abs(y);
            set(q, cx + x, cy + y, d != 2 && d != 4);
        }
}

static void marks(struct qr* q, int version)
{
    int side = q->side, middles[3] = {6, kAlign[version - 1][0], kAlign[version - 1][1]}, n = version == 1 ? 0 : version < 7 ? 2 : 3;
    for(int i = 0; i < side; i++)
    {
        set(q, 6, i, i % 2 == 0);
        set(q, i, 6, i % 2 == 0);
    }
    eye(q, 3, 3);
    eye(q, side - 4, 3);
    eye(q, 3, side - 4);
    for(int i = 0; i < n; i++)
        for(int k = 0; k < n; k++)
        {
            if((i == 0 && k == 0) || (i == 0 && k == n - 1) || (i == n - 1 && k == 0))
                continue;
            for(int y = -2; y <= 2; y++)
                for(int x = -2; x <= 2; x++)
                    set(q, middles[i] + x, middles[k] + y, (abs(x) > abs(y) ? abs(x) : abs(y)) != 1);
        }
    if(version < 7)
        return;
    unsigned rem = (unsigned)version;
    for(int i = 0; i < 12; i++)
        rem = rem << 1 ^ (rem >> 11) * 0x1f25;
    unsigned v = (unsigned)version << 12 | rem;
    for(int i = 0; i < 18; i++)
    {
        set(q, side - 11 + i % 3, i / 3, v >> i & 1);
        set(q, i / 3, side - 11 + i % 3, v >> i & 1);
    }
}

/* The level (M is 0) and the mask, twice. */
static void set_format(struct qr* q, int mask)
{
    unsigned rem = (unsigned)mask;
    for(int i = 0; i < 10; i++)
        rem = rem << 1 ^ (rem >> 9) * 0x537;
    unsigned v = ((unsigned)mask << 10 | rem) ^ 0x5412;
    int side = q->side;
    for(int i = 0; i <= 5; i++)
        set(q, 8, i, v >> i & 1);
    set(q, 8, 7, v >> 6 & 1);
    set(q, 8, 8, v >> 7 & 1);
    set(q, 7, 8, v >> 8 & 1);
    for(int i = 9; i < 15; i++)
        set(q, 14 - i, 8, v >> i & 1);
    for(int i = 0; i < 8; i++)
        set(q, side - 1 - i, 8, v >> i & 1);
    for(int i = 8; i < 15; i++)
        set(q, 8, side - 15 + i, v >> i & 1);
    set(q, 8, side - 8, 1);
}

static void lay(struct qr* q, const uint8_t* words, int count)
{
    int i = 0;
    for(int right = q->side - 1; right >= 1; right -= 2)
    {
        right = right == 6 ? 5 : right;
        for(int k = 0; k < q->side; k++)
            for(int j = 0; j < 2; j++)
            {
                int x = right - j, y = (right + 1) & 2 ? k : q->side - 1 - k;
                if((q->dark[y][x] & FIXED) || i >= count * 8)
                    continue;
                /* From the right, the first pair goes up. */
                q->dark[y][x] = words[i >> 3] >> (7 - (i & 7)) & 1;
                i++;
            }
    }
}

static int flips(int mask, int x, int y)
{
    switch(mask)
    {
    case 0: return (x + y) % 2 == 0;
    case 1: return y % 2 == 0;
    case 2: return x % 3 == 0;
    case 3: return (x + y) % 3 == 0;
    case 4: return (x / 3 + y / 2) % 2 == 0;
    case 5: return x * y % 2 + x * y % 3 == 0;
    case 6: return (x * y % 2 + x * y % 3) % 2 == 0;
    default: return ((x + y) % 2 + x * y % 3) % 2 == 0;
    }
}

static void put_mask(struct qr* q, int mask)
{
    for(int y = 0; y < q->side; y++)
        for(int x = 0; x < q->side; x++)
            if(!(q->dark[y][x] & FIXED) && flips(mask, x, y))
                q->dark[y][x] ^= 1;
}

/* How hard it would be to read: runs, blocks, what looks like an eye, and
   the balance of black and white. */
static int trouble_of(const struct qr* q)
{
    int sum = 0, dark = 0, n = q->side;
    for(int turn = 0; turn < 2; turn++)
        for(int a = 0; a < n; a++)
        {
            int run = 0, was = -1;
            unsigned seen = 0;
            for(int b = 0; b < n; b++)
            {
                int v = (turn ? q->dark[b][a] : q->dark[a][b]) & 1;
                run = v == was ? run + 1 : 1;
                was = v;
                sum += run == 5 ? 3 : run > 5;
                seen = (seen << 1 | (unsigned)v) & 0x7ff;
                sum += b >= 10 && (seen == 0x05d || seen == 0x5d0) ? 40 : 0;
                dark += turn ? 0 : v;
            }
        }
    for(int y = 0; y + 1 < n; y++)
        for(int x = 0; x + 1 < n; x++)
        {
            int v = (q->dark[y][x] & 1) + (q->dark[y][x + 1] & 1) + (q->dark[y + 1][x] & 1) + (q->dark[y + 1][x + 1] & 1);
            sum += v == 0 || v == 4 ? 3 : 0;
        }
    return sum + abs(dark * 20 - n * n * 10) / (n * n) * 10;
}

int qr_make(struct qr* q, const char* text)
{
    int len = (int)strlen(text), version = 1;
    memset(q, 0, sizeof(*q));
    /* The kind takes 4 bits, the length 8, or 16 from the version 10 on. */
    while(version <= VERSIONS && room_of(version) * 8 < 4 + (version > 9 ? 16 : 8) + 8 * len)
        version++;
    if(version > VERSIONS)
        return -1;
    struct bits b = {{0}, 0};
    int room = room_of(version);
    add(&b, 4, 4);
    add(&b, (unsigned)len, version > 9 ? 16 : 8);
    for(int i = 0; i < len; i++)
        add(&b, (uint8_t)text[i], 8);
    add(&b, 0, room * 8 - b.n < 4 ? room * 8 - b.n : 4);
    add(&b, 0, -b.n & 7);
    for(unsigned pad = 0xec; b.n < room * 8; pad ^= 0xec ^ 0x11)
        add(&b, pad, 8);
    uint8_t words[CODEWORDS_MOST];
    weave(b.bytes, version, words);
    q->side = 17 + 4 * version;
    marks(q, version);
    set_format(q, 0);
    lay(q, words, kAll[version - 1]);
    int best = 0, least = 1 << 30;
    for(int mask = 0; mask < 8; mask++)
    {
        put_mask(q, mask);
        set_format(q, mask);
        int t = trouble_of(q);
        if(t < least)
            least = t, best = mask;
        put_mask(q, mask);
    }
    put_mask(q, best);
    set_format(q, best);
    for(int y = 0; y < q->side; y++)
        for(int x = 0; x < q->side; x++)
            q->dark[y][x] &= 1;
    return 0;
}

void qr_draw(const struct qr* q, struct canvas* c, float x, float y, float size, int alpha)
{
    if(!q->side)
        return;
    int module = (int)size / (q->side + 2 * QUIET);
    int x0 = (int)x + ((int)size - module * q->side) / 2, y0 = (int)y + ((int)size - module * q->side) / 2;
    canvas_round_rect(c, x, y, size, size, 22, faded(RGB(0xff, 0xff, 0xff), alpha));
    for(int j = 0; j < q->side; j++)
        for(int i = 0; i < q->side; i++)
        {
            int run = 0;
            while(i + run < q->side && q->dark[j][i + run])
                run++;
            if(run)
                canvas_rect(c, x0 + i * module, y0 + j * module, run * module, module, faded(RGB(0x10, 0x14, 0x12), alpha));
            i += run;
        }
}
