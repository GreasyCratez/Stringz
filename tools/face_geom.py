"""Stringz face geometry, shared by face_paint.py, render_pedal.py and make_skin.py. No dependencies.

Portrait die-cast 9-series box (4.0 x 5.01 in, 492 x 616 face units), origin top left.
"""
FW, FH = 492, 616
PED_W = 4.0
PED_L = PED_W * FH / FW
PED_H = 1.45
UNIT = PED_W / FW
ENAMEL = (231, 233, 229)

KNOBS = {"Dry": (69.0, 98.0), "Effect": (187.0, 98.0), "Ctrl 1": (305.0, 98.0), "Ctrl 2": (423.0, 98.0)}
KNOB_R = 41.0
KNOB_H = 0.46
NAME_V = 160.0
VOICE_C = (364.0, 272.0)
VOICE_R = 33.0
VOICE_H = 0.40
VOICE_NUM_R = 59.0
VOICE_SWEEP = 240.0

LED = (241.0, 268.0)          # centered inside the upper loop of the tall 9
LED_R = 9.0
FOOTSWITCH = (248.0, 474.0)

LIST_U, LIST_V, LIST_PITCH, LIST_W, LIST_H = 290.0, 320.0, 23.0, 160.0, 23.0
PIPS = [(LIST_U + LIST_W - 10.0, LIST_V + k * LIST_PITCH + LIST_H / 2.0 - 0.5) for k in range(9)]
PIP_S = 10.5

MARK_V, MARK_W = 524.0, 108.0
TAG_V = 577.0

JACKS_LEFT = (294.0, 480.0)
JACKS_RIGHT = (394.0,)


def model_xy(u, v):
    return (u - FW / 2.0) * UNIT, (FH / 2.0 - v) * UNIT
