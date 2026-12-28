// tz_hand.h - where the hands are: the field's curve, the scale and its pull, the weight and trembling of a hand, the three
// ghosts and the recorded gestures. Pitches are MIDI notes with fractions. Nothing here makes sound.
//
// SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include "tz_core.h"
#include <atomic>
#include <vector>

namespace tz {

// ---- the field: 0 = far from the rod, 1 = at the rod -> 0..1 of the range. curve 0 even, 1 like a real one (crowded near the rod)
struct Field {
    float k = 0, e = 0;
    void set(float curve) { k = 2.4f * curve; e = std::exp(k) - 1.0f; }
    float up(float x) const { return k < 0.02f ? x : (std::exp(k * x) - 1.0f) / e; }
    float back(float u) const { return k < 0.02f ? u : std::log(1.0f + sat(u) * e) / k; }
};

// ---- the scale as a ladder, and the magnets on it ------------------------------------------------------------------------
struct Ladder {
    int mask = -1, key = -1, n = 0; float note[170] = {};
    int held = -1;                                         // the rung a fully locked hand stands on
    void set(int m, int k) {
        if (m == mask && k == key) return;
        mask = m; key = k; n = 0; held = -1;
        for (int i = -20; i < 150 && n < 170; i++) if ((m >> (((i - k) % 12 + 12) % 12)) & 1) note[n++] = float(i);
    }
    int below(float p) const {                              // the rung at or under p
        int lo = 0, hi = n - 2;
        while (lo < hi) { const int m = (lo + hi + 1) / 2; if (note[m] <= p) lo = m; else hi = m - 1; }
        return lo;
    }
    float degree(float p) const { const int i = below(p); return float(i) + (p - note[i]) / (note[i + 1] - note[i]); }
    float at(float d) const { d = clampf(d, 0.0f, float(n) - 1.001f); const int i = int(d); return note[i] + (d - float(i)) * (note[i + 1] - note[i]); }
    // Pull 0 = free; between = flat near every note, steep halfway, never a step; 1 = the nearest note, with a little stickiness.
    float pull(float p, float amount, int* stick = nullptr) const {
        if (amount < 0.005f) return p;
        const int i = below(p); const float gap = note[i + 1] - note[i], t = sat((p - note[i]) / gap);
        if (amount > 0.995f) {
            int j = t < 0.5f ? i : i + 1;
            if (stick) { if (*stick >= 0 && *stick < n && std::fabs(p - note[*stick]) < 0.58f * gap && std::abs(*stick - j) <= 1) j = *stick; *stick = j; }
            return note[j];
        }
        const float g = 1.0f / std::pow(1.0f - amount, 1.5f), a = std::pow(t, g), b = std::pow(1.0f - t, g);
        return note[i] + gap * (a + b > 1e-30f ? a / (a + b) : (t < 0.5f ? 0.0f : 1.0f));
    }
};

// ---- weight: two poles in a row, so a hand starts and stops softly ----------------------------------------------------------
struct Mass {
    float a = 0, b = 0;
    void snap(float v) { a = b = v; }
    float go(float target, float dt, float tau) { const float k = 1.0f - std::exp(-dt / std::max(tau, 0.0005f)); a += k * (target - a); b += k * (a - b); return b; }
};

// ---- vibrato of a hand: comes in after the hand has settled, never quite regular --------------------------------------------
struct Shake {
    float ph = 0, on = 0, still = 0, anchor = 60; Wander rate, depth, trem, lev;
    void seed(uint32_t s) { ph = 0.11f * float(s % 7); on = still = 0; rate.seed(s); depth.seed(s + 11); trem.seed(s + 23); lev.seed(s + 37); }
    void touch() { still = 0; }
    // target: where the hand is heading. Returns the pitch offset in semitones, gain = a small matching change of level.
    float go(float target, float dt, float hz, float amount, float wheel, float delay, float human, float tremble, float& gain) {
        if (std::fabs(target - anchor) > 0.7f) { anchor = target; still = 0; }
        still += dt;
        on += ((still > delay ? 1.0f : 0.0f) - on) * (1.0f - std::exp(-dt / (0.05f + 0.35f * delay)));
        const float n1 = rate.step(dt, 1.3f), n2 = depth.step(dt, 0.9f);
        ph += dt * hz * (1.0f + 0.22f * human * n1); ph -= std::floor(ph);
        const float d = amount * std::sqrt(amount) * 1.2f * on + wheel * wheel * 1.2f, s = sin1(ph);
        const float t1 = trem.step(dt, 6.5f), t2 = lev.step(dt, 4.0f);
        gain = 1.0f + 0.07f * std::min(d, 1.0f) * s + 0.16f * tremble * t2;
        return d * (1.0f + 0.45f * human * n2) * s + 0.30f * tremble * tremble * t1;
    }
};

// ---- recorded gestures ---------------------------------------------------------------------------------------------------------
// A lane is a list of (pitch, level). Bars: 48 points a beat, read from the song position, so it is in time for ever.
// Free: 100 points a second, read from a count of samples. One lane belongs to each ghost.
struct Lane {
    static constexpr int kPoints = 2048;
    static constexpr float kPerBeat = 48.0f, kPerSec = 100.0f;
    std::atomic<uint32_t> pt[kPoints];
    std::atomic<int> count{0}, free{0};                     // count 0 = empty
    std::atomic<int> length{0};                             // free lanes: length in samples at 44.1 kHz times 64 (exact for every rate used)
    int64_t clock = 0, span = 0;                            // free lanes: samples since the start, samples in the loop
    Lane() { for (auto& p : pt) p.store(0, std::memory_order_relaxed); }
    static uint32_t pack(float pitch, float level) { return (uint32_t(clampf(pitch, 0, 127.99f) * 512.0f + 0.5f) & 0xffffu) << 16 | (uint32_t(sat(level) * 65535.0f + 0.5f) & 0xffffu); }
    void put(int i, float pitch, float level) { if (i >= 0 && i < kPoints) pt[i].store(pack(pitch, level), std::memory_order_relaxed); }
    void wipe() { count.store(0, std::memory_order_relaxed); for (auto& p : pt) p.store(0, std::memory_order_relaxed); clock = 0; }
    void read(float pos, float& pitch, float& level) const {     // pos in points
        const int n = std::max(1, count.load(std::memory_order_relaxed)); int i = int(pos); const float f = pos - float(i); i %= n;
        const uint32_t a = pt[i].load(std::memory_order_relaxed), b = pt[(i + 1) % n].load(std::memory_order_relaxed);
        const float la = float(a & 0xffff) / 65535.0f, lb = float(b & 0xffff) / 65535.0f, pa = float(a >> 16) / 512.0f, pb = float(b >> 16) / 512.0f;
        level = la + f * (lb - la);
        pitch = la < 0.002f ? pb : lb < 0.002f ? pa : std::fabs(pb - pa) > 5.0f ? (f < 0.5f ? pa : pb) : pa + f * (pb - pa);
    }
};

enum GhostMode { G_OFF, G_INTERVAL, G_MIRROR, G_LATE, G_ORBIT };
inline int reachDegrees(float r) { return int(std::floor((r - 50.0f) * 0.28f + 0.5f)); }            // -14 .. 14 steps of the scale
inline float reachMirror(float r) { return std::floor((r - 50.0f) * 0.24f + 0.5f); }                 // the mirror moves -12 .. 12 semitones
inline float reachLate(float r) { return 0.05f * std::exp2(r * 0.063219f); }                         // 0.05 .. 4 s
inline float reachOrbit(float r) { return 0.03f * std::exp2(r * 0.066439f); }                        // 0.03 .. 3 Hz

}  // namespace tz
