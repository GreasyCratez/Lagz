#!/usr/bin/env python3
"""Lagz skin: writes the Plugin Skins folder (TUI.json, Q-Links.json, every PNG) from code, plus screen previews.

  PEDAL   the pedal (nine fluted knobs, four toggles that step on a tap, two footswitches) and its deck: a picture of the
          chosen programme, Low Cut, Level and four Q-Link columns of four.
  BENT    the circuit-bent board (tools/bent_board.py + tools/bent_spec.py), two Q-Link columns.

Usage:  make_skin.py <build/params.json> <out skins dir> [--preview <dir>] [--scene <dir>]
The parameter list comes from the plugin (host_sim dump). MIT, (c) 2026 GreasyCratez.
"""
import argparse
import json
import math
import os
import shutil
import sys

from PIL import Image, ImageDraw, ImageFont

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, os.path.join(os.environ.get("MPC_SDK") or os.path.join(HERE, "..", "..", ".."), "tools"))
from gen_ui import (Obj, obj, dump_json, entry, component_definition, button_data, knob_filmstrip_data, knob_overlay_data, overlay_component)  # noqa: E402
import bent_board  # noqa: E402
import bent_spec  # noqa: E402
import face3d as F  # noqa: E402
import stomp3d     # noqa: E402
import skin        # noqa: E402

CHASSIS = os.path.join(HERE, "chassis")
CH = None
VALUE_COL = (236, 244, 248)
SS = 4
PARAMS, P, CHOICES, BOOLS, DEMO, DEMO_TEXT = [], {}, {}, [], {}, {}

# the Q-Link columns of the PEDAL page, top to bottom
COLUMNS = [["Prog", "Clock", "P1", "P2"], ["Loop", "Feed", "Tone", "Mix"], ["Mod", "Volume", "Left", "Hold"], ["Stereo", "Duck", "Lock", "Engage"]]
DEMO2 = {"Level": .7, "Mod": .7, "Clock": .2, "Volume": .62, "P1": .75, "P2": .2, "Mix": .65, "Loop": .75, "Feed": .5, "Tone": .25, "Prog": 0, "Left": 1, "Bypass Mode": 1,
         "Hold": 1, "Engage": 0, "Lock": 1, "Stereo": .8, "Duck": .3, "Low Cut": .4, "Bend": 1}
DEMO2_TEXT = {"Level": "+1.2 dB", "Mod": "70 %", "Clock": "16.8 kHz", "Volume": "+3.8 dB", "P1": "Fwd 50 %", "P2": "Stretch 60", "Mix": "65 %", "Loop": "Forever", "Feed": "50 %",
              "Tone": "25 %", "Stereo": "80 %", "Duck": "30 %", "Low Cut": "88 Hz"}


def load_params(path):
    with open(path, encoding="utf-8") as f:
        for p in json.load(f)["params"]:
            n = p["name"]
            P[n] = len(PARAMS)
            PARAMS.append(n)
            DEMO[n] = p["default"]
            DEMO_TEXT[n] = p["display"]
            if p["kind"] == "choice":
                CHOICES[n] = p["choices"]
            elif p["kind"] == "bool":
                BOOLS.append(n)


def H(name):
    return "Parameter %d" % P[name]


def font(size):
    return ImageFont.truetype(F.SEMI, size)


# ------------------------------------------------------------------------------------------------------------------
# The live pictures: the chosen word on each toggle's panel, and the deck's drawing of what the programme does
# ------------------------------------------------------------------------------------------------------------------
def rect(x, y, w, h):
    return CH.rect(x, y, w, h)


