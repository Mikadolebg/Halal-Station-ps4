// The living room, computed with real light.
//   room bake OUT.bin SAMPLES           what each light gives to each point, seen from three places
//   room frames OUT.bin PATH W H [N]    pictures along PATH (lines "x y width eye"), to the standard output:
//                                       four pictures in one (the lamps and the window; the left, the middle
//                                       and the right of the television, as if it was white)
#include "scene.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#ifdef _WIN32
#include <fcntl.h>
#include <io.h>
#endif
#define LAYERS 4
#define CAMS 1
#define PI_ 3.14159265f
struct Layers { V l[LAYERS]; };
struct Cam { V eye; float x0, y0, step; int w, h; };        // a pixel of the app at (x0, y0), then `step` of them for each point
struct Point { float t; V n; int id; };
struct Bake { Cam cam; Point *g; V *e; V *s; float *m; };    // what is seen, the light it receives, what it reflects, how noisy
G V place(float x, float y) { return v3((x - 960.f) * U_, TVY - (y - 540.f) * U_, TVZ); }
#define CHECK(x) do { cudaError_t e_ = (x); if (e_ != cudaSuccess) { fprintf(stderr, "%s (line %d)\n", cudaGetErrorString(e_), __LINE__); exit(1); } } while (0)

G bool march(V o, V d, float &t, Hit &h, float most = 13.f, int steps = 220) {
  for (int i = 0; i < steps && t < most; i++) { h = scene(o + d * t); if (h.d < fmaxf(2.5e-4f, 1.6e-4f * t)) return true; t += h.d; }
  return t < most;
}
G bool clear_(V o, V to) {
  V d = to - o; float far = len(d), t = .002f; d = d / far;
  for (int i = 0; i < 90; i++) { if (t > far - .004f) return true; float s = dist(o + d * t); if (s < 2.5e-4f) return false; t += fmaxf(s, 4e-4f); }
  return t > far - .03f;
}
// ---- the lights -------------------------------------------------------------------
G V emission(V p, V n, int id) {
  if (id == SKY) return dusk(p) * 1.5f;
  if (id == SHADE) { if (fabsf(n.y) > .8f) return v3(1.f, .66f, .36f) * 6.f; float y = (p.y - LAMPY) / .135f; return v3(1.f, .60f, .29f) * (.42f + .86f * expf(-2.2f * (y + .15f) * (y + .15f))) * (.90f + .10f * weave(atan2f(p.z - LAMPZ, p.x - LAMPX) * 420.f, p.y * 2200.f)); }
  if (id == GLOBE) return v3(1.f, .66f, .36f) * (.45f + .95f * fmaxf(n.z, 0.f) + .15f * n.y);
  if (id == BAR) return v3(.20f, .42f, 1.f) * 1.6f;
  return v3(0.f);
}
G int zone(float x) { return x < -320.f * U_ ? 1 : x < 320.f * U_ ? 2 : 3; }
struct Lamp { V p, n, L; float k; int layer; bool all; };  // k: its area over how often it is chosen
G Lamp pick(Rng &r) {
  Lamp s; s.all = false; s.layer = 0; float c = r.f(), a = r.f(), b = r.f();
  if (c < .17f) { s.p = v3(mixf(WX0, WX1, a), mixf(WY0, WY1, b), -.236f); s.n = v3(0, 0, 1); s.L = dusk(s.p) * 3.6f; s.k = (WX1 - WX0) * (WY1 - WY0) / .17f; }
  else if (c < .37f) { float f = a * 6.28318f, y = 2 * b - 1, R = mixf(.195f, .150f, b) + .001f; s.n = norm(v3(cosf(f), .16f, sinf(f))); s.p = v3(LAMPX + R * cosf(f), LAMPY + y * .135f, LAMPZ + R * sinf(f)); s.L = v3(1.f, .60f, .29f) * 2.4f * (.42f + .86f * expf(-2.2f * (y + .15f) * (y + .15f))); s.k = 6.28318f * .1725f * .27f / .20f; }
  else if (c < .52f) { bool up = r.f() < .5f; float R = (up ? .145f : .19f), q = R * sqrtf(a), f = b * 6.28318f; s.p = v3(LAMPX + q * cosf(f), LAMPY + (up ? .1362f : -.1362f), LAMPZ + q * sinf(f)); s.n = v3(0, up ? 1.f : -1.f, 0); s.L = v3(1.f, .66f, .36f) * 11.f; s.k = PI_ * R * R / .075f; }
  else if (c < .62f) { float y = 2 * a - 1, q = sqrtf(fmaxf(0.f, 1 - y * y)), f = b * 6.28318f; s.n = v3(q * cosf(f), y, q * sinf(f)); s.p = v3(-.93f, .604f, .235f) + s.n * .0885f; s.L = v3(1.f, .64f, .33f) * (3.4f + .9f * y); s.k = 4 * PI_ * .0885f * .0885f / .10f; }
  else if (c < .70f) { s.p = v3(mixf(-1.4f, 1.4f, a), 2.6f, mixf(5.4f, 6.6f, b)); s.n = v3(0, -1, 0); s.L = v3(1.f, .84f, .68f) * 1.9f; s.k = 2.8f * 1.2f / .08f; }
  else if (c < .87f) { s.p = v3((a - .5f) * 1920.f * U_, TVY + (b - .5f) * 1080.f * U_, TVZ + .0005f); s.n = v3(0, 0, 1); s.L = v3(2.9f); s.k = 1920.f * U_ * 1080.f * U_ / .17f; s.layer = zone(s.p.x); }
  else { // the strip of light behind it, that takes the colours of its picture
    float w = 860.f * U_, h = 455.f * U_, q = a * 4 * (w + h), x, y; if (q < 2 * w) { x = q - w; y = h; } else if (q < 4 * w) { x = q - 3 * w; y = -h; } else if (q < 4 * w + 2 * h) { x = -w; y = q - 4 * w - h; } else { x = w; y = q - 4 * w - 3 * h; }
    s.p = v3(x, TVY + y, .0135f); s.n = v3(0, 0, -1); s.L = v3(150.f); s.k = 4 * (w + h) * .011f / .13f; s.layer = zone(x); s.all = true; }
  return s;
}
G void light(Layers &out, V p, V n, V T, Rng &r, bool linen = false) {
  Lamp s = pick(r); V d = s.p - p; float q = dot(d, d); d = d / sqrtf(q); float a = dot(n, d), b = s.all ? .5f : -dot(s.n, d);
  if (linen && a < 0) { n = -n; a = -a; T = T * .62f; p = p + n * .006f; }
  if (a <= 0 || b <= 0) return;
  V o = p + n * .0012f; if (!clear_(o, s.p + (s.all ? v3(0.f) : s.n * .0008f))) return;
  out.l[s.layer] += T * s.L * fminf(a * b * s.k / (PI_ * fmaxf(q, 1e-4f)), 30.f);
}
G V hemisphere(V n, Rng &r) { float u = r.f() * 2 - 1, f = r.f() * 6.28318f, q = sqrtf(fmaxf(0.f, 1 - u * u)); return norm(n + v3(q * cosf(f), q * sinf(f), u) * .9999f); }
G V gloss(V d, V n, float rough, Rng &r) { float a = rough * rough, x = r.f(), c = sqrtf((1 - x) / (1 + (a * a - 1) * x)), s = sqrtf(fmaxf(0.f, 1 - c * c)), f = r.f() * 6.28318f; V t = norm(fabsf(n.y) < .9f ? cross(v3(0, 1, 0), n) : cross(v3(1, 0, 0), n)), b = cross(n, t), h = norm(t * (s * cosf(f)) + b * (s * sinf(f)) + n * c); return d - h * (2 * dot(d, h)); }
G float mirror(Mat m, float c) { float k = 1 - clampf(c), k5 = k * k * k * k * k; return m.spec + (fmaxf(1 - m.rough, m.spec) - m.spec) * k5 * (m.spec > 0 ? 1.f : 0.f); }
G V within(V p, float x) { return v3(fminf(p.x, x), fminf(p.y, x), fminf(p.z, x)); }

