/* The codes, read back: the format, the mask, the blocks, their parity. */
#include <string.h>

#include "check.h"
#include "qr.h"

static uint8_t times(uint8_t a, uint8_t b)
{
    unsigned r = 0;
    for(; b; b >>= 1)
    {
        r ^= b & 1 ? a : 0;
        a = (uint8_t)(a << 1 ^ (a & 0x80 ? 0x1d : 0));
    }
    return (uint8_t)r;
}

static const int kParity[] = {10, 16, 26, 18, 24, 16, 18, 22, 22, 26}, kBlocks[] = {1, 1, 1, 2, 2, 4, 4, 4, 5, 5};
static const int kAll[] = {26, 44, 70, 100, 134, 172, 196, 242, 292, 346};

/* The modules that are not for the data. */
static int fixed(int version, int side, int x, int y)
{
    static const int middles[10][3] = {{0}, {6, 18}, {6, 22}, {6, 26}, {6, 30}, {6, 34}, {6, 22, 38}, {6, 24, 42}, {6, 26, 46}, {6, 28, 50}};
    if(x == 6 || y == 6 || (x < 9 && (y < 9 || y >= side - 8)) || (x >= side - 8 && y < 9))
        return 1;
    if(version >= 7 && ((x >= side - 11 && y < 6) || (y >= side - 11 && x < 6)))
        return 1;
    for(int i = 0; version > 1 && i < 3; i++)
        for(int k = 0; k < 3; k++)
        {
            int cx = middles[version - 1][i], cy = middles[version - 1][k];
            if(!cx || !cy || (cx == 6 && cy == 6) || (cx == 6 && cy > side - 10) || (cy == 6 && cx > side - 10))
                continue;
            if(x >= cx - 2 && x <= cx + 2 && y >= cy - 2 && y <= cy + 2)
                return 1;
        }
    return 0;
}

static int flips(int mask, int i, int j) /* row, column, as the standard writes them */
{
    const int v[8] = {(i + j) % 2, i % 2, j % 3, (i + j) % 3, (i / 2 + j / 3) % 2, i * j % 2 + i * j % 3, (i * j % 2 + i * j % 3) % 2, ((i + j) % 2 + i * j % 3) % 2};
    return v[mask] == 0;
}

static void read_back(const char* text)
{
    struct qr q;
    CHECK_EQ_INT(qr_make(&q, text), 0);
    int side = q.side, version = (side - 17) / 4;
    CHECK(version >= 1 && version <= 10 && side == 17 + 4 * version);
    unsigned format = 0;
    static const int at[15][2] = {{8, 0}, {8, 1}, {8, 2}, {8, 3}, {8, 4}, {8, 5}, {8, 7}, {8, 8}, {7, 8}, {5, 8}, {4, 8}, {3, 8}, {2, 8}, {1, 8}, {0, 8}};
    for(int i = 0; i < 15; i++)
        format |= (unsigned)q.dark[at[i][1]][at[i][0]] << i;
    format ^= 0x5412;
    CHECK_EQ_INT(format >> 13, 0); /* the level M */
    int mask = format >> 10 & 7;
    uint8_t words[346] = {0};
    int n = 0;
    for(int right = side - 1, up = 1; right > 0; right -= 2, up = !up)
    {
        right -= right == 6;
        for(int k = 0; k < side; k++)
            for(int x = right; x > right - 2; x--)
            {
                int y = up ? side - 1 - k : k;
                if(fixed(version, side, x, y) || n >= 8 * kAll[version - 1])
                    continue;
                words[n >> 3] |= (uint8_t)((q.dark[y][x] ^ flips(mask, y, x)) << (7 - n % 8));
                n++;
            }
    }
    CHECK_EQ_INT(n, 8 * kAll[version - 1]);
    int blocks = kBlocks[version - 1], parity = kParity[version - 1], all = kAll[version - 1], small = all / blocks - parity, longer = all % blocks, got = 0;
    uint8_t block[5][200], data[346];
    int len[5] = {0}, total = 0;
    for(int k = 0; k <= small; k++)
        for(int i = 0; i < blocks; i++)
            if(k < small || i >= blocks - longer)
                block[i][len[i]++] = words[got++];
    for(int i = 0; i < blocks; i++)
    {
        memcpy(data + total, block[i], (size_t)len[i]);
        total += len[i];
    }
    for(int k = 0; k < parity; k++)
        for(int i = 0; i < blocks; i++)
            block[i][len[i]++] = words[got++];
    /* A block without an error is a multiple of each (x - 2^k). */
    for(int i = 0; i < blocks; i++)
        for(int k = 0, root = 1; k < parity; k++, root = times((uint8_t)root, 2))
        {
            uint8_t sum = 0;
            for(int b = 0; b < len[i]; b++)
                sum = times(sum, (uint8_t)root) ^ block[i][b];
            CHECK_EQ_INT(sum, 0);
        }
    char out[400];
    int bits = version > 9 ? 16 : 8, size = version > 9 ? (data[0] & 15) << 12 | data[1] << 4 | data[2] >> 4 : (data[0] & 15) << 4 | data[1] >> 4;
    CHECK_EQ_INT(data[0] >> 4, 4);
    CHECK_EQ_INT(size, strlen(text));
    for(int i = 0; i < size && i < 399; i++)
        out[i] = (char)(data[i + bits / 8] << 4 | data[i + bits / 8 + 1] >> 4);
    out[size] = 0;
    CHECK(strcmp(out, text) == 0);
}

int main(void)
{
    char text[QR_TEXT_MOST + 3];
    struct qr q;
    for(int n = 1; n <= QR_TEXT_MOST; n++)
    {
        for(int i = 0; i < n; i++)
            text[i] = (char)('!' + (i * 31 + n * 7) % 90);
        text[n] = 0;
        read_back(text);
    }
    read_back("https://mikadolebg.github.io/Halal-Station-website/");
    memset(text, 'a', sizeof(text));
    text[QR_TEXT_MOST + 1] = 0;
    CHECK_EQ_INT(qr_make(&q, text), -1);
    return check_report("test_qr");
}
