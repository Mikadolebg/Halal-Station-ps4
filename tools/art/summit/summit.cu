// The mountains of the theme Summit: a relief that water has worn, a lake,
// mist in the valleys and the light of an hour of the day. Everything is
// computed; no photograph is used.
//
//   summit land OUT.bin SEED              makes the relief
//   summit see LAND.bin OUT.rgb W H SAMPLES  x y z  tx ty tz  fov  hour(0-3)
#include "math.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <vector>
#define CHECK(x) do { cudaError_t e_ = (x); if (e_ != cudaSuccess) { fprintf(stderr, "%s: %s\n", #x, cudaGetErrorString(e_)); exit(2); } } while (0)
#define N 2048
#define SIZE 24000.f          // metres on a side
#define CELL (SIZE / N)
#define WATER 420.f

// ---- the relief ------------------------------------------------------------------
F float slant(int i, int j, int s, float u, float v) { float a = 6.28318f * hash1(i, j, s); return cosf(a) * u + sinf(a) * v; }
F float hills(float x, float y, int s) { // -0.7 to 0.7, the same in every direction
  float fx = floorf(x), fy = floorf(y); int i = (int)fx, j = (int)fy; float u = x - fx, v = y - fy, a = u * u * u * (u * (u * 6 - 15) + 10), b = v * v * v * (v * (v * 6 - 15) + 10);
  return mixf(mixf(slant(i, j, s, u, v), slant(i + 1, j, s, u - 1, v), a), mixf(slant(i, j + 1, s, u, v - 1), slant(i + 1, j + 1, s, u - 1, v - 1), a), b);
}
#define TURN(x, y) { float x_ = .8f * x + .6f * y, y_ = -.6f * x + .8f * y; x = x_ * 2.03f + 13.7f; y = y_ * 2.03f + 7.1f; }
F float hill(float x, float y, int seed, int k = 6) { float a = .5f, s = 0; for (int i = 0; i < k; i++) { s += a * hills(x, y, seed + i); TURN(x, y) a *= .5f; } return s; }
F float ridge(float x, float y, int seed, int k = 10) { float a = .5f, s = 0, w = 1; for (int i = 0; i < k; i++) { float n = 1.f - 1.9f * fabsf(hills(x, y, seed + i)); n = clampf(n); n = n * n * w; w = clampf(n * 1.7f); s += a * n; TURN(x, y) a *= .52f; } return s; }
F float land0(float u, float v, int seed) {
  float qx = hill(u * 1.1f, v * 1.1f, seed + 40), qy = hill(u * 1.1f + 5.2f, v * 1.1f + 1.3f, seed + 50);
  float m = hill(u * .55f + .6f * qx, v * .55f + .6f * qy, seed + 60, 4), high = stepsm(-.16f, .26f, m), r = ridge(u * 1.15f + .55f * qx, v * 1.15f + .55f * qy, seed);
  return 330.f + 900.f * high * high + 3000.f * powf(r, 1.25f) * (.10f + .90f * high) + 130.f * (hill(u * 5.f, v * 5.f, seed + 70) + .3f);
}
__global__ void raise_(float *h, int seed) { int i = blockIdx.x * blockDim.x + threadIdx.x; if (i >= N * N) return; h[i] = land0((i % N) / (float)N * 4.f, (i / N) / (float)N * 4.f, seed); }
G float at(const float *h, int x, int y) { x = x < 0 ? 0 : x >= N ? N - 1 : x; y = y < 0 ? 0 : y >= N ? N - 1 : y; return h[y * N + x]; }
G float bil(const float *h, float x, float y) { int i = (int)floorf(x), j = (int)floorf(y); float u = x - i, v = y - j; return mixf(mixf(at(h, i, j), at(h, i + 1, j), u), mixf(at(h, i, j + 1), at(h, i + 1, j + 1), u), v); }
G void add(float *h, float x, float y, float d) { int i = (int)floorf(x), j = (int)floorf(y); if (i < 1 || j < 1 || i >= N - 2 || j >= N - 2) return; float u = x - i, v = y - j; atomicAdd(h + j * N + i, d * (1 - u) * (1 - v)); atomicAdd(h + j * N + i + 1, d * u * (1 - v)); atomicAdd(h + (j + 1) * N + i, d * (1 - u) * v); atomicAdd(h + (j + 1) * N + i + 1, d * u * v); }
__global__ void rain(float *h, int turn) { // each drop runs down, takes, and leaves
  Rng r(blockIdx.x * blockDim.x + threadIdx.x, turn, 5); float x = r.f() * (N - 3) + 1, y = r.f() * (N - 3) + 1, dx = 0, dy = 0, speed = 1, water = 1, load = 0;
  for (int k = 0; k < 90; k++) {
    float e = .5f, gx = (bil(h, x + e, y) - bil(h, x - e, y)) / CELL, gy = (bil(h, x, y + e) - bil(h, x, y - e)) / CELL, here = bil(h, x, y);
    dx = dx * .25f - gx * .75f; dy = dy * .25f - gy * .75f; float l = len2(dx, dy); if (l < 1e-5f) break; dx /= l; dy /= l;
    float nx = x + dx, ny = y + dy; if (nx < 2 || ny < 2 || nx > N - 3 || ny > N - 3) break;
    float fall = here - bil(h, nx, ny), cap = fmaxf(fall / CELL, .01f) * speed * water * 5.f;
    if (load > cap || fall < 0) { float d = fall < 0 ? fminf(-fall, load) : (load - cap) * .10f; load -= d; add(h, x, y, d); }
    else { float d = fminf((cap - load) * .22f, fall * .5f); load += d; add(h, x, y, -d); }
    speed = sqrtf(fmaxf(0.f, speed * speed * .92f + fall * .35f)); speed = fminf(speed, 7.f); water *= .982f; x = nx; y = ny;
  }
}
__global__ void slip(const float *h, float *o) { // what is too steep falls
  int i = blockIdx.x * blockDim.x + threadIdx.x; if (i >= N * N) return; int x = i % N, y = i / N; float c = h[i], s = 0; const float most = CELL * 1.25f;
  for (int k = 0; k < 4; k++) { float d = at(h, x + (k == 0) - (k == 1), y + (k == 2) - (k == 3)) - c; s += d > most ? d - most : d < -most ? d + most : 0; } o[i] = c + s * .18f;
}

