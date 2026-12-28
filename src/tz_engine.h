// tz_engine.h - Thereminz without the plugin round it: hands in, sixteen samples out.
//   finger / Q-Link / keys -> place in the field -> Pull -> weight -> vibrato, trembling, weather, bend
//   -> hand 1 and three ghosts (follow, mirror, late, orbit, or a recorded gesture) -> tones -> breath, ring, vowel, tube, cabinet
//   -> the ether -> tz_space.h
// Every slice is TICK samples long, whatever block the MPC asks for, so the block size cannot change the sound.
//
// Realtime: no allocation, locks or files. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
#pragma once
#include "tz_params.h"
#include "tz_hand.h"
#include "tz_tone.h"
#include "tz_space.h"

namespace tz {

struct Settings {
    float glide = .09f, open = .045f, close = .13f, swell = .5f, tremble = 0, pull = 0, vib = 0, vrate = 5.4f, vdelay = .35f, vhuman = .4f;
    int mask = 0xfff, key = 0, low = 48, range = 3; float field = 0, tune = 0, bend = 2;
    bool hold = false, slide = false; int keyoct = 0; float velo = .6f, press = .6f, pressb = .3f, wheelv = .8f, wheelw = 0;
    float wave = .35f, bright = .6f, taper = .4f, couple = .2f, voice = 0, vowel = 0, breath = 0, sub = 0, tube = 0, bias = 0, cabmix = 0; int cabinet = 0;
    int gmode[3] = {}; float greach[3] = {}, glevel[3] = {}, gpan[3] = {};
    int loop = 1, looplen = 1; float looplevel = .8f, loopshift = 0, weather = 0, spark = 0, feed = 0, ring = 0;
    SpaceSet space;
};
struct Clock { bool playing = false, ppq = false; double beat = 0; float bpm = 120, bar = 4; };

class Engine {
public:
    static constexpr int kHands = 4, kHist = 2048;
    Settings s;
    Lane lane[3];
    // what the screen shows
    float seenPitch[kHands] = {}, seenLevel[kHands] = {}, seenLoud = 0;
    int trace[kHands][kScoreC] = {}, head = 0, recording = -1;
    float wheel = 0, bendNow = 0, pressNow = 0;

    Engine() { tail_.assign(4096, 0.0f); hist_.assign(kHist, Point()); }

    void prepare(float fs) {
        fs_ = fs; dt_ = float(TICK) / fs; clear();
    }
    void clear() {
        for (int i = 0; i < kHands; i++) { tone_[i].clear(); shake_[i].seed(uint32_t(3 + 41 * i)); pos_[i].snap(60); lev_[i].snap(0); off_[i].seed(uint32_t(100 + i)); drift_[i].seed(uint32_t(200 + i)); dip_[i].seed(uint32_t(300 + i)); beat_[i] = .17f * float(i); gl_[i] = gr_[i] = .7071f; seenLevel[i] = 0; orbit_[i] = .31f * float(i); }
        throat_.clear(); tube_.clear(); cab_.clear(); cab_.rate(); ether_.clear(); space_.prepare(fs_); wind_.clear(); windr_ = Rng();
        std::fill(tail_.begin(), tail_.end(), 0.0f); std::fill(hist_.begin(), hist_.end(), Point()); tw_ = 0; hw_ = 0; hclock_ = 0; leak_ = 0; feed_ = ring_ = ringp_ = 0; dive_ = 1; bend_ = 0;
        notes_ = 0; src_ = NONE; finger_ = held_ = false; wait_ = 0; idle_ = 0; first_ = true; wheel = bendNow = pressNow = 0; stopRecording(false); free_ = 0; wasPlaying_ = paused_ = false; lastHead_ = -1; busy_ = 0;
        for (auto& l : lane) { l.clock = 0; respan(l); }
    }
    void respan(Lane& l) { l.span = int64_t(double(l.length.load(std::memory_order_relaxed)) * double(fs_) / (44100.0 * 64.0) + 0.5); }

