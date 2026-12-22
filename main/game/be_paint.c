// Beyond Earth - painting tools for the scenes. Original code, MIT licence.
#include "be_paint.h"
#include <math.h>
#include <string.h>

ART_BIG uint32_t P[ART_W * ART_H];
int p_ox, p_top;

#define GW (ART_W / 2)
#define GH (ART_H / 2)
static ART_BIG uint16_t s_glow[GW * GH][3];
static bool s_has_glow;

uint32_t p_hash(uint32_t a, uint32_t b, uint32_t c)
{
    uint32_t h = a * 0x9E3779B1u ^ (b + 0x7F4A7C15u) * 0x85EBCA77u ^ (c + 0x165667B1u) * 0xC2B2AE3Du;
    h ^= h >> 15; h *= 0x2C1B3C6Du; h ^= h >> 12; h *= 0x297A2D39u; h ^= h >> 15;
    return h;
}

int p_sin(int a)
{
    static int16_t t[256];
    static bool ready;
    if (!ready) {
        for (int i = 0; i < 256; i++) t[i] = (int16_t)lrintf(256.0f * sinf((float)i * 6.2831853f / 256.0f));
        ready = true;
    }
    return t[a & 255];
}

int p_noise(int x, int y)
{
    static uint8_t n[64][64];
    static bool ready;
    if (!ready) {
        for (int j = 0; j < 64; j++)
            for (int i = 0; i < 64; i++) {
                int v = 0, amp = 128;
                for (int cell = 16; cell >= 2; cell /= 2, amp /= 2) {
                    int per = 64 / cell, gx = i / cell, gy = j / cell, fx = i % cell, fy = j % cell;
#define LAT(a, b) (int)(p_hash((uint32_t)((a) % per), (uint32_t)((b) % per), (uint32_t)cell) & 255)
                    int t = LAT(gx, gy) * (cell - fx) + LAT(gx + 1, gy) * fx, u = LAT(gx, gy + 1) * (cell - fx) + LAT(gx + 1, gy + 1) * fx;
#undef LAT
                    v += (t * (cell - fy) + u * fy) / (cell * cell) * amp / 256;
                }
                n[j][i] = (uint8_t)p_clamp((v - 120) * 2 + 128, 0, 255);
            }
        ready = true;
    }
    return n[y & 63][x & 63];
}

void p_rect(int x, int y, int w, int h, uint32_t c)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) px(i, j, c);
}
void p_shade(int x, int y, int w, int h, uint32_t c, int t)
{
    for (int j = y; j < y + h; j++)
        for (int i = x; i < x + w; i++) px_mix(i, j, c, t);
}
void p_line(int x0, int y0, int x1, int y1, uint32_t c)
{
    int dx = x1 > x0 ? x1 - x0 : x0 - x1, dy = y1 > y0 ? y0 - y1 : y1 - y0;
    int sx = x0 < x1 ? 1 : -1, sy = y0 < y1 ? 1 : -1, err = dx + dy;
    for (;;) {
        px(x0, y0, c);
        if (x0 == x1 && y0 == y1) break;
        int e2 = 2 * err;
        if (e2 >= dy) { err += dy; x0 += sx; }
        if (e2 <= dx) { err += dx; y0 += sy; }
    }
}
void p_disc(int cx, int cy, int r, uint32_t c)
{
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++)
            if (i * i + j * j <= r * r + r / 2) px(cx + i, cy + j, c);
}
void p_ellipse(int cx, int cy, int rx, int ry, uint32_t c, int t)
{
    if (rx < 1 || ry < 1) return;
    for (int j = -ry; j <= ry; j++)
        for (int i = -rx; i <= rx; i++)
            if (i * i * ry * ry + j * j * rx * rx <= rx * rx * ry * ry) px_mix(cx + i, cy + j, c, t);
}
void p_ball(int cx, int cy, int r, uint32_t c)
{
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++) {
            if (i * i + j * j > r * r + r / 2) continue;
            int l = -(i + j) * 128 / r;                          // top left lit, bottom right dark
            px(cx + i, cy + j, l > 0 ? p_lite(c, p_min(l * 3 / 4, 150)) : p_dark(c, p_min(-l, 130)));
        }
}
void p_tri(int x, int y, int w, int h, uint32_t c, uint32_t side)
{
    for (int j = 0; j < h; j++) {
        int in = w * j / (2 * h);
        for (int i = in; i < w - in; i++) px(x + i, y - j, i < w / 2 ? c : side);
    }
}
void p_puff(int cx, int cy, int r, uint32_t c, int t)
{
    if (r < 1) { px_mix(cx, cy, c, t); return; }
    int rr = r * r + 1;
    for (int j = -r; j <= r; j++)
        for (int i = -r; i <= r; i++) {
            int d = i * i + j * j;
            if (d <= rr) px_mix(cx + i, cy + j, j < 0 ? p_lite(c, 40) : c, t * (rr - d / 2) / rr);
        }
}

