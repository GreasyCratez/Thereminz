"""panel_paint.py - the print: white and cream ink on black plates (3x screen pixels).

    python tools/panel_paint.py     writes tools/chassis/print_<page>.png, print_front.png (the cabinet's plate) and print_tower.png

Uses gc_mark.stamp for the Greasy.wtf logo (never text).
"""
import math
import os
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
import gc_mark  # noqa: E402
import panel  # noqa: E402
import panel_geom as G  # noqa: E402

S = 3
PLATE = (30, 30, 32)
INK = (236, 233, 224)
SOFT = (170, 167, 158)
RULE = (92, 91, 88)
DARK = (20, 20, 22)
OUT = os.path.join(HERE, "chassis")
HELP = [("THE FIELD", ["Touch the air on PLAY. Closer to the rod is", "higher, further up is louder. Lift, and it fades."]),
        ("KEYS AND PADS", ["The hand goes to the note. Legato keys glide,", "the wheel adds vibrato, pressure adds volume."]),
        ("PULL", ["0 is free. In between, notes draw the hand to", "them. At 100 it stands only on the scale."]),
        ("REC", ["Records your hand into the next free ghost.", "It plays on, in time. Then add another."])]


def font(size, kind="semi"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "medium": "BarlowSemiCondensed-Medium.ttf",
            "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(os.path.join(HERE, "fonts", name), int(round(size * S)))


def text(d, x, y, s, size, fill=INK, anchor="lm", track=0.0, kind="semi"):
    f = font(size, kind)
    w = sum(f.getlength(c) for c in s) / S + track * (len(s) - 1)
    cx = x - w / 2.0 if anchor[0] == "m" else x - w if anchor[0] == "r" else x
    for c in s:
        d.text((cx * S, y * S), c, font=f, fill=fill, anchor="l" + anchor[1])
        cx += f.getlength(c) / S + track
    return w


def frame(d, box, title, tab=INK, size=19, tab_h=G.TAB_H):
    x0, y0, x1, y1 = box
    d.rounded_rectangle([x0 * S, y0 * S, x1 * S, y1 * S], radius=8 * S, outline=RULE, width=int(1.4 * S))
    f = font(size)
    w = sum(f.getlength(c) for c in title) / S + 1.8 * (len(title) - 1)
    d.rounded_rectangle([x0 * S, y0 * S, (x0 + w + 28) * S, (y0 + tab_h) * S], radius=8 * S, fill=tab)
    d.rectangle([x0 * S, (y0 + 12) * S, (x0 + 12) * S, (y0 + tab_h) * S], fill=tab)
    d.rectangle([(x0 + w + 16) * S, y0 * S, (x0 + w + 28) * S, (y0 + 12) * S], fill=tab)
    text(d, x0 + 14, y0 + tab_h / 2.0 - 0.5, title, size, DARK, "lm", 1.8)


def scale(d, x, y, r, bipolar, steps=0, gap=5, long=12):
    n = steps if 2 <= steps <= 12 else 11
    for i in range(n):
        a = math.radians(-G.SWEEP / 2.0 + G.SWEEP * i / (n - 1))
        major = i in (0, n - 1) or (n % 2 == 1 and i == n // 2) or 2 <= steps <= 12
        centre = bipolar and n % 2 == 1 and i == n // 2
        p = [(x + q * math.sin(a), y - q * math.cos(a)) for q in (r + gap, r + gap + (long - 4 if centre else long - 5 if major else long - 7.5))]
        d.line([(p[0][0] * S, p[0][1] * S), (p[1][0] * S, p[1][1] * S)], fill=INK if major else SOFT, width=int((3.0 if centre else 2.0 if major else 1.3) * S))


def ground(w, h):
    """black enamel with the faintest unevenness"""
    rng = np.random.default_rng(3)
    small = Image.fromarray((rng.random((h * S // 5, w * S // 5)) * 255).astype(np.uint8)).resize((w * S, h * S), Image.BICUBIC)
    v = (np.asarray(small, np.float32) - 127) * 0.012
    return Image.fromarray(np.clip(np.array(PLATE, np.float32)[None, None] + v[..., None], 0, 255).astype(np.uint8))


def header(im, d, page):
    gc_mark.stamp(im, 66 * S, int((G.HEADER_Y - 100 / gc_mark.ASPECT / 2) * S), 100 * S, INK)
    x = 184 + text(d, 184, G.HEADER_Y - 1, "THEREMINZ", 30, INK, "lm", 6.0, "black") + 20
    d.line([x * S, (G.HEADER_Y - 14) * S, x * S, (G.HEADER_Y + 14) * S], fill=SOFT, width=int(1.4 * S))
    text(d, x + 20, G.HEADER_Y, G.SUBTITLE[page], 22, SOFT, "lm", 0.4, "medium")
    w = text(d, G.W - 78, G.HEADER_Y, page, 22, INK, "rm", 3.2)
    x = G.W - 78 - w - 20                                                 # a little rod and loop
    d.line([x * S, 18 * S, x * S, 45 * S], fill=INK, width=int(2.2 * S))
    d.ellipse([(x - 34) * S, 34 * S, (x - 12) * S, 45 * S], outline=INK, width=int(2 * S))
    d.line([(x - 13) * S, 39.5 * S, x * S, 39.5 * S], fill=INK, width=int(2 * S))
    d.line([44 * S, 57 * S, (G.W - 44) * S, 57 * S], fill=RULE, width=int(1.2 * S))


def paint(page):
    im = ground(G.W, G.H)
    d = ImageDraw.Draw(im)
    header(im, d, page)
    for n, (caption, box, _) in enumerate(G.columns(page)):
        frame(d, box, caption, G.HAND[n + 1] if page == "GHOSTS" else INK)
    for i, cell in G.cells(page):
        p = G.parts(cell)
        par = panel.params[i]
        scale(d, p["knob"][0], p["knob"][1], G.KNOB[0] * G.PPU, par[3] < 0 and i != 0, len(par[7]) if par[6] == "choice" else 0)
        name = G.short(i)
        room = cell[2] - 6 - p["name"][0]
        size = 22
        while sum(font(size).getlength(c) for c in name) / S + 1.4 * (len(name) - 1) > room:
            size -= 0.5
        text(d, p["name"][0], p["name"][1], name, size, INK, "lm", 1.4)
    if page in G.EXTRA:
        cap, box = G.EXTRA[page]
        frame(d, box, cap)
        cx = (box[0] + box[2]) / 2.0
        if page == "SOUND":
            text(d, cx, 336, "ONE TURN OF THE WAVE", 19, SOFT, "mm", 1.2)
            text(d, cx, 594, "THE LOUDSPEAKER", 19, SOFT, "mm", 1.2)
        elif page == "GHOSTS":
            for k, name in enumerate(("YOU", "ONE", "TWO", "THREE")):
                y = 492 + 30 * k
                d.ellipse([(972 - 7) * S, (y - 7) * S, (972 + 7) * S, (y + 7) * S], fill=G.HAND[k])
                text(d, 992, y, ("YOUR HAND", "GHOST ONE", "GHOST TWO", "GHOST THREE")[k], 20, INK, "lm", 1.2)
        elif page == "FIELD":
            for pid, name, (x0, y0, x1, y1) in G.FIELD_KEYS:
                text(d, (x0 + x1) / 2.0, y0 - 17, name, 20, INK, "mm", 1.6)
            text(d, (G.KEPT_GLASS[0] + G.KEPT_GLASS[2]) / 2.0, G.KEPT_GLASS[1] - 22, "KEPT", 20, INK, "mm", 1.6)
        elif page == "SETUP":
            y = 118
            for title, lines in HELP:
                text(d, box[0] + 30, y, title, 24, G.HAND[0], "lm", 1.8)
                for k, s in enumerate(lines):
                    text(d, box[0] + 30, y + 33 + 29 * k, s, 24, INK, "lm", 0.2, "medium")
                y += 125
    im.save(os.path.join(OUT, "print_%s.png" % page.lower()))


def front():
    """the plate on the cabinet: PLATE's own pixels"""
    x0, y0, x1, y1 = G.PLATE
    im = ground(x1 - x0, y1 - y0)
    d = ImageDraw.Draw(im)
    w = 104
    gc_mark.stamp(im, 13 * S, 14 * S, w * S, INK)
    text(d, 13 + w / 2.0, 92, "THEREMINZ", 17.5, INK, "mm", 2.0, "black")
    for pid, name, x in G.PLAY_KNOBS:
        text(d, x - x0, 16, name, 16.5, INK, "mm", 0.4)
        scale(d, x - x0, G.PLAY_KNOB_Y - y0, G.PLAY_R * G.PPU, False, 0, 4, 11)
    for pid, name, (a, b, c, e) in G.PLAY_KEYS:
        text(d, (a + c) / 2.0 - x0, 24, name, 17, INK, "mm", 0.9)
    im.save(os.path.join(OUT, "print_front.png"))


def tower():
    x0, y0, x1, y1 = G.TOWER
    im = ground(x1 - x0, y1 - y0)
    big = Image.new("RGB", (G.W * S, G.H * S))
    big.paste(im, (x0 * S, y0 * S))
    d = ImageDraw.Draw(big)
    for cap, box, col in G.tower():
        frame(d, box, cap, INK, 18, G.T_TAB)
        for i, cell in col:
            p = G.tower_parts(cell)
            text(d, p["name"][0], p["name"][1], {"px": "PITCH", "py": "VOLUME"}.get(panel.params[i][0], panel.params[i][1].upper()), 20, INK, "mm", 0.8)
    big.crop((x0 * S, y0 * S, x1 * S, y1 * S)).save(os.path.join(OUT, "print_tower.png"))


if __name__ == "__main__":
    os.makedirs(OUT, exist_ok=True)
    for name in G.PAGES:
        paint(name)
    front()
    tower()
    print("print: %d pages, the front plate and the tower" % len(G.PAGES))
