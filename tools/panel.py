"""One ordered contract for Thereminz: the parameter list (order and ids are permanent once released), which page and Q-Link
column each parameter is on, and src/tz_params.h for the engine. tools/make_skin.py imports it to draw the skin.

    python tools/panel.py        writes src/tz_params.h and refreshes plugin.json
"""
import json
import pathlib

VERSION = "0.1.0"
UID = "Thmz"
DESCRIPTION = (
    "A theremin you play in the air on the screen: closer to the rod is higher, further up is louder, and lifting your finger "
    "lets the note fade. Keys and pads move the same hand. Pull draws the pitch to a scale without steps. Then it gets "
    "strange: three ghost hands follow, mirror, echo or orbit yours, gestures are recorded and loop in time with the MPC, "
    "and the field has weather, radio stations, feedback and ring modulation. Tube, vowels, four speakers, echo and hall."
)
root = pathlib.Path(__file__).resolve().parents[1]

NOTES = ["C", "C#", "D", "Eb", "E", "F", "F#", "G", "Ab", "A", "Bb", "B"]
SCALES = {"Chromatic": range(12), "Major": (0, 2, 4, 5, 7, 9, 11), "Minor": (0, 2, 3, 5, 7, 8, 10), "Harmonic Minor": (0, 2, 3, 5, 7, 8, 11),
          "Dorian": (0, 2, 3, 5, 7, 9, 10), "Lydian": (0, 2, 4, 6, 7, 9, 11), "Mixolydian": (0, 2, 4, 5, 7, 9, 10),
          "Major Penta": (0, 2, 4, 7, 9), "Minor Penta": (0, 3, 5, 7, 10), "Blues": (0, 3, 5, 6, 7, 10),
          "Hungarian": (0, 2, 3, 6, 7, 8, 11), "Whole Tone": (0, 2, 4, 6, 8, 10)}
CABS = ["Line", "Wood", "Horn", "Radio"]
GHOSTS = ["Off", "Interval", "Mirror", "Late", "Orbit"]
LOOPS = ["Off", "On", "With Play"]
LENGTHS = ["1 Bar", "2 Bars", "4 Bars", "Free"]
ETIMES = ["1/16", "1/8 T", "1/8", "1/8 D", "1/4", "1/4 D", "1/2", "1/2 D"]
KEYS = ["Legato", "Slide"]

FIELD_X, FIELD_Y = 14, 6        # the field picture: 14 places across, 6 heights, and one picture for "no hand"
FIELD_F = 1 + FIELD_X * FIELD_Y
PUCK_X, PUCK_Y = 400, 200       # steps of a hand's light
SCORE_C, SCORE_R = 32, 36       # the score on FIELD: 32 columns, 36 heights, 4 hands
LAMP_F = 9

pages = {}      # page -> list of columns, each (caption, [parameter indices])
params = []     # (id, name, default, lo, hi, unit, kind, choices, decimals)
refs = []


def page(label):
    global cols
    cols = pages.setdefault(label, [])


def col(caption):
    global slots
    slots = []
    cols.append((caption, slots))


def ref(*ids):
    for id in ids:
        refs.append((slots, len(slots), id))
        slots.append(None)


def add(id, name, val, lo=0, hi=100, unit="%", kind="float", choices=None, dec=0):
    slots.append(len(params))
    params.append((id, name, val, lo, hi, unit, kind, choices, dec))


def choice(id, name, opts, index=0):
    opts = list(opts)
    add(id, name, opts.index(index) if isinstance(index, str) else index, 0, len(opts) - 1, "", "choice", opts, 0)


page("FIRST")
col("")
add("volume", "Volume", -6.0, -40.0, 6.0, "dB", dec=1)     # parameter 0: the MPC nudges it on every load

page("PLAY")
col("HANDS")
add("px", "Pitch Hand", 50, dec=1)
add("py", "Volume Hand", 0, dec=1)
add("glide", "Glide", 90, 0, 1500, "ms")
add("hold", "Hold", 0, 0, 1, "", "bool")
col("TONE")
add("pull", "Pull", 45)
add("vib", "Vibrato", 35)
add("wave", "Waveform", 58)
add("bright", "Brightness", 65)

