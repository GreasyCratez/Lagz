"""Lagz's PEDAL page as a stomp3d scene, in flat page positions: a raw tumbled aluminium box with a pale brushed plate
standing on it, printed in blue, and our deep-blue deck beside it on the butcher-block desk. make_skin.py --scene exports
it, tools/stomp3d/bake.py bakes tools/chassis/. Words, line art and letterforms are our own.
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
THIN = os.path.join(HERE, "fonts", "BarlowSemiCondensed-Medium.ttf")

# ---- paint -------------------------------------------------------------------------------------------------------
ALU = (172, 176, 180)               # the tumbled box
PLATE = (218, 222, 225)             # the pale plate
BLUE = (16, 66, 102)                # print on the plate
PANEL = (28, 94, 136)              # the rounded boxes behind the toggle words
WHITE = (246, 249, 250)
PINK, YELLOW, CREAM = (214, 58, 126), (232, 194, 56), (232, 224, 204)
DECK_C = (30, 54, 76)
BONE = (234, 242, 246)
ROSE = (244, 168, 198)              # headings on the deck
RULE = (84, 110, 134)
GLASS = (8, 14, 20)
MARK = (8, 30, 48)
METAL_INK = (10, 32, 50)
PILL, PILL_INK = (222, 236, 244), (18, 40, 60)

# ---- the pedal ---------------------------------------------------------------------------------------------------
PEDAL = (14, 8, 504, 610)
FACE = (28, 20, 476, 508)
COLX = (108, 266, 426)
ROWY = (100, 252, 409)
LABELY = (163, 317, 471)
CASE_KNOB = 72
TOGX = (188, 344)
TOP_TOG, LOW_TOG = 191, 337
PANEL_W = 68
NAME_Y = 507
LED_HOLD, LED_ON = (112, NAME_Y), (422, NAME_Y)
FOOT_X, FOOT_Y, FOOT_D = (96, 436), 576, 62

#            param     panel x   toggle y   word ys               words                    caption, caption y
TOGGLES = (("Lock", TOGX[0], TOP_TOG, (98, 117, 136), ("FREE", "NOTE", "SYNC"), "LOCK", 68),
           ("Bypass Mode", TOGX[1], TOP_TOG, (98, 117, 136), ("TRUE", "GATE", "TRAIL"), "BYPASS", 68),
           ("Left", TOGX[0], LOW_TOG, (378, 398, 418), ("LOOP", "LOOP", "FEED"), "LEFT", 444),
           ("Prog", TOGX[1], LOW_TOG, (378, 398, 418), ("GRAIN", "TDL", "TAPE"), "PROG", 444))
TOP_PANEL, LOW_PANEL = (80, 217), (310, 432)

# ---- the deck ----------------------------------------------------------------------------------------------------
DECK = (534, 14, 732, 600)
COLS = (626, 809, 992, 1175)
RULES = (717.5, 900.5, 1083.5)
ROWS = (215, 321, 427, 533)
HEAD_Y = 153
DECK_KNOB = 56
KX, VX = -53, 36
WIN_W, WIN_H = 96, 29
DIAL = (548, 30, 334, 98)


def styles():
    def flute(c):
        return dict(shape="fluted", skirt=c, cap_color=c, cap=.90, height=.46, flutes=10, rough=.34, coat=.35)
    return {"pink": flute(PINK), "yellow": flute(YELLOW), "cream": flute(CREAM),
            "deck": dict(shape="dome", skirt=(206, 216, 224), cap_color=(222, 230, 236), rough=.42, coat=.2, flutes=40, cap=.78, height=.24)}


def figure(d, x, y, s, col, fill):
    """A runner mid stride, the shape our three late shadows repeat. d = a ScaledDraw."""
    def P(pts):
        return [(x + a * s, y + b * s) for a, b in pts]
    limbs = (((0, -5), (-1, 3)), ((-1, 3), (6, 8)), ((6, 8), (5, 14)), ((-1, 3), (-6, 9)), ((-6, 9), (-12, 9)),
             ((0, -3), (7, 1)), ((7, 1), (11, -3)), ((0, -3), (-7, -1)), ((-7, -1), (-9, 4)))
    if fill:
        for a, b in limbs:
            d.line(P((a, b)), fill=col, width=2.6 * s)
        d.ellipse(P(((-1.2, -13), (5.2, -6.6))), fill=col)
    else:
        for a, b in limbs:
            d.line(P((a, b)), fill=col, width=1.0 * s)
        d.ellipse(P(((-1.2, -13), (5.2, -6.6))), outline=col, width=1.0 * s)


def wordmark(d, cx, cy, h, col):
    """LAGZ in thin even strokes, drawn here: L A G Z on a grid 4 wide, 6 tall."""
    u = h / 6.0
    glyphs = (((0, 0), (0, 6), (3.6, 6)),), (((0, 6), (0, 2), (2, 0), (4, 2), (4, 6)), ((0, 3.8), (4, 3.8))), \
             (((4, 1), (3, 0), (1, 0), (0, 1), (0, 5), (1, 6), (3, 6), (4, 5), (4, 3.2), (2.2, 3.2)),), (((0, 0), (4, 0), (0, 6), (4, 6)),)
    widths, gap = (3.6, 4, 4, 4), 2.2
    x = cx - (sum(widths) + gap * 3) * u / 2
    for g, w in zip(glyphs, widths):
        for path in g:
            d.line([(x + a * u, cy - h / 2 + b * u) for a, b in path], fill=col, width=3.2)
        x += (w + gap) * u
    return x


def _border(d):
    """Three nested rounded lines round the plate, opened where the words sit."""
    x, y, w, h = FACE
    for k, inset in enumerate((10, 15, 20)):
        r = 22 - k * 4
        x0, y0, x1, y1 = x + inset, y + 9 + k * 5, x + w - inset, NAME_Y + 10 - k * 5
        for side in (x0, x1):
            d.line([(side, y0 + r), (side, y1 - r)], fill=BLUE, width=1.5)
        d.arc([x0, y0, x0 + 2 * r, y0 + 2 * r], 180, 270, fill=BLUE, width=1.5)
        d.arc([x1 - 2 * r, y0, x1, y0 + 2 * r], 270, 360, fill=BLUE, width=1.5)
        d.arc([x0, y1 - 2 * r, x0 + 2 * r, y1], 90, 180, fill=BLUE, width=1.5)
        d.arc([x1 - 2 * r, y1 - 2 * r, x1, y1], 0, 90, fill=BLUE, width=1.5)
        for a, b in ((x0 + r, 96), (252, 318), (372, 406), (452, x1 - r)):            # top: open round the runners, OUT and IN
            d.line([(a, y0), (b, y0)], fill=BLUE, width=1.5)
        for a, b in ((x0 + r, LED_HOLD[0] - 14), (LED_HOLD[0] + 14, 210), (322, LED_ON[0] - 14), (LED_ON[0] + 14, x1 - r)):
            d.line([(a, y1), (b, y1)], fill=BLUE, width=1.5)


def _pedal(sc):
    pr = sc.print
    d = pr.d
    _border(d)
    # one runner and the three late shadows
    for i in (3, 2, 1, 0):
        figure(d, 222 - i * 33, 42, 1.0, BLUE + (255,) if i == 0 else BLUE + (255 - 30 * i,), i == 0)
    for i in range(3):
        d.line([(206 - i * 33, 49), (215 - i * 33, 49)], fill=BLUE, width=1.2)
    pr.text((345, 37), "OUT", THIN, 20, BLUE, track=1.0)
    pr.text((429, 37), "IN", THIN, 20, BLUE, track=1.0)
    for y, names in zip(LABELY, (("MOD", "CLOCK", "VOL"), ("P1", "P2", "MIX"), ("LOOP", "FEED", "TONE"))):
        for x, t in zip(COLX, names):
            pr.text((x, y), t, THIN, 22.5, BLUE, track=1.8)
    for ry, ly in zip(ROWY, LABELY):                      # the two dots at the ends of each knob's travel
        for x in COLX:
            for a in (-150, 150):
                px, py = x + 45 * math.sin(math.radians(a)), ry - 45 * math.cos(math.radians(a))
                d.ellipse([px - 2.4, py - 2.4, px + 2.4, py + 2.4], fill=BLUE)
    for name, x, ty, wys, words, cap, cy in TOGGLES:
        top, bottom = TOP_PANEL if ty == TOP_TOG else LOW_PANEL
        d.rounded_rectangle([x - PANEL_W / 2, top, x + PANEL_W / 2, bottom], radius=10, fill=PANEL)
        pr.text((x, cy), cap, THIN, 18.5, BLUE, track=.8)
    # what P1 and P2 mean under each programme, with a lead to the knob
    for x, to, words in ((TOGX[0], COLX[0], ("MOVE", "SHAPE", "OCT")), (TOGX[1], COLX[1], ("MODE", "VERB", "RAND"))):
        d.rounded_rectangle([x - PANEL_W / 2, 224, x + PANEL_W / 2, 294], radius=10, fill=PANEL)
        a, b = x - PANEL_W / 2, to + 38
        d.line([(a, ROWY[1]), (b, ROWY[1])], fill=PANEL, width=1.8)
        for i, t in enumerate(words):
            pr.text((x, 238 + i * 21), t, THIN, 19, WHITE, track=.9)
    end = wordmark(d, 266, NAME_Y - 1, 27, BLUE + (255,))
    pr.note("LAGZ", (266 - 52, NAME_Y - 15, end - 10, NAME_Y + 13), None, BLUE, wide=True)
    for a, b in ((134, 204), (328, 398)):
        for dy in (-6, 0, 6):
            d.line([(a, NAME_Y + dy), (b, NAME_Y + dy)], fill=BLUE, width=1.6)
    pr.text((169, 578), "HOLD", SEMI, 19, METAL_INK, track=1.0, bold=.2)
    pr.text((359, 578), "ON / OFF", SEMI, 19, METAL_INK, track=1.0, bold=.2)
    pr.mark(gc_mark, 266, 578, 92, MARK)


def _deck(sc, widgets):
    pr = sc.print
    d = pr.d
    for x, t in zip(COLS, ("TIME", "KEEP", "SWITCH", "OURS")):
        pr.text((x, HEAD_Y), t, BOLD, 20, ROSE, track=2.6)
    for x in RULES:
        d.line([(x, HEAD_Y - 8), (x, 592)], fill=RULE, width=1.2)
    for c in widgets:
        if c.get("label"):
            pr.text(c["label_at"], c["label"], BOLD, 19, BONE, track=.8)
    x, y, w, h = DIAL
    d.rounded_rectangle([x, y, x + w, y + h], radius=9, fill=GLASS + (255,))


def build(widgets):
    sc = stomp3d.Scene(
        slabs=[dict(id="plate", rect=list(FACE), height=.06, base=.80, radius=14, color=PLATE, finish="brushed", bevel=.018,
                    finish_opts=dict(metal=.50, rough=.40, bump=.05)),
               dict(id="pedal", rect=list(PEDAL), height=.80, radius=24, color=ALU, finish="satin", bevel=.09,
                    finish_opts=dict(metal=.85, rough=.46, bump=.30, scale=46)),
               dict(id="deck", rect=list(DECK), height=.40, radius=16, color=DECK_C, finish="powder", bevel=.07)],
        styles=styles(), camera=dict(zoom=.985, sy=-.010))
    _pedal(sc)
    _deck(sc, widgets)
    x, y, w, h = DIAL
    sc.screen(x + w / 2, y + h / 2, w, h, (96, 108, 120), bezel=5, height=.05, metal=.8, rough=.35, radius=9)
    skin.scene(sc, widgets, SEMI, window=GLASS, rim=(72, 96, 118), key=(40, 62, 84))
    for t in sc.j["toggles"]:
        t["vertical"] = True
        t["s"] = .82
    return sc
