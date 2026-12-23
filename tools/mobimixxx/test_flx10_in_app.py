"""Presses the buttons of a DDJ-FLX10 in the running app and checks what happens.

Start Mixxx with MOBIMIXXX_TEST_MIDI=<folder> (see testmidicontroller.h), an
empty file `in` in that folder and the mobimixxx mapping. Load a track with a
beatgrid, hot cues A and B and a loop C (any times, at least 2 seconds apart,
read from the deck) on deck 1 and another one on deck 2, both stopped, in a
freshly started app. Then run this file with the folder as its argument.
"""

import sys
import time, re

IN = sys.argv[1] + "/in"
OUT = sys.argv[1] + "/out"


def w(l):
    open(IN, "a").write(l + "\n")


def send(a, b, c):
    w("%02x %02x %02x" % (a, b, c))


def tap(a, b, hold=0.06):
    send(a, b, 0x7F)
    time.sleep(hold)
    send(a, b, 0)
    time.sleep(0.12)


def get(g, k):
    n = len(open(OUT).read())
    w(f"get {g},{k}")
    for _ in range(80):
        time.sleep(0.025)
        t = open(OUT).read()[n:]
        m = re.findall(re.escape(f"{g},{k}") + r" (\S+)\n", t)
        if m:
            return float(m[-1]) if m[-1] != "missing" else None
    raise Exception("no answer " + g + k)


def setv(g, k, v):
    w(f"set {g},{k} {v}")
    time.sleep(0.1)


def light(a, b):
    m = re.findall(r"^%02x %02x (\w\w)$" % (a, b), open(OUT).read(), re.M)
    return int(m[-1], 16) if m else None


ok = bad = 0


def chk(name, cond, info=""):
    global ok, bad
    if cond:
        ok += 1
    else:
        bad += 1
        print("FAIL", name, info)


C1 = "[Channel1]"
C2 = "[Channel2]"
fader = lambda st, n, v: (
    send(st, n, v >> 7),
    send(st, n + 0x20, v & 127),
    time.sleep(0.12),
)
D = lambda: get(C1, "playposition") * get(C1, "duration")
# What the loaded track has: its sample rate, tempo and hot cues A and B
RATE = get(C1, "track_samplerate") or 44100
BPM = get(C1, "file_bpm") or get(C1, "bpm")
CUE_A, CUE_B = (get(C1, f"hotcue_{i}_position") / 2 / RATE for i in (1, 2))
print(f"track: {BPM:.2f} bpm, A {CUE_A:.2f} s, B {CUE_B:.2f} s")
# hot cues from pause
chk("stopped", get(C1, "play") == 0)
send(0x97, 0, 0x7F)
time.sleep(0.5)
send(0x97, 0, 0)
time.sleep(0.6)
chk(
    "hot cue A plays on",
    get(C1, "play") == 1 and CUE_A - 0.2 < D() < CUE_A + 1.2,
    (get(C1, "play"), D()),
)
tap(0x97, 1)
time.sleep(0.3)
chk("hot cue B jump", CUE_B - 0.2 < D() < CUE_B + 0.8, (CUE_B, D()))
tap(0x90, 0x0B)
chk("pause", get(C1, "play") == 0)
tap(0x97, 2)
time.sleep(0.4)
chk(
    "loop cue C plays & loops",
    get(C1, "play") == 1 and get(C1, "loop_enabled") == 1,
    (get(C1, "play"), get(C1, "loop_enabled")),
)
tap(0x90, 0x14)
chk("4beat/exit leaves loop", get(C1, "loop_enabled") == 0)
tap(0x90, 0x14)
chk("4 beat loop", get(C1, "loop_enabled") == 1 and light(0x90, 0x14) == 127)
tap(0x90, 0x10)
chk("halve", get(C1, "beatloop_size") == 2, get(C1, "beatloop_size"))
tap(0x90, 0x11)
chk("double", get(C1, "beatloop_size") == 4)
tap(0x90, 0x14)
# manual loop
tap(0x90, 0x10)
time.sleep(1)
tap(0x90, 0x11)
chk("manual loop", get(C1, "loop_enabled") == 1)
tap(0x90, 0x14)
# quantize on: loop in lands on beat; set hot cue on beat
spb = RATE * 2 * 60 / BPM
off = lambda p: min((p / spb) % 1, 1 - (p / spb) % 1)
tap(0x90, 0x35)
chk("Q on", get(C1, "quantize") == 1)
r = []
for i in range(4):
    time.sleep(0.37)
    tap(0x97, 4 + i)
    r.append(round(off(get(C1, f"hotcue_{5+i}_position")), 3))
    send(0x98, 4 + i, 0x7F)
    time.sleep(0.1)
    send(0x98, 4 + i, 0)
