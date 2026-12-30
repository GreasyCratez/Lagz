"""bent_spec.py - Lagz's BENT page: what goes on the clock board (drawn by tools/bent_board.py, the family's shared
board; this file only says what is on this plugin's board).

The board is the memory's workings: the clock crystal, the memory chips, the tap ladder and the gate. The bends:
  SLIP    the clock slips                        -> time and pitch stumble
  BIT     one data line stuck high               -> crunch and a buzz that follows the memory
  CROSS   write and read addresses crossed       -> the memory is heard backwards
  TABLE   the tap table scrambled                -> the late copies arrive in the wrong places
  LATE    one side late                          -> the right channel trails behind
  LEAK    the gate leaks and chatters            -> sound creeps through bypass and freeze
  LINE    Low / Mid / High: which data line Bit holds
  BEND    the toggle that switches all of it in (down = the stock pedal)
Pale ice solder mask with blue print (mask "rime"), a tortoise holding a stopwatch in the copper, REV GC-186.

Q-Links in COLUMNS (the house direction): a two-column layout registered at run time; bent_board.py stays
byte-identical to the family's master.
"""
import math

from PIL import Image, ImageDraw

import bent_board as bb

bb.MASKS["rime"] = dict(sub=(136, 170, 188), pour=(204, 224, 234), hi=(218, 234, 242), hi2=(178, 204, 218), hatch=(120, 156, 178),
                        panel=(16, 30, 46), line=(30, 60, 92), dim=(26, 52, 80), edge=(82, 116, 138), bevel=(236, 246, 250))
NIGHT = (18, 52, 88)                                  # a pale board is printed and scribbled on in blue
for _f in (bb.silk_text, bb.silk_rect):
    _f.__defaults__ = tuple(NIGHT if v == bb.SILK else v for v in _f.__defaults__)
bb.SILK = bb.PAINT = NIGHT
bb.NAME_COL = (226, 238, 244)

# ---- the tortoise --------------------------------------------------------------------------------------------------
_mascot = bb.mascot_mask


def _mascot_mask(kind, x, y, s=1.0):
    if kind != "tortoise":
        return _mascot(kind, x, y, s)
    m = Image.new("L", (bb.W * bb.K, bb.H * bb.K), 0)
    d = ImageDraw.Draw(m)
    at = lambda px, py: (bb.P(x + px * s), bb.P(y + py * s))  # noqa: E731
    poly = lambda pts, fill=255: d.polygon([at(*p) for p in pts], fill=fill)  # noqa: E731
    oval = lambda cx, cy, rx, ry, fill=255: d.ellipse([at(cx - rx, cy - ry), at(cx + rx, cy + ry)], fill=fill)  # noqa: E731
    line = lambda a, b, w, fill=255: d.line([at(*a), at(*b)], fill=fill, width=int(bb.P(w * s)))  # noqa: E731
    # shell: a dome with plates cut into it
    d.pieslice([at(10, 26), at(122, 150)], 180, 360, fill=255)
    poly([(8, 88), (124, 88), (116, 100), (18, 100)])
    for a, b in (((40, 88), (50, 56)), ((50, 56), (82, 56)), ((82, 56), (92, 88)), ((50, 56), (40, 36)), ((82, 56), (94, 36)), ((16, 72), (44, 72)), ((88, 72), (116, 72)), ((66, 56), (66, 28))):
        line(a, b, 3.0, 0)
    line((10, 89), (122, 89), 2.4, 0)
    # feet and tail
    for cx in (34, 94):
        poly([(cx - 12, 100), (cx + 12, 100), (cx + 15, 122), (cx - 15, 122)])
        for k in (-8, 0, 8):
            line((cx + k, 116), (cx + k, 123), 1.8, 0)
    poly([(12, 92), (-6, 100), (16, 100)])
    # neck and head, turned to look at the watch
    poly([(108, 82), (128, 58), (144, 66), (122, 100)])
    oval(142, 56, 17, 14)
    oval(147, 52, 3.2, 3.2, 0)
    line((146, 63), (158, 60), 1.6, 0)
    # the stopwatch in a raised foot
    line((118, 96), (150, 104), 9)
    oval(166, 108, 24, 24)
    oval(166, 108, 19, 19, 0)
    poly([(162, 80), (170, 80), (170, 86), (162, 86)])
    line((180, 88), (185, 83), 4)
    line((166, 108), (166, 93), 2.6)
    line((166, 108), (176, 114), 2.6)
    oval(166, 108, 3, 3)
    for k in range(12):
        a = math.radians(30 * k)
        line((166 + 15 * math.sin(a), 108 - 15 * math.cos(a)), (166 + 18 * math.sin(a), 108 - 18 * math.cos(a)), 1.4)
    return m, [], []


bb.mascot_mask = _mascot_mask

# ---- the two-column layout -----------------------------------------------------------------------------------------
COL_X = (40, 962)                 # left / right column of panels
ROW_Y = (44, 186, 328, 470)       # the four panels of a column, top to bottom


def _slot_box(row, col):
    """row 0 = the left column (spec "top"), row 1 = the right column (spec "bottom"); col = place, top to bottom."""
    return COL_X[row], ROW_Y[col], bb.SLOT_W, bb.SLOT_H


def _qlink_rects():
    return ["%d %d %d %d" % (x - 6, ROW_Y[0] - 6, bb.SLOT_W + 12, ROW_Y[3] + bb.SLOT_H - ROW_Y[0] + 12) for x in COL_X]


_layout = bb.control_layout


