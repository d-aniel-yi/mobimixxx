# mobimixxx roadmap

**Goal:** match the functions and on-screen workflow of an XDJ-AZ, or two
CDJ-3000s and a DJM mixer, with a DDJ-FLX10 and a Windows tablet.

## How changes are tracked

- `mobimixxx` is the working branch. `2.6` stays as Mixxx left it.
- Each feature is its own commit, so one can be reviewed or reverted alone.
- Every build meant for testing has a branch (`builds/v0.1-proof`, `builds/v0.2-...`).
- Compare everything against Mixxx with `git diff b90225a79f mobimixxx`.
- Upstream files are changed as little as possible. New files carry
  `mobimixxx` in the name, and changes inside upstream files are marked with a
  `mobimixxx:` comment.

## Status

| Area | State |
| --- | --- |
| Windows build with stems | Works on the desktop |
| FLX10 lights, all four decks | Needs testing on the FLX10 |
| Jog dial information (no waveform) | Needs testing on the FLX10 |
| Beat FX, Color FX, pad modes | Needs testing on the FLX10 |
| Memory cues on CUE/LOOP CALL | Needs testing with a real stick |
| XDJ-AZ-style skin | First version done |
| Sticks open by themselves | Works with a generated stick |
| Rekordbox waveforms and exact tempo | Works with a generated stick |
| Stem files matched to rekordbox tracks | Works with a generated stick |
| Full-screen start, opening with Windows | Needs testing |
| Bar lines, phase meter, phrases | Works with a generated stick |
| Emergency loop when a stick is pulled | Works in a simulation |
| Key matching, track filter, Tag List, history, cue list | Works with a generated stick |
| Beat FX panel, level meter, prompt for My Settings | Works with a virtual FLX10 |
| Utility page, My Settings | Works with a generated stick |
| Enigma Jet, Stretch, Mobius and Roll effects | Measured, not yet listened to |
| Writing cues, ratings, tag list, history, My Settings to the stick | Works with a generated stick, with backups and a question first |
| History written into export.pdb as players do | Done in 0.12.0 |
| OneLibrary (read and write) | 0.13.0: read, ratings written. History and cue rows in it wait for a sample written by a OneLibrary player |
| Browse styles (full, CDJ-3000/XDJ-AZ, classic), menu and column from rekordbox | 0.14.0: works with a generated stick and the creator's export.pdb and OneLibrary |
| Vinyl speed adjust on touch and release | 0.14.0: works with a virtual FLX10; needs a feel test on the FLX10 |
| Browse categories FOLDER, DATE ADDED, LABEL and the rarer ones | 0.15.0: all but HOT CUE BANK |
| A screen skin for each player (practice for gigs) | Planned, see "After parity" |
| Waveforms on the jog dials | Experiment, on its own branch |
| Four stem decks on the Surface | Not tested yet |

## Known differences from an XDJ-AZ

[PARITY.md](PARITY.md) compares the screens item by item. Besides those:

- Enigma Jet, Stretch, Mobius Saw and Mobius Tri follow the descriptions of
  the mixer effects, so they will not sound identical.
- MIX POINT LINK works as Master Tempo, and MIX POINT SELECT shifts the key.
  Mix Point Link itself is a rekordbox feature.
- Stems must be made beforehand. There is no live separation.
- History is written to export.pdb only. A OneLibrary player's own history
  rows have not been seen yet, so they are not written to exportLibrary.db.
- The tag list is kept on the stick in a file of mobimixxx's own.

## Known issues

- Switching Beat FX can, once in a while, skip the effect for one audio
  buffer (a few milliseconds) while the new effect gets ready. No crash.

## After parity: 1.1

Ideas for once the players are matched.

1. **Software eject.** Done in 0.11.0: ⏏ USB in the browse bar.
2. **Smart caching and drive protection.** Done in 0.11.0: each deck plays a
   copy of its track on this computer, so a pulled stick is not heard, and
   writing to a stick only ever replaces whole files (see StickWriter).
3. **A screen for each player, for gig practice.** BROWSE (0.14.0) changes
   how browsing works, but every style still looks like the XDJ-AZ. Next:
   whole-screen skins that follow each player's own screen and flow, so the
   app can be used to practise on whatever a venue has. The hardware can't
   be matched, but the screen can:
   - CDJ-3000 / XDJ-AZ: the current skin.
   - CDJ-2000NXS2 / XDJ-1000MK2: smaller touch screen, its own waveform and
     browse layout.
   - CDJ-2000 / XDJ-700: the older screen and menus.
   - XDJ-RR / XDJ-RX2 / XDJ-RX3: the all-in-one screen, with two decks side
     by side; no touch on the RR and RX2.
   Each skin would set the matching BROWSE style by itself. Original
   graphics only, from each player's manual, as now.

## Publishing a version

1. Raise `res/skins/mobimixxx/version.txt` and describe it in the changelog
   under `## v<version>`.
2. Push to `mobimixxx` and wait for the Windows build to pass.
3. Push the same commit to `builds/v<version>-<name>`. That publishes the
   release that CHECK FOR UPDATE in the app installs.
