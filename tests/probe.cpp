// Thereminz probe: runs the real plugin class with no host.
//   build/probe [tune pull clicks alias lift order loop feedback blocks rates coupling screen parts bank stress state speed show demo] [--wav]
// Writes build/levels0.txt for tools/bank.py --level, build/show.json for the skin's previews, build/demos/*.wav.
#define GC_PLUGIN_ENTRY(X)
#include "../src/Thereminz.cpp"
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <complex>
using E = mpc::MidiEvent;
using Stamp = std::chrono::steady_clock;

static void check(bool ok, const char* label) { if (!ok) { std::printf("FAIL %s\n", label); std::fflush(stdout); std::exit(1); } }
static Thereminz* plugin;
static float L[512], R[512], *out[] = {L, R};
static double rate = 48000, spent = 0, hostBpm = 0, ppq = 0;
static bool playing = false;
static long rendered = 0, reports = 0; static double now_ = 0;
static std::vector<float> tape;
static bool record = false;
static VstIntPtr host(AEffect*, VstInt32 op, VstInt32, VstIntPtr, void*, float) { if (op == audioMasterAutomate) reports++; return op == audioMasterVersion ? 2400 : 0; }
static AEffect fx;

static void block(int n, std::initializer_list<E> events = {}) {
    mpc::ProcessContext c;
    c.outputs = out; c.numOutputs = 2; c.numFrames = n; c.midi = events.begin(); c.numMidiEvents = int(events.size()); c.sampleRate = rate;
    if (hostBpm > 0) { c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.bpm = hostBpm; c.transport.playing = playing; c.transport.ppqPos = ppq; if (playing) ppq += n * hostBpm / 60 / rate; }
    auto start = Stamp::now();
    plugin->process(c);
    spent += std::chrono::duration<double>(Stamp::now() - start).count(); rendered += n; now_ += n / rate;
    for (int j = 0; j < n; j++) {
        check(std::isfinite(L[j]) && std::isfinite(R[j]), "finite");
        check(std::fabs(L[j]) <= 1.0f && std::fabs(R[j]) <= 1.0f, "bounded");
        if (record) { tape.push_back(L[j]); tape.push_back(R[j]); }
    }
}
static void run(double seconds) { for (long s = 0; s < long(seconds * rate); s += 128) block(128); }
static void fresh(int program) {
    delete plugin; plugin = new Thereminz(); plugin->effect_ = &fx; plugin->host_ = &host;
    plugin->prepare(rate, 512); plugin->setProgram(program); plugin->reset();
    block(128);
}
static void setp(int id, float v) { plugin->set(id, v); }
static void hand(float x, float y) { setp(kpx, x * 100); setp(kpy, y * 100); }
static void press(int id) { setp(id, plugin->get(id) > 0.5f ? 0.0f : 1.0f); }
static void wav(const char* path) {
    FILE* f = std::fopen(path, "wb"); check(f, "wav file");
    uint32_t bytes = uint32_t(tape.size() * 2), sr = uint32_t(rate);
    auto u32 = [&](uint32_t v) { std::fwrite(&v, 4, 1, f); }; auto u16 = [&](uint16_t v) { std::fwrite(&v, 2, 1, f); };
    std::fwrite("RIFF", 4, 1, f); u32(36 + bytes); std::fwrite("WAVEfmt ", 8, 1, f); u32(16); u16(1); u16(2); u32(sr); u32(sr * 4); u16(4); u16(16); std::fwrite("data", 4, 1, f); u32(bytes);
    for (float s : tape) { int16_t v = int16_t(std::lround(clampf(s, -1, 1) * 32767)); std::fwrite(&v, 2, 1, f); }
    std::fclose(f);
}
static std::vector<double> capture(int N) { std::vector<double> x(size_t(N), 0.0); for (int s = 0; s + 128 <= N; s += 128) { block(128); for (int i = 0; i < 128; i++) x[size_t(s + i)] = 0.7 * L[i] + 0.3 * R[i]; } return x; }
static double loud(double seconds, double* peak = nullptr) {
    double s = 0; long n = 0;
    for (long k = 0; k < long(seconds * rate); k += 128) { block(128); for (int i = 0; i < 128; i++) { s += L[i] * L[i] + R[i] * R[i]; n += 2; if (peak) *peak = std::max(*peak, double(std::max(std::fabs(L[i]), std::fabs(R[i])))); } }
    return 10 * std::log10(s / double(n) + 1e-20);
}
// only the oscillator, straight and still
static void plain() { for (int k : {kvib, ktremble, kvhuman, kbreath, ksub, kweather, kspark, kfeed, kring, kecho, kreverb, kshimmer, kchorus, kwow, kglow, kg1mode, kg2mode, kg3mode}) setp(k, 0); setp(klowcut, 20); setp(ktune, 0); setp(kvolume, 0); }
static void dry() { plain(); setp(ktube, 0); setp(kvoice, 0); setp(kcabmix, 0); }
// frequency of a steady tone: phase of the fundamental in two halves of a long window
static double pitchOf(double guess) {
    const int N = int(0.4 * rate) / 128 * 128; auto x = capture(2 * N); const double pi = 3.14159265358979323846;
    std::complex<double> c[2]; for (int h = 0; h < 2; h++) for (int i = 0; i < N; i++) { const double g = 0.5 - 0.5 * std::cos(2 * pi * i / N); c[h] += g * x[size_t(h * N + i)] * std::polar(1.0, -2 * pi * guess * (h * N + i) / rate); }
    return guess + std::arg(c[1] / c[0]) / (2 * pi * N / rate);
}
static double hz(double note) { return 440 * std::pow(2.0, (note - 69) / 12); }