// ---- the air ----------------------------------------------------------------------
struct Hour { V sun; float power; V glow; float haze; float mist, top; float exposure; float night; };
#define RG 6360000.f
#define RA 6420000.f
G float shell(V o, V d, float r) { float b = dot(o, d), c = dot(o, o) - r * r, q = b * b - c; return q < 0 ? -1.f : -b + sqrtf(q); }
G V thick(V o, V d) { // what stands between here and the outside: Rayleigh, dust, ozone
  float t = shell(o, d, RA), s = t / 10, R = 0, M = 0, O = 0; for (int i = 0; i < 10; i++) { float a = len(o + d * (s * (i + .5f))) - RG; if (a < -400.f) return v3(1e6f, 1e6f, 0); R += expf(-a / 8000.f); M += expf(-a / 1200.f); O += fmaxf(0.f, 1.f - fabsf(a - 25000.f) / 15000.f); } return v3(R * s, M * s, O * s); }
#define BR v3(5.8e-6f, 13.5e-6f, 33.1e-6f)
#define BO v3(.65e-6f, 1.88e-6f, .085e-6f)
G V through(V k, float bm) { return v3(expf(-(BR.x * k.x + bm * 1.1f * k.y + BO.x * k.z)), expf(-(BR.y * k.x + bm * 1.1f * k.y + BO.y * k.z)), expf(-(BR.z * k.x + bm * 1.1f * k.y + BO.z * k.z))); }
G V sunlight(V p, const Hour &h) { return through(thick(v3(p.x, p.y + RG, p.z), h.sun), 4e-6f * h.haze) * h.power; }
G V sky(V p, V d, const Hour &h, float far_, V &left) { // the light the air sends along the way, and what is left of what is behind
  V o = v3(p.x, p.y + RG, p.z); float t = shell(o, d, RA), g = shell(o, d, RG - 200.f); { float b = dot(o, d), c = dot(o, o) - (RG - 200.f) * (RG - 200.f), q = b * b - c; if (q > 0 && -b - sqrtf(q) > 0) t = -b - sqrtf(q); } t = fminf(t, far_); (void)g;
  const int K = 20; V sr = v3(0), sm = v3(0), od = v3(0); float mu = dot(d, h.sun), bm = 4e-6f * h.haze, was = 0;
  for (int i = 0; i < K; i++) { float e = (i + 1.f) / K, to = t * e * e, s = to - was, m = (to + was) * .5f; was = to; V q = o + d * m; float a = fmaxf(len(q) - RG, 0.f), R = expf(-a / 8000.f) * s, M = expf(-a / 1200.f) * s, O = fmaxf(0.f, 1.f - fabsf(a - 25000.f) / 15000.f) * s; od += v3(R, M, O); V T = through(od + thick(q, h.sun), bm); sr += T * R; sm += T * M; }
  float pr = .0597f * (1 + mu * mu), gg = .78f, pm = .1194f * (1 - gg * gg) * (1 + mu * mu) / ((2 + gg * gg) * powf(1 + gg * gg - 2 * gg * mu, 1.5f)); left = through(od, bm);
  V many = v3(.26f, .5f, 1.f) * (.0028f * (1.f - dot(left, v3(.333f)))) * clampf(h.sun.y * 3.f + .55f); // what bounces more than once
  return (sr * BR * pr + v3(sm.x, sm.y, sm.z) * (bm * pm)) * h.power + many * h.power;
}
G float mist(V p, const Hour &h) { float top = h.top + 170.f * (fbm(p.x * .00042f, p.z * .00042f, 91) - .5f) * 2.f; float k = stepsm(top, top - 240.f, p.y + 60.f * (fbm(p.x * .0021f + p.y * .002f, p.z * .0021f, 95) - .5f)); return h.mist * k; }

