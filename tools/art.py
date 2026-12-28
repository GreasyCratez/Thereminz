"""Thereminz's drawn pictures: the lines in the air, the hands' lights, the wave, the loudspeakers, the score, gauges and tile."""
import math
from functools import lru_cache
from pathlib import Path

import numpy as np
from PIL import Image, ImageChops, ImageDraw, ImageFilter, ImageFont

import panel
import panel_geom as G

HERE = Path(__file__).resolve().parent
AMBER = (255, 200, 116)


@lru_cache(None)
def font(size, kind="bold"):
    name = {"semi": "BarlowSemiCondensed-SemiBold.ttf", "black": "TitilliumWeb-Black.ttf", "bold": "TitilliumWeb-Bold.ttf"}[kind]
    return ImageFont.truetype(str(HERE / "fonts" / name), size)


def plate(file):
    """a baked page at screen size"""
    return Image.open(HERE / "chassis" / file).convert("RGBA").resize((G.W, G.H), Image.LANCZOS)


def rgba(rgb, a):
    out = np.empty(a.shape + (4,), np.uint8)
    out[..., :3] = np.clip(rgb, 0, 255)
    out[..., 3] = np.clip(a * 255, 0, 255)
    return Image.fromarray(out)


# ---- the field ------------------------------------------------------------------------------------------------------------
FW, FH = 376, 184                      # one picture of the lines; the screen stretches it to the pad


def field(hand=None, w=FW, h=FH, box=G.PAD, gain=1.0):
    """lines of equal pull round the rod and the loop; a hand gathers them. hand: (0..1, 0..1) or None"""
    x0, y0, x1, y1 = box
    kx, ky = (x1 - x0) / w, (y1 - y0) / h
    X, Y = np.meshgrid(x0 + (np.arange(w) + .5) * kx, y0 + (np.arange(h) + .5) * ky)
    rod = np.hypot(X - G.ROD[0], np.maximum(0, G.ROD[1] - Y) + np.maximum(0, Y - G.ROD[2]))
    loop = np.hypot((X - 130) * 0.72, (Y - 518) * 1.25)
    f = 3.4 * np.log(1 + rod / 46.0) - 1.9 * np.log(1 + loop / 70.0)
    near = np.zeros_like(X)
    if hand:
        px, py = x0 + hand[0] * (x1 - x0), y1 - hand[1] * (y1 - y0)
        d = np.hypot(X - px, Y - py)
        f = f + (0.8 + 0.7 * hand[1]) * 1.9 * np.exp(-(d / 150.0) ** 2) + 0.9 * np.exp(-(d / 50.0) ** 2)
        near = np.exp(-(d / 190.0) ** 2)
    v = f * 2.6
    gy, gx = np.gradient(v, ky, kx)
    dist = np.abs(v - np.round(v)) / np.maximum(np.hypot(gx, gy), 1e-4)              # screen pixels to the nearest line
    line = np.exp(-(dist / 1.5) ** 2) + 0.22 * np.exp(-(dist / 5.0) ** 2)
    line *= np.clip(np.hypot(gx, gy) * 60, 0, 1)
    edge = np.clip((X - x0) / 60, 0, 1) * np.clip((Y - y0) / 40, 0, 1) * np.clip((y1 - Y) / 30, 0, 1) * np.clip((x1 - X) / 14, 0, 1)
    rise = 0.10 + 0.13 * np.exp(-rod / 160.0) + 0.10 * np.exp(-loop / 120.0)
    a = line * edge * (rise + 0.62 * near) * gain
    warm, white = np.array(AMBER, np.float32), np.array((255, 240, 214), np.float32)
    return rgba(warm + (white - warm) * near[..., None], a)


def field_strips():
    frames = [None] + [((c + .5) / panel.FIELD_X, (r + .5) / panel.FIELD_Y) for r in range(panel.FIELD_Y) for c in range(panel.FIELD_X)]
    half = FH // 2
    top, low = Image.new("RGBA", (FW, half * len(frames))), Image.new("RGBA", (FW, half * len(frames)))
    for n, q in enumerate(frames):
        im = field(q)
        top.paste(im.crop((0, 0, FW, half)), (0, n * half))
        low.paste(im.crop((0, half, FW, FH)), (0, n * half))
    return top, low


def puck(size, colour, ring=True):
    """a hand's light: a bright heart, a halo and a thin ring"""
    y, x = np.mgrid[0:size, 0:size] - (size - 1) / 2.0
    r = np.hypot(x, y) / (size / 2.0)
    a = 0.95 * np.exp(-(r / 0.13) ** 4) + 0.55 * np.exp(-(r / 0.27) ** 2) + 0.20 * np.exp(-(r / 0.5) ** 2) * np.clip((1 - r) * 4, 0, 1)
    if ring:
        a += 0.75 * np.exp(-((r - 0.52) / 0.030) ** 2)
    heart = np.exp(-(r / 0.16) ** 2)[..., None]
    c = np.array(colour, np.float32)
    return rgba(c + (np.array((255, 252, 244), np.float32) - c) * heart, np.clip(a, 0, 1))


