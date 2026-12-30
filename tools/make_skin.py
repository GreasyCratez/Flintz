#!/usr/bin/env python3
"""Flintz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal (seven two-layer knobs, four keys, two footswitches) and its deck: a picture of one sine through the
          shapers and four Q-Link columns of four.
  LFO / ENV    the modulation depths (the pedal's two MAP views, all at once).
  MORE / DRONE the rest.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>] [--page NAME]
MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

import numpy as np
from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_overlay_data, menu_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

VALUE_COL = (246, 238, 216)
MENUS = ("Range", "Slot", "Knob View", "Env Style", "Gate Style", "Wave", "Mod To")   # the lists; other worded knobs stay knobs
BGC = "ff5e4330"                                       # the desk's brown, so a late picture never flashes grey
R = "%d %d %d %d"

PARAMS, P, CHOICES, BOOLS, DEFAULTS, TEXTS = [], {}, {}, [], {}, {}


def load_params(path):
    with open(path, encoding="utf-8") as f:
        for p in json.load(f)["params"]:
            n = p["name"]
            PARAMS.append(n)
            P[n] = p["index"]
            DEFAULTS[n] = p["default"]
            TEXTS[n] = (p.get("display", "") + (" " + p["label"] if p.get("label") else "")).strip()
            if n in MENUS:
                CHOICES[n] = p["choices"]
            elif p["kind"] == "bool":
                BOOLS.append(n)


def H(name):
    return "Parameter %d" % P[name]


def lfo(*n):
    return ["LFO " + s for s in n]


def env(*n):
    return ["Env " + s for s in n]


# page -> (tab name, F key, sub tab, headings, four Q-Link columns, panel title)
PAGES = (
    ("main", "PEDAL", 0, 0, ("FIRE", "FILTER", "MOVE", "OUT"),
     [["Gain", "Drive/Fold", "Low Cut", "Level"], ["Mode", "Cutoff", "Resonance", "Blend"],
      ["Rate", "Shape", "Attack", "Sens"], ["Output", "Slot", "Preset", "Engage"]], None),
    ("lfo", "LFO MAP", 1, 0, ("FILTER", "FIRE", "GATE AND FOLLOWER", "THE LFO"),
     [lfo("Cutoff", "Mode", "Reso", "Blend"), lfo("Gain", "Drive", "Level", "LowCut"),
      lfo("Gate", "Attack", "Sens", "Spin"), ["Rate", "Shape", "Range", "LFO Sync"]],
     ("LFO MAP", "How far the LFO swings each knob. Middle = not at all, right = up first, left = down first.")),
    ("env", "ENV MAP", 1, 1, ("FILTER", "FIRE", "MOVEMENT", "FOLLOWER"),
     [env("Cutoff", "Mode", "Reso", "Blend"), env("Gain", "Drive", "Level", "LowCut"),
      env("Gate", "Rate", "Shape", "Spin"), ["Attack", "Sens", "Env Style", "Low Keep"]],
     ("ENVELOPE MAP", "How far your playing pushes each knob. Middle = not at all.")),
    ("more", "MORE", 2, 0, ("MOTION", "GATE", "FACE", "KEYS"),
     [["Spin", "Range", "LFO Sync", "Env Style"], ["Gate", "Gate Style", "Gate Dry", "Auto Level"],
      ["Knob View", "Layer", "Low Keep", "Engage"], ["Slot", "Reset", "Clear LFO", "Clear Env"]],
     ("MORE", "The gate, the keys of the face, and three keys that put knobs back.")),
    ("drone", "DRONE", 2, 1, ("DRONE", "VOICE", "MOVE", ""),
     [["Drone", "Hold", "Note", "Drone Level"], ["Wave", "Width", "Bits", "Hard Sync"], ["Mod To", "Depth", "Ring"], []],
     ("DRONE", "One small voice through the same fire and filter. Off until you light it.")),
)

# words on the deck that differ from the parameter's name
LABEL = {"Drive/Fold": "DRIVE / FOLD", "Knob View": "FACE SHOWS", "Drone Level": "VOLUME", "LFO Sync": "SYNC", "LFO LowCut": "LOW CUT",
         "Env LowCut": "LOW CUT", "LFO Reso": "RESONANCE", "Env Reso": "RESONANCE", "LFO Drive": "DRIVE / FOLD", "Env Drive": "DRIVE / FOLD",
         "Clear LFO": "LFO MAP", "Clear Env": "ENV MAP", "Reset": "KNOBS", "Env Style": "FOLLOWER"}
# keys: the word unlit, the word lit
KEYS = {"Preset": ("OFF", "STORED"), "Engage": ("BYPASS", "ON"), "LFO Sync": ("FREE", "TEMPO"), "Gate Dry": ("WET ONLY", "DRY TOO"),
        "Auto Level": ("OFF", "ON"), "Layer": ("BLACK", "WHITE"), "Reset": ("RESET", "RESET"), "Clear LFO": ("CLEAR", "CLEAR"),
        "Clear Env": ("CLEAR", "CLEAR"), "Drone": ("OFF", "ON"), "Hold": ("FOLLOW", "HOLD"), "Hard Sync": ("OFF", "ON"), "Ring": ("OFF", "ON")}
MOMENTARY = ("Reset", "Clear LFO", "Clear Env")


def label_of(p):
    if p in LABEL:
        return LABEL[p]
    if p.startswith("LFO ") or p.startswith("Env "):
        return p[4:].upper()
    return p.upper()


# ------------------------------------------------------------------------------------------------------------------
# Widgets, in flat positions
# ------------------------------------------------------------------------------------------------------------------
def page_widgets(page):
    name, _, _, _, _, cols, _ = next(p for p in PAGES if p[0] == page)
    xs, ys = (F.COLS, F.ROWS) if page == "main" else (F.PCOLS, F.PROWS)
    wg = []
    if page == "main":
        for black, _, x, y, size in F.FACE:
            wg.append(dict(kind="knob", page=page, face=True, id="f " + black, param=black, cx=x, cy=y, wy=None, size=size, style="case"))
        white, red, green = (255, 250, 236), (255, 52, 40), (90, 235, 90)
        lamp = dict(off=(120, 92, 46))
        for lid, at, param, colors, more in (
                ("led lfo", "lfo", "Knob View", [red], dict(frames=3, order=(0, 1, 0))), ("led env", "env", "Knob View", [red], dict(frames=3, order=(0, 0, 1))),
                ("led range", "range", "Range", [green, (255, 176, 40)], dict(frames=3)), ("led layer", "layer", "Layer", [white], dict(frames=2)),
                ("led cut", "cut", "Layer", [white], dict(frames=2)), ("led reso", "reso", "Layer", [white], dict(frames=2)),
                ("led mode", "mode", "Layer", [white], dict(frames=2)), ("led preset", "preset", "Preset", [(70, 255, 90)], dict(frames=2)),
                ("led bypass", "bypass", "Engage", [(255, 60, 40)], dict(frames=2))):
            wg.append(dict(kind="led", page=page, face=True, id=lid, param=param, cx=F.LEDS[at][0], cy=F.LEDS[at][1], r=6.0 if at in ("cut", "reso", "mode") else 6.5,
                           strip=lid.replace(" ", "_") + ".png", glow_box=34, colors=colors, **lamp, **more))
        for p, x in (("Preset", F.FOOT_X[0]), ("Engage", F.FOOT_X[1])):
            wg.append(dict(kind="stomp", page=page, face=True, id="s " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))
    for c, col in enumerate(cols):
        for r, p in enumerate(col):
            x, y = xs[c], ys[r]
            wid = "%s %s" % (page, p)
            if p in KEYS:
                off, on = KEYS[p]
                slug = wid.replace(" ", "_").replace("/", "-").lower()
                wg.append(dict(kind="button", page=page, id=wid, param=p, cx=x, cy=y + 13, w=132, h=46, sizes=[20], text=off, text_on=on, lit=(232, 160, 50), ink=F.BONE,
                               ink_on=F.INK, off=slug + "_off.png", on=slug + "_on.png", pad=10, pad_y=10, pure=1.0, glow=.55, momentary=p in MOMENTARY,
                               label=label_of(p), label_at=(x, y - 27)))
            else:
                wg.append(dict(kind="knob", page=page, id=wid, param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 15, size=F.DECK_KNOB, style="deck", ww=F.WIN_W, wh=F.WIN_H,
                               label=label_of(p), label_at=(x + F.VX, y - 19), **(dict(overlay="menu overlay") if p in CHOICES else {})))
    return wg


def scene(page, folder):
    _, _, _, _, heads, _, title = next(p for p in PAGES if p[0] == page)
    F.build(page, page_widgets(page), heads, title).export(folder)


# ------------------------------------------------------------------------------------------------------------------
# The deck picture: one cycle of a sine through Gain and Drive / Fold (the engine's two shapers)
# ------------------------------------------------------------------------------------------------------------------
ZONES, GAINS = 5, 21
FOLD_END = 4.5 * math.pi


def shaped(gain, drive):
    ph = np.linspace(0, 1, 900)
    y = .28 * np.sin(2 * math.pi * ph) * 10 ** (2.4 * gain)

    def soft(x):
        a = np.abs(x)
        return np.sign(x) * np.where(a > 1.5, 1.0, np.where(a > .5, a - (a - .5) ** 2 * .5, a))
    bias = .18 * gain
    cl = soft(y + bias) - soft(np.array(bias))
    a = np.abs(y)
    fo = np.sign(y) * np.where(a < FOLD_END, np.sin(np.minimum(a, FOLD_END)), 1.0)
    return ph, cl + drive * (fo - cl)


def scope_box(ch):
    x, y, w, h = F.DIAL
    a, b = ch.at(x + 200, y + 7), ch.at(x + w - 200, y + h - 7)
    return [int(round(a[0])), int(round(a[1])), int(round(b[0] - a[0])), int(round(b[1] - a[1]))]


def scope_strip(box, drive):
    w, h = box[2:]
    strip = Image.new("RGBA", (w, h * GAINS), (0, 0, 0, 0))
    for g in range(GAINS):
        ph, y = shaped(g / (GAINS - 1), drive)
        im = Image.new("RGBA", (w * 3, h * 3), (232, 166, 56, 0))
        d = ImageDraw.Draw(im)
        d.line([(0, h * 1.5), (w * 3, h * 1.5)], fill=(96, 84, 64, 255), width=3)
        pts = [(4 + p * (w * 3 - 8), h * 1.5 - v / 1.15 * (h * 1.5 - 6)) for p, v in zip(ph, y)]
        d.line(pts, fill=(232, 166, 56, 70), width=16, joint="curve")
        d.line(pts, fill=(255, 208, 110, 255), width=7, joint="curve")
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, g * h))
    return strip


def scope_words(bg, ch):
    """The words beside the picture: fixed, printed on the glass."""
    d = ImageDraw.Draw(bg)
    x, y, w, h = F.DIAL
    f, g = ImageFont.truetype(F.BOLD, 22), ImageFont.truetype(F.SEMI, 18)
    for at, top, under in ((x + 100, "ONE SINE", "what Gain and Drive / Fold do"), (x + w - 100, "NEXT", "the filter, then Level")):
        px, py = ch.at(at, y + h / 2)
        d.text((px, py - 12), top, font=f, fill=(236, 182, 82, 255), anchor="mm")
        d.text((px, py + 16), under, font=g, fill=(200, 192, 172, 255), anchor="mm")


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def when(param, idx, n):
    return "IndexedEnabling/%d/%d/%s" % (idx, n, H(param))


def face_variants(base):
    """One knob position, six meanings: (layer, view) -> parameter. None = that target cannot be mapped by that source."""
    lfo_of = {"Mode": "LFO Mode", "Blend": "LFO Blend", "Cutoff": "LFO Cutoff", "Spin": "LFO Spin", "Resonance": "LFO Reso", "Gate": "LFO Gate", "Gain": "LFO Gain",
              "Level": "LFO Level", "Attack": "LFO Attack", "Sens": "LFO Sens", "Drive/Fold": "LFO Drive", "Low Cut": "LFO LowCut"}
    env_of = {"Mode": "Env Mode", "Blend": "Env Blend", "Cutoff": "Env Cutoff", "Spin": "Env Spin", "Resonance": "Env Reso", "Gate": "Env Gate", "Gain": "Env Gain",
              "Level": "Env Level", "Rate": "Env Rate", "Shape": "Env Shape", "Drive/Fold": "Env Drive", "Low Cut": "Env LowCut"}
    out = []
    for black, white, _, _, _ in F.FACE:
        w = base["f " + black]
        for layer, p in enumerate((black, white)):
            for view, target in enumerate((p, lfo_of.get(p), env_of.get(p))):
                if target is None:
                    continue
                v = dict(w, id="f %s %d%d" % (black, layer, view), param=target, layer=layer, view=view)
                if view:
                    v["strip"] = "map_%d.png" % w["size"]
                out.append(v)
    return out


def map_strip(ch, baked_id, size):
    """The pointer of a depth knob: red left of the middle, white in it, green right of it."""
    opt = dict(width=5.6, r0=.12, bar=True, edge=(2, 4, 4, 190))
    red, green, mid = (ch.pointer_strip("case", size, color=c, **opt) for c in ((255, 66, 52), (84, 224, 92), (246, 248, 246)))
    n = 127
    out = red.copy()
    h = out.height // n
    for k in range(63, n):
        src = mid if k == 63 else green
        out.paste(src.crop((0, k * h, out.width, (k + 1) * h)), (0, k * h))
    return out


def next_buttons(ch):
    """The four face keys. A key that steps: one touch area per present value, each picking the next one."""
    out = []
    for key, param, steps in (("lfo", "Knob View", {0: 1, 1: 0, 2: 1}), ("env", "Knob View", {0: 2, 1: 2, 2: 0}),
                              ("range", "Range", {0: 1, 1: 2, 2: 0}), ("layer", "Layer", {0: 1, 1: 0})):
        x, y = F.BUTTONS[key]
        for i, to in steps.items():
            out.append(dict(name="%s next %d" % (key, i), param=param, idx=i, to=to, n=len(steps), box=ch.rect(x - 27, y - 27, 54, 54)))
    return out


def no_repeats(definitions, names):
    for what, got in (("component definition", definitions), ("control", names)):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))


def build_tui(pages, scope):
    defs = [("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)),
            ("menu overlay", overlay_component("MenuOverlay", menu_overlay_data(), BGC))]
    tabs, all_names, all_rects = [], [], {}
    for name, tab, fkey, sub, _, cols, _ in PAGES:
        wg, ch = pages[name]["widgets"], pages[name]["ch"]
        children = []
        if name == "main":
            for z in range(ZONES):
                children.append(entry("sine %d" % z, "Image", film_image("sine_%d.png" % z, GAINS), R % tuple(scope), "No", "Hide", "Always",
                                      remap=[("Data", H("Gain"))], invalidating=["RangedEnabling/%d/%d/%d/%s" % (z, z, ZONES, H("Drive/Fold"))]))
        plain = [w for w in wg if not w.get("variant")]
        defs.extend(skin.defs([w for w in wg if w["kind"] == "knob"], VALUE_COL, height=25.0).items())
        order = {"led": 0, "knob": 1, "button": 3, "stomp": 4}
        for w in sorted(plain, key=lambda w_: order[w_["kind"]]):
            children.append(skin.entry_for(w, H, [("Data", H(w["param"]))]))
        for w in wg:
            if w.get("variant"):
                children.append(entry(w["id"], "cell " + w["id"], obj(("version", 1), ("handleName", "Data")), R % tuple(w["cell"]), "Yes", "Hide", "Always",
                                      remap=[("Data", H(w["param"]))], invalidating=[when("Layer", w["layer"], 2), when("Knob View", w["view"], 3)]))
        if name == "main":
            for b in next_buttons(ch):
                children.append(entry(b["name"], "Button", button_data("clear.png", "clear.png", b["to"], b["n"]), R % tuple(b["box"]), "No", "Hide", "Always",
                                      remap=[("Data", H(b["param"]))], invalidating=[when(b["param"], b["idx"], b["n"])]))
        deck = [w for w in plain if not w.get("face")]
        rects = [skin.qrect(deck, c, pad=2, ch=ch) for c in cols if c]
        all_rects[name] = rects
        all_names += [dict(dict(c)["componentData"])["name"] for c in children]
        tabs.append(obj(("version", 1), ("tabName", tab), ("fnKeyIndex", fkey), ("fnKeySubIndex", sub),
                        ("componentDefinition", component_definition([], children, BGC, bg_image="bg_%s.png" % name)), ("qlinkBoundsData", rects)))
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 3), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff120f0c", bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    all_names += [dict(dict(c)["componentData"])["name"] for c in bchildren]
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    no_repeats([k for k, _ in defs], all_names)
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page)), all_rects


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", fkey + 1), ("SubTab", sub + 1), ("Bank Direction", "Column"), ("Q-Links", qmap(cols))) for _, _, fkey, sub, _, cols, _ in PAGES]
    entries.append(obj(("Tab", 4), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC)))))
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(PAGES[0][5])))


# ------------------------------------------------------------------------------------------------------------------
def render_preview(name, pages, assets, scope, rects=(), demo=None):
    wg, bg = pages[name]["widgets"], pages[name]["bg"]
    demo = demo or {}
    values = dict(DEFAULTS, **demo)
    norm = lambda p: float(values[p])  # noqa: E731
    layer, view = int(round(norm("Layer"))), int(round(norm("Knob View") * 2))
    im = bg.convert("RGBA")
    if name == "main":
        z = int(round(norm("Drive/Fold") * (ZONES - 1)))
        im.alpha_composite(stomp3d.frame(assets["sine_%d.png" % z], int(round(norm("Gain") * (GAINS - 1))), GAINS), tuple(scope[:2]))
    order = {"led": 0, "knob": 1, "button": 3, "stomp": 4}
    for w in sorted(wg, key=lambda w_: order[w_["kind"]]):
        if w.get("face") and w["kind"] == "knob" and not w.get("variant"):
            continue
        if w.get("variant") and (w["layer"], w["view"]) != (layer, view):
            continue
        skin.preview(im, w, assets, norm, TEXTS.get(w["param"], ""), ImageFont.truetype(F.SEMI, 21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(90, 200, 255, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write one 3D scene for tools/stomp3d/bake.py into this folder")
    ap.add_argument("--page", default="", help="with --scene: lfo, env, more or drone (default: the pedal page)")
    a = ap.parse_args()
    load_params(a.params)
    if a.scene:
        scene(a.page or "main", a.scene)
        return
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    line = dict(color=(246, 248, 246), edge=(2, 4, 4, 190), bar=True)
    pointers = {"case": dict(line, width=5.6, r0=.12), "deck": dict(line, width=5.2, r0=.12)}
    pages = {}
    for name, *_ in PAGES:
        ch = stomp3d.Chassis(os.path.join(HERE, "chassis" + ("" if name == "main" else "_" + name)))
        wg = skin.place(ch, page_widgets(name))
        bg = ch.background()
        if name == "main":
            base = {w["id"]: w for w in wg if w.get("face") and w["kind"] == "knob"}
            variants = face_variants(base)
            for v in variants:
                v["variant"] = True
            for size in sorted({w["size"] for w in base.values()}):
                save("map_%d.png" % size, map_strip(ch, None, size))
            skin.save_parts(ch, wg, save, pointers, F.SEMI)          # the baked parts (the plain face knobs: the pointer strips)
            wg = [w for w in wg if not (w.get("face") and w["kind"] == "knob")] + variants
            scope = scope_box(ch)
            for z in range(ZONES):
                save("sine_%d.png" % z, scope_strip(scope, z / (ZONES - 1)))
            scope_words(bg, ch)
        else:
            skin.save_parts(ch, wg, save, pointers, F.SEMI)
        bg.convert("RGB").save(os.path.join(a.out, "bg_%s.png" % name), optimize=True)
        pages[name] = dict(widgets=wg, ch=ch, bg=bg)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    tui, rects = build_tui(pages, scope)
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        white = {"Layer": 1, "Spin": .5, "Gate": .2, "Level": .5, "Shape": .6, "Sens": .7, "Low Cut": .3, "Blend": .5, "Gain": .8, "Drive/Fold": 1}
        shots = [("PEDAL (clean)", "main", (), None), ("PEDAL (Q-Links)", "main", rects["main"], None), ("PEDAL (white layer)", "main", (), white),
                 ("PEDAL (LFO map view)", "main", (), {"Knob View": .5, "LFO Cutoff": .8, "LFO Mode": .2, "Range": .5, "Preset": 1})]
        shots += [(tab, name, rects[name], None) for name, tab, *_ in PAGES if name != "main"]
        for title, name, frames, demo in shots:
            render_preview(name, pages, assets, scope, frames, demo).convert("RGB").save(os.path.join(a.preview, "Flintz - %s.png" % title))
        bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO).convert("RGB").save(os.path.join(a.preview, "Flintz - BENT.png"))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