def word_strip(name, x, wys, words):
    """The three words of a toggle panel as one film strip: frame k = word k in a pale pill. LEFT's first word keeps its box."""
    y0, y1 = wys[0] - 11, wys[-1] + 11
    box = rect(x - F.PANEL_W / 2 + 2, y0, F.PANEL_W - 4, y1 - y0)
    w, h = box[2:]
    strip = Image.new("RGBA", (w, h * 3), F.PANEL + (0,))
    for k in range(3):
        im = Image.new("RGBA", (w * SS, h * SS), F.PANEL + (0,))
        d = ImageDraw.Draw(im)
        for i, t in enumerate(words):
            cy = CH.at(x, wys[i])[1] - box[1]
            on = i == k
            if on:
                d.rounded_rectangle([4 * SS, (cy - 9) * SS, (w - 4) * SS, (cy + 9) * SS], radius=5 * SS, fill=F.WHITE + (255,))
            elif name == "Left" and i == 0:
                d.rounded_rectangle([8 * SS, (cy - 10) * SS, (w - 8) * SS, (cy + 10) * SS], radius=2 * SS, outline=F.WHITE + (255,), width=int(1.3 * SS))
            f = ImageFont.truetype(F.THIN, int(19 * SS))
            tw = stomp3d.text_width(F.THIN, int(18.5 * SS), t, .6 * SS)
            cx = w * SS / 2 - tw / 2
            for c in t:
                d.text((cx, (cy + 18.5 * .35) * SS), c, font=f, fill=(F.PANEL if on else F.WHITE) + (255,), anchor="ls")
                cx += f.getlength(c) + .6 * SS
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, k * h))
    return strip, box


PIC_FRAMES = 33


def picture(prog):
    """The deck's picture for one programme, following P1: grains in the memory, the tap shape, or the tape's speed."""
    x, y, w, h = F.DIAL
    box = rect(x + 8, y + 8, w - 16, h - 16)
    w, h = box[2:]
    strip = Image.new("RGBA", (w, h * PIC_FRAMES), (8, 14, 20, 0))
    amber, pink, pale, dim = (232, 194, 56, 255), (244, 130, 176, 255), (222, 236, 244, 255), (72, 110, 138, 255)
    for k in range(PIC_FRAMES):
        v = k / (PIC_FRAMES - 1)
        im = Image.new("RGBA", (w * 2, h * 2), (8, 14, 20, 0))
        d = ImageDraw.Draw(im)
        W, Hh = w * 2, h * 2
        if prog == 1:                                                   # the taps: fading out .. flat .. fading in
            a = min(1, abs(v - .5) * 2.1)
            d.line([(4, Hh - 8), (W - 4, Hh - 8)], fill=dim, width=2)
            for i in range(22):
                u = (i + .6 + .22 * math.sin(i * 7.3)) / 22.6
                t = u if v < .5 else 1 - u
                e = 1 - a + a * math.exp(-4.5 * t)
                px = 12 + u * (W - 24)
                d.line([(px, Hh - 9), (px, Hh - 9 - e * (Hh - 24))], fill=pink if i % 2 else amber, width=7)
                d.ellipse([px - 6, Hh - 15 - e * (Hh - 24), px + 6, Hh - 3 - e * (Hh - 24)], fill=pale)
        elif prog == 0:                                                 # grains: where the reader heads and how fast
            d.line([(4, Hh / 2), (W - 4, Hh / 2)], fill=dim, width=2)
            sp = v * 2 - 1
            for i in range(9):
                cx = 50 + i * (W - 100) / 8
                amp = Hh * .34 * (.6 + .4 * math.sin(i * 2.1 + 1))
                pts = [(cx - 40 + j, Hh / 2 - amp * (.5 - .5 * math.cos(2 * math.pi * j / 80)) * math.sin(j * (.22 + .2 * abs(sp)) + i)) for j in range(81)]
                d.line(pts, fill=pink if i % 2 else pale, width=3)
            n = int(round(abs(sp) * 5))
            for i in range(max(n, 0)):
                cx = W / 2 + (i - (n - 1) / 2) * 34
                s = 1 if sp > 0 else -1
                d.polygon([(cx - 10 * s, 6), (cx + 12 * s, 20), (cx - 10 * s, 34)], fill=amber)
            if n == 0:
                d.rectangle([W / 2 - 14, 6, W / 2 - 4, 34], fill=amber)
                d.rectangle([W / 2 + 4, 6, W / 2 + 14, 34], fill=amber)
        else:                                                           # tape: six speeds, three of them backwards
            oct_ = min(5, int(v * 6))
            mid = Hh / 2
            d.line([(4, mid), (W - 4, mid)], fill=dim, width=2)
            for i, sp in enumerate((-2, -1, -.5, .5, 1, 2)):
                cx = (i + .5) * W / 6
                hh = (Hh / 2 - 10) * (abs(sp) ** .6) / (2 ** .6)
                col = amber if i == oct_ else dim
                s = 1 if sp > 0 else -1
                d.rectangle([cx - 24, mid - (hh if s > 0 else 0), cx + 24, mid + (0 if s > 0 else hh)], fill=col)
                tip = mid - s * hh
                d.polygon([(cx - 32, tip), (cx + 32, tip), (cx, tip - s * 14)], fill=pink if i == oct_ else dim)
        strip.paste(im.resize((w, h), Image.LANCZOS), (0, k * h))
    return strip, box