page("HANDS")
col("PITCH")
ref("pull")
choice("scale", "Scale", SCALES, "Major")
choice("key", "Key", NOTES)
add("tune", "Tune", 0, -100, 100, "ct")
col("REACH")
add("low", "Low Note", 48, 24, 72, "", "int")
add("range", "Range", 3, 1, 5, "oct", "int")
add("field", "Field Curve", 0)
ref("glide")
col("VIBRATO")
ref("vib")
add("vrate", "Vibrato Rate", 5.4, 2.0, 9.0, "Hz", dec=1)
add("vdelay", "Vibrato Delay", 0.35, 0.0, 2.0, "s", dec=2)
add("vhuman", "Human", 40)
col("VOLUME")
add("open", "Open", 45, 8, 2000, "ms", "log")
add("close", "Close", 130, 15, 3000, "ms", "log")
add("swell", "Swell", 50)
add("tremble", "Tremble", 10)

page("SOUND")
col("TONE")
ref("wave", "bright")
add("taper", "Taper", 40)
add("couple", "Coupling", 20)
col("THROAT")
add("voice", "Voice", 15)
add("vowel", "Vowel", 40)
add("breath", "Breath", 4)
add("sub", "Sub", 0)
col("TUBE")
add("tube", "Tube", 25)
add("bias", "Bias", 30)
choice("cabinet", "Cabinet", CABS, "Wood")
add("cabmix", "Cabinet Mix", 70)

page("GHOSTS")
for n, name in enumerate(("One", "Two", "Three")):
    col("GHOST " + name.upper())
    choice("g%dmode" % (n + 1), "Ghost %d" % (n + 1), GHOSTS)
    add("g%dreach" % (n + 1), "Ghost %d Reach" % (n + 1), (57, 71, 36)[n], dec=1)
    add("g%dlevel" % (n + 1), "Ghost %d Level" % (n + 1), 65)
    add("g%dpan" % (n + 1), "Ghost %d Pan" % (n + 1), (-45, 45, 0)[n], -100, 100, "")

page("FIELD")
col("LOOP")
choice("loop", "Loop", LOOPS, "On")
choice("looplen", "Loop Length", LENGTHS, "2 Bars")
add("looplevel", "Loop Level", 80)
add("loopshift", "Loop Shift", 0, -12, 12, "st", "int")
col("WEATHER")
add("weather", "Weather", 0)
add("spark", "Spark", 0)
add("feed", "Feedback", 0)
add("ring", "Ring", 0)

page("SPACE")
col("ECHO")
add("echo", "Echo", 18)
choice("etime", "Echo Time", ETIMES, "1/4 D")
add("repeats", "Echo Repeats", 35, 0, 95)
add("etone", "Echo Tone", 45)
col("HALL")
add("reverb", "Hall", 35)
add("size", "Hall Size", 60)
add("damp", "Hall Damp", 45)
add("shimmer", "Shimmer", 0)
col("WARMTH")
add("chorus", "Ensemble", 0)
add("wow", "Wow", 8)
add("glow", "Glow", 10)
add("tone", "Tone", 0, -100, 100, "")
col("OUT")
ref("volume")
add("width", "Width", 100, 0, 150)
add("lowcut", "Low Cut", 40, 20, 400, "Hz", "log")

page("SETUP")
col("KEYS")
choice("keys", "Keys", KEYS)
add("keyoct", "Key Octave", 0, -2, 2, "", "int")
add("velo", "Key Velocity", 60)
add("bend", "Bend Range", 2, 0, 12, "st", "int")
col("MOVES")
add("press", "Press Volume", 60)
add("pressb", "Press Bright", 30)
add("wheelv", "Wheel Vibrato", 80)
add("wheelw", "Wheel Wave", 0, -100, 100, "")

# ---- touch only: keys that act on every press -------------------------------------------------------------------------
page("KEYS")
col("")
add("rec", "Record Hand", 0, 0, 1, "", "bool")
add("clear", "Clear Loops", 0, 0, 1, "", "bool")

# ---- written by the plugin, shown by the skin -------------------------------------------------------------------------
add("note", "Note", 0, 0, 127, "", "int")
add("cents", "Cents", -51, -51, 50, "", "int")
add("lines", "Field Lines", 0, 0, FIELD_F - 1, "", "int")
for n in range(4):
    add("hx%d" % (n + 1), "Hand %d X" % (n + 1), 0, 0, PUCK_X, "", "int")
    add("hy%d" % (n + 1), "Hand %d Y" % (n + 1), 0, 0, PUCK_Y, "", "int")
