// GreasyCratez Thereminz: a theremin played in the air on the screen, with ghost hands. SPDX-License-Identifier: MIT
// Copyright (c) 2026 GreasyCratez
//
// Signal flow (src/tz_engine.h):
//   finger (Pitch Hand across, Volume Hand up), Q-Links, keys or a recorded gesture -> src/tz_hand.h: the field's curve, the scale
//   that pulls, the weight, vibrato and trembling of a hand, three ghosts -> src/tz_tone.h: four tones, vowels, tube, loudspeaker,
//   radio stations -> src/tz_space.h: glow, wow, ensemble, tone, echo, hall, low cut, width, volume -> out
//
// Parameters (list, order and ids live in tools/panel.py, which writes src/tz_params.h; never reorder them):
//   0 Volume (the MPC nudges parameter 0 on every load, so it is the harmless one), then page by page, then two keys (Record Hand,
//   Clear Loops: every change is a press), then what the screen shows. Those are worked out thirty times a second on the audio
//   thread and reported only when they change, at most eight at a time, never in the two seconds after a load.
//
// The finger: the MPC never says "lifted", but the pad's Volume Hand has ResetOnGestureEnd, so it drops to exactly 0. That means
// "hand away". The MPC writes X and Y one after the other; a new touch waits 9 ms before it sounds, so their order does not matter.
//
// Recorded gestures are saved with the project (saveExtraState). Realtime: nothing in process() allocates, locks or waits.
#include "tz_params.h"
#include "tz_engine.h"
#include "tz_bank.h"
#include "gc_preset_report.h"

#include <atomic>
#include <memory>

using namespace tz;

class Thereminz : public mpc::Plugin {
    std::unique_ptr<Waves> waves;
    std::unique_ptr<Engine> engine_;
    std::atomic<bool> hard{true}, soft{false};             // start from silence / a program was picked: keep ringing
    std::atomic<uint32_t> loads{0};                        // odd while a program or a project is being written
    struct Kept { int count = 0, free = 0, length = 0; std::vector<uint32_t> pt; };
    Kept kept[3]; std::atomic<bool> keptReady{false};      // gestures from a project, waiting for the audio thread
    float sr = 44100, bufL[TICK] = {}, bufR[TICK] = {}; int bufAt = TICK;
    int recKey = 0, clearKey = 0, holdKey = 0;
    int liveClock = 0, quiet = 88200, nextShow = 0, slowShow = 0;
    int want[Count - kLive0] = {}, shown[Count - kLive0] = {};

    static mpc::PluginInfo infoForHost() {
        mpc::PluginInfo i;
        i.name = "Thereminz";
        i.vendor = "GreasyCratez";
        i.isInstrument = true;
        i.uniqueId = MPC_FOURCC('T', 'h', 'm', 'z');     // == "uid" in plugin.json
        i.version = 1000;                               // 0.1.0 = X*10000 + Y*1000 + Z*10
        i.numInputs = 0;
        i.numOutputs = 2;
        i.tailSamples = 441000;
        return i;
    }
    static int whole(float x) { return int(std::floor(x + 0.5f)); }
    static int pick(float x, int n) { return std::min(n - 1, std::max(0, whole(x))); }

