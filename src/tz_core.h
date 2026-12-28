// tz_core.h - small tools: random numbers, slow noise, filters, the 2x oversampler. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstring>

namespace tz {

constexpr int TICK = 16;                       // everything is worked out in slices of 16 samples, whatever block the MPC asks for
constexpr float kPi = 3.14159265358979f, kTau = 6.28318530717958647692f;

inline float clampf(float v, float lo, float hi) { return v > lo ? (v < hi ? v : hi) : lo; }      // NaN gives lo
inline float sat(float v) { return clampf(v, 0.0f, 1.0f); }
inline float midiHz(float m) { return 440.0f * std::exp2((m - 69.0f) * (1.0f / 12.0f)); }
inline float smooth01(float x) { x = sat(x); return x * x * (3.0f - 2.0f * x); }
inline float lerp(float a, float b, float t) { return a + (b - a) * t; }
inline float soft(float x) { x = clampf(x, -3.0f, 3.0f); return x * (27.0f + x * x) / (27.0f + 9.0f * x * x); }      // like tanh
// sin(2 pi p) for p in 0..1, good to 0.1 %
inline float sin1(float p) { const float x = 1.0f - 2.0f * p, y = 4.0f * x * (1.0f - std::fabs(x)); return y * (0.775f + 0.225f * std::fabs(y)); }

struct Rng {
    uint32_t s = 0x9E3779B9u;
    uint32_t next() { s ^= s << 13; s ^= s >> 17; s ^= s << 5; return s; }
    float uni() { return float(next() >> 8) * (1.0f / 16777216.0f); }
    float bi() { return uni() * 2.0f - 1.0f; }
};

// Slow noise: a new random height every 1 / hz seconds, a smooth curve between them. The same at every sample rate.
struct Wander {
    Rng r; float a = 0, b = 0, t = 0;
    void seed(uint32_t s) { r.s = s * 2654435761u + 77u; a = 0; b = r.bi(); t = 0; }
    float step(float dt, float hz) {
        t += dt * hz;
        while (t >= 1.0f) { t -= 1.0f; a = b; b = r.bi(); }
        return a + (b - a) * smooth01(t);
    }
};

// Trapezoidal state-variable filter (Simper): safe to sweep.
struct Svf {
    float a1 = 0, a2 = 0, a3 = 0, k = 1, s1 = 0, s2 = 0;
    void set(float hz, float q, float fs) { const float g = std::tan(kPi * clampf(hz, 10.0f, 0.45f * fs) / fs); k = 1.0f / q; a1 = 1.0f / (1.0f + g * (g + k)); a2 = g * a1; a3 = g * a2; }
    void clear() { s1 = s2 = 0; }
    void run(float x, float& band, float& low) {
        const float v3 = x - s2, v1 = a1 * s1 + a2 * v3, v2 = s2 + a2 * s1 + a3 * v3;
        s1 = 2.0f * v1 - s1; s2 = 2.0f * v2 - s2; band = v1; low = v2;
    }
    float band(float x) { float b, l; run(x, b, l); return b * k; }           // 1 at its centre
    float low(float x) { float b, l; run(x, b, l); return l; }
    float high(float x) { float b, l; run(x, b, l); return x - k * b - l; }
};

// 2x oversampling with a half-band pair of all-pass chains (the usual polyphase design, about 70 dB).
struct HalfBand {
    float x[4] = {}, y[4] = {};
    static float stage(float in, float& x1, float& y1, float c) { const float o = c * (in - y1) + x1; x1 = in; y1 = o; return o; }
    float even(float v) { v = stage(v, x[0], y[0], 0.07986642623635751f); return stage(v, x[1], y[1], 0.5453536510711322f); }
    float odd(float v) { v = stage(v, x[2], y[2], 0.28382934487410993f); return stage(v, x[3], y[3], 0.8344118914807379f); }
    void clear() { for (float& v : x) v = 0; for (float& v : y) v = 0; }
};

}  // namespace tz