void p_glow_clear(void)
{
    if (s_has_glow) memset(s_glow, 0, sizeof(s_glow));
    s_has_glow = false;
}
void p_glow(int x, int y, int r, uint32_t c, int power)
{
    x = (x - p_ox) / 2; y /= 2; r = (r + 1) / 2;
    if (power <= 0 || r < 1 || x + r < 0 || x - r >= GW) return;
    s_has_glow = true;
    int cr = (int)(c >> 16 & 255), cg = (int)(c >> 8 & 255), cb = (int)(c & 255), rr = r * r;
    for (int j = p_max(-r, -y); j <= r && y + j < GH; j++)
        for (int i = p_max(-r, -x); i <= r && x + i < GW; i++) {
            int d = i * i + j * j;
            if (d >= rr) continue;
            int k = power * (rr - d) / rr;
            k = k * k / 256;
            uint16_t *g = s_glow[(y + j) * GW + x + i];
            g[0] = (uint16_t)(g[0] + cr * k / 256); g[1] = (uint16_t)(g[1] + cg * k / 256); g[2] = (uint16_t)(g[2] + cb * k / 256);
        }
}

int p_night(int ph)
{
    ph &= 1023;
    if (ph < 635) return 0;
    if (ph < 740) return (ph - 635) * 256 / 105;
    if (ph < 950) return 256;
    return (1024 - ph) * 256 / 74;
}
p_light_t p_sky_light(int ph, int depth)
{
    static const struct { int16_t at, r, g, b; } key[] = {
        { 0, 256, 236, 220 }, { 60, 256, 256, 256 }, { 560, 256, 256, 256 }, { 635, 262, 226, 180 }, { 690, 220, 142, 130 },
        { 740, 84, 92, 160 }, { 930, 66, 80, 146 }, { 985, 180, 136, 160 }, { 1024, 256, 236, 220 },
    };
    ph &= 1023;
    int k = 0;
    while (ph >= key[k + 1].at) k++;
    int span = key[k + 1].at - key[k].at, f = ph - key[k].at;
    p_light_t l = { (int16_t)(key[k].r + (key[k + 1].r - key[k].r) * f / span), (int16_t)(key[k].g + (key[k + 1].g - key[k].g) * f / span),
                    (int16_t)(key[k].b + (key[k + 1].b - key[k].b) * f / span) };
    l.r = (int16_t)(256 + (l.r - 256) * depth / 256);
    l.g = (int16_t)(256 + (l.g - 256) * depth / 256);
    l.b = (int16_t)(256 + (l.b - 256) * depth / 256);
    return l;
}

typedef struct { uint16_t *out; p_light_t col[ART_W]; bool plain; } finish_t;    // plain: full daylight and no lamps
static finish_t s_fin;

// One line of the picture with its light on, 8 bits a channel. The brightest values stop where the dither can still be
// added without a carry into the next channel; the screen shows no difference.
static void light_line(uint32_t *lit, int y)
{
    const uint32_t *src = &P[y * ART_W];
    const p_light_t *col = s_fin.col;
    const uint16_t *gl = s_glow[(y / 2) * GW];
    bool glow = s_has_glow;
    for (int x = 0; x < ART_W; x++) {
        uint32_t c = src[x];
        int r = (int)(c >> 16 & 255), g = (int)(c >> 8 & 255), b = (int)(c & 255), em = (int)(c >> 24);
        if (em != 255 && !s_fin.plain) {
            int lr = col[x].r, lg = col[x].g, lb = col[x].b;
            if (glow) {
                const uint16_t *q = gl + x / 2 * 3;
                lr = p_min(lr + q[0], 330); lg = p_min(lg + q[1], 320); lb = p_min(lb + q[2], 310);
            }
            if (em) { lr += (256 - lr) * em / 255; lg += (256 - lg) * em / 255; lb += (256 - lb) * em / 255; }
            r = r * lr >> 8; g = g * lg >> 8; b = b * lb >> 8;
        }
        lit[x] = (uint32_t)(p_min(r, 248) << 16 | p_min(g, 252) << 8 | p_min(b, 248));
    }
}
#define PARTS 4      // strips of the picture that can be finished at the same time
#define DITHER(d) ((uint32_t)((d) / 2) << 16 | (uint32_t)((d) / 4) << 8 | (uint32_t)((d) / 2))
static inline uint32_t rgb565(uint32_t c) { return (c >> 8 & 0xf800) | (c >> 5 & 0x07e0) | (c >> 3 & 0x001f); }