    // ---- parameters -> settings, once a block -----------------------------------------------------------------------
    void derive(const float* p, float bpm) {
        auto pc = [&](int k) { return p[k] * 0.01f; };
        Settings& s = engine_->s;
        s.glide = p[kglide] * 0.001f; s.hold = p[khold] > 0.5f; s.pull = pc(kpull); s.vib = pc(kvib); s.wave = pc(kwave); s.bright = pc(kbright);
        s.mask = kScaleMask[pick(p[kscale], kScales)]; s.key = pick(p[kkey], 12); s.tune = p[ktune]; s.low = whole(p[klow]); s.range = whole(p[krange]); s.field = pc(kfield);
        s.vrate = p[kvrate]; s.vdelay = p[kvdelay]; s.vhuman = pc(kvhuman);
        s.open = p[kopen] * 0.001f; s.close = p[kclose] * 0.001f; s.swell = pc(kswell); s.tremble = pc(ktremble);
        s.taper = pc(ktaper); s.couple = pc(kcouple); s.voice = pc(kvoice); s.vowel = pc(kvowel); s.breath = pc(kbreath); s.sub = pc(ksub);
        s.tube = pc(ktube); s.bias = pc(kbias); s.cabinet = pick(p[kcabinet], kCabs); s.cabmix = pc(kcabmix);
        for (int g = 0; g < 3; g++) { const int b = kg1mode + 4 * g; s.gmode[g] = pick(p[b], 5); s.greach[g] = p[b + 1]; s.glevel[g] = p[b + 2] * 0.01f; s.gpan[g] = p[b + 3] * 0.01f; }
        s.loop = pick(p[kloop], 3); s.looplen = pick(p[klooplen], 4); s.looplevel = pc(klooplevel); s.loopshift = float(whole(p[kloopshift]));
        s.weather = pc(kweather); s.spark = pc(kspark); s.feed = pc(kfeed); s.ring = pc(kring);
        s.slide = p[kkeys] > 0.5f; s.keyoct = whole(p[kkeyoct]); s.velo = pc(kvelo); s.bend = float(whole(p[kbend])); s.press = pc(kpress); s.pressb = pc(kpressb); s.wheelv = pc(kwheelv); s.wheelw = pc(kwheelw);
        SpaceSet& f = s.space;
        static const float eb[] = { 0.25f, 1.0f / 3, 0.5f, 0.75f, 1.0f, 1.5f, 2.0f, 3.0f };
        f.chorus = pc(kchorus); f.wow = pc(kwow); f.glow = pc(kglow); f.tone = pc(ktone);
        f.echo = pc(kecho); f.echoSamples = eb[pick(p[ketime], 8)] * 60.0f / bpm * sr; while (f.echoSamples > 2.7f * sr) f.echoSamples *= 0.5f;   // very slow songs: half the time
        f.repeats = pc(krepeats); f.echoTone = pc(ketone);
        f.reverb = pc(kreverb); f.size = pc(ksize); f.damp = pc(kdamp); f.shimmer = pc(kshimmer);
        f.width = pc(kwidth); f.lowcut = p[klowcut]; f.volume = p[kvolume] <= -39.9f ? 0.0f : std::pow(10.0f, p[kvolume] * 0.05f);
    }

    void midi(const mpc::MidiEvent& e) {
        Engine& g = *engine_;
        if (e.isNoteOn()) { g.noteOn(e.note() & 127, float(e.velocity()) / 127.0f); return; }
        if (e.isNoteOff()) { g.noteOff(e.note() & 127); return; }
        if (e.isPitchBend()) { g.bendNow = float(e.pitchBend()) / 8192.0f; return; }
        if (e.isAftertouch()) { g.pressNow = float(e.data[1] & 127) / 127.0f; return; }
        if (!e.isController()) return;
        const int cc = e.controller(), v = e.controllerValue();
        if (cc == 1) g.wheel = float(v) / 127.0f;
        else if (cc == 64) g.pedal(v >= 64);
        else if (cc == 121) { g.bendNow = g.wheel = g.pressNow = 0; g.pedal(false); }
        else if (cc == 120 || cc == 123) g.keysOff();
    }

    // ---- the screen ----------------------------------------------------------------------------------------------------------
    void look() {
        Engine& g = *engine_;
        int* w = want;
        const bool on = g.seenLevel[0] > 0.012f;
        const float p = g.seenPitch[0]; const int n = int(std::floor(p + 0.5f));
        if (on) { w[knote - kLive0] = std::min(127, std::max(1, n)); w[kcents - kLive0] = std::min(50, std::max(-50, whole((p - float(n)) * 100.0f))); }
        else { w[knote - kLive0] = 0; w[kcents - kLive0] = -51; }
        for (int h = 0; h < 4; h++) {
            const bool seen = g.seenLevel[h] > 0.012f;
            if (seen) w[khx1 - kLive0 + 2 * h] = whole(g.fieldPlace(g.seenPitch[h]) * kPuckX);
            w[khy1 - kLive0 + 2 * h] = seen ? std::max(1, whole(sat(g.seenLevel[h]) * kPuckY)) : 0;
        }
        if ((slowShow ^= 1) == 0)                                                    // the lines are the biggest picture: fifteen times a second
            w[klines - kLive0] = on ? 1 + std::min(kFieldX - 1, int(g.fieldPlace(p) * kFieldX)) + kFieldX * std::min(kFieldY - 1, int(g.seenLevel[0] * kFieldY)) : 0;
        w[klamp - kLive0] = g.seenLoud > 0.0005f ? std::min(kLampF - 1, 1 + int(g.seenLoud * 14.0f)) : 0;
        w[krecl - kLive0] = g.recording >= 0 ? 2 : g.kept() > 0 ? 1 : 0;
        w[klanes - kLive0] = g.kept();
        w[khead - kLive0] = g.head;
        for (int h = 0; h < 4; h++) for (int c = 0; c < kScoreC; c++) w[kt1_01 - kLive0 + h * kScoreC + c] = g.trace[h][c];
    }
    void show(int frames) {
        if (quiet > 0) { quiet -= frames; return; }
        if ((liveClock -= frames) > 0) return;
        liveClock += std::max(1, int(sr / 30)); if (liveClock <= 0) liveClock = 1;
        look();
        constexpr int all = Count - kLive0, front = khy4 - kLive0 + 1; int sent = 0;
        auto tell = [&](int j) { if (want[j] == shown[j]) return; shown[j] = want[j]; set(kLive0 + j, float(want[j])); notifyHostParameterChanged(kLive0 + j); sent++; };
        tell(khx1 - kLive0); tell(khy1 - kLive0);                                    // your own hand first
        for (int i = 0; i < all && sent < 8; i++) { const int j = (nextShow + i) % all; tell(j); if (sent == 8) { nextShow = (j + 1) % all; return; } }
        nextShow = (nextShow + 1) % front;
    }