def lamp_strip(size, frames, colour=(255, 70, 46)):
    out = Image.new("RGBA", (size, size * frames))
    y, x = np.mgrid[0:size, 0:size] - (size - 1) / 2.0
    r = np.hypot(x, y)
    for f in range(1, frames):
        q = (f / (frames - 1)) ** 0.7
        a = q * (0.95 * np.exp(-(r / 5.5) ** 4) + 0.5 * np.exp(-(r / 10.0) ** 2) * np.clip((size / 2 - r) / 4, 0, 1))
        heart = np.exp(-(r / 4.0) ** 2)[..., None] * q
        c = np.array(colour, np.float32)
        out.paste(rgba(c + (np.array((255, 226, 196), np.float32) - c) * heart, a), (0, f * size))
    return out


# ---- the tower's bars: the whole cell is the touch area, the bar sits in its gauge ------------------------------------------
GAUGE_F = 41


def gauge(cell, v, bipolar=False, colour=AMBER):
    x0, y0, x1, y1 = cell
    im = Image.new("RGBA", (x1 - x0, y1 - y0))
    a, b, c, d = G.tower_parts(cell)["gauge"]
    a, b, c, d = a - x0 + 3, b - y0 + 3, c - x0 - 3, d - y0 - 3
    n = 16
    w = (c - a) / n
    dr = ImageDraw.Draw(im)
    for k in range(n):
        q = min(1.0, max(0.0, v * n - k))
        base = np.array((52, 47, 40)) + (np.array(colour) - np.array((52, 47, 40))) * q
        dr.rectangle([a + k * w, b, a + (k + 1) * w - 2, d], fill=tuple(int(z) for z in base) + (255,))
    return im


def gauge_strip(cell):
    fr = [gauge(cell, f / (GAUGE_F - 1)) for f in range(GAUGE_F)]
    out = Image.new("RGBA", (fr[0].width, fr[0].height * GAUGE_F))
    for f, im in enumerate(fr):
        out.paste(im, (0, f * im.height))
    return out


# ---- SOUND: the wave and the loudspeakers ----------------------------------------------------------------------------------------
WAVE_F = 25


def wave(t):
    """the same curve as tz_tone.h"""
    size, lean, valve, clip = 0.16 + 0.82 * min(1.0, t / 0.65) ** 0.7, 0.9 * t, -(0.25 + 4.6 * t), 1.2 * max(0.0, t - 0.7)
    p = np.arange(512) * math.tau / 512
    q = p + lean * np.sin(p + 0.9 * t)
    x = np.exp(valve * (np.sqrt(1 + size * size + 2 * size * np.cos(q)) - 1))
    x = x / x.mean() - 1
    if clip > 0:
        x = np.tanh(x * clip) / clip
    x -= x.mean()
    return x / np.abs(x).max()


def wave_strip(w, h):
    s, out = 3, Image.new("RGBA", (w, h * WAVE_F))
    for f in range(WAVE_F):
        y = np.roll(wave(f / (WAVE_F - 1)), 128)
        y = np.concatenate([y, y[:1]])
        pts = [((8 + (w - 16) * i / 512) * s, (h / 2 - (h / 2 - 14) * v) * s) for i, v in enumerate(y)]
        lay = Image.new("L", (w * s, h * s))
        ImageDraw.Draw(lay).line(pts, fill=255, width=int(3.2 * s), joint="curve")
        halo = lay.filter(ImageFilter.GaussianBlur(5 * s)).point(lambda v: int(v * 0.8))
        im = Image.new("RGBA", lay.size, AMBER + (0,))
        im.putalpha(ImageChops.lighter(lay, halo))
        out.paste(im.resize((w, h), Image.LANCZOS), (0, f * h))
    return out


