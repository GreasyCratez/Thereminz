"""panel_geom.py - where everything sits, in final screen pixels (1280 x 628). The print painter (panel_paint.py), the two Blender
bakes (render_play.py: the instrument; render_plates.py: the knob pages) and the skin (make_skin.py) all read this one file.

Knob pages: orthographic camera tilted TILT degrees, so panel rectangles stay rectangles. PLAY: orthographic, seen from ELEV
degrees above the horizon, so the front of the cabinet keeps its rectangles too.
"""
import math

import panel

W, H = 1280, 628
PPU = 100.0
TILT = 15.0
CT = math.cos(math.radians(TILT))
PANEL_Z = 0.42
CHEEK = 36
KNOB = (0.33, 0.37)
CAP = 0.62                      # the nickel cap's radius, in knob radii
SWEEP = 270.0

HEADER_Y = 32
COL_TOP, COL_BOT = 64, 620
TAB_H = 26
ROW0, PITCH, CELL_H = 98, 129, 124
WIN_H = 42
COL_W, COL_GAP, COL_X = 292, 8, 44

HAND = [(255, 200, 116), (104, 222, 206), (178, 156, 255), (255, 138, 158)]        # your hand, ghost one, two, three

PAGES = [t[0] for t in panel.TABS if t[0] != "PLAY"]
SUBTITLE = {"HANDS": "where the hand goes and how it moves", "SOUND": "from a whisper to a reed",
            "GHOSTS": "three more hands that watch yours", "FIELD": "gestures that repeat, and trouble in the air",
            "SPACE": "echo, hall and old tape", "SETUP": "keys, pads and wheels"}
PREFIX = ("Vibrato ", "Echo ", "Hall ", "Ghost 1 ", "Ghost 2 ", "Ghost 3 ", "Loop ", "Key ")
NAMES = {"vib": "DEPTH", "field": "CURVE", "cabmix": "MIX", "tube": "DRIVE", "wheelv": "WHEEL VIB", "wheelw": "WHEEL WAVE", "press": "PRESS VOL",
         "pressb": "PRESS BRIGHT", "g1mode": "HAND", "g2mode": "HAND", "g3mode": "HAND", "reverb": "HALL", "echo": "ECHO", "loop": "PLAY",
         "bend": "BEND", "keys": "KEYS", "keyoct": "OCTAVE", "velo": "VELOCITY", "low": "LOW NOTE", "wave": "WAVEFORM"}


def short(i):
    pid, name = panel.params[i][:2]
    if pid in NAMES:
        return NAMES[pid]
    for pre in PREFIX:
        if name.startswith(pre) and len(name) > len(pre):
            name = name[len(pre):]
            break
    return name.upper()


def col_box(c, wide=1):
    x = COL_X + (COL_W + COL_GAP) * c
    return (x, COL_TOP, x + COL_W * wide + COL_GAP * (wide - 1), COL_BOT)


def cell_rect(c, r):
    x = COL_X + (COL_W + COL_GAP) * c
    return (x + 5, ROW0 + PITCH * r, x + COL_W - 5, ROW0 + PITCH * r + CELL_H)


def parts(cell):
    x0, y0, x1, y1 = cell
    return dict(knob=(x0 + 50, y0 + 66), name=(x0 + 104, y0 + 36), window=(x0 + 100, y0 + 56, x1 - 9, y0 + 56 + WIN_H))


def columns(page):
    """[(caption, frame, [(parameter, cell)])]"""
    return [(caption, col_box(c), [(i, cell_rect(c, r)) for r, i in enumerate(ids)]) for c, (caption, ids) in enumerate(panel.pages[page])]


def cells(page):
    return [q for _, _, col in columns(page) for q in col]


# ---- the pages with a picture beside the knobs -----------------------------------------------------------------------------
EXTRA = {"SOUND": ("THE WAVE", col_box(3)), "GHOSTS": ("THE FIELD", col_box(3)), "FIELD": ("THE SCORE", col_box(2, 2)), "SETUP": ("HOW TO PLAY", col_box(2, 2))}
WAVE_GLASS = (960, 106, 1220, 306)
CAB_GLASS = (960, 366, 1220, 566)
MINI_GLASS = (960, 106, 1220, 466)
SCORE_GLASS = (660, 106, 1220, 478)
SCORE = (676, 122, 16.5, 9.4)          # left, top, column pitch, row pitch
FIELD_KEYS = [("rec", "REC", (668, 526, 788, 596)), ("clear", "CLEAR", (808, 526, 928, 596))]
KEPT_GLASS = (956, 540, 1212, 584)


def glasses(page):
    g = [parts(c)["window"] for _, c in cells(page)]
    return g + {"SOUND": [WAVE_GLASS, CAB_GLASS], "GHOSTS": [MINI_GLASS], "FIELD": [SCORE_GLASS, KEPT_GLASS]}.get(page, [])


# ---- PLAY: the instrument itself ------------------------------------------------------------------------------------------------
ELEV = 14.0
FACE = (232, 474, 984, 606)            # the cabinet's front
LID_Y = 430                            # the far edge of its lid
LID_IN = 14                            # how much shorter that edge is, each side
PLATE = (298, 483, 952, 599)
ROD = (958, 12, 448)                   # x, top, foot
PAD = (24, 10, 948, 422)               # the playing field
PLAY_KNOBS = [("pull", "PULL", 595), ("vib", "VIBRATO", 697), ("wave", "WAVEFORM", 799), ("bright", "BRIGHTNESS", 901)]
PLAY_KNOB_Y = 555
PLAY_R = 0.27
PLAY_KEYS = [("hold", "HOLD", (424, 527, 480, 583)), ("rec", "REC", (490, 527, 546, 583))]
PILOT = (555, 502)
TOWER = (1004, 8, 1272, 620)
T_TAB, T_ROW0, T_PITCH, T_CELL = 24, 50, 140, 134


def tower_box(c):
    x = TOWER[0] + 12 + 124 * c
    return (x, 20, x + 120, 610)


def tower_cell(c, r):
    x0, _, x1, _ = tower_box(c)
    return (x0 + 4, T_ROW0 + T_PITCH * r, x1 - 4, T_ROW0 + T_PITCH * r + T_CELL)


def tower_parts(cell):
    x0, y0, x1, y1 = cell
    return dict(name=((x0 + x1) / 2.0, y0 + 24), window=(x0 + 5, y0 + 44, x1 - 5, y0 + 90), gauge=(x0 + 7, y0 + 102, x1 - 7, y0 + 116))


def tower():
    return [(cap, tower_box(c), [(i, tower_cell(c, r)) for r, i in enumerate(ids)]) for c, (cap, ids) in enumerate(panel.pages["PLAY"])]