  public:
    Thereminz() : mpc::Plugin(infoForHost()), waves(std::make_unique<Waves>()), engine_(std::make_unique<Engine>()) {
        std::vector<float> seed(Count);
        for (int j = 0; j < Count; j++) {
            auto d = descriptor(j);
            if (j >= kSound) d.automatable = false;
            addParam(d);
            seed[size_t(j)] = d.def;
        }
        for (const auto& program : factoryBank) {
            std::vector<float> v = seed;
            for (int j = 0; j < program.count; j++) v[size_t(program.values[j].id)] = program.values[j].value;
            addProgram(program.name, v);
        }
        for (auto& k : kept) k.pt.assign(Lane::kPoints, 0);
        engine_->prepare(sr);
    }

    static std::string noteName(int n) { static const char* names[] = { "C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B" }; return std::string(names[((n % 12) + 12) % 12]) + std::to_string(n / 12 - 2); }   // 60 = C3, as on the MPC

    bool formatValue(int index, float value, std::string& out) override {
        char b[48];
        const int n = whole(value);
        auto say = [&](const char* f, auto... v) { std::snprintf(b, sizeof b, f, v...); out = b; return true; };
        auto two = [&](const char* lo, const char* hi, const char* mid) { return n == 0 ? (out = mid, true) : say("%s %d", n < 0 ? lo : hi, std::abs(n)); };
        switch (index) {
            case kpx: {                                                              // the note at that place, before the scale pulls
                Field f; f.set(get(kfield) * 0.01f);
                out = noteName(whole(get(klow) + 12.0f * std::round(get(krange)) * f.up(value * 0.01f))); return true;
            }
            case kpy: if (value <= 0.0f) { out = "Away"; return true; } break;
            case kpull: if (n == 0) { out = "Free"; return true; } if (n >= 100) { out = "Locked"; return true; } break;
            case ktone: return two("Dark", "Clear", "Even");
            case klow: out = noteName(n); return true;
            case kfield: if (n == 0) { out = "Even"; return true; } if (n >= 100) { out = "Real"; return true; } break;
            case kkeyoct: case kloopshift: say(n ? "%+d" : "0", n); if (index == kloopshift && n) out += " st"; return true;
            case ktune: return n ? say("%+d ct", n) : (out = "0 ct", true);
            case kbend: if (n == 0) { out = "Off"; return true; } break;
            case kglide: if (value >= 999.5f) return say("%.2f s", double(value) * 0.001); break;
            case kopen: case kclose: if (value >= 999.5f) return say("%.2f s", double(value) * 0.001); break;
            case kg1pan: case kg2pan: case kg3pan: return two("L", "R", "Middle");
            case kg1reach: case kg2reach: case kg3reach: {
                const int mode = pick(get(index - 1), 5);
                if (mode == G_INTERVAL) {
                    static const char* th[] = { "Same", "2nd", "3rd", "4th", "5th", "6th", "7th", "Octave", "9th", "10th", "11th", "12th", "13th", "14th", "15th" };
                    const int d = reachDegrees(value), a = std::min(14, std::abs(d));
                    if (d == 0) { out = "Same"; return true; }
                    return say("%s %s", th[a], d > 0 ? "Up" : "Dn");
                }
                if (mode == G_MIRROR) { const int m = whole(reachMirror(value)); return say(m ? "%+d st" : "Centre", m); }
                if (mode == G_LATE) return say("%.2f s", double(reachLate(value)));
                if (mode == G_ORBIT) return say("%.2f Hz", double(reachOrbit(value)));
                return say("%d %%", n);
            }
            case knote: if (n <= 0) out.clear(); else out = noteName(n); return true;
            case kcents: if (n < -50) out = "Touch the air"; else say("%+d cents", n); return true;
            case klanes: if (n == 0) out = "No loops"; else say(n == 1 ? "%d loop" : "%d loops", n); return true;
            default: break;
        }
        if (index >= kSound) { out.clear(); return true; }                         // the lights: no text
        const char* u = kUnit[index];
        if (!*u) return false;
        out = param(index).display(value) + " " + u;                             // the MPC shows only this text, so the unit goes in it
        return true;
    }