# ------------------------------------------------------------------------------------------------------------------
# Layout table (FLAT page positions; tools/face3d.py builds the 3D scene from it)
# ------------------------------------------------------------------------------------------------------------------
def pill(size, pill_w, pill_h=34, text=None, track=.4):
    def draw(w, on):
        ink = F.PILL_INK if on else F.BONE
        im = Image.new("RGBA", (w["w"] * SS, w["h"] * SS), (F.PILL if on else ink) + (0,))
        d = ImageDraw.Draw(im)
        cx, cy = im.width / 2, im.height / 2
        if on:
            d.rounded_rectangle([cx - pill_w * SS / 2, cy - pill_h * SS / 2, cx + pill_w * SS / 2, cy + pill_h * SS / 2], radius=7 * SS, fill=F.PILL + (255,))
        f = font(int(size * SS))
        x = cx - stomp3d.text_width(F.SEMI, int(size * SS), text, track * SS) / 2
        for c in text:
            d.text((x, cy + size * SS * .35), c, font=f, fill=ink + (255,), anchor="ls")
            x += f.getlength(c) + track * SS
        return im.resize((w["w"], w["h"]), Image.LANCZOS)
    return draw


def face_widgets():
    wg = []
    for row, (style, names) in enumerate((("pink", ("Mod", "Clock", "Volume")), ("yellow", ("P1", "P2", "Mix")), ("cream", ("Loop", "Feed", "Tone")))):
        for x, p in zip(F.COLX, names):
            wg.append(dict(kind="knob", id="face " + p, param=p, cx=x, cy=F.ROWY[row], wy=None, size=F.CASE_KNOB, style=style))
    for name, x, ty, wys, words, cap, cy in F.TOGGLES:
        wg.append(dict(kind="lever", id="face " + name, param=name, cx=x, cy=ty, pos=(1, 0, -1), s=.82))
    for p, at, c in (("Hold", F.LED_HOLD, dict(colors=[(255, 120, 40)], off=(112, 92, 56))), ("Engage", F.LED_ON, dict(colors=[(178, 255, 70)], off=(104, 108, 52)))):
        wg.append(dict(kind="led", param=p, id="lamp " + p, cx=at[0], cy=at[1], r=7.0, strip="led_%s.png" % p.lower(), frames=2, glow_box=40, **c))
    for p, x in (("Hold", F.FOOT_X[0]), ("Engage", F.FOOT_X[1])):
        wg.append(dict(kind="stomp", id="stomp " + p, param=p, cx=x, cy=F.FOOT_Y, size=F.FOOT_D))

    def knob(p, x, y):
        wg.append(dict(kind="knob", param=p, cx=x + F.KX, cy=y, wx=x + F.VX, wy=y + 15, size=F.DECK_KNOB, style="deck", ww=F.WIN_W, wh=F.WIN_H,
                       label=p.upper(), label_at=(x + F.VX, y - 19)))

    def words(p, c, r, names, size, widths, gap, track=.4):
        x, y, n = F.COLS[c], F.ROWS[r], len(names)
        left = x - sum(widths) / 2 - (4 if p == "Left" else 0)     # clear of the next column's Q-Link frame
        for i, t in enumerate(names):
            w = widths[i]
            wg.append(dict(kind="legend", param=p, idx=i, n=n, x=left + sum(widths[:i]), y=y + 13 - 25, w=w, h=50, text=t, size=size, track=track,
                           draw_img=pill(size, w - gap, text=t, track=track), img="%s_%d" % (p.lower(), i)))
        wg[-1].update(label={"Prog": "PROGRAM", "Left": "HOLD DOES", "Lock": "CLOCK LOCK"}[p], label_at=(x, y - 28))

    def key(p, c, r, off, on, label):
        x, y = F.COLS[c], F.ROWS[r]
        wg.append(dict(kind="button", param=p, cx=x, cy=y + 13, w=128, h=48, sizes=[21], text=off, text_on=on, lit=(240, 170, 200), ink=F.BONE, ink_on=F.PILL_INK,
                       off="key_%s_off.png" % p.lower(), on="key_%s_on.png" % p.lower(), pad=10, pad_y=10, pure=1.0, glow=.55, label=label, label_at=(x, y - 28)))

    for c, col in enumerate(COLUMNS):
        for r, p in enumerate(col):
            if p == "Prog":
                words(p, c, r, ("GRAIN", "TDL", "TAPE"), 19, (62, 48, 54), 4)
            elif p == "Left":
                words(p, c, r, ("FROZEN", "ENDLESS", "FEED"), 16, (61, 67, 48), 2, 0)
            elif p == "Lock":
                words(p, c, r, ("FREE", "NOTE", "SYNC"), 19, (55, 55, 55), 5)
            elif p == "Hold":
                key(p, c, r, "HOLD", "HELD", "LOOP HOLD")
            elif p == "Engage":
                key(p, c, r, "OFF", "ON", "ENGAGE")
            else:
                knob(p, F.COLS[c], F.ROWS[r])
    knob("Low Cut", 990, 82)
    knob("Level", 1175, 82)
    return wg


