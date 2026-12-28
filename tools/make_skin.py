"""Thereminz's skin: the instrument and its field, and live controls over the six Blender knob pages.

    python tools/make_skin.py build/params.json skins --preview docs/skin-preview
"""
import argparse
import json
import os
import sys
from pathlib import Path
from PIL import Image, ImageDraw

here = Path(__file__).resolve().parent
sdk = Path(os.getenv("MPC_SDK", here.parents[2]))
sys.path.insert(0, str(sdk / "tools"))
from gen_ui import (  # noqa: E402
    Obj, obj, entry, component_definition as comp, action,
    knob_filmstrip_data, overlay_component, knob_overlay_data, dump_json,
)
import art, gc_mark, panel  # noqa: E402,F401  # gc_mark prints the Greasy.wtf logo via panel_paint.py
import panel_geom as G  # noqa: E402
from knob_indent_line import indent_line_strip  # noqa: E402

ap = argparse.ArgumentParser()
ap.add_argument("params", type=Path)
ap.add_argument("out", type=Path)
ap.add_argument("--preview", type=Path, required=True)
args = ap.parse_args()
for path in (args.out, args.preview):
    path.mkdir(parents=True, exist_ok=True)

P = json.loads(args.params.read_text(encoding="utf-8"))["params"]
assert len(P) == len(panel.params) and all(p["name"] == q[1] for p, q in zip(P, panel.params)), \
    "panel.py and build/params.json disagree"

ID = panel.ID
CHASSIS = here / "chassis"
PTR = json.loads((CHASSIS / "pointer.json").read_text(encoding="utf-8"))

PTP = json.loads((CHASSIS / "pointer_play.json").read_text(encoding="utf-8"))

WARM = (255, 232, 196)
FOCUS = (214, 150, 70)
KNOB_BOX = 72
POINTER_FRAMES = 101
VALUE_SIZE = 28

# what the previews show in the places the plugin fills in while it plays: real values, written by build/probe show
show_file = here.parent / "build/show.json"
LIVE = {int(k): v for k, v in json.loads(show_file.read_text(encoding="utf-8")).items()} if show_file.exists() else {}
_moved = {panel.ID[k] for k in ("px", "py", "pull", "g1mode", "g2mode", "g3mode", "g2reach", "g3reach")}        # what show() plays with
SHOW = {i: v[0] for i, v in LIVE.items() if i >= panel.LIVE0 or i in _moved}
TEXT = {i: v[1] for i, v in LIVE.items() if i >= panel.LIVE0 or i in _moved}


def handle(i): return "Parameter %d" % i
def rect(*v): return " ".join(str(int(round(x))) for x in v)
def argb(c): return "ff%02x%02x%02x" % tuple(c[:3])
def norm(i): return SHOW.get(i, P[i]["default"])


assets = {}
defs = {"knob overlay": overlay_component("KnobOverlay", knob_overlay_data(False), "ff1c1a18")}
tabs, links, touch = [], [], []
ACTS = [
    action("Mouse Down", "Q-Link", "Data", ""),
    action("Double Click", "Show Overlay", "Data", "knob overlay"),
    action("Enter Pressed", "Show Overlay", "Data", "knob overlay"),
]


def asset(name, make):
    if name not in assets:
        assets[name] = make()
    return name


def frame_of(name, frames, v):
    im = assets[name]
    h = im.height // frames
    f = min(frames - 1, max(0, int(round(v * (frames - 1)))))
    return im.crop((0, f * h, im.width, (f + 1) * h))


def shown(i):
    return TEXT.get(i, P[i]["display"])


def value_label(col, size, just="left"):
    return obj(
        ("version", 1),
        ("textStyle", obj(
            ("version", 1),
            ("font", obj(("version", 1), ("name", "Titillium Web"), ("style", "SemiBold"), ("height", float(size)))),
            ("colour", argb(col)),
            ("justification", just + " verticallyCentred"),
            ("case", "Original"),
        )),
        ("type", "Value"),
        ("handleName", "Data"),
    )


def focus(w, h, col):
    return entry(
        "focus", "Focus",
        obj(("version", 1), ("backgroundColour", "10ffffff"), ("outlineColour", argb(col)),
            ("backgroundInset", 1.0), ("outlineThickness", 2.0)),
        rect(0, 0, w, h), "No", "Show", "WhenFocussed",
    )