static void tune() {
    double worst = 0;
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        rate = sr; double here = 0; int wrong = 0, count = 0;
        for (int octs : {3, 5}) for (int low : {36, 48}) {
            fresh(0); plain(); setp(kpull, 100); setp(kscale, 0); setp(klow, float(low)); setp(krange, float(octs)); setp(kglide, 0); hand(0.02f, 0.8f); run(0.6);
            for (int k = 0; k <= 10; k++) {
                const double x = 0.03 + 0.094 * k, want = std::floor(low + 12 * octs * x + 0.5); hand(float(x), 0.8f); run(0.35);
                const double f = pitchOf(hz(want)), cents = 1200 * std::log2(f / hz(want)); here = std::max(here, std::fabs(cents)); wrong += std::fabs(cents) > 20; count++;
            }
        }
        for (int note = 36; note <= 96; note += 6) { fresh(0); plain(); block(128, {E::noteOn(0, note, 110)}); run(0.5); const double cents = 1200 * std::log2(pitchOf(hz(note)) / hz(note)); here = std::max(here, std::fabs(cents)); count++; }
        std::printf("tune: %.0f Hz: %d notes by finger with Pull 100 and by key, at most %.2f cents off\n", sr, count, here); check(!wrong, "the right note"); worst = std::max(worst, here);
    }
    rate = 48000; check(worst < 2.0, "within 2 cents");
}
static void pull() {
    Ladder l; l.set(kScaleMask[1], 0); float most = 0, last = l.pull(48, .5f), flat = 0; int n = 0;
    for (int i = 1; i <= 36000; i++) { const float p = 48 + i * 0.001f, q = l.pull(p, 0.5f); check(q >= last - 1e-5f, "Pull 50 never goes back"); most = std::max(most, q - last); last = q; if (std::fabs(q - std::round(q)) < 0.1f) flat++; n++; }
    std::printf("pull: Pull 50, 36000 places a tenth of a cent apart: largest move %.2f cents; %.0f %% of the field is within 10 cents of a note (free: %.0f %%)\n", most * 100, 100 * flat / n, 20.0); check(most < 0.012f, "continuous");
    // the sound: a slow slide with Pull 50 has no step
    fresh(0); plain(); setp(kpull, 50); setp(kglide, 0); hand(0.3f, 0.8f); run(0.5); float before = plugin->engine().seenPitch[0], jump = 0;
    for (int k = 0; k < 3000; k++) { hand(0.3f + 0.0001f * float(k), 0.8f); block(64); const float p = plugin->engine().seenPitch[0]; jump = std::max(jump, std::fabs(p - before)); before = p; }
    std::printf("pull: slide over 11 semitones in 4 s: largest move in 1.3 ms %.1f cents\n", jump * 100); check(jump < 0.05f, "no step in the slide");
}
// clicks: the energy above 9 kHz of the worst 3 ms, against the steady tone's own
struct HighPass { double z[8] = {}; double go(double x) { static double k = std::exp(-2 * 3.14159265 * 9000 / 48000); for (int i = 0; i < 4; i++) { const double y = k * (z[2 * i + 1] + x - z[2 * i]); z[2 * i] = x; z[2 * i + 1] = y; x = y; } return x; } };
static std::vector<E> evs;
static void clicks() {
    rate = 48000;
    auto listen = [&](auto act, int start) {
        fresh(0); dry(); setp(kwave, 5); setp(kbright, 40); setp(kopen, 8); setp(kclose, 15); setp(kglide, 0); setp(kpull, 100); setp(kvelo, 0); if (start) hand(0.4f, 0.9f); run(0.5);
        HighPass h; double worst = 0, sum = 0; int n = 0; long step = 0;
        for (int k = 0; k < 750; k++) { evs.clear(); act(k); { mpc::ProcessContext c; c.outputs = out; c.numOutputs = 2; c.numFrames = 64; c.midi = evs.data(); c.numMidiEvents = int(evs.size()); c.sampleRate = rate; plugin->process(c); } for (int i = 0; i < 64; i++) { const double y = h.go(L[i]); sum += y * y; if (++n == 144) { if (step++ > 4) worst = std::max(worst, sum); sum = 0; n = 0; } } }
        return 10 * std::log10(worst / 144 + 1e-20);
    };
    const double still = listen([](int) {}, 1);
    struct Case { const char* name; double db; } c[] = {
        { "leaps across the field", listen([](int k) { if (k % 60 == 30) hand((k / 60) & 1 ? 0.1f : 0.95f, 0.9f); }, 1) },
        { "lifting and touching", listen([](int k) { if (k % 60 == 30) hand(0.5f, (k / 60) & 1 ? 0.9f : 0.0f); }, 1) },
        { "keys on and off", listen([](int k) { if (k % 60 == 30) evs.push_back((k / 60) & 1 ? E::noteOff(0, 62) : E::noteOn(0, 62, 120)); }, 0) },
        { "legato keys", listen([](int k) { if (k % 60 == 30) evs.push_back((k / 60) & 1 ? E::noteOff(0, 79) : E::noteOn(0, (k / 60) & 2 ? 79 : 50, 120)); }, 0) } };
    std::printf("clicks: above 9 kHz, the worst 3 ms: steady tone %.0f dB\n", still);
    for (auto& q : c) { std::printf("clicks:   %-24s %.0f dB\n", q.name, q.db); check(q.db < -72, q.name); }
    // every knob jumps from end to end while a tone sounds
    std::string bad; double most = -200; std::string who;
    for (int j = 0; j < kSound; j++) {
        if (j == kpx || j == kpy || j == kspark || j == ktremble || j == kbreath || j == kfeed || j == kring || j == kwave || j == kbright || j == kpressb || j == kwheelw) continue;
        const auto& d = plugin->param(j); const float lo = d.min, hi = d.max;
        const double db = listen([&](int k) { if (k % 60 == 30) setp(j, (k / 60) & 1 ? lo : hi); }, 1); if (db > most) { most = db; who = descriptor(j).name; }
        if (db > -66) bad += descriptor(j).name + " " + std::to_string(int(db)) + "  ";
    }
    std::printf("clicks: knobs thrown from end to end: worst %.0f dB (%s)\n", most, who.c_str()); if (!bad.empty()) std::printf("clicks: LOOK %s\n", bad.c_str()); check(bad.empty(), "no knob clicks");
}
static void alias() {
    for (double sr : {44100.0, 48000.0, 96000.0}) for (int note : {84, 96, 108}) for (int full : {0, 1}) {
        rate = sr; fresh(0); plain(); if (full) { setp(kwave, 100); setp(kbright, 100); setp(ktaper, 0); setp(ktube, 60); setp(kbias, 60); setp(kcabmix, 0); } setp(kvelo, 0);
        block(128, {E::noteOn(0, note, 127)}); run(0.5); auto x = capture(32768 / 128 * 128); const double f0 = hz(note); double own = 0, other = 0, at = 0;
        const double bin = rate / 32768;
        std::vector<double> spec; for (double f = 60; f < std::min(20000.0, rate / 2 - 100); f += bin * 2) spec.push_back(0);
        // a plain FFT, Blackman-Harris window
        std::vector<std::complex<double>> z(32768); for (int i = 0; i < 32768; i++) { const double a = 2 * 3.14159265358979 * i / 32768; z[size_t(i)] = x[size_t(i)] * (0.35875 - 0.48829 * std::cos(a) + 0.14128 * std::cos(2 * a) - 0.01168 * std::cos(3 * a)); }
        for (int i = 1, j = 0; i < 32768; i++) { int b = 16384; for (; j & b; b >>= 1) j ^= b; j ^= b; if (i < j) std::swap(z[size_t(i)], z[size_t(j)]); }
        for (int len = 2; len <= 32768; len <<= 1) { const auto w1 = std::polar(1.0, -2 * 3.14159265358979 / len); for (int i = 0; i < 32768; i += len) { std::complex<double> w = 1; for (int k = 0; k < len / 2; k++) { auto u = z[size_t(i + k)], v = z[size_t(i + k + len / 2)] * w; z[size_t(i + k)] = u + v; z[size_t(i + k + len / 2)] = u - v; w *= w1; } } }
        for (int i = int(40 / bin); i < int(std::min(20000.0, rate / 2) / bin); i++) { const double f = i * bin, h = std::round(f / f0), p = std::norm(z[size_t(i)]); if (h >= 1 && std::fabs(f - h * f0) < 9 * bin) own = std::max(own, p); else if (p > other) { other = p; at = f; } }
        const double db = 10 * std::log10(other / own + 1e-20); std::printf("alias: %.0f Hz, note %d%s: strongest stranger %.0f dB at %.0f Hz\n", sr, note, full ? ", all at full" : "", db, at); check(db < (full ? -55 : -60), "alias");
    }
    rate = 48000;
}
static void lift() {
    fresh(0); setp(kecho, 0); setp(kreverb, 0); hand(0.4f, 0.9f); run(1); const double a = loud(0.3); setp(kpy, 0); run(1.5); const double b = loud(0.3); std::printf("lift: %.0f dB, 1.5 s after the finger lifts %.0f dB\n", a, b); check(a > -35 && b < -100, "silence after a lift");
    setp(khold, 1); hand(0.5f, 0.8f); run(0.5); setp(kpy, 0); run(1.5); const double c = loud(0.3); check(c > -35, "Hold keeps it"); setp(khold, 0); run(1.5); check(loud(0.3) < -100, "and lets go");
    setp(khold, 1); block(128, {E::noteOn(0, 60, 100), }); run(0.2); block(128, {E::noteOff(0, 60)}); run(1); check(loud(0.2) > -40, "Hold keeps a key"); block(128, {E::noteOn(0, 67, 100)}); run(0.5); block(128, {E::noteOff(0, 67)}); run(0.3); check(std::fabs(plugin->engine().seenPitch[0] - 67) < 0.8f, "the next key takes over"); setp(khold, 0); run(1.5); check(loud(0.2) < -100, "off");
    // finger and keys together
    hand(0.5f, 0.7f); run(0.5); block(128, {E::noteOn(0, 72, 100)}); run(0.5); check(std::fabs(plugin->engine().seenPitch[0] - 72) < 0.8f, "a key takes the hand"); setp(kpy, 0); run(0.5); check(plugin->engine().seenLevel[0] > 0.1f, "lifting the finger leaves the key"); block(128, {E::noteOff(0, 72)}); run(1.5); check(plugin->engine().seenLevel[0] < 1e-4f, "then nothing");
    for (int k = 0; k < 40; k++) block(128, {E::noteOn(0, 40 + k, 100)}); for (int k = 0; k < 40; k++) block(128, {E::noteOff(0, 40 + k)}); run(1.5); check(plugin->engine().seenLevel[0] < 1e-4f, "forty keys, none stuck");
    // a project saved with the volume hand up is silent until something moves
    fresh(0); check(loud(0.3) < -100, "silent after a load"); std::printf("lift: hold, keys against finger, forty keys: fine\n");
}
static void order() {
    // a new touch far from the last one: X first, Y first, together, up to 6 ms apart. The pitch must start where the finger is.
    for (int way = 0; way < 3; way++) for (int gap : {64, 128, 256}) {
        fresh(0); plain(); setp(kpull, 0); hand(0.1f, 0.8f); run(0.5); setp(kpy, 0); run(1.0);
        if (way == 0) { setp(kpx, 90); block(gap); setp(kpy, 80); } else if (way == 1) { setp(kpy, 80); block(gap); setp(kpx, 90); } else hand(0.9f, 0.8f);
        const float want = 48 + 36 * 0.9f; float off = 0; for (int k = 0; k < 400; k++) { block(32); if (plugin->engine().seenLevel[0] > 0.004f) off = std::max(off, std::fabs(plugin->engine().seenPitch[0] - want)); }
        check(off < 0.05f, "a touch starts on its own pitch");
    }
    std::printf("order: X first, Y first or together, up to 5 ms apart: the note starts within 5 cents of the finger\n");
}
static void loop() {
    // bars: record two bars at 120, play five minutes, the gesture is still in place to the sample slice
    rate = 48000; hostBpm = 120; playing = true; ppq = 0; fresh(0); ppq = 0; plain(); setp(kpull, 0); setp(klooplen, 1); setp(kg1mode, 0); hand(0.2f, 0); block(128); press(krec);
    auto play = [&](double from, double to) { for (double q = from; q < to; q = ppq) { const double m = std::fmod(ppq, 8.0); if (m >= 1 && m < 2) hand(0.25f, 0.8f); else if (m >= 4 && m < 6) hand(0.75f, 0.8f); else setp(kpy, 0); block(32); } };
    play(ppq, 8.1); check(plugin->engine().recording < 0 && plugin->engine().kept() == 1, "recording ends by itself after two bars"); setp(kpy, 0);
    auto edges = [&](double upTo) { std::vector<double> e; bool was = plugin->engine().seenLevel[1] > 0.3f; while (ppq < upTo) { block(32); const bool is = plugin->engine().seenLevel[1] > 0.3f; if (is && !was) e.push_back(std::fmod(ppq, 8.0)); was = is; } return e; };
    auto e1 = edges(24.5), dummy = edges(592.0), e2 = edges(608.5); check(e1.size() >= 4 && e2.size() >= 4, "it plays on"); double drift = 0; for (size_t k = 0; k < 4; k++) drift = std::max(drift, std::fabs(e1[k] - e2[k]) * 500);
    std::printf("loop: two bars at 120: starts at beat %.3f and %.3f (played at 1 and 4); after five minutes moved %.2f ms\n", std::min(e1[0], e1[1]), std::max(e1[0], e1[1]), drift); check(drift < 1.0 && std::fabs(std::min(e1[0], e1[1]) - 1) < 0.12, "in time");
    // the song jumps
    ppq = 1.5; run(0.1); check(std::fabs(plugin->engine().seenPitch[1] - 57) < 1, "right after a jump"); ppq = 5; run(0.1); check(std::fabs(plugin->engine().seenPitch[1] - 75) < 1, "and after another");
    playing = false; run(0.6); check(plugin->engine().seenLevel[1] < 0.01f, "the MPC stops, the loop stops"); playing = true; ppq = 1.5; run(0.2); check(plugin->engine().seenLevel[1] > 0.3f, "and starts again");
    // two more hands, then the oldest is written over
    for (int k = 0; k < 2; k++) { press(krec); run(4.2); } check(plugin->engine().kept() == 3, "three loops"); press(krec); run(0.1); check(plugin->engine().recording == 0, "the fourth replaces the first"); press(krec);
    press(kclear); run(0.2); check(plugin->engine().kept() == 0, "clear"); hostBpm = 0; playing = false;
    // free: length exact for five minutes at every rate
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        rate = sr; fresh(0); plain(); setp(klooplen, 3); hand(0.5f, 0.0f); block(128); press(krec); long n = 0; for (int k = 0; k < 700; k++) { hand(0.5f, k > 200 && k < 400 ? 0.8f : 0.0f); block(160); n += 160; } press(krec); block(128);
        const long span = long(plugin->engine().lane[0].span); std::vector<long> up; long t = 0; bool was = false; while (t < long(300 * sr)) { block(128); t += 128; const bool is = plugin->engine().seenLevel[1] > 0.3f; if (is && !was) up.push_back(t); was = is; }
        const double each = double(up.back() - up.front()) / double(up.size() - 1); std::printf("loop: free, %.0f Hz: recorded %ld samples, loop %ld, measured over 5 minutes %.2f\n", sr, n, span, each); check(std::labs(span - n) <= 32 && std::fabs(each - double(span)) < 2, "free length");
    }
    rate = 48000;
    // no finger on a stopped MPC: REC works too
    fresh(0); hostBpm = 100; press(krec); hand(0.5f, 0.8f); run(4.9); setp(kpy, 0); run(1.0); check(plugin->engine().kept() == 1, "records with the MPC stopped"); run(3); hostBpm = 0;
}
static void feedback() {
    double most = 0; for (int w : {0, 50, 100}) for (int note : {36, 60, 84}) for (int f : {30, 60, 100}) { fresh(0); setp(kfeed, float(f)); setp(kwave, float(w)); setp(ktube, 100); setp(kreverb, 100); block(128, {E::noteOn(0, note, 127), E::cc(0, 1, 127)}); double pk = 0; loud(1.5, &pk); most = std::max(most, pk); block(128, {E::noteOff(0, note)}); run(1); check(plugin->engine().seenLoud < 1e-4f, "feedback ends with the note"); }
    std::printf("feedback: 27 settings, highest peak %.2f\n", most); check(most < 0.999, "feedback stays bounded");
}
static std::vector<float> phrase(int size, uint32_t seed) {      // the same playing cut into blocks of any size
    fresh(9); setp(kspark, 40); setp(kweather, 50); setp(kfeed, 20); setp(kg1mode, 1); setp(kg2mode, 3); setp(kbreath, 40); hostBpm = 0; std::vector<float> all; Rng r; r.s = seed; plugin->reset(); long at = 0; const long end = 96000; const long ev[4] = { 4096, 20000, 41003, 70001 };
    while (at < end) { int n = size > 0 ? size : 1 + int(r.uni() * 511); const long stop = at < 49152 ? 49152 : end; n = int(std::min(long(n), stop - at)); if (at == 49152) hand(0.6f, 0.7f); std::vector<E> e; for (int k = 0; k < 4; k++) if (ev[k] >= at && ev[k] < at + n) e.push_back(k == 3 ? E::noteOff(0, 64, int(ev[k] - at)) : E::noteOn(0, 57 + 7 * k, 100, int(ev[k] - at)));
        mpc::ProcessContext c; c.outputs = out; c.numOutputs = 2; c.numFrames = n; c.midi = e.data(); c.numMidiEvents = int(e.size()); c.sampleRate = rate; plugin->process(c); for (int i = 0; i < n; i++) all.push_back(L[i]); at += n; }
    return all;
}
static void blocks() { auto a = phrase(128, 1); for (int n : {1, 16, 37, 512, 0}) { auto b = phrase(n, 7); double d = 0; for (size_t i = 0; i < a.size(); i++) d = std::max(d, double(std::fabs(a[i] - b[i]))); std::printf("blocks: %d against 128: largest difference %g\n", n, d); check(d == 0, "blocks"); } }
static void rates() {
    for (int prog : {0, 2, 5, 9, 13}) { double band[3][5]; int k = 0; for (double sr : {44100.0, 48000.0, 96000.0}) { rate = sr; fresh(prog); setp(ktremble, 0); setp(kvhuman, 0); block(128, {E::noteOn(0, 57, 100)}); run(1.0); for (int b = 0; b < 5; b++) band[k][b] = 0; double s[5] = {}, z[4] = {}; const double f[4] = { 200, 800, 2500, 7000 }; long n = 0;
            for (int q = 0; q < int(1.5 * sr) / 128; q++) { block(128); for (int i = 0; i < 128; i++) { double x = L[i], prev = 0; for (int b = 0; b < 4; b++) { z[b] += (1 - std::exp(-6.2831853 * f[b] / sr)) * (x - z[b]); const double y = z[b] - prev; s[b] += y * y; prev = z[b]; } n++; } } for (int b = 0; b < 4; b++) band[k][b] = 10 * std::log10(s[b] / double(n) + 1e-12); k++; }
        double d = 0; for (int b = 0; b < 4; b++) if (band[1][b] > -60) for (int j : {0, 2}) d = std::max(d, std::fabs(band[j][b] - band[1][b])); std::printf("rates: %-16s four bands at 44.1 and 96 against 48 kHz: at most %.1f dB apart\n", plugin->programName(prog), d); check(d < 1.8, "rates"); }
    rate = 48000;
}
static void coupling() {
    // near zero beat the note sags, its shape sharpens, then it stops
    Waves W; std::printf("coupling: at 100 %% (40 Hz):");
    for (float f : {400.f, 100.f, 60.f, 45.f, 39.f}) { Tone t; float o[TICK], s[TICK], b[TICK] = {}; long wraps = 0; float last = 0; for (int k = 0; k < 30000; k++) { t.run(W, o, s, f, 0.5f, 0.3f, 0.6f, 40, 0, b, 48000, k == 0); if (t.ph < last - 0.5f) wraps++; last = t.ph; } const double got = double(wraps) / 10.0; std::printf("  %.0f -> %.1f Hz", double(f), got); if (f > 40) check(std::fabs(got - std::sqrt(f * f - 1600)) < 0.02 * f + 0.2, "sag"); else check(wraps < 3, "stops"); }
    std::printf("\n");
}
static void screen() {
    fresh(0); reports = 0; hand(0.4f, 0.8f); run(1.9); check(reports == 0, "quiet for two seconds after a load"); run(0.5);
    setp(kg1mode, 1); setp(kg2mode, 3); setp(kg3mode, 4); long most = 0, total = 0; Rng g; double x = 0.5, y = 0.7;
    for (int s = 0; s < 2000; s++) { reports = 0; x = clampf(float(x + 0.02 * g.bi()), 0, 1); y = clampf(float(y + 0.02 * g.bi()), 0.05f, 1); hand(float(x), float(y)); block(256); most = std::max(most, reports); total += reports; }
    std::printf("screen: four hands moving: %.0f reports a second, at most %ld a block\n", double(total) / (2000 * 256 / rate), most); check(most <= 8, "at most eight a block");
    setp(kpy, 0); run(6); reports = 0; run(3); check(reports == 0, "a still room reports nothing"); check(plugin->get(khy1) == 0 && plugin->get(khy4) == 0 && plugin->get(klamp) == 0, "every light goes out");
}
static void parts() {
    std::vector<std::string> dead; hostBpm = 120;
    auto go = [&](int id, float v) {
        fresh(0); playing = false; for (int k : {kecho, kreverb, kshimmer, kchorus, kwow}) setp(k, 45); setp(kg1mode, 1); setp(kg2mode, 3); setp(kg3mode, 4); setp(kvoice, 40); setp(kcouple, 60); setp(kvdelay, 0.1f); setp(klow, 36);
        if (id == kglide) setp(kkeys, 1);
        setp(id, v); std::vector<double> all; auto take = [&](int n) { auto a = capture(128 * n); all.insert(all.end(), a.begin(), a.end()); };
        E bend; bend.size = 3; bend.data[0] = 0xE0; bend.data[1] = 0; bend.data[2] = 90; bend.sampleOffset = 0; E prs; prs.size = 2; prs.data[0] = 0xD0; prs.data[1] = 90; prs.sampleOffset = 0;
        if (id == kpx || id == kpy) { if (id == kpx) setp(kpy, 70); take(300); return all; }
        hand(0.30f, 0.6f); take(120); hand(0.62f, 0.8f); take(120); setp(kpy, 0); take(100);
        block(128, {E::noteOn(0, 57, 70)}); take(100); block(128, {bend, prs, E::cc(0, 1, 60), E::noteOn(0, 64, 100)}); take(200); block(128, {E::noteOff(0, 57), E::noteOff(0, 64)}); take(300); return all; };
    int n = 0;
    for (int j = 1; j < kSound; j++) {
        if (j == kloop || j == klooplen || j == klooplevel || j == kloopshift) continue;              // the loop test turns these
        const auto& d = plugin->param(j); const float lo = d.min, hi = d.max; const std::string name = d.name;
        auto a = go(j, lo), b = go(j, hi); double df = 0, s = 0; for (size_t i = 0; i < a.size(); i++) { df += (a[i] - b[i]) * (a[i] - b[i]); s += a[i] * a[i] + b[i] * b[i]; } n++; if (df < 1e-4 * s) dead.push_back(name); }
    for (auto& x : dead) std::printf("dead knob: %s\n", x.c_str());
    // the loop's own four
    auto lp = [&](int id, float v) { fresh(0); playing = true; ppq = 0; setp(klooplen, 0); if (id == klooplen) setp(id, v); press(krec); hand(0.4f, 0.8f); run(1.0); setp(kpy, 0); run(4.0); if (id != klooplen) setp(id, v); return capture(128 * 800); };
    for (int j : {kloop, klooplen, klooplevel, kloopshift}) { const float lo = plugin->param(j).min, hi = plugin->param(j).max; auto a = lp(j, lo), b = lp(j, hi); double df = 0, s = 0; for (size_t i = 0; i < a.size(); i++) { df += (a[i] - b[i]) * (a[i] - b[i]); s += a[i] * a[i] + b[i] * b[i]; } n++; if (df < 1e-4 * s) dead.push_back(plugin->param(j).name); }
    playing = false; hostBpm = 0; check(dead.empty(), "every knob does something"); std::printf("parts: all %d sound knobs change the sound\n", n);
}
// the same short piece for every program: finger, then keys
static void bank(bool save) {
    FILE* lv = std::fopen("build/levels0.txt", "w"); check(lv, "build/levels0.txt"); double most = 0, lo = 0, hi = -99; const int count = plugin->numPrograms(); bool ok = true;
    for (int pr = 0; pr < count; pr++) {
        fresh(pr); record = save; tape.clear(); spent = 0; rendered = 0; hostBpm = 100; double e = 0, pk = 0, el = 0, er = 0;
        auto go = [&](double sec) { for (long k = 0; k < long(sec * rate); k += 128) { block(128); for (int i = 0; i < 128; i++) { el += L[i] * L[i]; er += R[i] * R[i]; pk = std::max(pk, double(std::max(std::fabs(L[i]), std::fabs(R[i])))); } } };
        for (float x : {0.35f, 0.5f, 0.42f, 0.7f}) { hand(x, 0.85f); go(0.9); } setp(kpy, 0); go(0.3); const int root = plugin->getInt(klow) + 12 + plugin->getInt(kkey) % 12;
        for (int k : {0, 7, 12, 10}) { block(128, {E::noteOn(0, root + k, 110)}); go(0.6); } block(128, {E::noteOff(0, root), E::noteOff(0, root + 7), E::noteOff(0, root + 12), E::noteOff(0, root + 10)}); go(0.4);
        e = el + er; const double db = 10 * std::log10(e / (2.0 * double(rendered)) + 1e-20), lr = 10 * std::log10((el + 1e-12) / (er + 1e-12)), cpu = 100 * spent / (double(rendered) / rate); most = std::max(most, cpu); lo = std::min(lo, db); hi = std::max(hi, db);
        run(18); const double end = loud(1);
        std::fprintf(lv, "LEVEL\t%s\t%.2f\t%.4f\n", plugin->programName(pr), db, pk);
        std::printf("%3d %-20s %6.1f dB  peak %.2f  L-R %+4.1f  18 s later %6.1f  %.2f %%\n", pr + 1, plugin->programName(pr), db, pk, lr, end, cpu);
        ok &= db > -45 && std::fabs(lr) < 2.5 && end < -70; if (save) { char f[80]; std::snprintf(f, sizeof f, "build/tmp/%02d.wav", pr + 1); wav(f); }
    }
    hostBpm = 0; record = false; std::fclose(lv); std::printf("bank: %d programs from %.1f to %.1f dB, at most %.2f %% of one core of this PC\n", count, lo, hi, most); check(ok, "every program is audible, balanced and ends");
}
static void stress() {
    Rng rng;
    for (double sr : {44100.0, 48000.0, 96000.0}) {
        rate = sr; fresh(0); double q = 0; int held[8] = {0};
        for (int b = 0; b < 4000; b++) {
            if (rng.uni() < 0.3f) for (int k = 0; k < 6; k++) { const int j = int(rng.uni() * kLive0); const auto& d = plugin->param(j); setp(j, d.min + (d.max - d.min) * rng.uni()); }
            if (rng.uni() < 0.02f) { plugin->loading(false, true); plugin->setProgram(int(rng.uni() * plugin->numPrograms())); plugin->reset(); plugin->loading(false, false); }
            if (rng.uni() < 0.3f) hand(rng.uni(), rng.uni() < 0.3f ? 0 : rng.uni());
            const int slot = int(rng.uni() * 8), n = 1 + int(rng.uni() * rng.uni() * 511); E ev[3]; int ne = 0;
            if (rng.uni() < 0.4f) { if (held[slot]) { ev[ne++] = E::noteOff(0, held[slot]); held[slot] = 0; } else { held[slot] = 1 + int(rng.uni() * 126); ev[ne++] = E::noteOn(0, held[slot], 1 + int(rng.uni() * 126), int(rng.uni() * n)); } }
            if (rng.uni() < 0.1f) ev[ne++] = E::cc(0, rng.uni() < 0.5f ? 1 : 64, int(rng.uni() * 127), n - 1);
            mpc::ProcessContext c; c.outputs = out; c.numOutputs = 2; c.numFrames = n; c.midi = ev; c.numMidiEvents = ne; c.sampleRate = rate;
            c.transport.valid = c.transport.tempoValid = c.transport.ppqValid = true; c.transport.bpm = 30 + 250 * rng.uni(); c.transport.playing = (b / 200) & 1; if (rng.uni() < 0.02f) q = rng.uni() * 64 - 4; c.transport.ppqPos = q; q += n * c.transport.bpm / 60 / rate;
            plugin->process(c);
            for (int j = 0; j < n; j++) check(std::isfinite(L[j]) && std::isfinite(R[j]) && std::fabs(L[j]) <= 1 && std::fabs(R[j]) <= 1, "stress: finite and bounded");
        }
    }
    rate = 48000; std::printf("stress: random knobs, hands, keys, programs and song jumps at 44.1, 48 and 96 kHz, blocks of 1 to 512: fine\n");
}
static void state() {
    hostBpm = 120; playing = true; fresh(0); ppq = 0; plain(); setp(klooplen, 0); press(krec); hand(0.3f, 0.8f); run(1); hand(0.8f, 0.6f); run(1.2); setp(kpy, 0); block(128); std::vector<uint8_t> saved = plugin->internalSaveState(); check(plugin->engine().kept() == 1, "one loop");
    auto load = [&](const std::vector<uint8_t>& s) { delete plugin; plugin = new Thereminz(); plugin->effect_ = &fx; plugin->host_ = &host; plugin->prepare(rate, 512); block(128); plugin->loading(true, true); check(plugin->internalLoadState(s.data(), s.size()), "loads"); plugin->loading(true, false); block(128); };
    load(saved); check(plugin->engine().kept() == 1, "the gesture is in the project"); std::vector<uint8_t> again = plugin->internalSaveState(); check(again == saved, "saved again, the same"); run(0.6); check(plugin->engine().seenLevel[1] > 0.2f, "and it plays");
    for (size_t cut = saved.size() - 9000; cut < saved.size(); cut += 611) { auto s = saved; s.resize(cut); delete plugin; plugin = new Thereminz(); plugin->effect_ = &fx; plugin->host_ = &host; plugin->prepare(rate, 512); plugin->loading(true, true); plugin->internalLoadState(s.data(), s.size()); plugin->loading(true, false); run(0.05); }
    std::printf("state: a gesture survives saving (%zu bytes), broken projects do no harm\n", saved.size()); hostBpm = 0; playing = false;
}
// the quietest of six windows: other programs on this PC can only make a window slower
static double window(double seconds) { double best = 1e9; for (int k = 0; k < 6; k++) { spent = 0; rendered = 0; run(seconds); best = std::min(best, 100 * spent / (double(rendered) / rate)); } return best; }
static void speed() {
    double worst = 0; std::string who;
    auto time = [&](const char* what) { const double c = window(1.0); std::printf("speed: %-34s %.2f %% of one core of this PC\n", what, c); };
    fresh(0); run(3); time("nothing played"); hand(0.5f, 0.8f); run(0.2); time("Concert Hall");
    for (int pr = 0; pr < plugin->numPrograms(); pr++) { fresh(pr); hand(0.5f, 0.8f); run(0.3); const double c = window(0.5); if (c > worst) { worst = c; who = plugin->programName(pr); } }
    std::printf("speed: worst program: %-19s %.2f %% of one core of this PC\n", who.c_str(), worst);
    fresh(0); for (int k : {kg1mode, kg2mode, kg3mode}) setp(k, 1); for (int k : {kecho, kreverb, kshimmer, kchorus, kspark, kfeed, kring, kbreath, kvoice, ktube, kweather, kcouple, ksub, kwow, kglow, kcabmix}) setp(k, 60); hand(0.5f, 0.8f); run(0.3); time("everything on");
}
static void show() {                                          // what the skin's previews need: real display values in the middle of playing
    fresh(0); hostBpm = 120; playing = true; ppq = 0; setp(kg1mode, 1); setp(kg2mode, 3); setp(kg3mode, 4); setp(kg2reach, 60); setp(kg3reach, 45); setp(kpull, 60); hand(0.3f, 0.6f); run(2.2);
    for (int k = 0; k < 330; k++) { const float t = float(k) / 330; hand(0.2f + 0.55f * smooth01(t * 1.3f) - 0.12f * std::sin(9 * t), 0.62f + 0.2f * std::sin(5 * t)); block(512); } hand(0.62f, 0.72f); run(0.9);
    FILE* f = std::fopen("build/show.json", "wb"); check(f, "show file"); std::fprintf(f, "{");
    for (int k = 0; k < Count; k++) std::fprintf(f, "%s\"%d\": [%.6f, \"%s\"]", k ? ", " : "", k, plugin->getNormalised(k), plugin->displayText(k).c_str());
    std::fprintf(f, "}\n"); std::fclose(f); hostBpm = 0; playing = false;
}
// ---- demos: hands that play, with a slow curve between places -------------------------------------------------------------------
struct Move { float at, note, level; };
static void sing(std::initializer_list<Move> m, double tail) {
    const Move* a = m.begin(); double t = 0;
    for (size_t k = 0; k < m.size(); k++) { const Move& q = a[k]; const Move prev = k ? a[k - 1] : q; const double len = q.at; const double start = t;
        while (t < start + len) { const float u = float((t - start) / std::min(len, 0.16)), n = prev.note + (q.note - prev.note) * smooth01(u), v = prev.level + (q.level - prev.level) * smooth01(float((t - start) / 0.12)); const float place = plugin->engine().fieldPlace(n); hand(place, v < 0.02f ? 0 : v); block(128); t += 128 / rate; } }
    setp(kpy, 0); run(tail);
}
static void begin(const char* name) { int pr = 0; while (pr < plugin->numPrograms() && std::strcmp(plugin->programName(pr), name)) pr++; check(pr < plugin->numPrograms(), name); fresh(pr); tape.clear(); record = true; }
static void demo() {
    begin("Concert Hall"); sing({{.7f,60,.7f},{.35f,64,.75f},{1.0f,67,.85f},{.35f,65,.75f},{.35f,64,.7f},{1.2f,62,.8f},{.3f,62,0},{.7f,64,.75f},{.35f,67,.8f},{1.2f,72,.95f},{.35f,71,.8f},{.35f,69,.75f},{1.8f,67,.8f},{.6f,60,.55f},{1.6f,60,.7f}}, 3); record = false; wav("build/demos/1-concert-hall.wav");
    begin("Three Sisters"); sing({{1.2f,67,.8f},{.6f,69,.8f},{.6f,71,.85f},{1.6f,74,.9f},{.6f,72,.8f},{.6f,71,.8f},{2.0f,67,.75f}}, 4); record = false; wav("build/demos/2-three-sisters.wav");
    begin("Saucer Landing"); sing({{1.0f,84,.6f},{2.6f,62,.9f},{2.2f,76,.8f},{3.0f,50,.9f},{1.0f,49,.5f}}, 5); record = false; wav("build/demos/3-saucer-landing.wav");
    begin("Between Stations"); sing({{1.0f,50,.7f},{1.2f,55,.8f},{1.2f,61,.8f},{1.5f,64,.8f},{1.0f,70,.8f},{2.0f,66,.7f}}, 2); record = false; wav("build/demos/4-between-stations.wav");
    hostBpm = 100; playing = true; ppq = 0; begin("Slow Followers"); ppq = 0; for (int k : {kg1mode, kg2mode, kg3mode}) setp(k, 0); setp(klooplen, 1); press(krec); sing({{1.2f,48,.8f},{1.2f,55,.8f},{1.2f,51,.8f},{1.3f,53,.75f}}, 0.1); press(krec); sing({{.6f,63,0},{.6f,63,.6f},{.6f,67,.6f},{1.2f,70,.65f},{.6f,67,.6f},{1.2f,65,.6f}}, 0.1); sing({{.4f,72,0},{1.2f,75,.8f},{.6f,77,.8f},{.6f,79,.85f},{1.2f,82,.9f},{.8f,79,.8f},{2.2f,75,.75f}}, 1); playing = false; run(4); record = false; wav("build/demos/5-looped-hands.wav"); hostBpm = 0;
    std::printf("demo: five WAVs in build/demos\n");
}
int main(int argc, char** argv) {
    bool save = false; std::vector<std::string> pick;
    for (int i = 1; i < argc; i++) if (!std::strcmp(argv[i], "--wav")) save = true; else pick.push_back(argv[i]);
    auto on = [&](const char* n, bool always = true) { return (pick.empty() && always) || std::find(pick.begin(), pick.end(), n) != pick.end(); };
    plugin = new Thereminz();
    if (on("tune")) tune();
    if (on("pull")) pull();
    if (on("clicks")) clicks();
    if (on("alias")) alias();
    if (on("lift")) lift();
    if (on("order")) order();
    if (on("loop")) loop();
    if (on("feedback")) feedback();
    if (on("blocks")) blocks();
    if (on("rates")) rates();
    if (on("coupling")) coupling();
    if (on("screen")) screen();
    if (on("parts")) parts();
    if (on("bank")) bank(save);
    if (on("stress")) stress();
    if (on("state")) state();
    if (on("speed")) speed();
    if (on("show", false)) show();
    if (on("demo", false)) demo();
    std::printf("probe: all checks passed\n");
    return 0;
}