    // ---- the finger: x, y are the two parameters, 0..1. y exactly 0 = hand away -------------------------------------------------------
    void place(float x, float y) { fx_ = lastX_ = x; lastY_ = y; }       // after a load: known, but not a touch
    void finger(float x, float y) {
        const bool mx = x != lastX_, my = y != lastY_;
        if (!mx && !my) return;
        lastX_ = x; lastY_ = y; fx_ = x;
        if (my) {
            if (y <= 0.0f) { if (finger_) { if (s.hold && fy_ > 0.02f) held_ = true; else letGo(); } return; }
            if (!finger_ || held_) { if (!finger_) wait_ = 0.009f; shake_[0].touch(); finger_ = true; held_ = false; }
            fy_ = y;
        }
        if (finger_) src_ = HAND;
    }
    void letGo() { finger_ = held_ = false; if (src_ == HAND) src_ = notes_ > 0 ? KEYS : NONE; }

    // ---- keys and pads: the last one still held is where the hand goes ------------------------------------------------------------------
    void noteOn(int n, float v) {
        drop(n); if (notes_ == 32) drop(note_[0]);
        note_[notes_] = n; vel_[notes_++] = v; keyNote_ = n; keyVel_ = v; src_ = KEYS; shake_[0].touch();
    }
    void noteOff(int n) {
        drop(n);
        if (notes_ > 0) { keyNote_ = note_[notes_ - 1]; if (src_ == KEYS) return; }
        else if (src_ == KEYS && !s.hold && !pedal_) src_ = finger_ ? HAND : NONE;
    }
    void pedal(bool down) { pedal_ = down; if (!down && !s.hold && notes_ == 0 && src_ == KEYS) src_ = finger_ ? HAND : NONE; }
    void keysOff() { notes_ = 0; pedal_ = false; if (src_ == KEYS) src_ = finger_ && !held_ ? HAND : NONE; if (held_) letGo(); }
    void holdMoved(bool on) { if (on) return; if (held_) letGo(); if (notes_ == 0 && !pedal_ && src_ == KEYS) src_ = finger_ ? HAND : NONE; }

    // ---- gestures ---------------------------------------------------------------------------------------------------------------------------
    void recordKey() {
        if (recording >= 0) { stopRecording(true); return; }
        int k = 0; while (k < 3 && lane[k].count.load(std::memory_order_relaxed) > 0) k++;
        if (k == 3) { k = over_; over_ = (over_ + 1) % 3; }
        lane[k].wipe(); recording = k; recFree_ = s.looplen == 3; recDone_ = 0; recLast_ = -1; paused_ = false;
    }
    void clearKey() { stopRecording(false); for (auto& l : lane) l.wipe(); over_ = 0; std::memset(trace, 0, sizeof trace); }
    void wake() { paused_ = false; }
    int kept() const { int n = 0; for (auto& l : lane) n += l.count.load(std::memory_order_relaxed) > 0; return n; }
    float loopBeats(const Clock& c) const { static const float bars[] = { 1, 2, 4, 2 }; return bars[s.looplen & 3] * c.bar; }

