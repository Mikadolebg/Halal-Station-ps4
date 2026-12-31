// Vectors, chance and noise, for the graphics card.
#pragma once
#include <cuda_runtime.h>
#include <cmath>
#define F __host__ __device__ __forceinline__
#define G __device__ __forceinline__
typedef float3 V;
F V v3(float x, float y, float z) { return make_float3(x, y, z); }
F V v3(float a) { return make_float3(a, a, a); }
F V operator+(V a, V b) { return v3(a.x + b.x, a.y + b.y, a.z + b.z); }
F V operator-(V a, V b) { return v3(a.x - b.x, a.y - b.y, a.z - b.z); }
F V operator-(V a) { return v3(-a.x, -a.y, -a.z); }
F V operator*(V a, V b) { return v3(a.x * b.x, a.y * b.y, a.z * b.z); }
F V operator*(V a, float k) { return v3(a.x * k, a.y * k, a.z * k); }
F V operator*(float k, V a) { return a * k; }
F V operator/(V a, float k) { return a * (1.f / k); }
F V &operator+=(V &a, V b) { a = a + b; return a; }
F float dot(V a, V b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
F V cross(V a, V b) { return v3(a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x); }
F float len(V a) { return sqrtf(dot(a, a)); }
F float len2(float x, float y) { return sqrtf(x * x + y * y); }
F V norm(V a) { return a / fmaxf(len(a), 1e-12f); }
F float clampf(float x, float a = 0.f, float b = 1.f) { return x < a ? a : x > b ? b : x; }
F float mixf(float a, float b, float t) { return a + (b - a) * t; }
F V mixv(V a, V b, float t) { return a + (b - a) * t; }
F float stepsm(float a, float b, float x) { float t = clampf((x - a) / (b - a)); return t * t * (3.f - 2.f * t); }
F float fractf_(float x) { return x - floorf(x); }

struct Rng { // PCG
  unsigned s;
  F Rng(unsigned a, unsigned b, unsigned c) { s = a * 1973u + b * 9277u + c * 26699u + 1u; next(); s ^= b * 747796405u; next(); s += c * 2891336453u; next(); }
  F unsigned next() { s = s * 747796405u + 2891336453u; unsigned w = ((s >> ((s >> 28) + 4u)) ^ s) * 277803737u; return (w >> 22) ^ w; }
  F float f() { return (next() >> 8) * (1.f / 16777216.f); }
};
F float hash1(int a, int b = 0, int c = 0) { unsigned h = (unsigned)a * 374761393u + (unsigned)b * 668265263u + (unsigned)c * 2147483647u; h = (h ^ (h >> 13)) * 1274126177u; h ^= h >> 16; return (h & 0xffffff) / 16777216.f; }
F float noise2(float x, float y, int seed = 0) {
  float fx = floorf(x), fy = floorf(y); int i = (int)fx, j = (int)fy; float u = x - fx, v = y - fy; u = u * u * (3 - 2 * u); v = v * v * (3 - 2 * v);
  return mixf(mixf(hash1(i, j, seed), hash1(i + 1, j, seed), u), mixf(hash1(i, j + 1, seed), hash1(i + 1, j + 1, seed), u), v);
}
F float fbm(float x, float y, int seed = 0) { float a = .5f, s = 0; for (int i = 0; i < 5; i++) { s += a * noise2(x, y, seed + i); x = x * 2.03f + 17.1f; y = y * 2.03f + 9.7f; a *= .5f; } return s; }