// What comes along a ray, from every light.
G void follow(Layers &out, V o, V d, V T, bool sees, int bounces, Rng &r) {
  for (int i = 0; i < bounces; i++) {
    float t = .0015f; Hit h; if (!march(o, d, t, h, 13.f, 110)) return;
    V p = o + d * t;
    if (h.id == SKY || h.id == SHADE || h.id == GLOBE || h.id == BAR) { if (sees || h.id == BAR) out.l[0] += T * within(emission(p, normal(p), h.id), 4.f); return; }
    if (h.id == TVBODY && sees && p.z > TVZ - .004f && fabsf(p.x) < 960.f * U_ && fabsf(p.y - TVY) < 540.f * U_) { out.l[zone(p.x)] += T * 1.15f; return; }
    V n = normal(p, 6e-4f); if (dot(n, d) > 0) n = -n;
    Mat m = matter(p, n, h.id); light(out, p, n, T * m.a, r, h.id == LINEN);
    float k = m.spec > 0 ? mirror(m, -dot(n, d)) : 0.f; V b = p + n * .0012f;
    if (k > 0 && r.f() < k) { V e = gloss(d, n, m.rough, r); if (dot(e, n) <= 0) return; d = e; sees = true; } else { d = hemisphere(n, r); T = T * m.a; sees = false; }
    o = b; float q = fmaxf(T.x, fmaxf(T.y, T.z)); if (i > 1) { if (r.f() > q) return; T = T / fmaxf(q, 1e-3f); }
  }
}
G V along(Cam c, float px, float py) { return norm(place(c.x0 + px * c.step, c.y0 + py * c.step) - c.eye); }
__global__ void see(Cam c, Point *g, int row, int rows) {
  int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y + row; if (x >= c.w || y >= c.h || y >= row + rows) return;
  V d = along(c, x + .5f, y + .5f); float t = .05f; Hit h; Point p; p.id = NONE; p.t = 0; p.n = v3(0, 0, 1);
  if (march(c.eye, d, t, h, 14.f, 400)) { p.t = t; p.id = h.id; p.n = normal(c.eye + d * t, 5e-4f); if (dot(p.n, d) > 0) p.n = -p.n; } g[y * c.w + x] = p;
}
__global__ void gather(Cam c, const Point *g, V *e, V *s, float *m, int row, int rows, int from, int n) {
  int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y + row; if (x >= c.w || y >= c.h || y >= row + rows) return;
  int i = y * c.w + x; Point q = g[i]; if (q.id == NONE || q.id == SKY || q.id == SHADE || q.id == GLOBE || q.id == BAR) return;
  V d = along(c, x + .5f, y + .5f), p = c.eye + d * q.t; Mat a = matter(p, q.n, q.id); float k = a.spec > 0 ? mirror(a, -dot(q.n, d)) : 0.f; V o = p + q.n * .0012f;
  for (int j = 0; j < n; j++) {
    Rng r(x, y, from + j); Layers E, S; for (int l = 0; l < LAYERS; l++) E.l[l] = S.l[l] = v3(0.f);
    light(E, p, q.n, v3(1.f), r, q.id == LINEN); light(E, p, q.n, v3(1.f), r, q.id == LINEN); for (int l = 0; l < LAYERS; l++) E.l[l] = E.l[l] * .5f;
    follow(E, o, hemisphere(q.n, r), v3(1.f), false, 4, r);
    if (k > 0) { V b = gloss(d, q.n, a.rough, r); if (dot(b, q.n) > 0) follow(S, o, b, v3(k), true, 3, r); }
    for (int l = 0; l < LAYERS; l++) { V v = within(E.l[l], 12.f); e[i * LAYERS + l] += v; s[i * LAYERS + l] += within(S.l[l], 8.f); float u = v.x * .3f + v.y * .59f + v.z * .11f; m[i * LAYERS + l] += u * u; }
  }
}
__global__ void settle(int count, V *e, V *s, float *m, int n) { int i = blockIdx.x * blockDim.x + threadIdx.x; if (i >= count) return; e[i] = e[i] / n; s[i] = s[i] / n; float u = e[i].x * .3f + e[i].y * .59f + e[i].z * .11f; m[i] = fmaxf(0.f, m[i] / n - u * u) / n; }
// The noise that is left goes; the shapes and the shadows stay.
__global__ void calm(Cam c, const Point *g, const V *in, const float *vin, V *out, float *vout, int gap, float sharp) {
  int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y; if (x >= c.w || y >= c.h) return;
  int i = y * c.w + x; Point q = g[i]; const float K[3] = {.375f, .25f, .0625f}; V d0 = along(c, x + .5f, y + .5f), p0 = c.eye + d0 * q.t;
  float var[LAYERS]; for (int l = 0; l < LAYERS; l++) { float a = 0, w = 0; for (int j = -1; j <= 1; j++) for (int k = -1; k <= 1; k++) { int X = min(max(x + k, 0), c.w - 1), Y = min(max(y + j, 0), c.h - 1); float b = 1.f / (1 + abs(j) + abs(k)); a += vin[(Y * c.w + X) * LAYERS + l] * b; w += b; } var[l] = a / w; }
  V sum[LAYERS]; float vs[LAYERS], ws[LAYERS]; for (int l = 0; l < LAYERS; l++) { sum[l] = v3(0.f); vs[l] = ws[l] = 0; }
  for (int j = -2; j <= 2; j++) for (int k = -2; k <= 2; k++) {
    int X = x + k * gap, Y = y + j * gap; if (X < 0 || Y < 0 || X >= c.w || Y >= c.h) continue; int o = Y * c.w + X; const Point &a = g[o]; if (a.id != q.id) continue;
    V p = c.eye + along(c, X + .5f, Y + .5f) * a.t; float off = fabsf(dot(p - p0, q.n)), nn = fmaxf(0.f, dot(a.n, q.n)); float w = K[abs(j)] * K[abs(k)] * powf(nn, 48.f) * expf(-off / (.0025f + .0008f * gap)); if (w < 1e-5f) continue;
    for (int l = 0; l < LAYERS; l++) { V A = in[i * LAYERS + l], B = in[o * LAYERS + l], D = A - B; float u = fabsf(D.x * .3f + D.y * .59f + D.z * .11f), z = w * expf(-u / (sharp * sqrtf(var[l]) + 1e-5f)); sum[l] += B * z; vs[l] += z * z * vin[o * LAYERS + l]; ws[l] += z; }
  }
  for (int l = 0; l < LAYERS; l++) { if (ws[l] > 1e-6f) { out[i * LAYERS + l] = sum[l] / ws[l]; vout[i * LAYERS + l] = vs[l] / (ws[l] * ws[l]); } else { out[i * LAYERS + l] = in[i * LAYERS + l]; vout[i * LAYERS + l] = vin[i * LAYERS + l]; } }
}