    // ---- sixteen samples ------------------------------------------------------------------------------------------------------------------------
    void tick(const Waves& W, float* l, float* r, const Clock& c) {
        const float dt = dt_;
        if (c.playing && c.ppq) free_ = c.beat; else free_ += double(dt) * double(c.bpm) / 60.0;       // one clock: the song's, or our own when it stands
        if (wasPlaying_ && !c.playing) paused_ = true;
        if (c.playing) paused_ = false;
        wasPlaying_ = c.playing;
        ladder_.set(s.mask, s.key); field_.set(s.field);
        const float span = 12.0f * float(s.range), low = float(s.low);

        // ---- hand 1 ----
        float target = pos_[0].b, level = 0, dive = 1;
        const float fingerPitch = ladder_.pull(low + span * field_.up(fx_), s.pull, &ladder_.held);
        const float now = lev_[0].b;
        bool snap = false;
        if (src_ == HAND) {
            target = fingerPitch; level = fy_;
            const float edge = 0.07f * s.field; if (edge > 0.001f && fx_ < edge) dive = fx_ / edge;            // a real field ends in silence at zero beat
            if (wait_ > 0) { wait_ -= dt; if (now < 0.004f) { snap = true; level = 0; } }
        } else if (src_ == KEYS) {
            target = float(keyNote_ + 12 * s.keyoct); level = 1.0f - s.velo * 0.85f * (1.0f - keyVel_);
            level = std::min(1.0f, level * (1.0f - 0.35f * s.press) + 0.45f * s.press * pressNow + 0.12f * s.press);
            snap = !s.slide && now < 0.004f;
        }
        const float tauP = std::max(0.011f, s.glide / 4.74f);
        if (snap) { pos_[0].snap(target); dive_ = dive; } else pos_[0].go(target, dt, tauP);
        dive_ += (1.0f - std::exp(-dt / 0.02f)) * (dive - dive_);
        lev_[0].go(level, dt, std::max(0.003f, (level > now ? s.open : s.close) / 3.9f));
        bend_ += (1.0f - std::exp(-dt / 0.008f)) * (bendNow * s.bend - bend_);

        // ---- remember it, for the hands that come later ----
        hclock_ += dt * 250.0f;
        while (hclock_ >= 1.0f) { hclock_ -= 1.0f; hw_ = (hw_ + 1) & (kHist - 1); hist_[size_t(hw_)] = Point{ pos_[0].b, lev_[0].b }; }
        record(c);
        const bool looping = s.loop == 1 ? !paused_ : s.loop == 2 ? c.playing : false;

        // ---- the ghosts ----
        float gain[kHands] = { 1, 1, 1, 1 };
        for (int g = 0; g < 3; g++) {
            const int h = g + 1; float p = pos_[0].b, v = 0, tau = 0.012f; const float reach = s.greach[g];
            Lane& L = lane[g]; const int n = L.count.load(std::memory_order_relaxed);
            if (n > 0 && recording != g) {
                if (looping) {
                    float at;
                    if (L.free.load(std::memory_order_relaxed)) { at = float(double(L.clock) / double(fs_)) * Lane::kPerSec; L.clock += TICK; if (L.span > 0 && L.clock >= L.span) L.clock -= L.span; }
                    else { const double beats = double(n) / double(Lane::kPerBeat); double q = std::fmod(free_, beats); if (q < 0) q += beats; at = float(q * double(Lane::kPerBeat)); }
                    L.read(at, p, v); p += s.loopshift; v *= s.looplevel;
                }
                if (v < 0.002f) p = pos_[h].b;                                   // a lifted hand stays where it was
                else if (lev_[h].b < 0.004f) pos_[h].snap(p);
                gain[h] = 1; tau = 0.010f;
            } else if (recording == g) { p = pos_[h].b; }
            else switch (s.gmode[g]) {
                case G_INTERVAL: p = ladder_.at(ladder_.degree(pos_[0].b) + float(reachDegrees(reach))); v = lev_[0].b; break;
                case G_MIRROR: p = ladder_.pull(2.0f * (low + 0.5f * span + reachMirror(reach)) - pos_[0].b, s.pull); v = lev_[0].b; tau = 0.02f; break;
                case G_LATE: {
                    const float back = std::min(float(kHist - 3), reachLate(reach) * 250.0f + hclock_); const int i = int(back); const float f = back - float(i);
                    const Point &a = hist_[size_t((hw_ - i) & (kHist - 1))], &b = hist_[size_t((hw_ - i - 1) & (kHist - 1))];
                    p = a.p + f * (b.p - a.p); v = a.v + f * (b.v - a.v); break;
                }
                case G_ORBIT: {
                    orbit_[h] += dt * reachOrbit(reach); orbit_[h] -= std::floor(orbit_[h]); float q = orbit_[h] + .25f; q -= std::floor(q);
                    p = ladder_.pull(pos_[0].b + 7.0f * sin1(orbit_[h]), s.pull); v = lev_[0].b * (0.62f + 0.38f * sin1(q)); tau = std::max(0.02f, 0.5f * tauP); break;
                }
                default: p = pos_[h].b; break;
            }
            if (v > 0 && lev_[h].b < 0.0005f && lev_[h].a < 0.002f) pos_[h].snap(p);
            pos_[h].go(p, dt, tau); lev_[h].go(v, dt, 0.012f);
            // place and loudness
            const float a = (s.gpan[g] * 0.5f + 0.5f) * 0.5f * kPi, k = 1.0f - std::exp(-dt / 0.03f), lv = s.glevel[g] * s.glevel[g] * 1.3f;
            pl_[h] = gl_[h]; pr_[h] = gr_[h]; gl_[h] += k * (std::cos(a) * lv - gl_[h]); gr_[h] += k * (std::sin(a) * lv - gr_[h]);
        }
        pl_[0] = pr_[0] = gl_[0] = gr_[0] = 0.7071f;

        // ---- tones ----
        float L[TICK] = {}, R[TICK] = {}, bend[TICK], out[TICK], sub[TICK];
        const float feed = 0.80f * s.feed * std::sqrt(s.feed), dfeed = (feed - feed_) / float(TICK), kl = 1.0f - std::exp(-kTau * 1800.0f / fs_); const int late = int(0.002f * fs_);
        for (int i = 0; i < TICK; i++) { feed_ += dfeed; leak_ += kl * (tail_[size_t((tw_ + i - late) & 4095)] - leak_); bend[i] = feed_ * soft(2.6f * leak_); }
        feed_ = feed;
        const float wave = s.wave + s.wheelw * wheel, bright = sat(s.bright + s.pressb * pressNow * 0.7f), fc = 40.0f * s.couple * s.couple, w2 = s.weather * s.weather;
        float most = 0;
        for (int h = 0; h < kHands; h++) {
            const float lv = lev_[h].b; float g = 1;
            float off = shake_[h].go(h ? pos_[h].b : target, dt, s.vrate * (1.0f + 0.045f * float(h)), s.vib * (h ? 0.85f : 1.0f), s.wheelv * wheel, s.vdelay, s.vhuman, s.tremble, g);
            const float slow = drift_[h].step(dt, 0.23f), quick = off_[h].step(dt, 1.1f), dip = dip_[h].step(dt, 0.4f);
            off += w2 * 1.5f * slow + s.weather * 0.22f * quick + (h ? 0.035f * slow : 0.0f);
            beat_[h] += dt * (0.8f + 5.0f * (0.5f + 0.5f * slow)) ; beat_[h] -= std::floor(beat_[h]);
            g *= (1.0f - 0.55f * s.weather * smooth01(0.5f + 0.7f * dip)) * (1.0f - 0.38f * s.weather * (0.5f + 0.5f * sin1(beat_[h])));
            const float p = pos_[h].b + off + bend_, hz = clampf(midiHz(p + s.tune * 0.01f) * (h ? 1.0f : dive_), 0.0f, 0.4f * fs_);
            const float amp = lv < 1e-5f ? 0.0f : std::pow(lv, 1.0f + 1.5f * s.swell) * g * 0.62f;
            seenPitch[h] = p; seenLevel[h] = lv; most = std::max(most, amp);
            if (amp <= 0 && tone_[h].amp <= 0) { tone_[h].inc = hz / fs_; continue; }
            const float br = sat(bright * (0.86f + 0.14f * lv)), shape = sat(wave * (1.0f - 0.75f * s.taper * sat((p - 45.0f) / 42.0f)) * (0.80f + 0.20f * lv) * (0.55f + 0.75f * br));   // Brightness opens the filter and sharpens the wave
            tone_[h].run(W, out, sub, hz, amp, shape, br, fc, h ? 0.0f : s.sub * 0.8f, bend, fs_, first_ || tone_[h].amp <= 0);
            const float dl = (gl_[h] - pl_[h]) / float(TICK), dr = (gr_[h] - pr_[h]) / float(TICK);
            for (int i = 0; i < TICK; i++) { const float x = out[i] + sub[i]; L[i] += x * (pl_[h] + dl * float(i + 1)); R[i] += x * (pr_[h] + dr * float(i + 1)); }
        }
        first_ = false; seenLoud = most;
        idle_ = most > 0 ? 0.0f : idle_ + dt;
        if (idle_ < 1.0f) {                                                        // nothing sounding for a second: only the room goes on
            const float br = s.breath * s.breath * most, nz = std::sqrt(fs_ / 44100.0f);
            wind_.set(clampf(midiHz(pos_[0].b) * 1.5f, 200.0f, 6000.0f), 1.6f, fs_);
            const float db = (br - brk_) / float(TICK); for (int i = 0; i < TICK; i++) { brk_ += db; const float n = wind_.band(windr_.bi() * nz) * brk_ * 1.1f; L[i] += n; R[i] += n; } brk_ = br;
            const float rhz = midiHz(48.0f + float(s.key)) / fs_, dg = (s.ring - ring_) / float(TICK);
            if (ring_ > 0.0005f || s.ring > 0.0005f) for (int i = 0; i < TICK; i++) { ring_ += dg; ringp_ += rhz; ringp_ -= std::floor(ringp_); const float m = 1.0f - ring_ + ring_ * 1.45f * sin1(ringp_); L[i] *= m; R[i] *= m; }
            ring_ = s.ring;
            throat_.set(s.voice, s.vowel, fs_); throat_.run(L, R);
            tube_.run(L, R, s.tube, s.bias, fs_);
            cab_.run(L, R, s.cabinet, s.cabmix, fs_);
            for (int i = 0; i < TICK; i++) tail_[size_t((tw_ + i) & 4095)] = 0.7f * (L[i] + R[i]);
            const float lv = std::max(lev_[0].b, std::max(lev_[1].b, std::max(lev_[2].b, lev_[3].b)));
            if (s.spark > 0.001f || ether_.amp > 0 || ether_.mut > 0) ether_.run(L, R, s.spark, seenPitch[0], std::min(1.0f, 1.6f * lv * lv), fs_);
        } else for (int i = 0; i < TICK; i++) tail_[size_t((tw_ + i) & 4095)] = 0;
        tw_ = (tw_ + TICK) & 4095;
        score(c, low, span);
        for (int i = 0; i < TICK; i++) { l[i] = L[i]; r[i] = R[i]; }
        space_.process(s.space, l, r, TICK);
    }
    float fieldPlace(float pitch) const { return sat(field_.back(sat((pitch - float(s.low)) / (12.0f * float(s.range))))); }

private:
    enum Source { NONE, HAND, KEYS };
    struct Point { float p = 60, v = 0; };