def film(file, frames, animated=False):
    pairs = [("version", 2), ("imageType", "FilmStrip"), ("colour", "0"),
             ("image", file), ("numFrames", frames), ("handleName", "Data")]
    if animated:
        pairs.append(("animated", True))
    return Obj(pairs)


def picture(name, file, frames, i, x, y, w=None, h=None):
    im = assets[file]
    w, h = w or im.width, h or im.height // frames
    kids.append(entry(name, "Image", film(file, frames), rect(x, y, w, h), "No", "Show", "Always",
                      remap=[("Data", handle(i))]))
    fg.alpha_composite(frame_of(file, frames, norm(i)).resize((int(w), int(h)), Image.BILINEAR), (int(x), int(y)))


def pointer_strip():
    c = KNOB_BOX / 2.0
    return indent_line_strip(
        KNOB_BOX, POINTER_FRAMES, (c, c + PTR["dy"]), (PTR["rx"], 0), (0, -PTR["ry"]),
        sweep=G.SWEEP, rho=(0.10, 0.97), width=0.20, depth=1.0, paint=(22, 22, 24),
    )


def live_text(x, y, w, h, s, size, col, just="left"):
    at = {"left": (x, "lm"), "horizontallyCentred": (x + w / 2.0, "mm"), "right": (x + w, "rm")}[just]
    ImageDraw.Draw(fg).text((at[0], y + h / 2.0), s, font=art.font(int(round(size * 0.72)), "bold"), fill=col, anchor=at[1])


def label(i, x, y, w, h, size, col=WARM, just="left"):
    kids.append(entry(P[i]["name"], "Label", value_label(col, size, just), rect(x, y, w, h), "No", "Show", "Always", remap=[("Data", handle(i))]))
    live_text(x, y, w, h, shown(i), size, col, just)


def cell(i, q, col):
    x0, y0, x1, y1 = q
    w, h = x1 - x0, y1 - y0
    p = G.parts(q)
    kx, ky = p["knob"]
    wx0, wy0, wx1, wy1 = p["window"]
    size = VALUE_SIZE
    file = asset("pointer.png", pointer_strip)
    text_w = wx1 - wx0 - 12
    key = "cell %d %d %d %s" % (w, text_w, size, argb(col))
    if key not in defs:
        defs[key] = comp(
            ACTS,
            [
                focus(w, h, FOCUS),
                entry("knob", "Knob", knob_filmstrip_data(file, POINTER_FRAMES),
                      rect(kx - x0 - KNOB_BOX / 2, ky - y0 - KNOB_BOX / 2, KNOB_BOX, KNOB_BOX), "No", "Show", "Always"),
                entry("value", "Label", value_label(col, size), rect(wx0 - x0 + 9, wy0 - y0, text_w, wy1 - wy0), "No", "Show", "Always"),
            ],
            "00000000",
        )
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")),
                      rect(x0, y0, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, w, h))
    live_text(wx0 + 9, wy0, text_w, wy1 - wy0, shown(i), size, col)
    fg.alpha_composite(frame_of(file, POINTER_FRAMES, norm(i)), (int(kx - KNOB_BOX / 2), int(ky - KNOB_BOX / 2)))


def begin(name):
    global bg, fg, kids
    bg = art.plate("plate_%s.png" % name.lower())
    assert bg.size == (G.W, G.H)
    fg = Image.new("RGBA", bg.size)
    kids = []


def qmap(groups):
    q = {13 + c - 4 * r: v for c, col in enumerate(groups) for r, v in enumerate(col)}
    return Obj(("Q-Link %d" % n, q.get(n, -1)) for n in range(1, 17))


def finish(name, groups, boxes):
    num = len(tabs)
    _, key, sub = panel.TABS[num]
    assert panel.TABS[num][0] == name
    file = "page_%d.png" % num
    assets[file] = bg.convert("RGB")
    tabs.append(obj(
        ("version", 1),
        ("tabName", name),
        ("fnKeyIndex", key),
        ("fnKeySubIndex", sub),
        ("componentDefinition", comp([], kids, "ff1e1e20", bg_image=file)),
        ("qlinkBoundsData", boxes),
    ))
    links.append(obj(("Tab", key + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(groups))))
    im = bg.copy()
    im.alpha_composite(fg)
    im.convert("RGB").save(args.preview / ("%d-%s.png" % (num + 1, name)))
    if not boxes:
        return
    d = ImageDraw.Draw(im)
    for b in boxes:
        x, y, w, h = map(int, b.split())
        d.rounded_rectangle((x, y, x + w, y + h), 6, outline=(220, 60, 30), width=2)
    im.convert("RGB").save(args.preview / ("%d-%s (Q-Link frames).png" % (num + 1, name)))