// ---- a picture ---------------------------------------------------------------------
// The light was computed from three places; here every point finds it again.
G bool found(const Bake &b, V p, V n, int id, Layers &E, Layers &S, float loose) {
  V d = p - b.cam.eye; float k = (TVZ - b.cam.eye.z) / d.z; if (d.z >= -1e-4f) return false; V q = b.cam.eye + d * k; float t = len(d);
  float u = (q.x / U_ + 960.f - b.cam.x0) / b.cam.step - .5f, v = (540.f - (q.y - TVY) / U_ - b.cam.y0) / b.cam.step - .5f; int x = (int)floorf(u), y = (int)floorf(v); if (x < -1 || y < -1 || x > b.cam.w - 1 || y > b.cam.h - 1) return false;
  int R = loose > 1 ? 3 : 0; float w = 0; for (int l = 0; l < LAYERS; l++) E.l[l] = S.l[l] = v3(0.f);
  for (int j = -R; j <= 1 + R; j++) for (int i = -R; i <= 1 + R; i++) {
    int X = min(max(x + i, 0), b.cam.w - 1), Y = min(max(y + j, 0), b.cam.h - 1), o = Y * b.cam.w + X; const Point &g = b.g[o]; if (g.id != id) continue;
    float a = fmaxf(0.f, 1 + R - fabsf(u - (x + i))) * fmaxf(0.f, 1 + R - fabsf(v - (y + j))) / ((1 + R) * (1 + R)), z = fabsf(g.t - t), f = a * expf(-z / (.012f * loose)) * (.02f + powf(fmaxf(0.f, dot(g.n, n)), loose > 1 ? 4.f : 24.f)); if (f < 1e-5f) continue;
    for (int l = 0; l < LAYERS; l++) { E.l[l] += b.e[o * LAYERS + l] * f; S.l[l] += b.s[o * LAYERS + l] * f; } w += f;
  }
  if (w < (loose > 1 ? 1e-4f : .25f)) return false; for (int l = 0; l < LAYERS; l++) { E.l[l] = E.l[l] / w; S.l[l] = S.l[l] / w; } return true;
}
// A corner that no place saw (the sofa hid it): the light that falls around it.
G bool around(const Bake &b, V p, Layers &E, Layers &S) {
  V d = p - b.cam.eye; if (d.z >= -1e-4f) return false; V q = b.cam.eye + d * ((TVZ - b.cam.eye.z) / d.z);
  int x = (int)clampf((q.x / U_ + 960.f - b.cam.x0) / b.cam.step, 24.f, b.cam.w - 25.f), y = (int)clampf((540.f - (q.y - TVY) / U_ - b.cam.y0) / b.cam.step, 24.f, b.cam.h - 25.f);
  float w = 0; for (int l = 0; l < LAYERS; l++) E.l[l] = S.l[l] = v3(0.f);
  for (int j = -24; j <= 24; j += 4) for (int i = -24; i <= 24; i += 4) { int o = (y + j) * b.cam.w + x + i; const Point &g = b.g[o]; if (g.id == NONE || g.id == SKY || g.id == SHADE || g.id == GLOBE || g.id == BAR) continue; V at = b.cam.eye + norm(place(b.cam.x0 + (x + i + .5f) * b.cam.step, b.cam.y0 + (y + j + .5f) * b.cam.step) - b.cam.eye) * g.t; float f = 1.f / (.02f + dot(at - p, at - p)); for (int l = 0; l < LAYERS; l++) E.l[l] += b.e[o * LAYERS + l] * f; w += f; }
  if (w <= 0) return false; for (int l = 0; l < LAYERS; l++) E.l[l] = E.l[l] * (.8f / w); return true;
}
struct View { float x, y, w, eye; };
struct All { Bake b[CAMS]; };
#define FOCAL (5.2f / (5000.f * U_))
__global__ void paint(All a, View v0, View v1, float far0, int W, int H, int n, int seed, float iris, V *out) {
  int px = blockIdx.x * blockDim.x + threadIdx.x, py = blockIdx.y * blockDim.y + threadIdx.y; if (px >= W || py >= H) return;
  Layers sum; for (int l = 0; l < LAYERS; l++) sum.l[l] = v3(0.f);
  int side = (int)ceilf(sqrtf((float)n));
  for (int j = 0; j < n; j++) {
    Rng r(px, py, seed + j); float jx = (j % side + r.f()) / side, jy = (j / side + r.f()) / side, T = (j + r.f()) / n;
    float x = mixf(v0.x, v1.x, T), y = mixf(v0.y, v1.y, T), w = mixf(v0.w, v1.w, T), up = mixf(v0.eye, v1.eye, T), k = w / W, D = w * U_ * far0;
    V eye = place(x, y); eye.y += up; eye.z = TVZ + D; float f = r.f() * 6.28318f, q = sqrtf(r.f()) * iris; V at = place(x + (px + jx - W * .5f) * k, y + (py + jy - H * .5f) * k), from = eye + v3(q * cosf(f), q * sinf(f), 0); V d = norm(at - from);
    float t = .05f; Hit h; if (!march(from, d, t, h, 14.f, 300)) continue; V p = from + d * t;
    if (h.id == SKY || h.id == SHADE || h.id == GLOBE || h.id == BAR) { sum.l[0] += within(emission(p, h.id == SKY ? v3(0, 0, 1) : normal(p), h.id), 6.f); continue; }
    V nn = normal(p, 5e-4f); if (dot(nn, d) > 0) nn = -nn; Mat m = matter(p, nn, h.id); Layers E, S; float depth = eye.z; bool ok = false;
    // The nearest place that sees it, then the others; at worst, what is around.
    int order[CAMS]; for (int c = 0; c < CAMS; c++) order[c] = c; for (int c = 0; c < CAMS; c++) for (int e = c + 1; e < CAMS; e++) if (fabsf(a.b[order[e]].cam.eye.z - depth) < fabsf(a.b[order[c]].cam.eye.z - depth)) { int z = order[c]; order[c] = order[e]; order[e] = z; }
    Layers E2, S2; float mixing = 0;
    ok = found(a.b[order[0]], p, nn, h.id, E, S, 1.f);
    if (ok && found(a.b[order[1]], p, nn, h.id, E2, S2, 1.f)) { float d0 = fabsf(a.b[order[0]].cam.eye.z - depth), d1 = fabsf(a.b[order[1]].cam.eye.z - depth); mixing = d0 / fmaxf(d0 + d1, 1e-4f); for (int l = 0; l < LAYERS; l++) { E.l[l] = mixv(E.l[l], E2.l[l], mixing); S.l[l] = mixv(S.l[l], S2.l[l], mixing); } }
    for (int c = 1; c < CAMS && !ok; c++) ok = found(a.b[order[c]], p, nn, h.id, E, S, 1.f);
    for (int c = 0; c < CAMS && !ok; c++) ok = found(a.b[order[c]], p, nn, h.id, E, S, 8.f);
    for (int c = 0; c < CAMS && !ok; c++) ok = around(a.b[order[c]], p, E, S);
    if (ok) for (int l = 0; l < LAYERS; l++) sum.l[l] += m.a * E.l[l] + S.l[l];
  }
  for (int l = 0; l < LAYERS; l++) out[(py * W + px) * LAYERS + l] = sum.l[l] / n;
}
__global__ void pack(const V *in, unsigned char *out, int W, int H, int seed) { // 2 x 2 pictures, 8 bits, the dark well served
  int x = blockIdx.x * blockDim.x + threadIdx.x, y = blockIdx.y * blockDim.y + threadIdx.y; if (x >= W || y >= H) return;
  for (int l = 0; l < LAYERS; l++) { V v = in[(y * W + x) * LAYERS + l]; float top = l ? 1.f : 4.f; int X = x + (l & 1) * W, Y = y + (l >> 1) * H; float z = hash1(x, y, seed * 4 + l) - .5f; unsigned char *o = out + 3 * (Y * 2 * W + X); o[0] = (unsigned char)clampf(255.f * powf(clampf(v.x / top), 1 / 2.4f) + .5f + z, 0, 255); o[1] = (unsigned char)clampf(255.f * powf(clampf(v.y / top), 1 / 2.4f) + .5f + z, 0, 255); o[2] = (unsigned char)clampf(255.f * powf(clampf(v.z / top), 1 / 2.4f) + .5f + z, 0, 255); }
}