    void stopRecording(bool keep) {
        if (recording < 0) return;
        Lane& L = lane[recording];
        if (keep && recLast_ >= 0) {
            L.free.store(recFree_ ? 1 : 0, std::memory_order_relaxed);
            if (recFree_) { L.span = recDone_; L.length.store(int(double(recDone_) * 44100.0 * 64.0 / double(fs_) + 0.5), std::memory_order_relaxed); L.clock = 0; L.count.store(std::max(2, recLast_ + 1), std::memory_order_relaxed); }
            else L.count.store(recCount_, std::memory_order_relaxed);
        } else L.wipe();
        recording = -1;
    }
    void record(const Clock& c) {
        if (recording < 0) return;
        Lane& L = lane[recording]; const float v = lev_[0].b, p = pos_[0].b;
        if (recFree_) {
            const int i = int(double(recDone_) / double(fs_) * double(Lane::kPerSec));
            for (int k = std::max(0, recLast_ + 1); k <= i; k++) L.put(k, p, v);
            recLast_ = i; recDone_ += TICK;
            if (double(recDone_) >= 16.0 * double(fs_)) stopRecording(true);
            return;
        }
        if (recLast_ < 0) { recCount_ = std::min(Lane::kPoints, std::max(12, int(loopBeats(c) * Lane::kPerBeat + 0.5f))); recWrote_ = 0; }
        double q = std::fmod(free_ * double(Lane::kPerBeat), double(recCount_)); if (q < 0) q += recCount_;
        const int i = std::min(recCount_ - 1, int(q));
        if (i == recLast_) return;
        const int step = recLast_ < 0 ? 1 : (i - recLast_ + recCount_) % recCount_;
        if (step > 6) { L.put(i, p, v); recWrote_++; }                                // the song jumped
        else for (int k = step - 1; k >= 0; k--) { L.put((i - k + recCount_) % recCount_, p, v); recWrote_++; }
        recLast_ = i;
        if (recWrote_ >= recCount_) stopRecording(true);
    }
    void score(const Clock& c, float low, float span) {
        busy_ = seenLoud > 0.001f ? 1.0f : busy_ - dt_;
        if (busy_ <= 0) return;                                                       // a still room draws nothing
        const double beats = loopBeats(c); double q = std::fmod(free_, beats); if (q < 0) q += beats;
        const int col = std::min(kScoreC - 1, int(q / beats * kScoreC));
        if (col == lastHead_) return;
        lastHead_ = col; head = col + 1;
        for (int h = 0; h < kHands; h++) trace[h][col] = seenLevel[h] > 0.03f && (h == 0 || gl_[h] + gr_[h] > 0.01f) ? 1 + int(sat((seenPitch[h] - low) / span) * float(kScoreR - 1) + 0.5f) : 0;
    }