// ---- the ground ------------------------------------------------------------------
struct Land { const float *h; };
G float height(const Land &l, float x, float z) { return bil(l.h, x / CELL, z / CELL); }
G float fine(const Land &l, float x, float z, float far_) { float s = height(l, x, z); if (far_ < 9000.f) { float k = 1.f - far_ / 9000.f; s += k * (14.f * (ridge(x * .012f, z * .012f, 71) - .35f) + 3.f * (fbm(x * .11f, z * .11f, 77) - .5f)); } return s; }
G V slope(const Land &l, float x, float z, float far_) { float e = fmaxf(.8f, far_ * .0011f); return norm(v3(fine(l, x - e, z, far_) - fine(l, x + e, z, far_), 2 * e, fine(l, x, z - e, far_) - fine(l, x, z + e, far_))); }
G float march(const Land &l, V o, V d, float most, float start = 0.f) { // how far the ground is, or -1
  float t = start; for (int i = 0; i < 420 && t < most; i++) { V p = o + d * t; if (p.y > 4300.f && d.y > 0) return -1; float g = p.y - fine(l, p.x, p.z, t); if (g < .0006f * t + .05f) return t; t += fmaxf(g * .42f, .0012f * t + .6f); } return -1; }
G float shadow(const Land &l, V p, V d) { float t = 12.f, s = 1; for (int i = 0; i < 110 && t < 15000.f; i++) { V q = p + d * t; if (q.y > 4300.f) break; float g = q.y - height(l, q.x, q.z); s = fminf(s, .5f + .5f * g / (.0065f * t)); if (s <= 0) return 0; t += clampf(g * .5f, 14.f, 260.f); } s = clampf(s); return s * s * (3 - 2 * s); }