def button(key, i, q, on, off):
    """a key: two pictures of the plate itself, or nothing but the touch area"""
    x0, y0, x1, y1 = q
    if key not in defs:
        data = obj(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", 1), ("numButtonsInGroup", 1), ("handleName", "Data"), ("gestureBehaviour", "Instant"))
        defs[key] = comp([], [entry("button", "Button", data, rect(0, 0, x1 - x0, y1 - y0), "No", "Show", "Always")], "00000000")
    kids.append(entry(P[i]["name"], key, obj(("version", 1), ("handleName", "Data")), rect(x0, y0, x1 - x0, y1 - y0), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
    touch.append((len(tabs), P[i]["name"], x0, y0, x1 - x0, y1 - y0))
    fg.alpha_composite(assets[on if norm(i) > 0.5 else off], (x0, y0))


def clear():
    return asset("clear.png", lambda: Image.new("RGBA", (8, 8), (0, 0, 0, 0)))


def crop(name, file, q):
    return asset(name, lambda: art.plate(file).crop(q))


def rec_lamp(name, plate, q):
    """dark, faint while loops are kept, bright while it records"""
    def make():
        dark, lit = (art.plate(plate + e).crop(q) for e in (".png", "_lit.png"))
        out = Image.new("RGBA", (dark.width, dark.height * 3))
        out.paste(Image.blend(dark, lit, 0.28), (0, dark.height))
        out.paste(lit, (0, dark.height * 2))
        return out
    picture("record lamp", asset(name, make), 3, ID["recl"], q[0], q[1])


def hands(box, size):
    """the lights of the four hands: pads that nothing touches, only there while the hand sounds"""
    x0, y0, x1, y1 = box
    for h in (3, 2, 1, 0):
        file = asset("hand_%d_%d.png" % (h + 1, size), lambda: art.puck(size, G.HAND[h], h == 0))
        ix, iy = ID["hx%d" % (h + 1)], ID["hy%d" % (h + 1)]
        kids.append(entry("hand %d" % (h + 1), "XYPad", obj(("version", 1), ("xPositionHandle", handle(ix)), ("yPositionHandle", handle(iy)), ("image", file)),
                          rect(x0, y0, x1 - x0, y1 - y0), "No", "Hide", "Always",
                          invalidating=["RangedEnabling/1/%d/%d/%s" % (panel.PUCK_Y, panel.PUCK_Y + 1, handle(iy))]))
        if norm(iy) > 0:
            lay = Image.new("RGBA", fg.size)
            lay.paste(assets[file], (int(x0 + norm(ix) * (x1 - x0) - size / 2), int(y1 - norm(iy) * (y1 - y0) - size / 2)))
            fg.alpha_composite(lay)


def play():
    """the first page: the instrument. The air between loop and rod is the touch pad; the tower beside it shows the eight Q-Links"""
    begin("PLAY")
    x0, y0, x1, y1 = G.PAD
    strips = {}
    for k, name in enumerate(("air_top.png", "air_low.png")):
        asset(name, lambda: (strips or strips.update(zip((0, 1), art.field_strips())) or strips)[k])
        picture("air %d" % (k + 1), name, panel.FIELD_F, ID["lines"], x0, y0 + k * (y1 - y0) // 2, x1 - x0, (y1 - y0) // 2)
    label(ID["note"], 40, 14, 220, 78, 72)
    label(ID["cents"], 42, 88, 260, 36, 28, (236, 226, 210))
    hands(G.PAD, 132)
    file = asset("lamp.png", lambda: art.lamp_strip(44, panel.LAMP_F))
    picture("tone lamp", file, panel.LAMP_F, ID["lamp"], G.PILOT[0] - 22, G.PILOT[1] - 23)
    kids.append(entry("air", "XYPad", obj(("version", 1), ("xPositionHandle", handle(ID["px"])), ("yPositionHandle", "ResetOnGestureEnd/" + handle(ID["py"])), ("image", clear())),
                      rect(x0, y0, x1 - x0, y1 - y0), "No", "Show", "Always"))
    touch.append((0, "air", x0, y0, x1 - x0, y1 - y0))
    for pid, _, q in G.PLAY_KEYS:
        if pid == "hold":
            button("hold key", ID[pid], q, crop("hold_on.png", "plate_play_lit.png", q), crop("hold_off.png", "plate_play.png", q))
        else:
            rec_lamp("rec.png", "plate_play", q)
            button("rec key", ID[pid], q, clear(), clear())
    size = 80
    file = asset("pointer_play.png", lambda: indent_line_strip(size, POINTER_FRAMES, (size / 2.0, size / 2.0 + PTP["dy"]), (PTP["rx"], 0), (0, -PTP["ry"]),
                                                             sweep=G.SWEEP, rho=(0.10, 0.97), width=0.22, depth=1.0, paint=(22, 22, 24)))
    defs["plate knob"] = comp(ACTS, [entry("knob", "Knob", knob_filmstrip_data(file, POINTER_FRAMES), rect(0, 0, size, size), "No", "Show", "Always")], "00000000")
    for pid, _, x in G.PLAY_KNOBS:
        i, q = ID[pid], (x - size // 2, G.PLAY_KNOB_Y - size // 2)
        kids.append(entry(P[i]["name"], "plate knob", obj(("version", 1), ("handleName", "Data")), rect(*q, size, size), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
        touch.append((0, P[i]["name"], *q, size, size))
        fg.alpha_composite(frame_of(file, POINTER_FRAMES, norm(i)), q)
    groups, boxes = [], []
    for _, box, col in G.tower():
        for i, q in col:
            a, b, c, d = q
            w, h, p = c - a, d - b, G.tower_parts(q)
            wa, wb, wc, wd = p["window"]
            text = entry("value", "Label", value_label(WARM, 27, "horizontallyCentred"), rect(wa - a, wb - b, wc - wa, wd - wb), "No", "Show", "Always")
            if i == ID["hold"]:
                on, off = asset("bar_on.png", lambda: art.gauge(q, 1)), asset("bar_off.png", lambda: art.gauge(q, 0))
                data = obj(("version", 2), ("onImage", on), ("offImage", off), ("buttonId", 1), ("numButtonsInGroup", 1), ("handleName", "Data"), ("gestureBehaviour", "Instant"))
                defs["tower switch"] = comp([], [focus(w, h, FOCUS), text, entry("button", "Button", data, rect(0, 0, w, h), "No", "Show", "Always")], "00000000")
                bar = assets[on if norm(i) > 0.5 else off]
            else:
                file = asset("bar.png", lambda: art.gauge_strip(q))
                if "tower" not in defs:
                    defs["tower"] = comp(ACTS, [focus(w, h, FOCUS), entry("knob", "Knob", knob_filmstrip_data(file, art.GAUGE_F), rect(0, 0, w, h), "No", "Show", "Always"), text], "00000000")
                bar = frame_of(file, art.GAUGE_F, norm(i))
            kids.append(entry(P[i]["name"], "tower switch" if i == ID["hold"] else "tower", obj(("version", 1), ("handleName", "Data")), rect(a, b, w, h), "Yes", "Hide", "Always", remap=[("Data", handle(i))]))
            touch.append((0, P[i]["name"], a, b, w, h))
            fg.alpha_composite(bar, (a, b))
            live_text(wa, wb, wc - wa, wd - wb, shown(i), 27, WARM, "horizontallyCentred")
        groups.append([i for i, _ in col])
        boxes.append(rect(box[0] + 2, G.T_ROW0 - 2, box[2] - box[0] - 4, G.T_PITCH * 3 + G.T_CELL + 4))
    finish("PLAY", groups, boxes)
    return groups


def extras(name):
    """what else is on a knob page"""
    if name == "SOUND":
        a, b, c, d = G.WAVE_GLASS
        file = asset("wave.png", lambda: art.wave_strip(c - a - 16, d - b - 16))
        picture("wave picture", file, art.WAVE_F, ID["wave"], a + 8, b + 8)
        a, b, c, d = G.CAB_GLASS
        file = asset("speakers.png", lambda: art.cabinet_strip(c - a - 16, d - b - 16))
        picture("speaker picture", file, 4, ID["cabinet"], a + 8, b + 8)
    elif name == "GHOSTS":
        a, b, c, d = G.MINI_GLASS
        q = (a + 8, b + 8, c - 8, d - 8)
        lay = Image.new("RGBA", bg.size)
        d1 = ImageDraw.Draw(lay)
        for k in range(1, 6):                                  # calm lines, closer together near the rod
            x = q[2] - 6 - (q[2] - q[0] - 12) * (k / 5.0) ** 1.6
            d1.line([(x, q[1] + 6), (x, q[3] - 6)], fill=(255, 226, 180, 40), width=1)
        d1.line([(q[2] - 4, q[1] + 4), (q[2] - 4, q[3] - 4)], fill=(230, 226, 216, 255), width=4)
        bg.alpha_composite(lay)
        hands((q[0] + 22, q[1] + 22, q[2] - 26, q[3] - 22), 72)
    elif name == "FIELD":
        art.score_grid(bg)
        x, y, cw, rh = G.SCORE
        for h in range(4):
            file = asset("trace_%d.png" % (h + 1), lambda: art.trace_strip(16, 169, G.HAND[h]))
            for c in range(panel.SCORE_C):
                picture("trace %d %d" % (h + 1, c + 1), file, panel.SCORE_R + 1, ID["t%d_01" % (h + 1)] + c, round(x + c * cw), y, 16, 338)
        file = asset("head.png", lambda: art.head_strip(528, 13))
        picture("playhead", file, panel.SCORE_C + 1, ID["head"], x, y - 14)
        for pid, _, q in G.FIELD_KEYS:
            if pid == "rec":
                rec_lamp("rec_wide.png", "plate_field", q)
            button(pid + " wide", ID[pid], q, clear(), clear())
        a, b, c, d = G.KEPT_GLASS
        label(ID["lanes"], a, b, c - a, d - b, 28, WARM, "horizontallyCentred")


def build_page(name):
    begin(name)
    groups, boxes = [], []
    for caption, (fx0, fy0, fx1, fy1), col in G.columns(name):
        for i, q in col:
            cell(i, q, WARM)
        groups.append([i for i, _ in col])
        boxes.append(rect(fx0 + 3, G.ROW0 - 3, fx1 - fx0 - 6, G.PITCH * (len(col) - 1) + G.CELL_H + 6))
    extras(name)
    finish(name, groups, boxes)


FIRST = play()                 # the MPC's Program mode turns the same eight
for name in G.PAGES:
    build_page(name)
# Overlap & completeness checks
for a in range(len(touch)):
    for b in range(a + 1, len(touch)):
        ta, na, ax, ay, aw, ah = touch[a]
        tb, nb, bx, by, bw, bh = touch[b]
        if ta == tb and ax < bx + bw and bx < ax + aw and ay < by + bh and by < ay + ah:
            sys.exit("touch areas overlap on page %d: %s / %s" % (ta + 1, na, nb))

placed = {n for _, n, *_ in touch}
missing = [p[1] for p in panel.params[:panel.LIVE0] if p[1] not in placed]
assert not missing, "not on any page: %s" % missing
assert len(tabs) == len(panel.TABS)

total = 0
for name, im in assets.items():
    im.save(args.out / name, optimize=True)
    if not name.startswith("page_"):
        total += im.width * im.height * 4
print("skin: %d images, strips unpack to %.1f MB (pages %.1f MB)" %
      (len(assets), total / 1e6, len(tabs) * 1280 * 628 * 4 / 1e6))

strings = [obj(("key", handle(p["index"])), ("value", p["choices"]))
           for p in P if p["choices"] and panel.params[p["index"]][6] == "choice"]
info = obj(("version", 1), ("type", "CompleteDescription"))
tui = obj(
    ("version", 1),
    ("componentDefinitions", obj(
        ("version", 2),
        ("importFiles", []),
        ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs.items()]),
    )),
    ("replacementStrings", strings),
    ("info", info),
    ("tabs", tabs),
)
q = obj(
    ("version", 4),
    ("info", info),
    ("Screen Mode Q-Links", obj(("version", 4), ("map", links))),
    ("Program Mode Q-Links", qmap(FIRST)),
)
for fn, data in (("TUI", obj(("pageData", tui))), ("Q-Links", q)):
    (args.out / (fn + ".json")).write_text(dump_json(data) + "\n", encoding="utf-8")
