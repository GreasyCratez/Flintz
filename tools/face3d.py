"""Flintz's 3D pages as stomp3d scenes, in flat page positions: the saffron pedal with its charcoal deck (page "main"),
and one charcoal panel each for "lfo", "env", "more" and "drone". make_skin.py --scene exports them,
tools/stomp3d/bake.py [--page=NAME] bakes tools/chassis[_NAME]/.
The face keeps the places and colours of the pedal it is a study of; words, art and letterforms are our own.
MIT, (c) 2026 GreasyCratez.
"""
import math
import os
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
sys.path.insert(0, os.path.join(HERE, "stomp3d"))
import stomp3d  # noqa: E402
import gc_mark  # noqa: E402
import skin     # noqa: E402

SEMI = os.path.join(HERE, "fonts", "BarlowSemiCondensed-SemiBold.ttf")
BOLD = os.path.join(HERE, "fonts", "TitilliumWeb-Bold.ttf")

# ---- paint -------------------------------------------------------------------------------------------------------
SAFFRON = (222, 160, 50)
INK = (20, 16, 12)
WHITE = (250, 247, 238)
CAPSULE = (104, 98, 90)             # the grey under the white print
CHAR = (50, 45, 39)                 # the deck
BONE = (240, 234, 218)
SAND = (236, 182, 82)               # headings: the pedal's colour, lifted
RULE = (92, 82, 66)
GLASS = (10, 9, 8)

# ---- the pedal ---------------------------------------------------------------------------------------------------
PEDAL = (32, 12, 364, 604)
# face knobs: black-print parameter, white-print parameter, x, y, size
FACE = (("Mode", "Blend", 214, 74, 58), ("Cutoff", "Spin", 94, 127, 62), ("Resonance", "Gate", 335, 127, 62),
        ("Gain", "Level", 214, 198, 84), ("Rate", "Shape", 94, 272, 62), ("Attack", "Sens", 335, 272, 62),
        ("Drive/Fold", "Low Cut", 214, 334, 62))
BUTTONS = dict(lfo=(94, 392), range=(152, 392), layer=(276, 392), env=(335, 392))
BUTTON_D = 30
LEDS = dict(lfo=(94, 362), range=(152, 362), layer=(276, 362), env=(335, 362), cut=(94, 80), reso=(335, 80), mode=(214, 126),
            preset=(94, 503), bypass=(335, 503))
FOOT_X, FOOT_Y, FOOT_D = (94, 335), 569, 62
MARK = (214, 570, 96)
WORD_Y = 479

# ---- the deck ----------------------------------------------------------------------------------------------------
DECK = (420, 12, 840, 604)
COLS = (525, 735, 945, 1155)
ROWS = (215, 321, 427, 533)
HEAD_Y = 153
DIAL = (440, 32, 800, 94)
# ---- the four panel pages ----------------------------------------------------------------------------------------
PANEL = (30, 12, 1220, 604)
PCOLS = (182, 488, 794, 1100)
PROWS = (205, 312, 419, 526)
PHEAD_Y = 140

DECK_KNOB = 56
KX, VX = -53, 36                    # knob and value, from the column's centre
WIN_W, WIN_H = 96, 29


def styles():
    face = dict(shape="dome", skirt=(17, 17, 18), cap_color=(232, 229, 220), rough=.42, coat=.22, flutes=0, cap=.64, height=.30)
    deck = dict(shape="dome", skirt=(17, 17, 18), cap_color=(228, 224, 214), rough=.46, coat=.18, flutes=40, cap=.66, height=.23)
    return {"case": face, "deck": deck}


def _capsule(pr, x, y, w, h=18, r=9):
    pr.d.rounded_rectangle([x - w / 2, y - h / 2, x + w / 2, y + h / 2], radius=r, fill=CAPSULE + (255,))


def _white(pr, xy, s, size, w):
    """A word of the second layer: white on its own grey capsule."""
    _capsule(pr, xy[0], xy[1], w, size + 1)
    pr.text(xy, s, SEMI, size, WHITE, track=.8)