struct Ctx { Land l; Hour h; V amb; };
G V ground(const Ctx &c, V p, V d, float t, Rng &r) {
  V n = slope(c.l, p.x, p.z, t), big = slope(c.l, p.x, p.z, 26000.f); float f = fbm(p.x * .004f, p.z * .004f, 31), g = fbm(p.x * .035f, p.z * .035f, 33);
  // Rock in layers; woods below; snow above, where it holds.
  float bed = .5f + .5f * sinf((p.y + 130.f * f + 20.f * g) * .045f); V rock = mixv(v3(.115f, .105f, .100f), v3(.215f, .195f, .175f), clampf(.25f + .5f * bed * g + .5f * f));
  float woods = stepsm(1500.f, 1150.f, p.y + 420.f * (f - .5f)) * stepsm(.60f, .76f, big.y + .10f * (g - .5f)); V tree = mixv(v3(.011f, .021f, .013f), v3(.030f, .042f, .020f), g); 
  float grass = stepsm(2050.f, 1500.f, p.y + 500.f * (f - .5f)) * stepsm(.70f, .84f, n.y); V a = mixv(rock, v3(.085f, .083f, .040f), grass * .8f); a = mixv(a, tree, woods);
  float snow = stepsm(1250.f, 1900.f, p.y + 700.f * (f - .5f) + 160.f * (g - .5f)) * stepsm(.42f, .60f, .5f * n.y + .5f * big.y + .10f * (g - .5f)); a = mixv(a, v3(.80f, .83f, .88f), snow);
  float sun = fmaxf(dot(n, c.h.sun), 0.f), sh = sun > 0 ? shadow(c.l, p + n * 6.f, norm(c.h.sun + v3(r.f() - .5f, r.f() - .5f, r.f() - .5f) * .012f)) : 0;
  // How much of the sky it sees: one short way at random each time.
  float a1 = 6.2832f * r.f(), z = sqrtf(r.f()), q = sqrtf(1 - z * z); V u = norm(cross(fabsf(n.y) < .9f ? v3(0, 1, 0) : v3(1, 0, 0), n)), w = cross(n, u); V o = u * (q * cosf(a1)) + w * (q * sinf(a1)) + n * z; float open = 1; { float s = 30.f; for (int i = 0; i < 9; i++) { V k = p + n * 8.f + o * s; if (k.y < height(c.l, k.x, k.z)) { open = .12f; break; } s *= 1.7f; } }
  if (woods > .3f) { sun = sun * .6f + .1f * sh; open *= .75f; }
  V back = norm(v3(-c.h.sun.x, .12f, -c.h.sun.z)); V light = sunlight(p, c.h);
  return a * (light * (sun * sh) + c.amb * (open * (.6f + .4f * n.y)) + light * (.05f * open * clampf(dot(n, back) * .5f + .5f)));
}
G V behind(const Ctx &c, V o, V d, Rng &r, float &t, bool water) { // the ground, or the sky with its stars
  t = march(c.l, o, d, 30000.f, r.f() * .5f); V left; if (t >= 0) { V p = o + d * t; V e = ground(c, p, d, t, r); V in = sky(o, d, c.h, t * 1.6f, left); return e * left + in; }
  V s = sky(o, d, c.h, 1e9f, left); float mu = dot(d, c.h.sun);
  if (!water && c.h.night < .5f) s += sunlight(o, c.h) * (stepsm(.999955f, .999975f, mu) * 14.f);
  if (c.h.night > 0) { V q = d * 260.f; int i = (int)floorf(q.x), j = (int)floorf(q.y), k = (int)floorf(q.z); float z = hash1(i, j, k); if (z > .965f && !water) { V m = v3(i + .3f + .4f * hash1(i, j, k + 99), j + .3f + .4f * hash1(j, k, i + 7), k + .3f + .4f * hash1(k, i, j + 3)); float e = len(q - m); float b = powf(hash1(j, i, k + 5), 5.f); s += mixv(v3(.8f, .88f, 1.f), v3(1.f, .85f, .7f), hash1(k, j, i)) * (c.h.night * (.006f + .10f * b) * expf(-e * e * 34.f) * left.y * clampf(d.y * 5.f)); } }
  t = 1e9f; return s;
}
__global__ void look(Ctx c, V eye, V fwd, V right, V up, float k, int W, int H, int seed, V *out) {
  int x = blockIdx.x * 8 + threadIdx.x, y = blockIdx.y * 8 + threadIdx.y; if (x >= W || y >= H) return; Rng r(x, y, seed);
  float px = (x + r.f() - W * .5f) / W * k, py = (H * .5f - y - r.f()) / W * k; V d = norm(fwd + right * px + up * py); float t; V s = behind(c, eye, d, r, t, false);
  if (d.y < 0) { float w = (eye.y - WATER) / -d.y; if (w < t && w < 28000.f) { V p = eye + d * w; float e = .018f * clampf(1400.f / w, .12f, 1.f); V n = norm(v3(e * (noise2(p.x * .09f, p.z * .22f, 3) - .5f) + e * .7f * (noise2(p.x * .31f, p.z * .8f, 4) - .5f), 1, e * (noise2(p.x * .1f + 9, p.z * .24f, 5) - .5f))); V q = d - n * (2 * dot(d, n)); if (q.y < .003f) q.y = .003f; q = norm(q); float t2; V m = behind(c, v3(p.x, WATER + 1.f, p.z), q, r, t2, true); float fr = .02f + .98f * powf(1.f - clampf(q.y), 5.f); V left; V in = sky(eye, d, c.h, w * 1.6f, left); s = (m * fr + v3(.010f, .022f, .026f) * c.amb * (1 - fr)) * left + in; t = w; } }
  // The mist in the valleys, lit through the relief.
  if (c.h.mist > 0) { float far_ = fminf(t, 22000.f); const int K = 34; float T = 1, was = 0; V add_ = v3(0); float mu = dot(d, c.h.sun), ph = .25f + .75f * powf(.5f + .5f * mu, 6.f) * 2.2f; float j = r.f(); for (int i = 0; i < K && T > .02f; i++) { float e = (i + j) / K, to = far_ * e * e; V p = eye + d * to; float step = to - was; was = to; if (p.y > c.h.top + 400.f) continue; if (p.y < WATER) break; float m = mist(p, c.h) * step; if (m <= 0) continue; float a = 1 - expf(-m); float lit = shadow(c.l, p, c.h.sun); add_ += (sunlight(p, c.h) * (lit * ph * .55f) + c.amb * .85f) * (T * a); T *= 1 - a; } s = s * T + add_; }
  if (s.x == s.x && s.y == s.y && s.z == s.z) out[y * W + x] += s;
}

