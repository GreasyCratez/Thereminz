// tz_tone.h - the tone: the difference of two radio oscillators, through an amplitude detector.
// Two carriers of size 1 and a, one a little higher than the other, add up to a carrier whose size is sqrt(1 + a^2 + 2 a cos(phase)):
// that size is what the ear gets. Small a = nearly a sine; a near 1 = a sharp dip once a turn. The detector valve turns the dip into a
// peak (an exponential curve) and leans it over: throaty, then reedy and bright. Thirteen such waves, each in eight band-limited copies.
//
// Realtime: tables are built in the constructor. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include "tz_core.h"
#include <vector>

namespace tz {

class Waves {
public:
    static constexpr int kShapes = 13, kMips = 8, kSize = 1024, kTop = 128;     // mip m holds the first 128 >> m partials
    Waves() : t_(size_t(kShapes * kMips * (kSize + 1))) {
        std::vector<double> s(kSize), x(kSize), a(kTop + 1), b(kTop + 1);
        const double tau = 6.283185307179586;
        for (int i = 0; i < kSize; i++) s[size_t(i)] = std::sin(tau * i / kSize);
        for (int w = 0; w < kShapes; w++) {
            const double t = double(w) / (kShapes - 1), size = 0.16 + 0.82 * std::pow(std::min(1.0, t / 0.65), 0.7), lean = 0.9 * t, valve = -(0.25 + 4.6 * t), clip = 1.2 * std::max(0.0, t - 0.7);
            double mean = 0;
            for (int i = 0; i < kSize; i++) {
                const double p = tau * i / kSize, q = p + lean * std::sin(p + 0.9 * t);
                x[size_t(i)] = std::exp(valve * (std::sqrt(1 + size * size + 2 * size * std::cos(q)) - 1)); mean += x[size_t(i)] / kSize;
            }
            for (double& v : x) v = v / mean - 1;
            if (clip > 0) for (double& v : x) v = std::tanh(v * clip) / clip;
            double power = 0;
            for (int k = 1; k <= kTop; k++) {
                double c = 0, d = 0;
                for (int i = 0; i < kSize; i++) { c += x[size_t(i)] * s[size_t((i * k + kSize / 4) % kSize)]; d += x[size_t(i)] * s[size_t((i * k) % kSize)]; }
                const double fade = k > 96 ? 0.5 + 0.5 * std::cos(3.14159265 * (k - 96) / 33.0) : 1;
                a[size_t(k)] = 2 * c / kSize * fade; b[size_t(k)] = 2 * d / kSize * fade;
                power += (a[size_t(k)] * a[size_t(k)] + b[size_t(k)] * b[size_t(k)]) * (k > 1 ? 1.35 : 1.0);   // upper partials sound louder than they measure
            }
            const double g = 0.5 / std::sqrt(0.5 * power);
            for (int m = 0; m < kMips; m++) {
                float* o = &t_[size_t((w * kMips + m) * (kSize + 1))];
                for (int i = 0; i < kSize; i++) {
                    double v = 0;
                    for (int k = 1; k <= (kTop >> m); k++) v += a[size_t(k)] * s[size_t((i * k + kSize / 4) % kSize)] + b[size_t(k)] * s[size_t((i * k) % kSize)];
                    o[i] = float(v * g);
                }
                o[kSize] = o[0];
            }
        }
    }
    const float* table(int shape, int mip) const { return &t_[size_t((shape * kMips + mip) * (kSize + 1))]; }
private:
    std::vector<float> t_;
};

// ---- one hand's oscillator --------------------------------------------------------------------------------------------------------
struct Tone {
    float ph = 0, half = 0, inc = 0, amp = 0, lp = 0, lp2 = 0, w = 0, mix = 0, kf = 0.5f, sub = 0;
    void clear() { *this = Tone(); }
    // hz, level: where to be at the end of this slice. fc: how strongly the two oscillators pull each other (Hz).
    // bend[i]: the output leaking back into the field, as a factor on the pitch, minus one.
    void run(const Waves& W, float* out, float* low, float hz, float level, float shape, float bright, float fc, float subTo, const float* bend, float fs, bool snap) {
        const float inc1 = std::min(hz / fs, 0.45f);
        if (snap) { inc = inc1; w = shape; }
        const float s = clampf(shape, 0.0f, 1.0f) * float(Waves::kShapes - 1);
        w += 0.12f * (s - w);
        const int w0 = std::min(int(w), Waves::kShapes - 2); const float wf = w - float(w0);
        // the richest copy whose top partial stays under 0.36 of the sample rate, faded into the next one
        const float at = std::log2(std::max(1e-6f, inc1 * float(Waves::kTop) / 0.36f)) + 1.0f, mp = clampf(at, 0.0f, float(Waves::kMips - 1) - 0.001f);
        const int m = int(mp); const float mf = mp - float(m);
        const float *a = W.table(w0, m), *b = W.table(w0 + 1, m), *c = W.table(w0, m + 1), *d = W.table(w0 + 1, m + 1);
        const float cut = clampf(hz * (0.8f + 15.0f * bright * bright) + 200.0f * bright, 30.0f, 0.42f * fs);
        const float k1 = 1.0f - std::exp(-kTau * cut / fs), dk = (k1 - kf) / float(TICK), di = (inc1 - inc) / float(TICK), da = (level - amp) / float(TICK), ds = (subTo - sub) / float(TICK);
        const float pull = fc / fs; const bool stuck = pull > 0 && hz < 60.0f * fc;
        for (int i = 0; i < TICK; i++) {
            inc += di; amp += da; kf += dk; sub += ds;
            float step = inc * (1.0f + bend[i]);
            if (stuck) step -= pull * sin1(ph);                       // Adler: near zero beat the oscillators lock and the note sags, then stops
            ph += step; ph -= std::floor(ph); half += 0.5f * step; half -= std::floor(half);
            const float x = ph * float(Waves::kSize); const int j = std::min(int(x), Waves::kSize - 1); const float f = x - float(j);
            const float lo = lerp(lerp(a[j], a[j + 1], f), lerp(b[j], b[j + 1], f), wf), hi = lerp(lerp(c[j], c[j + 1], f), lerp(d[j], d[j + 1], f), wf);
            lp += kf * (lerp(lo, hi, mf) - lp);
            out[i] = lp * amp; low[i] = sin1(half) * sub * amp;
        }
        inc = inc1; amp = level; kf = k1; sub = subTo;
    }
};

// ---- vowels: three resonances that follow Vowel -----------------------------------------------------------------------------------------
struct Throat {
    Svf f[2][3]; float am = 0, vo = 0.4f, g[3] = {};
    void clear() { for (auto& c : f) for (auto& x : c) x.clear(); }
    void set(float amount, float vowel, float fs) {
        am += 0.02f * (amount - am); vo += 0.02f * (vowel - vo);
        static const float hz[5][3] = { {320, 800, 2300}, {480, 900, 2500}, {760, 1180, 2700}, {560, 1750, 2600}, {310, 2150, 2950} };     // oo oh ah eh ee
        static const float db[5][3] = { {1, .32f, .10f}, {1, .5f, .12f}, {1, .7f, .22f}, {1, .5f, .32f}, {1, .32f, .28f} };
        const float x = clampf(vo, 0.0f, 0.9999f) * 4.0f; const int i = int(x); const float t = x - float(i);
        for (int k = 0; k < 3; k++) { const float h = lerp(hz[i][k], hz[i + 1][k], t); for (auto& c : f) c[k].set(h, k ? 7.0f : 4.0f, fs); g[k] = lerp(db[i][k], db[i + 1][k], t); }
    }
    void run(float* l, float* r) {
        if (am < 0.002f) return;
        const float dry = 1.0f - 0.78f * am, wet = 1.9f * am;
        for (int c = 0; c < 2; c++) { float* x = c ? r : l; for (int i = 0; i < TICK; i++) { const float v = x[i]; x[i] = dry * v + wet * (g[0] * f[c][0].band(v) + g[1] * f[c][1].band(v) + g[2] * f[c][2].band(v)); } }
    }
};

// ---- a valve: bends more on one side than on the other. 2x oversampled ---------------------------------------------------------------
struct Tube {
    HalfBand up[2], down[2]; float dcx[2] = {}, dcy[2] = {}, amt = 0, bias = 0;
    void clear() { *this = Tube(); }
    void run(float* l, float* r, float amount, float lopsided, float fs) {
        const float a0 = amt, b0 = bias; amt += 0.03f * (amount - amt); bias += 0.03f * (lopsided - bias);
        const float hp = 1.0f - kTau * 12.0f / fs;
        for (int c = 0; c < 2; c++) {
            float* x = c ? r : l;
            for (int i = 0; i < TICK; i++) {
                const float t = float(i + 1) / float(TICK), a = lerp(a0, amt, t), b = lerp(b0, bias, t) * 0.9f * std::min(1.0f, 4.0f * a), drive = 1.0f + 7.0f * a * a, mix = std::min(1.0f, 5.0f * a), back = 1.0f / (1.0f + 2.6f * a * a);
                const float sb = soft(b);
                auto bendIt = [&](float v) { return v + mix * ((soft(v * drive + b) - sb) * back * (1.0f + 0.5f * b * b) - v); };
                const float e = bendIt(up[c].even(x[i])), o = bendIt(up[c].odd(x[i]));       // two samples for one
                const float y = 0.5f * (down[c].odd(e) + down[c].even(o));
                const float z = y - dcx[c] + hp * dcy[c]; dcx[c] = y; dcy[c] = z; x[i] = z;
            }
        }
    }
};

// ---- loudspeakers --------------------------------------------------------------------------------------------------------------------------------
struct Cabinet {
    struct Box { Svf hp[2], a[2], b[2], c[2], lp[2]; float ga = 0, gb = 0, gc = 0, gain = 1; } box[2];
    int type = -1, live = 0; float fade = 1, mixv = 0;
    void clear() { for (auto& q : box) for (int c = 0; c < 2; c++) { q.hp[c].clear(); q.a[c].clear(); q.b[c].clear(); q.c[c].clear(); q.lp[c].clear(); } fade = 1; }
    void rate() { type = -1; }
    void build(Box& q, int t, float fs) {
        static const float v[4][12] = {     // low end, Q | three resonances: Hz, Q, gain | top end, Q | loudness
            {  25, .7f,  300, 1, 0,        1000, 1, 0,        3000, 1, 0 }, {  85, 1.0f, 190, 2.2f, .85f, 430, 2.5f, .55f, 2300, 1.6f, .55f },
            { 330, 1.1f, 700, 2.2f, 1.1f, 1350, 2.8f, 1.5f,  2600, 2.4f, .9f }, { 420, 1.0f, 900, 1.6f, .7f, 1700, 2.5f, .9f, 2500, 3, .4f } };
        static const float top[4][3] = { { 18000, .7f, 1 }, { 4800, .8f, .80f }, { 5200, .9f, .80f }, { 2900, 1.0f, 1.0f } };
        for (int c = 0; c < 2; c++) {
            q.hp[c].set(v[t][0], v[t][1], fs); q.a[c].set(v[t][2], v[t][3], fs); q.b[c].set(v[t][5], v[t][6], fs); q.c[c].set(v[t][8], v[t][9], fs); q.lp[c].set(top[t][0], top[t][1], fs);
            q.hp[c].clear(); q.a[c].clear(); q.b[c].clear(); q.c[c].clear(); q.lp[c].clear();
        }
        q.ga = v[t][4]; q.gb = v[t][7]; q.gc = v[t][10]; q.gain = top[t][2];
    }
    static float one(Box& q, int c, float x) { float y = q.hp[c].high(x); y += q.ga * q.a[c].band(y) + q.gb * q.b[c].band(y) + q.gc * q.c[c].band(y); return q.lp[c].low(y) * q.gain; }
    void run(float* l, float* r, int want, float mix, float fs) {
        if (want != type && fade >= 1.0f) { if (type < 0) { build(box[live], want, fs); fade = 1; } else { live ^= 1; build(box[live], want, fs); fade = 0; } type = want; }
        const float m0 = mixv; mixv += 0.03f * ((type == 0 ? 0.0f : mix) - mixv);
        const float df = 1.0f / (0.03f * fs);
        for (int i = 0; i < TICK; i++) {
            const float m = lerp(m0, mixv, float(i + 1) / float(TICK)), f = std::min(1.0f, fade + df * float(i + 1));
            for (int c = 0; c < 2; c++) {
                float& x = c ? r[i] : l[i]; float y = one(box[live], c, x);
                if (fade < 1.0f) y = lerp(one(box[live ^ 1], c, x), y, f);
                x += m * (y - x);
            }
        }
        fade = std::min(1.0f, fade + df * float(TICK));
    }
};

// ---- the ether: hiss, crackle, and stations that whistle as the hand passes them, and mutter when it finds them -------------------------
struct Ether {
    Rng r; Svf hiss, mouth, mouth2; float ph = 0, carrier = 0, amp = 0, mut = 0, crack = 0, inc = 0; Wander syl, vow, inton; int st = -1000;
    void clear() { hiss.clear(); mouth.clear(); mouth2.clear(); r = Rng(); syl.seed(5); vow.seed(6); inton.seed(7); ph = carrier = amp = mut = crack = 0; st = -1000; }
    static float place(int i) { uint32_t h = uint32_t(i + 500) * 2654435761u; h ^= h >> 15; return float(i) * 5.0f + 1.0f + 3.0f * float(h & 1023) / 1023.0f; }     // one station every five semitones or so
    void run(float* l, float* r_, float amount, float pitch, float level, float fs) {
        const float dt = float(TICK) / fs, a = amount * amount * level;
        int best = 0; float d = 1e9f;
        const int around = int(std::floor(pitch / 5.0f));
        for (int i = around - 2; i <= around + 2; i++) { const float q = pitch - place(i); if (std::fabs(q) < std::fabs(d)) { d = q; best = i; } }
        const float hz = std::fabs(d) * 620.0f, open = std::exp(-(hz / 850.0f) * (hz / 850.0f)), edge = 1.0f - smooth01((std::fabs(d) - 1.0f) * 1.2f);
        const float amp1 = a * open * edge * smooth01(hz / 30.0f) * 0.20f, inc1 = std::min(0.4f, (best == st || amp < 1e-5f ? hz : inc * fs) / fs); st = best;
        const float y = syl.step(dt, 4.6f), mut1 = a * std::exp(-(hz / 260.0f) * (hz / 260.0f)) * smooth01(0.15f + 1.2f * y) * 0.9f, v = vow.step(dt, 3.1f), voiceHz = (best & 1 ? 190.0f : 115.0f) * (1.0f + 0.12f * inton.step(dt, 1.7f));
        hiss.set(1900.0f + 900.0f * v, 0.8f, fs); mouth.set(520.0f + 230.0f * v, 5.0f, fs); mouth2.set(1500.0f + 600.0f * v, 6.0f, fs);
        const float da = (amp1 - amp) / float(TICK), dm = (mut1 - mut) / float(TICK), di = (inc1 - inc) / float(TICK), vi = voiceHz / fs, chance = a * 26.0f / fs, fall = std::exp(-1.0f / (0.0022f * fs)), nz = std::sqrt(fs / 44100.0f);
        for (int i = 0; i < TICK; i++) {
            amp += da; mut += dm; inc += di;
            ph += inc; ph -= std::floor(ph); carrier += vi; carrier -= std::floor(carrier);
            const float n = r.bi();
            if (r.uni() < chance) crack = r.bi() * 0.9f;
            crack *= fall;
            const float buzz = (carrier < 0.12f ? 1.0f : -0.13f) + 0.15f * n;
            const float say = mouth.band(buzz) + 0.7f * mouth2.band(buzz), h = hiss.band(n * nz);
            const float o = amp * sin1(ph) + mut * 0.55f * say;
            l[i] += o + a * 0.055f * h + a * 0.5f * crack * n; r_[i] += o * 0.9f - a * 0.055f * h + a * 0.4f * crack * n;
        }
    }
};

}  // namespace tz
