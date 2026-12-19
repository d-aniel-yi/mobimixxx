#!/usr/bin/env python3
"""Records the sound of mobimixxx with every effect off and on.

The other tests look at controls. This one plays the same bars with and without
an effect and fails if the sound is the same.

Needs the test bridge (MOBIMIXXX_TEST_MIDI), PulseAudio with a null sink as the
main output, parec, numpy and a track on deck 1.

Usage: test_fx_sound.py /tmp/midi n.monitor
"""

import re
import subprocess
import sys
import time

import numpy as np

FOLDER, MONITOR = sys.argv[1:3]
RATE = 44100
DECK = "[Channel1]"
UNIT = "[EffectRack1_EffectUnit1]"
BEAT = ["Low Cut Echo", "Echo", "MT Delay", "Spiral", "Reverb", "Trans", "Enigma Jet",
        "Flanger", "Phaser", "Stretch", "Slip Roll", "Roll", "Mobius Saw", "Mobius Tri"]
COLOR = ["Space", "Dub Echo", "Crush", "Pitch", "Noise", "Filter"]


def write(line):
    with open(f"{FOLDER}/in", "a") as file:
        file.write(line + "\n")


def send(*data):
    write(" ".join(f"{byte:02x}" for byte in data))
    time.sleep(0.03)


def tap(status, note):
    send(status, note, 0x7F)
    time.sleep(0.05)
    send(status, note, 0)
    time.sleep(0.1)


def fader(status, number, value):
    raw = round(value * 16383)
    send(status, number, raw >> 7)
    send(status, number + 0x20, raw & 127)


def put(key, value):
    write(f"set {key} {value}")
    time.sleep(0.08)


def get(key):
    with open(f"{FOLDER}/out") as file:
        start = len(file.read())
    write(f"get {key}")
    for _ in range(80):
        time.sleep(0.025)
        with open(f"{FOLDER}/out") as file:
            found = re.findall(re.escape(key) + r" (\S+)\n", file.read()[start:])
        if found:
            return float(found[-1])
    raise RuntimeError("no answer for " + key)


def record(during=None):
    """Sometimes parec does not get the sound in time, so try again then"""
    for _ in range(4):
        sound = record_once(during)
        if len(sound) == 2 * RATE:
            return sound
        print(f"     (recorded only {len(sound)} samples, again)", flush=True)
    raise RuntimeError("no sound")


def record_once(during):
    """The same four seconds of the track, from where it starts to sound"""
    put(f"{DECK},playposition", 0.3)
    time.sleep(0.3)
    recorder = subprocess.Popen(
        ["parec", "-d", MONITOR, "--format=s16le", f"--rate={RATE}", "--channels=2",
         "--latency-msec=20"], stdout=subprocess.PIPE)
    time.sleep(0.3)
    put(f"{DECK},play", 1)
    if during:
        during()
    time.sleep(3.6)
    recorder.terminate()
    data = recorder.stdout.read()
    put(f"{DECK},play", 0)
    time.sleep(1.5)
    sound = np.frombuffer(data[: len(data) // 4 * 4], "<i2").reshape(-1, 2).mean(1) / 32768
    start = int(np.argmax(np.abs(sound) > 0.004))
    return sound[start + RATE: start + 3 * RATE]


def describe(sound):
    spectrum = np.abs(np.fft.rfft(sound * np.hanning(len(sound)))) ** 2
    frequency = np.fft.rfftfreq(len(sound), 1 / RATE)
    edges = [20, 120, 500, 2000, 6000, 16000]
    bands = [10 * np.log10(spectrum[(frequency >= low) & (frequency < high)].sum() + 1e-9)
             for low, high in zip(edges, edges[1:])]
    blocks = sound[: len(sound) // 1102 * 1102].reshape(-1, 1102)
    return np.array(bands), np.sqrt((blocks ** 2).mean(1))


failures = 0


def compare(name, sound, reference, same=False):
    global failures
    bands = np.abs(describe(sound)[0] - reference[0]).max()
    envelope = np.sqrt(((describe(sound)[1] - reference[1]) ** 2).mean()) / reference[1].mean()
    heard = bands > 0.5 or envelope > 0.04
    good = heard != same
    failures += not good
    print(f"{'ok  ' if good else 'FAIL'} {name}: tone {bands:.1f} dB, loudness {envelope:.0%}",
          flush=True)


for channel in range(2):
    fader(0xB0 + channel, 0x13, 1)
fader(0xB0, 0x04, 0.4)
fader(0xB6, 0x17, 0.5)
fader(0xB4, 0x02, 0.5)
reference = describe(record())
compare("nothing on", record(), reference, same=True)

for target, note in (("master", 0x14), ("channel 1", 0x10)):
    tap(0x94, note)
    for index, name in enumerate(BEAT):
        tap(0x94, 0x20 + index)
        if "Roll" in name:
            # Starts from the beat that plays
            sound = record(lambda: (time.sleep(0.5), tap(0x94, 0x47)))
        else:
            tap(0x94, 0x47)
            sound = record()
        tap(0x94, 0x47)
        compare(f"Beat FX {name} on {target}", sound, reference)
compare("Beat FX off again", record(), reference, same=True)
tap(0x94, 0x11)
tap(0x94, 0x21)
tap(0x94, 0x47)
compare("Beat FX on channel 2 leaves channel 1 alone", record(), reference, same=True)
tap(0x94, 0x47)

tap(0x94, 0x14)
fader(0xB4, 0x02, 1)
tap(0x94, 0x24)
meta = get(UNIT[:-1] + "_Effect1],meta")
failures += abs(meta - 1) > 0.01
print(f"{'ok  ' if abs(meta - 1) <= 0.01 else 'FAIL'} a new effect takes the depth: {meta:.2f}")

tap(0x94, 0x4B)
tap(0x94, 0x21)
time.sleep(0.2)
beats = get(UNIT[:-1] + "_Effect1],parameter1")
failures += beats != 2
print(f"{'ok  ' if beats == 2 else 'FAIL'} a new effect takes the beats: {beats}")
tap(0x94, 0x4A)

for page, name, number in ((0, "Echo", 0), (0, "Reverb", 1), (0, "Flanger", 3)):
    tap(0x90, 0x6B)  # PAD FX 2
    pad = 0x50 + number
    compare(f"Pad FX {name}", record(lambda: send(0x97, pad, 0x7F)), reference)
    send(0x97, pad, 0)
    time.sleep(0.3)
compare("Pad FX let go", record(), reference, same=True)

tap(0x96, 0x05)  # the filter is on at the start
for index, name in enumerate(COLOR):
    for side in (0.15, 0.85):
        fader(0xB6, 0x17, side)
        tap(0x96, index)
        compare(f"Color FX {name} at {side}", record(), reference)
        tap(0x96, index)
tap(0x96, 0x05)
fader(0xB6, 0x17, 0.5)
compare("Filter in the middle", record(), reference, same=True)

print("bad", failures)
sys.exit(failures > 0)