    // The MPC may call these while process() runs: they only leave a note.
    void prepare(double, int) override { hard.store(true, std::memory_order_release); }
    void reset() override { (loads.load(std::memory_order_acquire) & 1u ? soft : hard).store(true, std::memory_order_release); }

    void process(mpc::ProcessContext& ctx) override {
        if (ctx.numOutputs < 1) return;
        float p[kLive0];
        for (int j = 0; j < kLive0; j++) { const float x = get(j); p[j] = std::isfinite(x) ? x : param(j).def; }
        Engine& g = *engine_;
        const float rate = ctx.sampleRate >= 16000 && ctx.sampleRate <= 192000 ? float(ctx.sampleRate) : 44100.0f;
        const bool h = hard.exchange(false, std::memory_order_acq_rel) || sr != rate;
        if (h) { sr = rate; g.prepare(sr); bufAt = TICK; }
        if (keptReady.exchange(false, std::memory_order_acq_rel)) {              // the gestures of the project that was loaded
            g.clearKey();
            for (int k = 0; k < 3; k++) if (kept[k].count > 0) {
                for (int i = 0; i < kept[k].count; i++) g.lane[k].pt[i].store(kept[k].pt[size_t(i)], std::memory_order_relaxed);
                g.lane[k].free.store(kept[k].free, std::memory_order_relaxed); g.lane[k].length.store(kept[k].length, std::memory_order_relaxed);
                g.lane[k].clock = 0; g.respan(g.lane[k]); g.lane[k].count.store(kept[k].count, std::memory_order_relaxed);
            }
        }
        const float x = p[kpx] * 0.01f, y = p[kpy] * 0.01f;
        if (soft.exchange(false, std::memory_order_acq_rel) || h) {              // the screen, the keys and the finger start from what was loaded
            quiet = int(2 * sr); for (int& v : shown) v = -1;
            recKey = pick(p[krec], 2); clearKey = pick(p[kclear], 2); holdKey = pick(p[khold], 2); g.place(x, y); g.letGo();
        }
        const mpc::Transport& t = ctx.transport;
        float bpm = float(t.bpm);
        if (!t.tempoValid || !(bpm >= 20 && bpm <= 400)) bpm = 100;
        Clock c;
        c.playing = t.valid && t.playing; c.ppq = t.ppqValid && std::isfinite(t.ppqPos); c.bpm = bpm;
        c.bar = t.timeSigNumerator > 0 && t.timeSigDenominator > 0 ? clampf(4.0f * float(t.timeSigNumerator) / float(t.timeSigDenominator), 1.0f, 10.0f) : 4.0f;
        if ((loads.load(std::memory_order_acquire) & 1u) == 0) {
            const int loopWas = g.s.loop;
            derive(p, bpm);
            if (loopWas != g.s.loop) g.wake();
            if (pick(p[khold], 2) != holdKey) { holdKey = pick(p[khold], 2); g.holdMoved(holdKey != 0); }
            if (pick(p[krec], 2) != recKey) { recKey = pick(p[krec], 2); g.recordKey(); }
            if (pick(p[kclear], 2) != clearKey) { clearKey = pick(p[kclear], 2); g.clearKey(); }
            g.finger(x, y);
        }
        int event = 0, done = 0;
        while (done < ctx.numFrames) {
            if (bufAt == TICK) {
                while (event < ctx.numMidiEvents && ctx.midi[event].sampleOffset <= done) midi(ctx.midi[event++]);
                c.beat = c.ppq ? t.ppqPos + double(done) * double(bpm) / (60.0 * double(sr)) : 0;
                g.tick(*waves, bufL, bufR, c);
                for (int i = 0; i < TICK; i++) { bufL[i] = guard(bufL[i]); bufR[i] = guard(bufR[i]); }
                bufAt = 0;
            }
            const int n = std::min(TICK - bufAt, ctx.numFrames - done);
            std::memcpy(ctx.outputs[0] + done, bufL + bufAt, size_t(n) * sizeof(float));
            if (ctx.numOutputs > 1) std::memcpy(ctx.outputs[1] + done, bufR + bufAt, size_t(n) * sizeof(float));
            bufAt += n; done += n;
        }
        while (event < ctx.numMidiEvents) midi(ctx.midi[event++]);               // heard from the next slice on
        show(ctx.numFrames);
    }
    static float guard(float v) {                                                // untouched up to -2.5 dB, never over 1
        const float a = std::fabs(v);
        if (!(a > 0.75f)) return a == a ? v : 0.0f;
        const float x = (std::min(a, 3.0f) - 0.75f) * 4.0f, o = 0.75f + 0.25f * (x / (1.0f + x));
        return v < 0 ? -o : o;
    }

