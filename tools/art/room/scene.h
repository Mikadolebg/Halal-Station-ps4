// The living room: metres, the floor at y = 0, the wall of the television at
// z = 0, and the one who watches towards +z. Nobody is in it, and nothing is
// written in it.
#pragma once
#include "math.h"
enum { NONE, WALL, CEIL, OAK, SKIRT, METAL, SKY, LINEN, TVBODY, WALNUT, BRASS, CONSOLE, GLOSS, GLOBE, BOOK, CERAMIC, SHADE, POT, LEAF, SOFA, CUSHION, THROW, PAD, BAR, PLINTH };

// ---- shapes -------------------------------------------------------------------
G float box(V p, V b, float r = 0.f) { V q = v3(fabsf(p.x) - b.x + r, fabsf(p.y) - b.y + r, fabsf(p.z) - b.z + r); V m = v3(fmaxf(q.x, 0.f), fmaxf(q.y, 0.f), fmaxf(q.z, 0.f)); return len(m) + fminf(fmaxf(q.x, fmaxf(q.y, q.z)), 0.f) - r; }
G float drum(V p, float r0, float r1, float h, float e = 0.f) { // upright, its middle at 0
  float t = clampf((p.y + h) / (2 * h)), r = mixf(r0, r1, t) - e, x = len2(p.x, p.z) - r, y = fabsf(p.y) - h + e; return fminf(fmaxf(x, y), 0.f) + len2(fmaxf(x, 0.f), fmaxf(y, 0.f)) - e; }
G float stick(V p, V a, V b, float ra, float rb) { V pa = p - a, ba = b - a; float h = clampf(dot(pa, ba) / dot(ba, ba)); return len(pa - ba * h) - mixf(ra, rb, h); }
G float smin(float a, float b, float k) { float h = fmaxf(k - fabsf(a - b), 0.f) / k; return fminf(a, b) - h * h * k * .25f; }
struct Hit { float d; int id; };
G void put(Hit &h, float d, int id) { if (d < h.d) { h.d = d; h.id = id; } }

// ---- where things are -----------------------------------------------------------
#define U_ .00075f            // a pixel of the app, on the wall: a television of 65 inches
#define TVY 1.24f
#define TVZ .062f             // the front of the television
#define WX0 -2.42f
#define WX1 -1.26f
#define WY0 .62f
#define WY1 2.34f
#define LAMPX 1.20f
#define LAMPZ .40f
#define LAMPY 1.56f