def _wave(pr, x, y, kind):
    """The six LFO shapes, small."""
    d, c = pr.d, WHITE + (255,)
    pr.d.ellipse([x - 11, y - 11, x + 11, y + 11], fill=CAPSULE + (255,))
    if kind == 0:
        pts = [(x - 8 + i, y - 5 * math.sin(i / 16 * 2 * math.pi)) for i in range(17)]
    elif kind == 1:
        pts = [(x - 8, y), (x - 4, y - 5), (x + 4, y + 5), (x + 8, y)]
    elif kind == 2:
        pts = [(x - 7, y + 4), (x + 4, y - 5), (x + 4, y + 4)]
    elif kind == 3:
        pts = [(x - 8, y + 4), (x - 4, y + 4), (x - 4, y - 4), (x + 3, y - 4), (x + 3, y + 4), (x + 8, y + 4)]
    elif kind == 4:
        pts = [(x - 8, y + 2), (x - 4, y + 2), (x - 4, y - 5), (x, y - 5), (x, y + 5), (x + 4, y + 5), (x + 4, y - 1), (x + 8, y - 1)]
    else:
        pts = [(x - 8, y + 3), (x - 3, y - 5), (x + 1, y + 5), (x + 5, y - 1), (x + 8, y + 1)]
    d.line(pts, fill=c, width=2, joint="curve")
    pr.note("wave %d" % kind, (x - 8, y - 6, x + 8, y + 6), None, WHITE)


def _flint_art(pr):
    """Our own picture: a steel striker hits a flint, the sparks fly over the name and land as a waveform."""
    d = pr.d
    y = WORD_Y
    # the steel: a C-shaped striker
    d.line([(74, y - 18), (60, y - 16), (52, y - 4), (54, y + 9), (64, y + 16), (78, y + 14)], fill=INK + (255,), width=7, joint="curve")
    d.ellipse([71, y - 22, 79, y - 14], fill=INK + (255,))
    d.ellipse([74, y + 10, 82, y + 18], fill=INK + (255,))
    # the flint: a knapped stone with white facets
    d.polygon([(80, y - 3), (96, y - 16), (114, y - 8), (112, y + 10), (94, y + 15)], fill=INK + (255,))
    for a, b in (((80, y - 3), (98, y - 1)), ((98, y - 1), (96, y - 16)), ((98, y - 1), (112, y + 10))):
        d.line([a, b], fill=WHITE + (255,), width=1)
    # sparks: short bright strokes leaving the strike point
    for ang, r0, r1 in ((-100, 8, 17), (-70, 11, 18), (-45, 9, 15), (-135, 9, 15), (-20, 8, 13)):
        a = math.radians(ang)
        d.line([(84 + r0 * math.cos(a), y - 9 + r0 * math.sin(a)), (84 + r1 * math.cos(a), y - 9 + r1 * math.sin(a))], fill=WHITE + (255,), width=3)
    # they arc over the name and settle into a wave
    for i in range(14):
        t = i / 13
        px, py = 122 + 180 * t, y - 26 - 9 * math.sin(math.pi * t) + 26 * t ** 4
        r = 2.6 - 1.4 * t
        d.ellipse([px - r, py - r, px + r, py + r], fill=WHITE + (255,))
    pts = [(302 + i, y - 1 - 15 * math.sin(i / 34 * 2 * math.pi) * (.55 + .45 * i / 68)) for i in range(0, 69, 2)]
    d.line([(p, q + 2) for p, q in pts], fill=INK + (255,), width=4, joint="curve")
    d.line(pts, fill=WHITE + (255,), width=3, joint="curve")
    size = 52
    pr.text((214 + 2, y + 3), "flintz", BOLD, size, INK, track=.5, check=False)
    pr.text((214, y + 1), "flintz", BOLD, size, WHITE, track=.5, check=False)
    pr.note("flintz", (156, y - 18, 272, y + 18), None, INK, wide=True)


