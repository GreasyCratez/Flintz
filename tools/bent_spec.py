"""bent_spec.py - Flintz's BENT page (drawn by tools/bent_board.py, the family's shared board).

The board is the fire and the filter from above. The bends:
  FOLD DEAD  one stage of the folder stops turning
  SAG        the supply gives way under load
  CAPS       the filter's two capacitors swapped for odd ones
  LFO LEAK   the LFO bleeds into the output
  ENV FLIP   the follower works backwards
  LATCH      an op-amp sticks to the rail
  CROSS      each side leaks into the other's input
  BEND       the toggle that switches all of it in (down = the stock pedal)
Tinder-olive solder mask, a cricket striking a match in the copper, REV GC-181.

Q-Links in COLUMNS (the house direction): the shared bent_board.py draws two rows of four panels, so this file registers
a two-column layout at run time (as other plugins of the family do); bent_board.py stays byte-identical.
"""
from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["tinder"] = dict(sub=(30, 27, 10), pour=(88, 76, 26), hi=(106, 92, 34), hi2=(140, 120, 46), hatch=(132, 114, 44),
                          panel=(19, 17, 7), line=(240, 230, 196), dim=(224, 212, 170), edge=(20, 17, 4), bevel=(128, 110, 46))

# ---- the cricket with its match ------------------------------------------------------------------------------------
_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "cricket":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    line = lambda pts, w: d.line([at(*p) for p in pts], fill=255, width=int(bb.P(w * s)), joint="curve")  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    poly([(50, 72), (78, 58), (122, 70), (140, 92), (112, 98), (68, 94)])                  # body and folded wing
    for k in (84, 98, 112):
        d.line([at(k, 66), at(k + 16, 92)], fill=0, width=int(bb.P(1.6)))
    oval(46, 62, 19, 20)                                                                   # head
    oval(40, 56, 6, 7, 0)
    oval(42, 57, 2.6, 3)
    line([(42, 44), (30, 16), (2, 8)], 2.6)                                                # feelers
    line([(52, 43), (60, 12), (90, 0)], 2.6)
    line([(92, 84), (124, 36), (146, 108), (158, 112)], 7)                                 # the long back leg
    line([(74, 92), (70, 116), (56, 120)], 5)
    line([(58, 88), (40, 108), (26, 108)], 5)
    line([(52, 80), (26, 84), (14, 76)], 5)                                                # the arm with the match
    line([(14, 76), (-18, 46)], 4.5)                                                       # the match
    oval(-21, 43, 7, 8)
    for pts in ([(-22, 30), (-34, 8), (-18, 16), (-14, -4), (-8, 18), (-10, 32)],):        # its flame
        poly(pts)
    for a, b in (((-36, 40), (-50, 38)), ((-34, 54), (-46, 62)), ((-4, 40), (8, 32))):     # sparks
        line([a, b], 3)
    line([(-40, 76), (30, 112)], 3)                                                        # the striking strip
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)
ROW_Y = (44, 186, 328, 470)


def _slot_box(row, col):
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


def parts(d, lyr):
    _ = lyr
    bb.dip(d, 520, 150, 14, 150, 44, ("FOLDER", "x 4"), socket=False, print_size=15)
    bb.dip(d, 760, 150, 8, 100, 40, ("FILTER", "OTA"), socket=False, print_size=14)
    bb.dip(d, 700, 450, 8, 108, 40, ("ENV", "FOLLOW"), socket=False, print_size=14)
    bb.electrolytic(d, 448, 300, 30, "SUPPLY")
    bb.film_box(d, 830, 270, 58, 28, "C1")
    bb.film_box(d, 830, 320, 58, 28, "C2")
    bb.glass_diode(d, 462, 440, (206, 110, 44), (30, 30, 30))
    bb.glass_diode(d, 462, 470, (206, 110, 44), (30, 30, 30))
    bb.trimpot(d, 830, 520, 28, 65)
    bb.silk_text(d, (830, 556), "LATCH", 13, anchor="mm")
    bb.ceramic(d, 462, 530, 13, "10n")


SPEC = dict(
    mask="tinder",
    title="FLINTZ",
    rev="REV GC-181",
    mascot=("cricket", 590, 262, 0.95),
    seed=181,
    top=[
        dict(kind="knob", param="Fold Dead", name="Fold Dead", pad_dx=LPAD, to=(445, 150), path=[lpad(0), (360, lpad(0)[1]), (385, 150), (445, 150)]),
        dict(kind="knob", param="Sag", name="Sag", pad_dx=LPAD, to=(418, 300), path=[lpad(1), (364, lpad(1)[1]), (380, 300), (418, 300)]),
        dict(kind="knob", param="Caps", name="Caps", pad_dx=LPAD, to=(430, 440), path=[lpad(2), (366, lpad(2)[1]), (380, 440), (430, 440)]),
        dict(kind="knob", param="LFO Leak", name="LFO Leak", pad_dx=LPAD, to=(449, 530), path=[lpad(3), (366, lpad(3)[1]), (400, 530), (449, 530)]),
    ],
    bottom=[
        dict(kind="knob", param="Env Flip", name="Env Flip", pad_dx=RPAD, to=(810, 150), path=[rpad(0), (880, rpad(0)[1]), (850, 150), (810, 150)]),
        dict(kind="knob", param="Latch", name="Latch", pad_dx=RPAD, to=(860, 270), path=[rpad(1), (916, rpad(1)[1]), (900, 270), (860, 270)]),
        dict(kind="knob", param="Cross", name="Cross", pad_dx=RPAD, to=(860, 320), path=[rpad(2), (920, rpad(2)[1]), (896, 320), (860, 320)]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(595, 150), (710, 150)],
        [(520, 172), (520, 262), (560, 300)],
        [(760, 170), (760, 230), (801, 270)],
        [(490, 440), (560, 450), (646, 450)],
        [(754, 450), (800, 490), (830, 492)],
        [(448, 330), (448, 380), (520, 450)],
    ],
    vias=[(560, 300), (520, 450)],
    parts=parts,
    tape=[],
    wires=[((520, 128), (600, 80), (720, 80), (760, 130), (236, 236, 236))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 50, 5),
    notes=[
        (398, 92, "one fold gone", 18, -3),
        (350, 250, "starving", 19, -3),
        (396, 396, "odd caps", 18, -2),
        (420, 562, "it bleeds", 19, -3),
        (866, 100, "backwards", 18, -3),
        (862, 236, "sticks!", 18, -3),
        (838, 376, "sides touch", 17, -3),
    ],
    arrows=[],
    skulls=[(590, 530, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(668, 506),
    legend=(574, 566),
)

PRODUCT = "Flintz"
TABS = ["PEDAL", "LFO MAP", "MORE", "BENT"]
ACTIVE = 3
DEMO = {"Fold Dead": (0.35, "35 %"), "Sag": (0.5, "50 %"), "Caps": (0.15, "15 %"), "LFO Leak": (0.0, "0 %"),
        "Env Flip": (0.6, "60 %"), "Latch": (0.45, "45 %"), "Cross": (0.2, "20 %"), "Bend": (1, "")}