def extra_widgets():
    out = []
    for name, x, ty, wys, words, cap, cy in F.TOGGLES:
        film, box = word_strip(name, x, wys, words)
        out.append(dict(kind="film", name=name + " words", param=name, box=box, strip="words_%s.png" % name.lower().replace(" ", "_"), frames=3, film=film))
    for i, n in enumerate(("grain", "tdl", "tape")):
        film, box = picture(i)
        out.append(dict(kind="film", name="picture " + n, param="P1", box=box, strip="pic_%s.png" % n, frames=PIC_FRAMES, film=film, when=("Prog", i, 3)))
    for name, x, ty, wys, words, cap, cy in F.TOGGLES:                      # one tap anywhere on the panel moves the lever on
        top, bottom = F.TOP_PANEL if ty == F.TOP_TOG else F.LOW_PANEL
        for i in range(3):
            out.append(dict(kind="next", param=name, idx=i, n=3, box=rect(x - F.PANEL_W / 2, top, F.PANEL_W, bottom - top)))
    return out


# ------------------------------------------------------------------------------------------------------------------
# TUI
# ------------------------------------------------------------------------------------------------------------------
R = "%d %d %d %d"
BGC = "ff5e4330"


def film_image(image, frames):
    return obj(("version", 2), ("imageType", "FilmStrip"), ("colour", "0"), ("image", image), ("numFrames", frames), ("handleName", "Data"))


def is_deck(w):
    return w.get("cx", w.get("x", 0)) > F.DECK[0]


def when(p, i, n):
    return "IndexedEnabling/%d/%d/%s" % (i, n, H(p))