static Cam cam(float x, float y, float w, float h, float far_, float step, float up) { Cam c; c.eye = v3((x - 960) * U_, TVY - (y - 540) * U_ + up, TVZ + far_); c.x0 = x - w / 2; c.y0 = y - h / 2; c.step = step; c.w = (int)(w / step); c.h = (int)(h / step); return c; }
int main(int n, char **v) {
#ifdef _WIN32
  _setmode(_fileno(stdout), _O_BINARY);
#endif
  if (n < 4) { fprintf(stderr, "room bake OUT.bin SAMPLES [COARSE] | room frames OUT.bin PATH W H [N]\n"); return 1; }
  dim3 B(8, 8); auto grid = [&](int w, int h) { return dim3((w + 7) / 8, (h + 7) / 8); };
  if (!strcmp(v[1], "bake")) {
    int spp = atoi(v[3]); float coarse = n > 4 ? (float)atof(v[4]) : 1.f; FILE *f = fopen(v[2], "wb"); if (!f) return 1;
    Cam c[CAMS] = {cam(960, 780, 4200, 2560, 4.25f, 1.9f * coarse, .17f)}; // what the screen shows, and a little around it
    for (int k = 0; k < CAMS; k++) {
      size_t N = (size_t)c[k].w * c[k].h; Point *g; V *e, *s, *e2; float *m, *m2; CHECK(cudaMalloc(&g, N * sizeof(Point))); CHECK(cudaMalloc(&e, N * LAYERS * sizeof(V))); CHECK(cudaMalloc(&s, N * LAYERS * sizeof(V))); CHECK(cudaMalloc(&m, N * LAYERS * 4)); CHECK(cudaMemset(e, 0, N * LAYERS * sizeof(V))); CHECK(cudaMemset(s, 0, N * LAYERS * sizeof(V))); CHECK(cudaMemset(m, 0, N * LAYERS * 4));
      const int rows = 160; for (int y = 0; y < c[k].h; y += rows) { see<<<grid(c[k].w, rows), B>>>(c[k], g, y, rows); CHECK(cudaDeviceSynchronize()); }
      int each = 4; for (int i = 0; i < spp; i += each) { for (int y = 0; y < c[k].h; y += rows) { gather<<<grid(c[k].w, rows), B>>>(c[k], g, e, s, m, y, rows, i, each); CHECK(cudaDeviceSynchronize()); } if (i % 64 == 0) fprintf(stderr, "place %d: %d of %d\n", k + 1, i, spp); }
      settle<<<(unsigned)((N * LAYERS + 255) / 256), 256>>>((int)(N * LAYERS), e, s, m, spp);
      CHECK(cudaMalloc(&e2, N * LAYERS * sizeof(V))); CHECK(cudaMalloc(&m2, N * LAYERS * 4)); float *zero; CHECK(cudaMalloc(&zero, N * LAYERS * 4));
      for (int i = 0; i < 6; i++) { calm<<<grid(c[k].w, c[k].h), B>>>(c[k], g, e, m, e2, m2, 1 << i, 3.2f); CHECK(cudaDeviceSynchronize()); std::swap(e, e2); std::swap(m, m2); }
      std::vector<float> flat(N * LAYERS, 1.2e-3f); CHECK(cudaMemcpy(zero, flat.data(), N * LAYERS * 4, cudaMemcpyHostToDevice));
      for (int i = 0; i < 3; i++) { calm<<<grid(c[k].w, c[k].h), B>>>(c[k], g, s, zero, e2, m2, 1 << i, 2.f); CHECK(cudaDeviceSynchronize()); std::swap(s, e2); }
      std::vector<Point> hg(N); std::vector<V> he(N * LAYERS), hs(N * LAYERS); CHECK(cudaMemcpy(hg.data(), g, N * sizeof(Point), cudaMemcpyDeviceToHost)); CHECK(cudaMemcpy(he.data(), e, N * LAYERS * sizeof(V), cudaMemcpyDeviceToHost)); CHECK(cudaMemcpy(hs.data(), s, N * LAYERS * sizeof(V), cudaMemcpyDeviceToHost));
      fwrite(&c[k], sizeof(Cam), 1, f); fwrite(hg.data(), sizeof(Point), N, f); fwrite(he.data(), sizeof(V), N * LAYERS, f); fwrite(hs.data(), sizeof(V), N * LAYERS, f);
      cudaFree(g); cudaFree(e); cudaFree(s); cudaFree(m); cudaFree(e2); cudaFree(m2); cudaFree(zero);
    }
    fclose(f); return 0;
  }
  // frames
  All a; FILE *f = fopen(v[2], "rb"); if (!f) { fprintf(stderr, "no %s\n", v[2]); return 1; }
  for (int k = 0; k < CAMS; k++) { Bake &b = a.b[k]; if (fread(&b.cam, sizeof(Cam), 1, f) != 1) return 1; size_t N = (size_t)b.cam.w * b.cam.h; std::vector<Point> g(N); std::vector<V> e(N * LAYERS), s(N * LAYERS); if (fread(g.data(), sizeof(Point), N, f) != N || fread(e.data(), sizeof(V), N * LAYERS, f) != N * LAYERS || fread(s.data(), sizeof(V), N * LAYERS, f) != N * LAYERS) return 1; CHECK(cudaMalloc(&b.g, N * sizeof(Point))); CHECK(cudaMalloc(&b.e, N * LAYERS * sizeof(V))); CHECK(cudaMalloc(&b.s, N * LAYERS * sizeof(V))); b.m = nullptr; CHECK(cudaMemcpy(b.g, g.data(), N * sizeof(Point), cudaMemcpyHostToDevice)); CHECK(cudaMemcpy(b.e, e.data(), N * LAYERS * sizeof(V), cudaMemcpyHostToDevice)); CHECK(cudaMemcpy(b.s, s.data(), N * LAYERS * sizeof(V), cudaMemcpyHostToDevice)); }
  fclose(f); int W = atoi(v[4]), H = atoi(v[5]), N = n > 6 ? atoi(v[6]) : 16; std::vector<View> path; float focal = 0; FILE *q = fopen(v[3], "r"); if (!q) return 1; if (fscanf(q, "%f", &focal) != 1) return 1; View w; while (fscanf(q, "%f %f %f %f", &w.x, &w.y, &w.w, &w.eye) == 4) path.push_back(w); fclose(q);
  V *sum, *one; unsigned char *px; CHECK(cudaMalloc(&sum, (size_t)W * H * LAYERS * sizeof(V))); CHECK(cudaMalloc(&one, (size_t)W * H * LAYERS * sizeof(V))); CHECK(cudaMalloc(&px, (size_t)W * H * 12)); std::vector<unsigned char> host((size_t)W * H * 12);
  for (size_t i = 0; i < path.size(); i++) { // the shutter is open half of the time
    View A = path[i], P = path[i ? i - 1 : 0], Q = path[i + 1 < path.size() ? i + 1 : i], a0, a1; auto half = [](View u, View v, float t) { View r = {u.x + (v.x - u.x) * t, u.y + (v.y - u.y) * t, u.w + (v.w - u.w) * t, u.eye + (v.eye - u.eye) * t}; return r; }; a0 = half(A, P, .25f); a1 = half(A, Q, .25f);
    paint<<<grid(W, H), B>>>(a, a0, a1, focal, W, H, N, (int)(i * 1009), .0085f, one); CHECK(cudaDeviceSynchronize()); pack<<<grid(W, H), B>>>(one, px, W, H, (int)i); CHECK(cudaMemcpy(host.data(), px, host.size(), cudaMemcpyDeviceToHost)); fwrite(host.data(), 1, host.size(), stdout);
  }
  return 0;
}