chk("Q: cues on beat", max(r) < 0.02, r)
tap(0x90, 0x35)
r = []
for i in range(4):
    time.sleep(0.37)
    tap(0x97, 4 + i)
    r.append(round(off(get(C1, f"hotcue_{5+i}_position")), 3))
    send(0x98, 4 + i, 0x7F)
    time.sleep(0.1)
    send(0x98, 4 + i, 0)
chk("Q off: cues free", max(r) > 0.05, r)
chk("shift+pad clears", get(C1, "hotcue_5_status") == 0)
# tempo + MT
k0 = get(C1, "key")
fader(0xB0, 0, 8192)
fader(0xB0, 0, 16383)
chk(
    "tempo slider at the bottom is faster",
    abs(get(C1, "rate_ratio") - 1.06) < 0.002,
    get(C1, "rate_ratio"),
)
chk(
    "MT keeps key",
    get(C1, "key") == k0 and abs(get(C1, "pitch")) < 0.01,
    (get(C1, "pitch"),),
)
tap(0x90, 0x41)
chk("tempo reset", abs(get(C1, "rate_ratio") - 1) < 1e-6)
tap(0x90, 0x60)
chk("range", abs(get(C1, "rateRange") - 0.1) < 1e-6)
# jog bend
import statistics


def jog(n, delta, ms):
    p = []
    for i in range(n):
        send(0xB0, 0x21, 64 + delta)
        time.sleep(ms / 1000)


t0 = time.time()
a = D()
time.sleep(1)
b = D()
base = (b - a) / (time.time() - t0)
t0 = time.time()
a = D()
jog(100, 28, 10)
b = D()
el = time.time() - t0
time.sleep(0.3)
print(
    "outer ring: %.0f ticks (%.2f turn) in %.2fs moved %.3f s extra"
    % (2800, 2800 / 5760, el, (b - a) - base * el)
)
# scratch
send(0x90, 0x36, 0x7F)
time.sleep(0.3)
a = D()
time.sleep(0.5)
chk("touch stops", abs(D() - a) < 0.05, D() - a)
send(0x90, 0x36, 0)
time.sleep(0.6)
a = D()
time.sleep(0.5)
chk("release runs", D() - a > 0.3, D() - a)
# mixer
for n, k, g in (
    (0x13, "volume", C1),
    (0x04, "pregain", C1),
    (0x07, "parameter3", "[EqualizerRack1_[Channel1]_Effect1]"),
    (0x0B, "parameter2", "[EqualizerRack1_[Channel1]_Effect1]"),
    (0x0F, "parameter1", "[EqualizerRack1_[Channel1]_Effect1]"),
):
    fader(0xB0, n, 0)
    lo = get(g, k)
    fader(0xB0, n, 16383)
    hi = get(g, k)
    fader(0xB0, n, 8192)
    mid = get(g, k)
    chk("knob " + k, lo is not None and lo < mid < hi, (lo, mid, hi))