int main(int n, char **v) {
  if (n < 4) { fprintf(stderr, "see the top of summit.cu\n"); return 1; }
  if (!strcmp(v[1], "land")) {
    float *h, *o; CHECK(cudaMalloc(&h, N * N * 4)); CHECK(cudaMalloc(&o, N * N * 4)); raise_<<<N * N / 256, 256>>>(h, atoi(v[3])); int turns = n > 4 ? atoi(v[4]) : 260;
    for (int i = 0; i < turns; i++) { rain<<<512, 256>>>(h, i); if (i % 8 == 7) { slip<<<N * N / 256, 256>>>(h, o); std::swap(h, o); } CHECK(cudaDeviceSynchronize()); }
    for (int i = 0; i < 3; i++) { slip<<<N * N / 256, 256>>>(h, o); std::swap(h, o); }
    std::vector<float> a(N * N); CHECK(cudaMemcpy(a.data(), h, N * N * 4, cudaMemcpyDeviceToHost)); FILE *f = fopen(v[2], "wb"); if (!f) return 1; fwrite(a.data(), 4, N * N, f); fclose(f); return 0;
  }
  if (n < 14) return 1;
  std::vector<float> a(N * N); FILE *f = fopen(v[2], "rb"); if (!f || fread(a.data(), 4, N * N, f) != N * N) return 1; fclose(f); float *h; CHECK(cudaMalloc(&h, N * N * 4)); CHECK(cudaMemcpy(h, a.data(), N * N * 4, cudaMemcpyHostToDevice));
  int W = atoi(v[4]), H = atoi(v[5]), S = atoi(v[6]); V eye = v3(atof(v[7]), atof(v[8]), atof(v[9])), to = v3(atof(v[10]), atof(v[11]), atof(v[12])); float fov = atof(v[13]) * .0174533f; int hour = n > 14 ? atoi(v[14]) : 0; float az = n > 15 ? atof(v[15]) : 0.f, el = n > 16 ? atof(v[16]) : 8.f, mistk = n > 17 ? atof(v[17]) : 1.f, top = n > 18 ? atof(v[18]) : 900.f, ex = n > 19 ? atof(v[19]) : 1.f;
  V fwd = norm(to - eye), right = norm(cross(fwd, v3(0, 1, 0))), up = cross(right, fwd); { float g = 0; for (int j = -2; j <= 2; j++) for (int i = -2; i <= 2; i++) g = fmaxf(g, a[(int)clampf(eye.z / CELL + j, 0, N - 1) * N + (int)clampf(eye.x / CELL + i, 0, N - 1)]); if (eye.y < g + 14) eye.y = g + 14; fprintf(stderr, "eye at %.0f, the ground is at %.0f\n", eye.y, g); }
  float base = atan2f(fwd.x, fwd.z) + az * .0174533f, e = el * .0174533f; Ctx c; c.l.h = h; c.h.sun = norm(v3(sinf(base) * cosf(e), sinf(e), cosf(base) * cosf(e))); c.h.power = hour == 3 ? .12f : 20.f; c.h.haze = n > 20 ? atof(v[20]) : 1.6f; c.h.mist = .0011f * mistk; c.h.top = top; c.h.night = hour == 3 ? 1.f : 0.f; c.h.exposure = ex;
  { V s = c.h.sun; float low = clampf(s.y * 4.f); c.amb = mixv(v3(.24f, .27f, .42f), v3(.9f, 1.35f, 2.1f), low) * (c.h.power / 20.f) * 1.1f; }
  V *out; CHECK(cudaMalloc(&out, (size_t)W * H * sizeof(V))); CHECK(cudaMemset(out, 0, (size_t)W * H * sizeof(V))); dim3 B(8, 8); for (int i = 0; i < S; i++) { look<<<dim3((W + 7) / 8, (H + 7) / 8), B>>>(c, eye, fwd, right, up, 2 * tanf(fov / 2), W, H, i, out); CHECK(cudaDeviceSynchronize()); }
  std::vector<V> o((size_t)W * H); CHECK(cudaMemcpy(o.data(), out, o.size() * sizeof(V), cudaMemcpyDeviceToHost)); f = fopen(v[3], "wb"); if (!f) return 1; for (V &q : o) q = q * (ex / S); fwrite(o.data(), sizeof(V), o.size(), f); fclose(f); return 0;
}