def _control_layout(ctl, row, col):
    out = _layout(ctl, row, col)
    for wd in out:
        if wd["kind"] == "bseg":                                  # the shared board's 40 px segments: finger size
            wd.update(y=wd["y"] - 4, h=48)
    return out


bb.control_layout = _control_layout
bb.slot_box = _slot_box
bb.qlink_rects = _qlink_rects
bb.SLOT_X = list(COL_X)


def qlink_columns(spec):
    """The two Q-Link banks as columns, top to bottom (parameter names)."""
    return [[c["param"] for c in spec["top"]], [c["param"] for c in spec["bottom"]]]


LPAD = bb.SLOT_W + 14
RPAD = -14


def lpad(k):
    return (COL_X[0] + LPAD, ROW_Y[k] + bb.SLOT_H + 14)


def rpad(k):
    return (COL_X[1] + RPAD, ROW_Y[k] - 14)


# ---- the parts -----------------------------------------------------------------------------------------------------
def parts(d, lyr):
    _ = lyr
    bb.crystal(d, 474, 112, "50.000", 76, 26)                                        # the clock
    bb.silk_text(d, (474, 138), "CLOCK", 14, anchor="mm")
    for k in range(3):                                                              # the memory
        bb.dip(d, 560 + 80 * k, 112, 8, 40, 66, ("32K", "x1"), socket=False, print_size=12)
    bb.dip(d, 560, 520, 8, 108, 32, ("TAP TABLE", "v1"), socket=False, print_size=13)
    bb.dip(d, 880, 286, 8, 88, 34, ("GATE", "CD4066"), socket=False, print_size=13)
    for k in range(5):                                                              # the ladder of the late copies
        bb.resistor(d, 440 + 4 * k, 540 - 4 * k, 420 + 16 * k)
    bb.ceramic(d, 462, 520, 13, "1n")
    bb.trimpot(d, 806, 98, 28, 65)
    bb.silk_text(d, (786, 91), "SKEW", 13, anchor="ra")
    bb.film_box(d, 852, 384, 50, 26, "K1")
    for k in range(6):                                                              # tick marks of a time line
        d.line([bb.P(548 + 36 * k), bb.P(462), bb.P(548 + 36 * k), bb.P(474)], fill=NIGHT, width=bb.PW(1.6))
    d.line([bb.P(540), bb.P(468), bb.P(748), bb.P(468)], fill=NIGHT, width=bb.PW(1.6))


SPEC = dict(
    mask="rime",
    title="LAGZ",
    rev="REV GC-186",
    mascot=("tortoise", 546, 216, 1.0),
    seed=186,
    top=[
        dict(kind="knob", param="Slip", name="Slip", pad_dx=LPAD, to=(434, 112),
             path=[lpad(0), (364, lpad(0)[1]), (380, lpad(0)[1] - 16), (380, 128), (396, 112), (434, 112)]),
        dict(kind="knob", param="Bit", name="Bit", pad_dx=LPAD, to=(480, 286),
             path=[lpad(1), (364, lpad(1)[1]), (390, 286), (480, 286)]),
        dict(kind="knob", param="Cross", name="Cross", pad_dx=LPAD, to=(440, 420),
             path=[lpad(2), (366, lpad(2)[1]), (400, 420), (440, 420)]),
        dict(kind="knob", param="Table", name="Table", pad_dx=LPAD, to=(504, 520),
             path=[lpad(3), (366, lpad(3)[1]), (382, lpad(3)[1] - 16), (382, 546), (480, 546), (504, 520)]),
    ],
    bottom=[
        dict(kind="knob", param="Late", name="Late", pad_dx=RPAD, to=(806, 84),
             path=[rpad(0), (822, rpad(0)[1]), (806, rpad(0)[1] + 16), (806, 84)]),
        dict(kind="knob", param="Leak", name="Leak", pad_dx=RPAD, to=(902, 397),
             path=[rpad(1), (948, 381), (932, 397), (902, 397)]),
        dict(kind="seg", param="Line", name="Line", options=["Low", "Mid", "High"]),
        dict(kind="toggle", param="Bend", name="BEND"),
    ],
    traces=[
        [(512, 112), (540, 112)],
        [(560, 160), (560, 190), (612, 190)],
        [(720, 160), (720, 220), (838, 220), (862, 244), (862, 268)],
        [(770, 520), (800, 500), (860, 420), (862, 330), (862, 304)],
        [(560, 502), (560, 484), (540, 468)],
    ],
    vias=[(612, 190), (540, 468)],
    parts=parts,
    tape=[],
    wires=[((854, 408), (620, 560), (400, 440), (450, 132), (26, 96, 168))],
    leads=[],
    glue=[],
    kapton=[],
    sticker=(706, 40, 5),
    notes=[
        (398, 50, "clock slips", 19, -3),
        (346, 250, "bit stuck", 18, -3),
        (392, 392, "crossed", 18, -2),
        (340, 500, "which tap?", 19, -3),
        (846, 46, "one side late", 17, -3),
        (836, 428, "gate leaks", 17, -3),
    ],
    arrows=[],
    skulls=[(650, 514, 11)],
    stars=[(560, 52), (930, 560)],
    tag=(744, 512),
    legend=(574, 566),
)

PRODUCT = "Lagz"
TABS = ["PEDAL", "BENT"]
ACTIVE = 1
DEMO = {"Slip": (0.35, "35 %"), "Bit": (0.2, "20 %"), "Cross": (0.15, "15 %"), "Table": (0.0, "0 %"),
        "Late": (0.6, "60 %"), "Leak": (0.45, "45 %"), "Line": (0.5, ""), "Bend": (1, "")}