add("lamp", "Tone Lamp", 0, 0, LAMP_F - 1, "", "int")
add("recl", "Record Lamp", 0, 0, 2, "", "int")
add("lanes", "Loops Kept", 0, 0, 3, "", "int")
add("head", "Loop Place", 0, 0, SCORE_C, "", "int")
for n in range(4):
    for c in range(SCORE_C):
        add("t%d_%02d" % (n + 1, c + 1), "Trace %d %02d" % (n + 1, c + 1), 0, 0, SCORE_R, "", "int")

ID = {p[0]: i for i, p in enumerate(params)}
assert len(ID) == len(params), "duplicate id"
assert len({p[1] for p in params}) == len(params), "duplicate name"
for lst, pos, pid in refs:
    lst[pos] = ID[pid]
SOUND = ID["rec"]            # below this: sound parameters, all on Q-Links
LIVE0 = ID["note"]           # from here: displays the plugin writes
assert params[0][0] == "volume"
TABS = [("PLAY", 0, 0), ("HANDS", 1, 0), ("SOUND", 2, 0), ("GHOSTS", 3, 0), ("FIELD", 3, 1), ("SPACE", 4, 0), ("SETUP", 5, 0)]


def generate():
    p = json.loads((root / "plugin.json").read_text(encoding="utf-8"))
    p.update(name="Thereminz", manufacturer="GreasyCratez", kind="instrument", version=VERSION, uid=UID,
             file32="VST/thereminz-arm32.so", file64="VST/thereminz-arm64.so", url="https://greasy.wtf", description=DESCRIPTION)
    (root / "plugin.json").write_text(json.dumps(p, indent=2) + "\n", encoding="utf-8")
    consts = dict(kSound="k" + params[SOUND][0], kLive0="k" + params[LIVE0][0], kFieldX=FIELD_X, kFieldY=FIELD_Y, kPuckX=PUCK_X,
                  kPuckY=PUCK_Y, kScoreC=SCORE_C, kScoreR=SCORE_R, kLampF=LAMP_F, kScales=len(SCALES), kCabs=len(CABS))
    src = ["// Written by tools/panel.py: do not edit. The order and the ids are permanent.", "#pragma once",
           '#include "mpc_plugin.h"', "namespace tz {",
           "enum Param { " + ", ".join("k" + a[0] for a in params) + ", Count };",
           "constexpr int " + ", ".join("%s = %s" % kv for kv in consts.items()) + ";",
           "static const unsigned short kScaleMask[] = { " + ", ".join(str(sum(1 << n for n in v)) for v in SCALES.values()) + " };",
           "static const char* const kUnit[] = { " + ", ".join(json.dumps(a[5]) for a in params) + " };",
           "inline mpc::Param descriptor(int i) {", "    switch (i) {"]
    for i, (pid, name, v, lo, hi, u, k, c, dec) in enumerate(params):
        if k == "choice":
            src.append('    case %d: return mpc::choiceParam("%s","%s",{%s},%d);' % (i, pid, name, ",".join(json.dumps(t) for t in c), v))
        elif k == "bool":
            src.append('    case %d: return mpc::boolParam("%s","%s",false);' % (i, pid, name))
        elif k == "int":
            src.append('    case %d: return mpc::intParam("%s","%s",%d,%d,%d,"");' % (i, pid, name, lo, hi, v))
        else:       # the unit is written by formatValue, or desktop hosts show it twice
            src.append('    case %d: return mpc::%sParam("%s","%s",%.6ff,%.6ff,%.6ff,"",%d);' % (i, k, pid, name, lo, hi, v, dec))
    src += ["    default: return {};", "    }", "}", "}"]
    (root / "src/tz_params.h").write_text("\n".join(src) + "\n", encoding="utf-8")
    print("panel: %d parameters (%d sound, %d keys, %d display), %d tabs"
          % (len(params), SOUND, LIVE0 - SOUND, len(params) - LIVE0, len(TABS)))


if __name__ == "__main__":
    generate()