G float curtain(V p, float x0, float x1, float phase) {
  float top = clampf((p.y - .02f) / 2.42f), a = mixf(.036f, .024f, top), u = p.x * 74.f + phase + 1.1f * sinf(p.x * 13.f + phase) + .5f * sinf(p.y * 1.3f + p.x * 5.f);
  float z = .115f + a * sinf(u) + .012f * sinf(u * .37f + p.y * .9f), d = (fabsf(p.z - z) - .0022f) * .36f;
  float bx = fmaxf(x0 - p.x, p.x - x1), by = fmaxf(.015f - p.y, p.y - 2.44f); return fmaxf(d, fmaxf(bx, by));
}
G float blade(V p, V at, float turn, float lean, float h, float w) { // a leaf of a snake plant
  p = p - at; float c = cosf(turn), s = sinf(turn); p = v3(c * p.x + s * p.z, p.y, -s * p.x + c * p.z);
  float t = clampf(p.y / h); p.z -= lean * t * t; p.x -= .012f * sinf(t * 5.f + turn * 3.f);
  float half = w * (0.55f + 1.5f * t * (1.f - t)) * sqrtf(fmaxf(0.f, 1.f - t * t * t * t)); float curl = .22f * p.x * p.x / w;
  float dx = fmaxf(fabsf(p.x) - half, 0.f), dz = fmaxf(fabsf(p.z - curl) - .0025f, 0.f), dy = fmaxf(fmaxf(-p.y, p.y - .955f * h), 0.f); return (sqrtf(dx * dx + dy * dy + dz * dz) - .0015f) * .72f;
}
G Hit scene(V p) {
  Hit h = {1e9f, NONE};
  // The shell, and the window in its wall.
  V w = v3(p.x - (WX0 + WX1) * .5f, p.y - (WY0 + WY1) * .5f, p.z); float hole = box(w, v3((WX1 - WX0) * .5f, (WY1 - WY0) * .5f, .4f));
  put(h, fmaxf(p.z, -hole), WALL); put(h, p.z + .24f, SKY); put(h, p.y, OAK); put(h, 2.66f - p.y, CEIL); put(h, 3.2f - fabsf(p.x), WALL); put(h, 7.2f - p.z, WALL);
  put(h, box(v3(p.x, p.y - .045f, p.z), v3(3.2f, .045f, .013f), .004f), SKIRT);
  float near = box(v3(w.x, w.y - .02f, p.z), v3(1.1f, 1.26f, .26f));
  if (near < h.d) {
    float ex = fabsf(w.x) - (WX1 - WX0) * .5f, ey = fabsf(w.y) - (WY1 - WY0) * .5f, frame = fmaxf(fmaxf(ex, ey), -fmaxf(ex + .038f, ey + .038f)), z = fabsf(p.z + .11f) - .022f;
    frame = fminf(frame, fmaxf(fabsf(w.x) - .017f, ey)); frame = fminf(frame, fmaxf(fabsf(w.y - .36f) - .013f, ex)); put(h, fmaxf(frame, z), METAL);
    put(h, box(v3(w.x, p.y - WY0 + .012f, p.z - .01f), v3((WX1 - WX0) * .5f + .03f, .014f, .05f), .004f), SKIRT);
    put(h, curtain(p, -2.80f, -2.16f, 0.f), LINEN); put(h, curtain(p, -1.47f, -1.05f, 2.f), LINEN);
    put(h, stick(p, v3(-2.86f, 2.47f, .115f), v3(-.98f, 2.47f, .115f), .0085f, .0085f), METAL);
  }
  // The television. Its picture is not here: that is the hole.
  put(h, box(v3(p.x, p.y - TVY, p.z - .040f), v3(971.f * U_, 551.f * U_, .021f), .012f), TVBODY);
  put(h, box(v3(p.x, p.y - TVY, p.z - .012f), v3(.30f, .20f, .012f)), TVBODY);
  // The low cabinet, its slats, and what stands on it.
  V c = v3(p.x - .05f, p.y - .33f, p.z - .245f); near = box(c, v3(1.24f, .34f, .23f));
  if (near < h.d) {
    float slats = .0032f * cosf(p.x * 6.28318f / .026f) * stepsm(.17f, .20f, c.z) * stepsm(.135f, .125f, fabsf(c.y + .01f));
    put(h, (box(v3(c.x, c.y + .012f, c.z), v3(1.18f, .148f, .196f), .006f) + slats) * .82f, WALNUT);
    put(h, box(v3(c.x, c.y - .150f, c.z), v3(1.205f, .0125f, .212f), .005f), WALNUT);
    float lx = fabsf(c.x) - 1.02f, lz = fabsf(c.z) - .15f; put(h, stick(v3(lx, p.y, lz), v3(.02f, 0, .012f), v3(0, .18f, 0), .011f, .017f), WALNUT);
  }
  near = box(v3(p.x, p.y - .62f, p.z - .24f), v3(1.12f, .14f, .20f));
  if (near < h.d) {
    // A PS4, seen from its front: two slabs that lean, and the line of light.
    V k = v3(p.x - .47f, p.y - .4925f - .0275f, p.z - .235f); k.z += k.y * .32f; 
    put(h, box(v3(k.x, k.y - .0145f, k.z), v3(.1375f, .0125f, .1525f), .0015f) * .95f, k.x < -.045f ? GLOSS : CONSOLE);
    put(h, box(v3(k.x, k.y + .0135f, k.z), v3(.1375f, .0120f, .1525f), .0015f) * .95f, CONSOLE);
    put(h, box(k, v3(.133f, .004f, .149f)) * .95f, CONSOLE);
    put(h, box(v3(k.x + .0445f, k.y - .0272f, k.z), v3(.0012f, .0007f, .150f)) * .95f, BAR);
    // Its controller.
    V d = v3(p.x - .83f, p.y - .4925f, p.z - .30f); { float a = .35f, cs = cosf(a), sn = sinf(a); d = v3(cs * d.x + sn * d.z, d.y, -sn * d.x + cs * d.z); }
    float body = box(v3(d.x, d.y - .034f, d.z), v3(.062f, .017f, .030f), .015f), gx = fabsf(d.x); float grip = stick(v3(gx, d.y, d.z), v3(.058f, .036f, -.006f), v3(.077f, .021f, .062f), .021f, .016f);
    body = smin(body, grip, .022f); put(h, body * .95f, PAD); put(h, drum(v3(gx - .027f, d.y - .056f, d.z - .018f), .0085f, .0095f, .006f, .002f), PAD);
    put(h, box(v3(d.x, d.y - .038f, d.z + .031f), v3(.018f, .005f, .003f), .002f), BAR);
    // A globe of opal glass. Between the two, the apps stand (app/homes.c).
    put(h, len(p - v3(-.93f, .604f, .235f)) - .088f, GLOBE); put(h, drum(v3(p.x + .93f, p.y - .502f, p.z - .235f), .058f, .050f, .010f, .003f), BRASS);
  }
  // The lamp that stands.
  near = len2(p.x - LAMPX, p.z - LAMPZ) - .20f;
  if (near < h.d) {
    V l = v3(p.x - LAMPX, p.y, p.z - LAMPZ); put(h, drum(v3(l.x, l.y - .010f, l.z), .135f, .130f, .010f, .004f), BRASS); put(h, stick(l, v3(0, .02f, 0), v3(0, LAMPY, 0), .0075f, .0075f), BRASS); put(h, drum(v3(l.x, l.y - LAMPY, l.z), .195f, .150f, .135f, .003f), SHADE);
  }
  // The plant in its corner.
  near = box(v3(p.x - 1.64f, p.y - .55f, p.z - .36f), v3(.30f, .62f, .30f));
  if (near < h.d) {
    V q = v3(p.x - 1.64f, p.y, p.z - .36f); put(h, drum(v3(q.x, q.y - .20f, q.z), .125f, .155f, .20f, .012f), POT); put(h, drum(v3(q.x, q.y - .37f, q.z), .13f, .135f, .012f), PLINTH);
    for (int i = 0; i < 11; i++) { float a = i * 2.39996f, r = .018f + .0082f * i; put(h, blade(q, v3(r * cosf(a), .37f, r * sinf(a)), a + 1.57f + .5f * hash1(i, 5), -.05f - .011f * i, .78f - .034f * i + .06f * hash1(i, 9), .030f), LEAF); }
  }
  // The sofa, seen from behind.
  near = box(v3(p.x - .98f, p.y - .40f, p.z - 2.55f), v3(1.32f, .46f, .60f));
  if (near < h.d) {
    float x = p.x - .98f, soft = .004f * sinf(p.x * 6.f + p.y * 9.f) + .003f * sinf(p.x * 17.f + 1.f);
    put(h, (box(v3(x, p.y - .37f, p.z - 2.94f), v3(1.16f, .29f, .095f), .055f) + soft) * .93f, SOFA);
    put(h, (box(v3(fabsf(x) - 1.13f, p.y - .32f, p.z - 2.56f), v3(.11f, .22f, .46f), .06f) + soft) * .93f, SOFA);
    put(h, box(v3(x, p.y - .24f, p.z - 2.52f), v3(1.05f, .15f, .42f), .05f), SOFA);
    for (int i = -1; i <= 1; i++) { V q = v3(x - i * .69f, p.y - .575f, p.z - 2.735f); q.z += q.y * .22f; float puff = .035f * (1.f - clampf(q.x * q.x / .12f)), crown = .018f * (1.f - clampf(q.x * q.x / .10f)); q.y -= crown * clampf(q.y / .2f); put(h, (box(q, v3(.338f, .195f, .085f + puff), .075f)) * .84f, SOFA); }
    V q = v3(x + .17f, p.y - .655f, p.z - 2.64f); { float a = -.16f, cs = cosf(a), sn = sinf(a); q = v3(cs * q.x + sn * q.y, -sn * q.x + cs * q.y, q.z + q.y * .25f); } float bulge = .055f * (1.f - clampf((q.x * q.x + q.y * q.y) / .075f)); put(h, box(q, v3(.205f, .205f, .03f + bulge), .03f) * .84f, CUSHION);
    float lx = fabsf(x) - 1.12f; put(h, stick(v3(lx, p.y, fabsf(p.z - 2.55f) - .40f), v3(0, 0, 0), v3(0, .13f, 0), .012f, .016f), BRASS);
    // A throw over its back.
    float fold = .006f * sinf(p.x * 52.f + p.y * 3.f) + .004f * sinf(p.x * 23.f), t = box(v3(x, p.y - .37f, p.z - 2.94f), v3(1.16f, .305f, .110f), .062f) + fold; t = fmaxf(fabsf(t) - .005f, fabsf(p.x - .22f - .02f * sinf(p.y * 7.f)) - .175f); t = fmaxf(t, (p.z > 2.94f ? .27f + .012f * sinf(p.x * 210.f) : .50f) - p.y); put(h, t * .8f, THROW);
  }
  return h;
}
G float dist(V p) { return scene(p).d; }
G V normal(V p, float e = 4e-4f) { const float k = .57735f; V a = v3(k, -k, -k), b = v3(-k, -k, k), c = v3(-k, k, -k), d = v3(k, k, k); return norm(a * dist(p + a * e) + b * dist(p + b * e) + c * dist(p + c * e) + d * dist(p + d * e)); }

