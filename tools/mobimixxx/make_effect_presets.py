#!/usr/bin/env python3
"""Writes the effect chain presets that the FLX10 mapping selects by position.

The file name order is the position, so keep it in step with BEAT_FX and the
Sound Color FX list in res/controllers/mobimixxx-DDJ-FLX10-scripts.js.
"""

from pathlib import Path
from xml.sax.saxutils import escape

OUT = Path(__file__).resolve().parents[2] / "res" / "effects" / "mobimixxx"
N, L, LEFT, RIGHT, BOTH = (
    "NONE",
    "LINKED",
    "LINKED_LEFT",
    "LINKED_RIGHT",
    "LINKED_LEFT_RIGHT",
)


def echo(time=1.0, feedback=0.6, pingpong=0.0, link=L):
    return (
        "echo",
        [
            ("delay_time", time, N),
            ("feedback_amount", feedback, N),
            ("pingpong_amount", pingpong, N),
            ("send_amount", 0.0, link),
            ("quantize", 1, N),
            ("triplet", 0, N),
        ],
    )


def filt(lpf=22050, hpf=13, q=0.707107, lpf_link=LEFT, hpf_link=RIGHT):
    return (
        "filter",
        [("lpf", lpf, lpf_link), ("q", q, N), ("hpf", hpf, hpf_link)],
    )


def reverb(decay=0.7, link=L, damping=0.2):
    return (
        "reverb",
        [
            ("decay", decay, N),
            ("bandwidth", 0.9, N),
            ("damping", damping, N),
            ("send_amount", 0, link),
        ],
    )


def flanger(speed=8, regen=0.35):
    return (
        "flanger",
        [
            ("speed", speed, N),
            ("width", 6.39, N),
            ("manual", 6.61, N),
            ("regen", regen, N),
            ("mix", 1.0, L),
            ("triplet", 0, N),
        ],
    )


def phaser(period=4, feedback=0.4, stages=8, stereo=0):
    return (
        "phaser",
        [
            ("lfo_period", period, N),
            ("feedback", feedback, N),
            ("range", 1.0, N),
            ("stages", stages, N),
            ("depth", 0.5, L),
            ("triplet", 0, N),
            ("stereo", stereo, N),
        ],
    )


def glitch(time=1.0):
    return (
        "glitch",
        [("delay_time", time, N), ("quantize", 1, N), ("triplet", 0, N)],
    )


def tremolo():
    return (
        "tremolo",
        [
            ("depth", 1, L),
            ("rate", 1, N),
            ("width", 0.5, N),
            ("waveform", 0.02, N),
            ("phase", 0, N),
            ("quantize", 1, N),
            ("triplet", 0, N),
        ],
    )


def crush():
    # 16 bit in the middle, coarser to either side
    return (
        "bitcrusher",
        [("bit_depth", 16, BOTH, 1), ("downsample", 1.0, BOTH, 1)],
    )


def pitch():
    return (
        "pitchshift",
        [
            ("pitch", 0.0, L),
            ("range", 1.0, N),
            ("semitonesMode", 0, N),
            ("formantPreserving", 0, N),
        ],
    )


def noise():
    return ("whitenoise", [("dry_wet", 0, BOTH)])


# Enigma Jet, Stretch and the two Mobius effects have no Mixxx equivalent.
# Those four are stand-ins with a similar role.
BEAT_FX = [
    ("LOW CUT ECHO", [filt(lpf_link=N, hpf_link=RIGHT), echo()]),
    ("ECHO", [echo()]),
    ("MT DELAY", [echo(0.5, 0.35, 0.5)]),
    ("SPIRAL", [echo(1.0, 0.7), reverb(0.5)]),
    ("REVERB", [reverb()]),
    ("TRANS", [tremolo()]),
    ("ENIGMA JET", [flanger(16, 0.7), phaser(4, 0.6)]),
    ("FLANGER", [flanger()]),
    ("PHASER", [phaser()]),
    ("STRETCH", [glitch(0.25)]),
    ("SLIP ROLL", [glitch()]),
    ("ROLL", [glitch()]),
    ("MOBIUS SAW", [phaser(4, 0.8, 12)]),
    ("MOBIUS TRI", [phaser(4, -0.8, 12, 1)]),
]
COLOR_FX = [
    ("SPACE", [filt(), reverb(0.8, BOTH)]),
    ("DUB ECHO", [filt(), echo(0.75, 0.65, 0.0, BOTH)]),
    ("CRUSH", [filt(), crush()]),
    ("PITCH", [pitch()]),
    ("NOISE", [filt(), noise()]),
    ("FILTER", [filt(q=1.2)]),
]


def effect_xml(effect):
    name, parameters = effect
    rows = []
    for parameter in parameters:
        key, value, link = parameter[:3]
        inverted = parameter[3] if len(parameter) > 3 else 0
        rows.append(
            f"    <Parameter>\n     <Id>{key}</Id>\n"
            f"     <Value>{value}</Value>\n"
            f"     <LinkType>{link}</LinkType>\n"
            f"     <LinkInversion>{inverted}</LinkInversion>\n"
            "     <Hidden>0</Hidden>\n    </Parameter>\n"
        )
    return (
        "  <Effect>\n   <MetaParameterValue>0.5</MetaParameterValue>\n"
        f"   <Id>org.mixxx.effects.{name}</Id>\n"
        "   <BackendType>Built-In</BackendType>\n   <Parameters>\n"
        + "".join(rows)
        + "   </Parameters>\n  </Effect>\n"
    )


def main():
    OUT.mkdir(parents=True, exist_ok=True)
    for old in OUT.glob("*.xml"):
        old.unlink()
    for index, (name, effects) in enumerate(BEAT_FX + COLOR_FX, 1):
        xml = (
            "<?xml version='1.0' encoding='utf-8'?>\n<EffectChain>\n"
            f" <Name>{escape(name)}</Name>\n <MixMode>DRY/WET</MixMode>\n"
            " <SuperParameterValue>0.5</SuperParameterValue>\n <Effects>\n"
            + "".join(effect_xml(effect) for effect in effects)
            + " </Effects>\n</EffectChain>\n"
        )
        (OUT / f"{index:02} {name}.xml").write_text(xml, encoding="utf-8")


if __name__ == "__main__":
    main()