def build_tui(face, extra, cell_defs):
    defs = list(cell_defs.items())
    defs.append(("knob overlay", overlay_component("KnobOverlay", knob_overlay_data(False), BGC)))
    children = []
    for w in extra:
        if w["kind"] == "film":
            inv = [when(*w["when"])] if w.get("when") else None
            children.append(entry(w["name"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=[("Data", H(w["param"]))], invalidating=inv))
    order = {"led": 0, "lever": 1, "knob": 2, "legend": 3, "button": 4, "stomp": 5}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        remap = [("Data", H(w["param"]))]
        if w["kind"] == "legend":
            children.append(entry("%s %d" % (w["param"], w["idx"]), "Button", button_data(w["img"] + "_on.png", w["img"] + "_off.png", w["idx"], w["n"]),
                                  R % (w["x"], w["y"], w["w"], w["h"]), "No", "Hide", "Always", remap=remap))
        elif w["kind"] == "lever":
            children.append(entry(w["id"], "Image", film_image(w["strip"], w["frames"]), R % tuple(w["box"]), "No", "Hide", "Always", remap=remap))
        else:
            children.append(skin.entry_for(w, H, remap))
    for w in extra:
        if w["kind"] == "next":
            children.append(entry("%s next %d" % (w["param"], w["idx"]), "Button", button_data("clear.png", "clear.png", (w["idx"] + 1) % w["n"], w["n"]), R % tuple(w["box"]),
                                  "No", "Hide", "Always", remap=[("Data", H(w["param"]))], invalidating=[when(w["param"], w["idx"], w["n"])]))
    parts = [w for w in face if is_deck(w)]
    rects = [skin.qrect(parts, c, pad=2, ch=CH) for c in COLUMNS]
    tabs = [obj(("version", 1), ("tabName", "PEDAL"), ("fnKeyIndex", 0), ("fnKeySubIndex", 0),
                ("componentDefinition", component_definition([], children, BGC, bg_image="bg_pedal.png")), ("qlinkBoundsData", rects))]
    bdefs, bchildren, brects = bent_board.tui_page(bent_spec.SPEC, H)
    defs.extend(bdefs.items())
    tabs.append(obj(("version", 1), ("tabName", "BENT"), ("fnKeyIndex", 1), ("fnKeySubIndex", 0),
                    ("componentDefinition", component_definition([], bchildren, "ff0c1420", bg_image="bg_bent.png")), ("qlinkBoundsData", brects)))
    replacements = [obj(("key", H(n)), ("value", list(c))) for n, c in CHOICES.items()]
    replacements += [obj(("key", H(n)), ("value", ["Off", "On"])) for n in BOOLS]
    for what, got in (("component definition", [k for k, _ in defs]), ("control", [dict(dict(c)["componentData"])["name"] for c in children + bchildren])):
        twice = sorted({n for n in got if got.count(n) > 1})
        if twice:
            sys.exit("make_skin: %s name used twice: %s" % (what, ", ".join(twice)))
    page = obj(("version", 1),
               ("componentDefinitions", obj(("version", 2), ("importFiles", []),
                                            ("localComponentDefinitions", [obj(("key", k), ("value", v)) for k, v in defs]))),
               ("replacementStrings", replacements), ("info", obj(("version", 1), ("type", "CompleteDescription"))), ("tabs", tabs))
    return obj(("pageData", page)), rects


def build_qlinks():
    def qmap(cols):
        m = {}
        for c, params in enumerate(cols):
            for r, p in enumerate(params):
                m[13 + c - 4 * r] = P[p]
        return Obj(("Q-Link %d" % q, m.get(q, -1)) for q in range(1, 17))

    entries = [obj(("Tab", 1), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(COLUMNS))),
               obj(("Tab", 2), ("SubTab", 1), ("Bank Direction", "Column"), ("Q-Links", qmap(bent_spec.qlink_columns(bent_spec.SPEC))))]
    return obj(("version", 4), ("info", obj(("version", 1), ("type", "CompleteDescription"))),
               ("Screen Mode Q-Links", obj(("version", 4), ("map", entries))), ("Program Mode Q-Links", qmap(COLUMNS)))


