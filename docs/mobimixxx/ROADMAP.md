# mobimixxx roadmap

**Goal:** match the functions and on-screen workflow of an XDJ-AZ, or two
CDJ-3000s and a DJM mixer, with a DDJ-FLX10 and a Windows tablet.

## How changes are tracked

- `mobimixxx` is the working branch. `2.6` stays as Mixxx left it.
- Each feature is its own commit, so one can be reviewed or reverted alone.
- Every build meant for testing has a tag (`v0.1-proof`, `v0.2-...`).
- Compare everything against Mixxx with `git diff b90225a79f mobimixxx`.
- Upstream files are changed as little as possible. New files carry
  `mobimixxx` in the name, and changes inside upstream files are marked with a
  `mobimixxx:` comment.

## Status

| Area | State |
| --- | --- |
| Windows build with stems | Works on the desktop |
| FLX10 lights, all four decks | Written, needs testing on the FLX10 |
| Jog dial information (no waveform) | Written, needs testing on the FLX10 |
| Beat FX, Color FX, pad modes | Written, needs testing on the FLX10 |
| Memory cues on CUE/LOOP CALL | Written, needs testing |
| XDJ-AZ-style skin | In progress |
| Sticks open by themselves | Next |
| Rekordbox waveforms on screen | Next |
| Stem files matched to rekordbox tracks | Next |
| OneLibrary | Planned |
| Full-screen start at power on | Planned |
| Waveforms on the jog dials | Experiment, on its own branch |

## Known differences from an XDJ-AZ

- Enigma Jet, Stretch, Mobius Saw and Mobius Tri are stand-ins. Mixxx has no
  matching effects yet.
- MIX POINT LINK works as Master Tempo, and MIX POINT SELECT shifts the key.
  Mix Point Link itself is a rekordbox feature.
- Stems must be made beforehand. There is no live separation.
- Nothing is written to the USB stick.