// Twice the size by the Scale2x rule: a corner takes the colour of its two neighbours when they agree, so slanted
// edges get steps of one screen pixel. The colours are compared before the light, which changes a little everywhere.
static void finish_part(int part)
{
    static const uint32_t bayer[4][4] = {
        { DITHER(0), DITHER(8), DITHER(2), DITHER(10) }, { DITHER(12), DITHER(4), DITHER(14), DITHER(6) },
        { DITHER(3), DITHER(11), DITHER(1), DITHER(9) }, { DITHER(15), DITHER(7), DITHER(13), DITHER(5) } };
    static uint32_t s_lines[PARTS][3][ART_W];
    uint32_t (*lines)[ART_W] = s_lines[part];
    int y0 = part * ART_H / PARTS, y1 = (part + 1) * ART_H / PARTS;
    if (y0) light_line(lines[(y0 - 1) % 3], y0 - 1);
    light_line(lines[y0 % 3], y0);
    for (int y = y0; y < y1; y++) {
        int up = y ? y - 1 : 0, dn = y < ART_H - 1 ? y + 1 : y;
        if (dn != y) light_line(lines[dn % 3], dn);
        const uint32_t *pu = &P[up * ART_W], *pc = &P[y * ART_W], *pd = &P[dn * ART_W];
        const uint32_t *lu = lines[up % 3], *lc = lines[y % 3], *ld = lines[dn % 3];
        uint16_t *o0 = &s_fin.out[y * 2 * ART_OUT_W], *o1 = o0 + ART_OUT_W;
        const uint32_t *b0 = bayer[y * 2 & 3], *b1 = bayer[(y * 2 + 1) & 3];
        uint32_t D = pc[0], C = pc[0];                       // left, here
        for (int x = 0; x < ART_W; x++) {
            uint32_t F = x < ART_W - 1 ? pc[x + 1] : C, e = lc[x], e0 = e, e1 = e, e2 = e, e3 = e;
            if (D != F) {
                uint32_t B = pu[x], H = pd[x];
                if (B != H) {
                    if (D == B) e0 = lu[x];
                    if (B == F) e1 = lu[x];
                    if (D == H) e2 = ld[x];
                    if (H == F) e3 = ld[x];
                }
            }
            int k = x * 2 & 3;
            o0[0] = (uint16_t)rgb565(e0 + b0[k]); o0[1] = (uint16_t)rgb565(e1 + b0[k + 1]);
            o1[0] = (uint16_t)rgb565(e2 + b1[k]); o1[1] = (uint16_t)rgb565(e3 + b1[k + 1]);
            o0 += 2; o1 += 2;
            D = C;
            C = F;
        }
    }
}

static void one_after_the_other(void (*part)(int), int parts) { for (int i = 0; i < parts; i++) part(i); }
void (*p_share)(void (*part)(int), int parts) = one_after_the_other;

void p_finish(uint16_t *out, int phase, int depth, int lx, int haze)
{
    p_light_t *col = s_fin.col;
    for (int x = 0; x < ART_W; x++) {
        if (x == 0 || lx) col[x] = p_sky_light(phase - x * lx / 256 + 1024, depth);
        else col[x] = col[0];
        if (!lx && x == 0 && haze) { col[0].r = (int16_t)(col[0].r * (256 - haze) / 256); col[0].g = (int16_t)(col[0].g * (256 - haze) / 256); col[0].b = (int16_t)(col[0].b * (270 - haze) / 270); }
    }
    s_fin.out = out;
    s_fin.plain = !s_has_glow && !lx && col[0].r == 256 && col[0].g == 256 && col[0].b == 256;
    p_share(finish_part, PARTS);
}