def cabinet_strip(w, h):
    s, out, ink = 3, Image.new("RGBA", (w, h * 4)), (236, 224, 200, 255)
    amber = AMBER + (255,)
    for k in range(4):
        im = Image.new("RGBA", (w * s, h * s))
        d = ImageDraw.Draw(im)
        cx, cy, L = w * s / 2, h * s / 2, int(3 * s)
        if k == 0:                                                     # a plug and its cable
            d.line([(cx - 92 * s, cy), (cx - 40 * s, cy)], fill=ink, width=5 * s)
            d.rounded_rectangle([cx - 44 * s, cy - 17 * s, cx + 14 * s, cy + 17 * s], 6 * s, outline=ink, width=L)
            d.rectangle([cx + 14 * s, cy - 8 * s, cx + 62 * s, cy + 8 * s], outline=amber, width=L)
            d.line([(cx + 44 * s, cy - 8 * s), (cx + 44 * s, cy + 8 * s)], fill=amber, width=L)
            d.ellipse([cx + 60 * s, cy - 10 * s, cx + 84 * s, cy + 10 * s], outline=amber, width=L)
        elif k == 1:                                                   # a wooden box with a round loudspeaker
            d.rounded_rectangle([cx - 78 * s, cy - 76 * s, cx + 78 * s, cy + 76 * s], 10 * s, outline=ink, width=L)
            for r, c in ((56, ink), (40, amber), (16, amber)):
                d.ellipse([cx - r * s, cy - r * s, cx + r * s, cy + r * s], outline=c, width=L)
        elif k == 2:                                                   # a horn
            d.polygon([(cx - 30 * s, cy - 10 * s), (cx + 66 * s, cy - 68 * s), (cx + 66 * s, cy + 68 * s), (cx - 30 * s, cy + 10 * s)], outline=ink, width=L)
            d.ellipse([cx + 50 * s, cy - 68 * s, cx + 82 * s, cy + 68 * s], outline=amber, width=L)
            d.rounded_rectangle([cx - 74 * s, cy - 26 * s, cx - 30 * s, cy + 26 * s], 8 * s, outline=ink, width=L)
        else:                                                          # an old table radio
            d.arc([cx - 72 * s, cy - 78 * s, cx + 72 * s, cy + 66 * s], 180, 360, fill=ink, width=L)
            d.line([(cx - 72 * s, cy - 8 * s), (cx - 72 * s, cy + 74 * s), (cx + 72 * s, cy + 74 * s), (cx + 72 * s, cy - 8 * s)], fill=ink, width=L, joint="curve")
            for q in range(-3, 4):
                y0 = cy - math.sqrt(max(0, 52 ** 2 - (q * 14) ** 2)) * s
                d.line([(cx + q * 14 * s, y0), (cx + q * 14 * s, cy + 10 * s)], fill=amber, width=L)
            d.rounded_rectangle([cx - 34 * s, cy + 26 * s, cx + 34 * s, cy + 46 * s], 4 * s, outline=ink, width=L)
            for q in (-54, 54):
                d.ellipse([cx + (q - 9) * s, cy + 27 * s, cx + (q + 9) * s, cy + 45 * s], outline=amber, width=L)
        out.paste(im.resize((w, h), Image.LANCZOS), (0, k * h))
    return out


# ---- FIELD: the score --------------------------------------------------------------------------------------------------------------
def trace_strip(w, h, colour):
    """one column of one hand: a short glowing dash at each of the heights; half height, the screen stretches it"""
    n = panel.SCORE_R
    out = Image.new("RGBA", (w, h * (n + 1)))
    y = np.arange(h)[:, None] + .5
    for f in range(1, n + 1):
        cy = h - (f - .5) * h / n
        a = np.exp(-((y - cy) / 1.5) ** 4) + 0.35 * np.exp(-((y - cy) / 4.0) ** 2)
        out.paste(rgba(np.array(colour, np.float32) * np.ones((h, w, 1)), np.repeat(np.clip(a, 0, 1), w, 1)), (0, f * h))
    return out


def head_strip(w, h):
    n = panel.SCORE_C
    out = Image.new("RGBA", (w, h * (n + 1)))
    d = ImageDraw.Draw(out)
    for f in range(1, n + 1):
        x = (f - .5) * w / n
        d.polygon([(x - 7, f * h + 1), (x + 7, f * h + 1), (x, f * h + h - 2)], fill=(255, 244, 220, 255))
    return out


def score_grid(im):
    x, y, cw, rh = G.SCORE
    lay = Image.new("RGBA", im.size)
    d = ImageDraw.Draw(lay)
    for k in range(0, 33, 4):
        d.line([(x + k * cw, y), (x + k * cw, y + 36 * rh)], fill=(255, 226, 180, 62 if k % 16 == 0 else 34), width=1)
    for k in range(0, 37, 12):
        d.line([(x, y + k * rh), (x + 32 * cw, y + k * rh)], fill=(255, 226, 180, 30), width=1)
    im.alpha_composite(lay)


def tile_art():
    """the instrument, cropped for the Sounds tile, with a hand's light in its field"""
    im = plate("plate_play.png")
    x0, y0, x1, y1 = G.PAD
    im.alpha_composite(field((0.62, 0.60), x1 - x0, y1 - y0, gain=1.5), (x0, y0))
    p = puck(190, AMBER)
    im.alpha_composite(p, (int(x0 + 0.62 * (x1 - x0)) - 95, int(y1 - 0.60 * (y1 - y0)) - 95))
    return im.crop((0, 200, 1000, 607)).convert("RGB")