    // ---- gestures in the project: version, then for each ghost count, free, length and the points ----------------------------
    void saveExtraState(std::vector<uint8_t>& out) override {
        auto u32 = [&](uint32_t v) { for (int k = 0; k < 4; k++) out.push_back(uint8_t(v >> (8 * k))); };
        if (engine_->kept() == 0) return;
        u32(1);
        for (auto& l : engine_->lane) {
            const int n = std::min(l.count.load(std::memory_order_relaxed), int(Lane::kPoints));
            u32(uint32_t(n)); u32(uint32_t(l.free.load(std::memory_order_relaxed))); u32(uint32_t(l.length.load(std::memory_order_relaxed)));
            for (int i = 0; i < n; i++) u32(l.pt[i].load(std::memory_order_relaxed));
        }
    }
    void loadExtraState(const uint8_t* data, size_t size) override {
        size_t at = 0; auto u32 = [&]() -> uint32_t { if (at + 4 > size) { at = size + 1; return 0; } const uint32_t v = uint32_t(data[at]) | uint32_t(data[at + 1]) << 8 | uint32_t(data[at + 2]) << 16 | uint32_t(data[at + 3]) << 24; at += 4; return v; };
        if (u32() != 1) return;
        for (auto& k : kept) {
            const uint32_t n = u32(), free = u32(), length = u32();
            if (n > uint32_t(Lane::kPoints) || length > 60000000u || at > size || at + size_t(n) * 4 > size || (free && (length < 2000 || n < 2))) return;
            for (uint32_t i = 0; i < n; i++) k.pt[size_t(i)] = u32();
            k.free = free ? 1 : 0; k.length = int(length); k.count = int(n);
        }
    }

    // host threads: called by the entry point below
    void loading(bool project, bool begins) {
        loads.fetch_add(1, std::memory_order_acq_rel);
        if (!project) return;
        if (begins) { keptReady.store(false, std::memory_order_release); for (auto& k : kept) k.count = 0; }
        else { keptReady.store(true, std::memory_order_release); hard.store(true, std::memory_order_release); }
    }
    Engine& engine() { return *engine_; }                                        // for the probe
};

// The entry point: GC_PLUGIN_ENTRY's (gc_preset_report.h), with a note before and after every load.
namespace {
VstIntPtr thereminzDispatcher(AEffect* e, VstInt32 opcode, VstInt32 index, VstIntPtr value, void* ptr, float opt) {
    Thereminz* p = e != nullptr && e->object != nullptr ? static_cast<Thereminz*>(static_cast<mpc::Plugin*>(e->object)) : nullptr;
    const bool load = p != nullptr && (opcode == effSetProgram || opcode == effSetChunk);
    if (load) p->loading(opcode == effSetChunk, true);
    const VstIntPtr r = gc::PresetReporting<Thereminz>::dispatcher(e, opcode, index, value, ptr, opt);
    if (load) p->loading(opcode == effSetChunk, false);
    return r;
}
}  // namespace
namespace gc {
template <> AEffect* PresetReporting<Thereminz>::create(audioMasterCallback host) {
    if (host != nullptr && host(nullptr, audioMasterVersion, 0, 0, nullptr, 0.0f) == 0) return nullptr;
    AEffect* e = mpc::detail::createEffect(new PresetReporting(), host);
    if (e != nullptr) e->dispatcher = &thereminzDispatcher;
    return e;
}
}  // namespace gc
GC_PLUGIN_ENTRY(Thereminz)