    float fs_ = 44100, dt_ = 16 / 44100.0f;
    Ladder ladder_; Field field_; Mass pos_[kHands], lev_[kHands]; Shake shake_[kHands]; Wander off_[kHands], drift_[kHands], dip_[kHands];
    Tone tone_[kHands]; Throat throat_; Tube tube_; Cabinet cab_; Ether ether_; Space space_; Svf wind_; Rng windr_;
    std::vector<float> tail_; std::vector<Point> hist_;
    int tw_ = 0, hw_ = 0; float hclock_ = 0, leak_ = 0, feed_ = 0, ring_ = 0, ringp_ = 0, brk_ = 0, dive_ = 1, bend_ = 0, beat_[kHands] = {}, orbit_[kHands] = {}, gl_[kHands] = {}, gr_[kHands] = {}, pl_[kHands] = {}, pr_[kHands] = {};
    int note_[32] = {}, notes_ = 0, keyNote_ = 60; float vel_[32] = {}, keyVel_ = .8f; bool pedal_ = false;
    int src_ = NONE; bool finger_ = false, held_ = false; float fx_ = .5f, fy_ = 0, lastX_ = -1, lastY_ = -1, wait_ = 0, idle_ = 0; bool first_ = true;
    double free_ = 0; bool wasPlaying_ = false, paused_ = false;
    int over_ = 0, recLast_ = -1, recCount_ = 0, recWrote_ = 0; bool recFree_ = false; int64_t recDone_ = 0; int lastHead_ = -1; float busy_ = 0;
    void drop(int n) { int k = 0; for (int i = 0; i < notes_; i++) if (note_[i] != n) { note_[k] = note_[i]; vel_[k++] = vel_[i]; } notes_ = k; }
};

}  // namespace tz
