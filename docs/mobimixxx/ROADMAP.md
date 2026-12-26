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
| Browse categories FOLDER, DATE ADDED, LABEL and the rarer ones | 0.15.0; HOT CUE BANK in 0.17.0, tried with a made-up OneLibrary stick: needs one made by rekordbox |
| A screen skin for each player (practice for gigs) | 0.16.0: CDJ-2000NXS2 / XDJ-1000MK2, XDJ-RX3, XDJ-RX2 / XDJ-RR, CDJ-2000 / XDJ-700 and CDJ-3000, with the XDJ-AZ. Close in layout, not pixel copies |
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
3. **A screen for each player, for gig practice.** Done in 0.16.0 (see
   README, SCREEN); their menus in 0.22.0: the older players' UTILITY list
   and the CDJ-3000 / XDJ-AZ SHORTCUT; the XDJ-RX3's SHORTCUT, with
   NEEDLE LOCK, in 0.26.0. Its UTILITY stays mobimixxx's own, as its menu
   layout is not confirmed from its manual.
4. **Record the mix.** Done in 0.18.0: REC to WAV, FLAC or MP3 320, copied
   whole to the stick when REC stops.
5. **Tracklist export.** Done in 0.18.0: a text tracklist and a cue sheet
   with each recording, and EXPORT TRACKLIST for a set without one.
6. **Stick check before a gig.** Done in 0.19.0: CHECK USB STICK.
7. **Gig profiles.** Done in 0.20.0: GIG PROFILE, with MATCH THE PLAYERS
   (stems and hot cues) and MY GIG 1 and 2. Not limited: the FLX10's four
   decks, which would need deck 3 and 4 messages remapped on the hardware.
8. **Touch hot cues and loops on every screen.** Done in 0.21.0: TOUCH PADS.

## Other platforms

macOS (Apple Silicon) and Linux (x64, arm64) are built and checked on every
change since 0.23.0 and attached to releases, untested with real sticks and
the FLX10. To try:

- the FLX10's sound and MIDI on macOS and Linux;
- finding and ejecting sticks (`/Volumes` with `diskutil`; `/media` and
  `/run/media` with `udisksctl`);
- installing beside a regular Mixxx (under its own name since 0.27.0);
- signing the macOS app, if it is ever shared.

## Publishing a version

1. Raise `res/skins/mobimixxx/version.txt` and describe it in the changelog
   under `## v<version>`.
2. Push to `mobimixxx` and wait for the Windows build to pass.
3. Push the same commit to `builds/v<version>-<name>`. That publishes the
   release that CHECK FOR UPDATE in the app installs.