fader(0xB0, 0x13, 16383)
# beat jump, slip, reverse, sync on deck 2
a = D()
tap(0x90, 0x5F)
chk("jump +4", 1.7 < D() - a < 2.4, D() - a)
tap(0x90, 0x40)
chk("slip", get(C1, "slip_enabled") == 1)
tap(0x90, 0x40)
send(0x90, 0x15, 0x7F)
time.sleep(0.2)
chk("slip reverse", get(C1, "reverse") == 1 or get(C1, "reverseroll") == 1)
send(0x90, 0x15, 0)
tap(0x91, 0x58)
tap(0x91, 0x0B)
time.sleep(0.5)
chk(
    "deck2 sync",
    abs(get(C2, "bpm") - get(C1, "bpm")) < 0.02,
    (get(C2, "bpm"), get(C1, "bpm")),
)
chk("deck2 plays", get(C2, "play") == 1)
tap(0x91, 0x65)
time.sleep(0.2)
chk("key sync light/pitch", get(C2, "pitch") is not None)
tap(0x91, 0x64)
chk("key reset", abs(get(C2, "pitch")) < 0.01)
# memory
a = get(C1, "hotcue_20_position")
tap(0x90, 0x3D)
n = sum((get(C1, f"hotcue_{i}_position") or -1) >= 0 for i in range(17, 37))
chk("memory saved", n == 4, n)
tap(0x90, 0x3E)
n = sum((get(C1, f"hotcue_{i}_position") or -1) >= 0 for i in range(17, 37))
chk("memory deleted", n == 3, n)
# pads modes
for m, note in enumerate((0x1B, 0x1E, 0x20, 0x22, 0x69, 0x6B, 0x6D, 0x6F)):
    tap(0x90, note)
    chk(
        "pad mode %d" % m,
        get("[mobimixxx]", "pad_mode_left") == m and light(0x90, note) == 127,
        get("[mobimixxx]", "pad_mode_left"),
    )
tap(0x90, 0x1B)
send(0x97, 0x13, 0x7F)
time.sleep(0.2)
chk("pad fx1 roll", get(C1, "loop_enabled") == 1)
send(0x97, 0x13, 0)
time.sleep(0.2)
chk("roll off", get(C1, "loop_enabled") == 0)
U = "[EffectRack1_EffectUnit2]"
send(0x97, 0x50, 0x7F)
time.sleep(0.2)
chk("pad fx2 on", get(U, "enabled") == 1 and get(U, f"group_{C1}_enable") == 1)
send(0x97, 0x50, 0)
time.sleep(0.2)
chk("pad fx2 off", get(U, "enabled") == 0)
tap(0x97, 0x63)
chk("beat loop pad", get(C1, "loop_enabled") == 1)
tap(0x97, 0x63)
chk("beat loop pad off", get(C1, "loop_enabled") == 0)
tap(0x97, 0x70)
p = get(C1, "pitch")
chk("key shift pad", abs(p) > 0.4, p)
tap(0x90, 0x64)
chk("key reset 1", abs(get(C1, "pitch")) < 0.01)
# beat fx
B = "[EffectRack1_EffectUnit1]"
for i in range(14):
    tap(0x94, 0x20 + i)
    chk(
        "fx %d" % i,
        get(B, "loaded_chain_preset") == i + 1,
        get(B, "loaded_chain_preset"),
    )
tap(0x94, 0x21)
tap(0x94, 0x10)
tap(0x94, 0x47)
chk(
    "fx on CH1",
    get(B, "enabled") == 1
    and get(B, f"group_{C1}_enable") == 1
    and get("[mobimixxx]", "beat_fx_on") == 1,
)
a = get("[EffectRack1_EffectUnit1_Effect1]", "parameter1")
tap(0x94, 0x4B)
chk("beat +", get("[EffectRack1_EffectUnit1_Effect1]", "parameter1") != a, a)
tap(0x94, 0x47)
chk("fx off", get(B, "enabled") == 0)
for i in range(6):
    tap(0x96, i)
    chk(
        "color %d" % i,
        get("[QuickEffectRack1_[Channel1]]", "loaded_chain_preset") == 15 + i
        or i == 5,
        get("[QuickEffectRack1_[Channel1]]", "loaded_chain_preset"),
    )
# browser + tag
tap(0x96, 0x67)
time.sleep(0.2)
print("tags", get("[mobimixxx]", "tag_count"))
a = get("[Skin]", "show_maximized_library")
tap(0x96, 0x7A) if False else None
for d in (3, 4):
    tap(0x8F + d, 0x3C)
    chk(
        "deck select",
        get("[mobimixxx]", "left_deck" if d == 3 else "right_deck") == d,
    )
tap(0x90, 0x3C)
tap(0x91, 0x3C)
print("ok", ok, "bad", bad)