# ------------------------------------------------------------------------------------------------------------------
def render_preview(bg, face, extra, assets, rects=(), demo=None, texts=None):
    norm = lambda p: float((demo or {}).get(p, DEMO.get(p, 0)))  # noqa: E731
    text = {**DEMO_TEXT, **(texts or {})}
    im = bg.convert("RGBA")
    for w in extra:
        if w["kind"] == "film":
            if w.get("when") and int(round(norm(w["when"][0]) * 2)) != w["when"][1]:
                continue
            im.alpha_composite(stomp3d.frame(assets[w["strip"]], int(round(norm(w["param"]) * (w["frames"] - 1))), w["frames"]), tuple(w["box"][:2]))
    order = {"led": 0, "lever": 1, "knob": 2, "legend": 3, "button": 4, "stomp": 5}
    for w in sorted(face, key=lambda w_: order[w_["kind"]]):
        if w["kind"] == "legend":
            on = int(round(norm(w["param"]) * (w["n"] - 1))) == w["idx"]
            im.alpha_composite(assets[w["img"] + ("_on.png" if on else "_off.png")], (w["x"], w["y"]))
        else:
            skin.preview(im, w, assets, norm, text.get(w["param"], ""), font(21), VALUE_COL)
    for q in rects:
        x, y, w_, h = map(int, q.split())
        ImageDraw.Draw(im).rounded_rectangle([x, y, x + w_, y + h], radius=10, outline=(255, 162, 26, 255), width=3)
    return im


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("params")
    ap.add_argument("out")
    ap.add_argument("--preview")
    ap.add_argument("--scene", help="only write the 3D scene for tools/stomp3d/bake.py into this folder")
    a = ap.parse_args()
    load_params(a.params)
    if a.scene:
        F.build([{k: v for k, v in w.items() if k != "draw_img"} for w in face_widgets()]).export(a.scene)
        return
    global CH
    CH = stomp3d.Chassis(CHASSIS)
    face = skin.place(CH, face_widgets())
    extra = extra_widgets()
    if os.path.isdir(a.out):
        shutil.rmtree(a.out)
    os.makedirs(a.out)
    assets = {}

    def save(name, im):
        assets[name] = im
        im.save(os.path.join(a.out, name), optimize=True)

    white = dict(color=(250, 250, 250), edge=(40, 8, 24, 120), width=5.0, r0=.16, r1=.76, bar=True)
    pointers = {"pink": white, "yellow": white, "cream": dict(white, color=(24, 22, 22), edge=(255, 255, 255, 60)),
                "deck": dict(color=(22, 40, 58), edge=(255, 255, 255, 90), width=5.0, r0=.14, bar=True)}
    skin.save_parts(CH, face, save, pointers, F.SEMI)
    for w in extra:
        if "film" in w:
            save(w["strip"], w["film"])
    bg = CH.background()
    bg.convert("RGB").save(os.path.join(a.out, "bg_pedal.png"), optimize=True)
    bg_bent = bent_board.render_page(bent_spec.SPEC)
    bg_bent.save(os.path.join(a.out, "bg_bent.png"), optimize=True)
    for n, im in bent_board.make_assets(bent_spec.SPEC).items():
        save(n, im)

    tui, rects = build_tui(face, extra, dict(skin.defs([w for w in face if w["kind"] != "lever"], VALUE_COL, height=25.0)))
    for name, data in (("TUI.json", tui), ("Q-Links.json", build_qlinks())):
        with open(os.path.join(a.out, name), "w", encoding="utf-8", newline="\n") as f:
            f.write(dump_json(data) + "\n")

    if a.preview:
        if os.path.isdir(a.preview):
            shutil.rmtree(a.preview)
        os.makedirs(a.preview)
        bent = bent_board.page_with_widgets(bg_bent, bent_spec.SPEC, assets, bent_spec.DEMO)
        for name, im in (("PEDAL (clean)", render_preview(bg, face, extra, assets)), ("PEDAL (Q-Links)", render_preview(bg, face, extra, assets, rects)),
                         ("PEDAL (grain, held, bypassed)", render_preview(bg, face, extra, assets, (), DEMO2, DEMO2_TEXT)),
                         ("PEDAL (tape)", render_preview(bg, face, extra, assets, (), {"Prog": 1, "P1": .92, "Left": 1}, {"P1": "2x Fwd"})), ("BENT", bent)):
            im.convert("RGB").save(os.path.join(a.preview, "Lagz - %s.png" % name))
    total = sum(os.path.getsize(os.path.join(a.out, n)) for n in os.listdir(a.out))
    print("make_skin: %d files, %.1f KB" % (len(os.listdir(a.out)), total / 1024))


if __name__ == "__main__":
    main()