def _pedal(sc):
    pr = sc.print
    d = pr.d
    for x, label in ((94, 0), (335, 1)):                                        # the grey capsules under the two MAP keys
        d.rounded_rectangle([x - 33, 325, x + 33, 430], radius=16, fill=CAPSULE + (255,))
    plain = dict(track=.8, bold=.2)
    pr.text((174, 125), "MODE", SEMI, 18, INK, **plain)
    _white(pr, (259, 125), "BLEND", 18, 54)
    for x, a, b, w in ((94, "CUTOFF", "SPIN", 46), (335, "RESONANCE", "GATE", 50)):
        pr.text((x, 174), a, SEMI, 18, INK, **plain)
        _white(pr, (x, 194), b, 18, w)
    pr.text((175, 256), "GAIN", SEMI, 18, INK, **plain)
    _white(pr, (256, 256), "LEVEL", 18, 52)
    for x, a, b in ((94, "RATE", "SHAPE"), (335, "ATTACK", "SENS")):
        pr.text((x, 316), a, SEMI, 18, INK, **plain)
        pr.text((x, 337), b, SEMI, 18, WHITE, track=.8)
    _white(pr, (214, 283), "LOW CUT", 17.5, 70)
    pr.text((167, 326), "DRIVE", SEMI, 18, INK, angle=90, **plain)
    pr.text((262, 326), "FOLD", SEMI, 18, INK, angle=90, **plain)
    for key, x in (("MAP", 94), ("MAP", 335)):
        pr.text((x, 418), key, SEMI, 17.5, WHITE, track=.8)
    pr.text((152, 419), "RANGE", SEMI, 17.5, INK, **plain)
    pr.text((276, 419), "LAYER", SEMI, 17.5, INK, **plain)
    pr.text((94, 442), "LFO", SEMI, 18, INK, **plain)
    pr.text((335, 442), "ENV", SEMI, 18, INK, **plain)
    for x, t in ((FOOT_X[0], "PRESET"), (FOOT_X[1], "BYPASS")):
        pr.text((x, 523), t, SEMI, 18, INK, **plain)
    for i, (dx, dy) in enumerate(((-37, 22), (-43, -4), (-24, -40), (24, -40), (43, -4), (37, 22))):
        _wave(pr, 94 + dx, 272 + dy, i)
    # the filter shapes round Mode
    for x, y, pts in ((162, 92, [(-12, 7), (-5, -5), (12, -5)]), (214, 30, [(-12, 6), (-4, 4), (0, -7), (4, 4), (12, 6)]), (266, 92, [(-12, -5), (5, -5), (12, 7)])):
        d.line([(x + a, y + b) for a, b in pts], fill=INK + (255,), width=3, joint="curve")
        pr.note("filter %d" % x, (x - 12, y - 7, x + 12, y + 7), None, INK)
    _flint_art(pr)
    pr.mark(gc_mark, *MARK, INK)


def _labels(sc, widgets, heads, cols, head_y, rule_bottom=592):
    pr = sc.print
    for x, t in zip(cols, heads):
        if t:
            pr.text((x, head_y), t, BOLD, 20, SAND, track=2.4)
    for a, b in zip(cols, cols[1:]):
        pr.d.line([((a + b) / 2, head_y - 10), ((a + b) / 2, rule_bottom)], fill=RULE, width=1.2)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, BONE, track=.8)


def build(page, widgets, heads, title=""):
    if page == "main":
        sc = stomp3d.Scene(
            slabs=[dict(id="pedal", rect=list(PEDAL), height=.86, radius=22, color=SAFFRON, finish="powder", bevel=.07, jacks=((-1, 270), (-1, 402), (1, 270), (1, 402))),
                   dict(id="deck", rect=list(DECK), height=.40, radius=16, color=CHAR, finish="powder", bevel=.07)],
            styles=styles(), camera=dict(zoom=.985, sy=-.010))
        _pedal(sc)
        _labels(sc, [w for w in widgets if w.get("page") == "main" and not w.get("face")], heads, COLS, HEAD_Y)
        x, y, w, h = DIAL
        sc.screen(x + w / 2, y + h / 2, w, h, (96, 88, 74), bezel=5, height=.05, metal=.8, rough=.35, radius=9)
        sc.print.d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS + (255,))
        for key, (bx, by) in BUTTONS.items():
            sc.push("key " + key, bx, by, BUTTON_D, black=key != "layer")
    else:
        sc = stomp3d.Scene(slabs=[dict(id="panel", rect=list(PANEL), height=.40, radius=18, color=CHAR, finish="powder", bevel=.07)],
                           styles=styles(), camera=dict(zoom=.985, sy=-.010))
        _labels(sc, widgets, heads, PCOLS, PHEAD_Y, 580)
        sc.print.text((640, 58), title[0], BOLD, 30, SAND, track=3)
        sc.print.text((640, 96), title[1], SEMI, 21, BONE, track=.8)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(92, 84, 70), key=(40, 37, 33))
    return sc