// ---- what things are made of ------------------------------------------------------
struct Mat { V a; float spec, rough; };
G float weave(float u, float v) { float a = sinf(u) * sinf(v); return .5f + .5f * a; }
G V wood(float along, float across, int plank, V dark, V light) { float g = fbm(along * 1.4f + plank * 7.3f, across * 26.f + 2.2f * fbm(along * 1.1f, across * 5.f, 40 + plank), plank), f = fbm(along * 9.f, across * 210.f, 90 + plank); return mixv(dark, light, clampf(.18f + 1.05f * (g - .25f) + .34f * (f - .5f))); }
G V dusk(V p) { // the sky at the end of the day, and far lights that are not sharp
  float y = clampf((p.y - WY0) / (WY1 - WY0)); V c = mixv(mixv(v3(.95f, .47f, .24f), v3(.50f, .36f, .44f), stepsm(.0f, .30f, y)), mixv(v3(.17f, .25f, .50f), v3(.05f, .11f, .31f), stepsm(.55f, 1.f, y)), stepsm(.12f, .62f, y));
  float ridge = .15f + .05f * fbm(p.x * 2.6f, 3.f, 7) + .035f * noise2(p.x * 9.f, 1.f, 8); c = mixv(v3(.035f, .045f, .085f), c, stepsm(ridge - .03f, ridge + .05f, y));
  for (int i = 0; i < 16; i++) { float x = mixf(WX0, WX1, hash1(i, 21)), yy = WY0 + (.02f + .13f * hash1(i, 22)) * (WY1 - WY0), r = .012f + .014f * hash1(i, 23), d = len2(p.x - x, p.y - yy); c += (hash1(i, 24) > .45f ? v3(1.f, .62f, .28f) : v3(.75f, .82f, 1.f)) * (.75f * hash1(i, 25) + .25f) * stepsm(r, r * .72f, d); }
  return c;
}
G Mat matter(V p, V n, int id) {
  Mat m = {v3(.5f), 0.f, 1.f};
  switch (id) {
    case WALL: { float f = fbm(p.x * 3.1f + p.z, p.y * 3.1f, 1), g = fbm((p.x + p.z) * 130.f, p.y * 130.f, 2); m.a = v3(.665f, .625f, .570f) * (1.f + .07f * (f - .5f) + .035f * (g - .5f)); break; }
    case CEIL: m.a = v3(.78f, .76f, .73f); break;
    case SKIRT: m.a = v3(.66f, .61f, .55f); m.spec = .02f; m.rough = .4f; break;
    case OAK: { float w = .142f; int k = (int)floorf(p.z / w); float s = p.x + hash1(k, 77) * 1.9f, L = 1.75f; int e = (int)floorf(s / L); int id2 = k * 57 + e; float u = p.z - k * w, x = s - e * L; m.a = wood(p.x, u, id2 & 255, v3(.235f, .135f, .070f), v3(.43f, .275f, .160f)) * (.86f + .28f * hash1(id2, 5)); float gap = fminf(fminf(u, w - u), fminf(x, L - x)); m.a = m.a * (.30f + .70f * stepsm(.0004f, .0022f, gap)); m.spec = .045f; m.rough = .16f + .10f * fbm(p.x * 6.f, p.z * 40.f, 12); break; }
    case METAL: m.a = v3(.022f, .023f, .026f); m.spec = .04f; m.rough = .30f; break;
    case LINEN: { float t = .5f * weave(p.x * 2600.f, p.y * 1500.f) + .5f * fbm(p.x * 150.f, p.y * 22.f, 31); m.a = v3(.70f, .635f, .55f) * (.88f + .22f * t); break; }
    case TVBODY: m.a = v3(.012f, .013f, .016f); m.spec = .04f; m.rough = .28f; break;
    case WALNUT: m.a = wood(p.x, p.y + p.z * .7f, 3, v3(.115f, .058f, .031f), v3(.300f, .168f, .092f)); if (p.z > .43f && p.y > .19f && p.y < .465f) { float s = p.x * 6.28318f / .026f; m.a = m.a * (.62f + .38f * (.5f - .5f * cosf(s))); } m.spec = .04f; m.rough = .34f; break;
    case BRASS: m.a = v3(.10f, .062f, .024f); m.spec = .62f; m.rough = .26f; break;
    case CONSOLE: m.a = v3(.017f, .018f, .021f); m.spec = .035f; m.rough = .42f; break;
    case GLOSS: m.a = v3(.008f, .008f, .010f); m.spec = .06f; m.rough = .07f; break;
    case PAD: m.a = v3(.020f, .021f, .025f); m.spec = .035f; m.rough = .45f; break;
    case BOOK: { int k = (int)clampf(floorf((p.y - .4925f) / .029f), 0.f, 2.f); V c = k == 0 ? v3(.055f, .085f, .15f) : k == 1 ? v3(.44f, .345f, .235f) : v3(.23f, .10f, .065f); float y = fractf_((p.y - .4925f) / .029f); bool paper = fabsf(n.y) < .5f && y > .17f && y < .83f && n.z < .5f; m.a = paper ? v3(.62f, .56f, .45f) * (.86f + .14f * sinf(p.y * 9000.f)) : c * (.92f + .16f * fbm(p.x * 300.f, p.z * 300.f, 4)); m.spec = .02f; m.rough = .5f; break; }
    case CERAMIC: m.a = v3(.66f, .60f, .52f) * (.9f + .2f * fbm(p.x * 60.f, p.y * 90.f, 6)); m.spec = .04f; m.rough = .3f; break;
    case POT: m.a = v3(.60f, .56f, .50f) * (.88f + .24f * fbm(p.x * 34.f + p.z * 20.f, p.y * 34.f, 8)); m.spec = .02f; m.rough = .5f; break;
    case PLINTH: m.a = v3(.05f, .036f, .025f) * (.6f + .8f * fbm(p.x * 160.f, p.z * 160.f, 3)); break;
    case LEAF: { float b = fbm(p.x * 26.f + p.z * 26.f, p.y * 46.f, 11); m.a = mixv(v3(.016f, .055f, .024f), v3(.115f, .200f, .085f), stepsm(.42f, .62f, b)); m.spec = .04f; m.rough = .36f; break; }
    case SOFA: { float t = weave(p.x * 1500.f + 700.f * p.z, p.y * 1500.f + 700.f * p.z), f = fbm(p.x * 210.f, p.y * 210.f + p.z * 210.f, 13); m.a = v3(.300f, .330f, .350f) * (.66f + .24f * t + .52f * f); break; }
    case CUSHION: { float s = .075f, a = fabsf(fractf_((p.x + p.y) / s) - .5f), b = fabsf(fractf_((p.x - p.y) / s) - .5f); float l = stepsm(.42f, .46f, fmaxf(a, b)); m.a = mixv(v3(.50f, .315f, .150f), v3(.70f, .62f, .50f), l) * (.80f + .40f * fbm(p.x * 260.f, p.y * 260.f, 14)); break; }
    case THROW: { float k = .5f + .5f * sinf(p.y * 420.f + p.z * 420.f), l = .5f + .5f * sinf(p.x * 330.f); float s = stepsm(.34f, .35f, p.y) * stepsm(.385f, .375f, p.y); m.a = mixv(v3(.66f, .60f, .51f), v3(.30f, .25f, .20f), s) * (.62f + .30f * k + .22f * l) ; break; }
    default: break;
  }
  return m;
}
