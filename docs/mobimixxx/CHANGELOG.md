# mobimixxx changes

## v0.27.0

- macOS and Linux: mobimixxx installs under its own name, beside a regular
  Mixxx: `mobimixxx.app` and the `mobimixxx` package, each with mobimixxx's
  icon, version and its own settings folder (`~/Library/Application
  Support/mobimixxx`, `~/.mobimixxx`). It never takes over an old Mixxx's
  settings.

## v0.26.0

- XDJ-RX3 screen: SHORTCUT in the status bar, as on the XDJ-AZ and
  CDJ-3000, with a row of its own: NEEDLE LOCK, VINYL START and VINYL BRAKE.
- NEEDLE LOCK (UTILITY > PLAYER): touching the overview waveform of a
  playing deck does not jump; a stopped deck still jumps.

## v0.25.0

- FOLDER shows every audio file on the stick, as a player does, also those
  rekordbox did not export: they load as plain files, analysed by mobimixxx,
  and nothing is written back for them. "♪ files here" lists the files right
  in a folder that also has folders.

## v0.24.0

- GRID ADJUST on the screen (GRID in the status bar), on every screen:
  slide, BPM, HALF, DOUBLE, SNAP GRID (CUE), BEAT HERE, SHIFT GRID and
  RESET for the deck on each side.

## v0.23.0

- macOS (Apple Silicon) and Linux (x64 and arm64) builds, made and checked
  on every change and attached to each release. Untested with real sticks
  and the FLX10: see Getting started in the README.
- CHECK FOR UPDATE on macOS and Linux looks for that platform's download
  and opens the release page to install it.

## v0.22.0

- Player menus: the CDJ-2000NXS2 / XDJ-1000MK2, XDJ-RX2 / XDJ-RR and
  CDJ-2000 screens open UTILITY as a list in those players' order, changed
  with a touch; MOBIMIXXX SETTINGS opens the rest.
- SHORTCUT on the XDJ-AZ and CDJ-3000 screens (status bar): QUANTIZE, SLIP
  and MASTER TEMPO for each side, QUANTIZE BEAT VALUE, PLAY MODE, HOT CUE
  AUTO LOAD, AUTO CUE and LOAD LOCK.
- Fixed: HOT CUE COLOR, HOT CUE AUTO LOAD, LOAD WITHOUT ASKING, the WRITE TO
  USB switches, A. CUE and S. CUE could be turned off on screen but not back
  on.

## v0.21.0

- TOUCH PADS (UTILITY > BROWSE AND SCREEN): CUE, PLAY, hot cues A to H in
  their colours, LOOP 4, IN, OUT and EXIT / RELOOP under the decks, on every
  screen, for playing without a controller.

## v0.20.0

- GIG PROFILE on UTILITY: one touch sets SCREEN and browsing for the
  players at a gig (XDJ-AZ, CDJ-3000 + DJM, CDJ-2000NXS2 + DJM, XDJ-RX3,
  XDJ-RX2 / XDJ-RR, CDJ-2000 / NXS).
- MATCH THE PLAYERS: no stems, and only the players' hot cues (8, or 3 on a
  CDJ-2000 / NXS) on the pads.
- MY GIG 1 and 2 keep the screen, browsing and player settings.

## v0.19.0

- CHECK USB STICK on UTILITY > USB STICK: before a gig, lists missing or
  unreadable files, tracks with no analysis, beat grid or waveform from
  rekordbox, stem files that are broken or the wrong length, stem files for
  no track, an unreadable database and too little free space. Only reads
  the stick; the result is kept in Music\mobimixxx\Stick checks.

## v0.18.0

- REC records to Music\mobimixxx\Recordings as WAV, FLAC or MP3 320,
  with a cue sheet and a text tracklist; REC lights while recording and the
  status bar shows its time. UTILITY > REC AND SET holds the settings.
- REC TO: COMPUTER, THEN USB STICK copies the finished recording whole to
  mobimixxx\Recordings on the stick when REC stops; ⏏ USB waits for it.
- EXPORT TRACKLIST saves the set so far, with times, to
  Music\mobimixxx\Tracklists and the stick.
- Fixed: the REC button did not light while recording.

## v0.17.1

- FOLDER is a tree, as on a player: the top of the stick first, the browse
  knob goes into a folder, BACK goes up one. A folder shows its tracks and
  those of the folders in it.
- HOT CUE BANK pads light in each cue's own colour (with HOT CUE COLOR on),
  from rekordbox's colour table as Beat Link lists it.

## v0.17.0

- HOT CUE BANK: rekordbox's hot cue bank lists, read from a stick's
  OneLibrary database, as a browse category. Loading a track from a list
  puts the list on the deck (BANK in the status bar); the HOT CUE pads then
  load each cue's track and jump to the cue, playing on if the deck was
  playing. A track loaded from anywhere else takes the list off.

## v0.16.1

- XDJ-RX3 screen: a BEAT FX SELECT strip, every Beat FX at a touch.
- CDJ-2000NXS2 / XDJ-1000MK2 screen: the waveform is a short strip, as on
  the player, and the whole track takes the rest.

## v0.16.0

- SCREEN on UTILITY > BROWSE AND SCREEN: the screen of the player you'll
  find at a gig, each a skin of its own, switched live, that sets its BROWSE
  style and keeps the stick open:
  - CDJ-2000NXS2 / XDJ-1000MK2: two screens, Beat FX between.
  - XDJ-RX3: stacked waveforms, deck rails, X-PAD beat lengths on the
    screen.
  - XDJ-RX2 / XDJ-RR: details on top, stacked waveforms, whole tracks below.
  - CDJ-2000 / XDJ-700: the older blue and white look.
  - CDJ-3000: two CDJ-3000 screens with artwork, phrases and hot cues.
- The 2/2-4/4 DECK buttons show only on the XDJ-AZ screen.
- Skins can build on another's style sheet (`<Style base=...>`).

## v0.15.0

- The rest of rekordbox's browse categories, offered when the stick's menu
  has them: FOLDER, DATE ADDED, LABEL, REMIXER, ORIGINAL ARTIST, COLOR,
  TIME, BITRATE, FILE NAME, COMMENTS and DJ PLAY COUNT. Read from export.pdb
  or OneLibrary.
- BACKGROUND now colours the waveforms, the beat and phrase strips and the
  deck panels too.
- The in-app test reads the tempo and cue times from the loaded track, so it
  runs with any track.
- ROADMAP: a screen skin for each player is planned, for practising on what
  a gig has.

## v0.14.0

- UTILITY has two pages: PLAYER AND MIXER, and BROWSE AND SCREEN.
- BROWSE: FULL, PLAYER (as a CDJ-3000 or XDJ-AZ) or CLASSIC (as a
  CDJ-2000NXS2, XDJ-1000, XDJ-RR or XDJ-RX), each a set of the settings
  below, which can also be changed on their own:
  - CATEGORIES: all, or those set up in rekordbox (Preferences > Device),
    in its order, read from export.pdb or OneLibrary. New categories:
    RATING and SEARCH.
  - MENU: buttons at the side, or a list of the categories that BACK goes
    up to, as on older players.
  - TRACK COLUMNS: all, or the title and one more: the column chosen in
    rekordbox, or one set here.
  - TOUCH LISTS: off makes the browse lists ignore touches, so only the
    browse knob moves through them.
- INFO is also in the browse bar, and shows the track chosen in the list
  (or a deck's, with INFO SHOWS DECK TRACK).
- VINYL SPEED ADJ: a touch of the platter slows the deck down over the
  VINYL BRAKE time, letting go speeds it up over the VINYL START time.
- BACKGROUND: black, grey, navy or brown.

## v0.13.0

- OneLibrary: mobimixxx now opens the stick's OneLibrary database
  (exportLibrary.db), the one newer players such as the XDJ-AZ read.
  - A stick that has only exportLibrary.db (no export.pdb) is found and
    browsed like any other.
  - Ratings are saved to exportLibrary.db as well as export.pdb, with the
    usual question and a backup of each.
  - Cues stay in the ANLZ files, where rekordbox itself puts them for
    OneLibrary players. History stays in export.pdb.
  - Reading the database writes nothing to the stick.
- The note in the save question about OneLibrary players is gone, as it
  no longer applies.

## v0.12.0

- HISTORY is now written into the stick's export.pdb the way a player does
  it: at EXIT (or ⏏ USB) the session becomes the next "HISTORY nnn"
  playlist, which rekordbox imports when the stick is plugged in. Matched
  against an export.pdb from a real player. Only the history pages, new
  free pages and the header change; a stick without history tables (or
  without room) gets the playlist file as before. Saved twice in one
  session (⏏ USB, then EXIT), the second one holds only the tracks since.
- The OneLibrary key (from pyrekordbox) is in the source, ready for
  reading and writing OneLibrary.
- A README for the project.

## v0.11.0

- ⏏ USB in the browse bar ejects a stick, as there is no eject button on a
  hub: it saves what belongs on the stick (cues, tag list, history, with
  the usual question), takes its tracks off the decks and makes it safe to
  pull out. Decks keep their tracks (see below), so it works while they
  play.
- A track loaded on a deck is copied to this computer first, and the deck
  plays the copy until the next track is loaded. Pulling a stick out,
  even the wrong one, no longer stops the music; a notice says which
  stick went and which decks play on. (Files over 120 MB are still read
  from the stick, with the emergency loop as before.)
- Cues of a track whose stick is gone are no longer offered for saving.

## v0.10.0

Writing to the stick (first part):

- Hot cues and memory cues you change are saved to the track's analysis
  files when the track leaves the deck or when you press EXIT. Cues you
  did not touch keep their colours and comments exactly.
- INFO > RATING: touch a star to rate the track (the same star again
  clears it). The stars are saved to the stick's export.pdb, and ratings
  already on the stick now show.
- TAG LIST: each stick keeps its own tag list (up to 100 tracks), saved
  to PIONEER/mobimixxx/taglist.m3u8 at EXIT and loaded again next time.
- HISTORY: at EXIT, the tracks played from each stick are saved as
  PIONEER/mobimixxx/history/HISTORY <date time>.m3u8, a playlist rekordbox
  can import. (Players write history into export.pdb itself; that comes
  later.)
- UTILITY > SAVE MY SETTINGS writes the player settings (quantize, auto
  cue level, beat jump, tempo range and so on) to the stick, the way
  rekordbox reads them.
- UTILITY > WRITE TO USB picks what may be written: CUES, HISTORY, MY
  SETTINGS, RATING, TAG LIST. ASK FIRST (on by default) asks before
  every save.
- Before a file is changed for the first time, a copy goes to
  PIONEER/mobimixxx/backup on the stick. The last 5 sessions are kept.
- Note: players that read the newer OneLibrary database (such as the
  XDJ-AZ) will not see these changes yet; the rekordbox-format files are
  updated. When a stick has OneLibrary, the first question of the session
  says so.

Player features:

- MEMORY, DELETE and CALL ◀ ▶ under each deck's cue list (CUES), as on a
  player: MEMORY saves a memory cue where the deck is (or the loop that
  plays), CALL moves between memory cues with the deck paused, DELETE
  removes the one the deck is at. They are saved to the stick with the
  other cues.
- UTILITY > PLAY MODE: SINGLE (the XDJ-AZ default) stops at the end of a
  track; CONTINUE loads and plays the next track of the list it came from.
- Touching the search box brings up an on-screen keyboard, as on a
  player (a mouse or a real keyboard works as before).
- GENRE and YEAR categories in browse. Touching the genre on INFO now
  opens the genre list.
- S. CUE (Smart Cue) in the top bar: when on, a hot cue you set or play
  from becomes the cue point, as on the XDJ-AZ. Off at first.
- UTILITY > VINYL START: in vinyl mode, PLAY speeds the deck up over
  0.5, 1 or 2 seconds, like a turntable. PLAY again during it stops.
- UTILITY > LOAD LOCK: UNLOCK lets a track load onto a deck that plays.
- The whole-track waveform follows WAVEFORM (3 BAND, RGB or BLUE) too.
- UTILITY > HOT CUE > AUTO LOAD: off, a track loads without its hot cues.
  Saving its cues then keeps the stick's hot cues, except on pads you set.
- UTILITY > HOT CUE > COLOR: pads light in each cue's own colour (on, as
  before) or green for cues and orange for loops (off), as on a player.
- UTILITY > DIVISIONS: the whole-track waveform shows its phrases (as at
  first) or a time scale every 30 seconds, as on the XDJ-AZ.
- UTILITY > CROSSFADER and CH FADER CURVE 1 to 3, PHONES STEREO or MONO
  SPLIT, and EQ or ISO (EQ: +12 to -26 dB with kills, as a DJM in EQ mode;
  ISO, as before, cuts deeper), as on a DJM.
- UTILITY > TALKOVER: OFF or how far the music goes down while the mic
  is on, -24 to -6 dB as on a DJM (-18 dB at first).
- UTILITY now takes the whole screen, and is rearranged so everything fits, SAVE MY SETTINGS among the
  buttons at the bottom.

## v0.9.1

- SHIFT and the browse knob zoom the waveforms the right way round:
  counter-clockwise out, clockwise in.

## v0.9.0

- AUTO CUE: A. CUE in the top bar. A loaded track waits at the memory cue or
  hot cue closest to its start, or at its first sound, as set in AUTO CUE
  LEVEL on UTILITY. Without one of those cues, at its first sound. Also read
  from MY SETTINGS.
- INFO in the top bar shows the details of the track on a deck. Touch the
  artist, album, genre, BPM or key to see the tracks of the stick that share it.
- PLAYLIST BANK: four places under the playlists. Choose a playlist, then touch
  an empty bank to keep it there; touch the bank to open it. The bin, then a
  bank, empties it.

## v0.8.0

- Touch KEY beside a waveform to shift the key. Every step shows the key it
  gives, in green if it matches the master.
- Touch BEAT JUMP to choose 1/2 to 64 beats. It starts at 16, as on a player.
- Quantize to 1/8, 1/4, 1/2 or 1 beat: touch the value beside Q. Cues, loops and
  jumps follow it. With SYNC on, jumps stay on the beat. Also read from MY
  SETTINGS.
- UTILITY: the waveforms in 3 BAND, RGB or BLUE, and the playhead in the centre
  or on the left.
- PREVIEW on the browse screen shows or hides the waveforms and artwork.

## v0.7.2

- BEAT FX and PAD FX 2 can be heard. The effects inside the unit were off, so
  the lights came on and the sound stayed the same.
- Switching to a SOUND COLOR FX starts where the COLOR knob is. It used to do
  nothing until the knob moved.
- A newly chosen Beat FX takes the beats and the LEVEL/DEPTH that are set.
- As loud as before v0.7.1 again. A loud track reaches the red of the meters
  with the trim at 11 o'clock.
- A limiter on the main output, so two loud tracks together do not crackle.

## v0.7.1

- Swipe the track list, playlists, artists and other lists to scroll them, and
  the track list sideways too. The list glides on; touch it to stop. Tap to
  choose, tap twice to load, rest a finger on a waveform to hear it.
- 6 dB of headroom, so two loud tracks with their trims in the middle do not
  clip. Everything is 6 dB quieter than before; make up for it with MASTER LEVEL.
- The level meters show dB in even steps. They used to be full long before
  anything clipped.
- Against gaps in the sound: Windows no longer slows the app down to save power,
  the app goes before background programs, and a loaded track is read into
  memory, so a slow USB stick is not heard.
- UTILITY counts sound dropouts and late reads from the stick.
- No boxes beside the BPM in the track list.

## v0.7.0

New screens, laid out like those of an XDJ-AZ. [PARITY.md](PARITY.md) lists what
matches and what does not yet.

- Browse: buttons for playlists, matching tracks, artists, albums, tracks, keys,
  tempos, history and the tag list. The browse knob opens lists and loads
  tracks, and BACK returns to the list.
- The track list shows the waveform and artwork of every track. Hold a finger on
  the waveform to hear that part in the headphones.
- 2 DECK has tall deck panels with track number, time, tempo and BPM, a strip of
  hot cues, and stick, key, beat jump, loop and quantize beside each waveform.
- The Beat FX panel shows the tempo, three beat values and the time.
- Black and grey with blue and orange, like the players. Three text sizes.
- Stem buttons no longer push one playhead out of line with the other.
- Starts in 2 DECK. 2/4 DECK and 4 DECK are still there.

## v0.6.2

- VINYL BRAKE on the UTILITY page: PLAY/PAUSE slows the deck to a stop in 0.5,
  1 or 2 seconds. It is off by default and works while VINYL is lit. Pressing
  PLAY/PAUSE again before it stops plays on.

## v0.6.1

- The FLX10 always gets the mobimixxx mapping. A simple mapping from the first
  test build was still in the app and could be used instead, for example on
  another USB port or PC. It had no quantize button, no Sound Color FX, no Beat
  FX, few lights and a jog ring that bent far too much. It is gone now.
- The tempo slider was upside down. Down is faster now, as on a CDJ.
- The position of all knobs and faders is asked for again if the controller
  does not answer at once. UTILITY shows whether it did.
- New logo on the app and the start screen.

## v0.6.0

- CHECK FOR UPDATE on the UTILITY page installs the latest version and opens
  the app again. It looks only when it is pressed, and not while music plays.
- "Go back to the previous version" undoes an update. Settings are kept.

## v0.5.1

- Holding KEY SYNC on the FLX10 switches master tempo, as in rekordbox.
- Holding KEY SYNC or VIEW no longer also does what a short press does.
- Faders and knobs are read when the app starts. Channels are silent until the
  position of their fader is known, instead of fully open.
- Button lights are sent again, so that a lost message cannot leave one lit
  that is off. This could make headphone CUE seem stuck.
- A button that bounces counts as one press.

## v0.5

After the first test with the FLX10.

- Opening `mixxx.exe` is now the same as `Start mobimixxx.bat`. Before, it used
  plain Mixxx settings without the skin and the FLX10 mapping.
- All four decks and 16 samplers exist before the controller starts. Decks 3
  and 4 could miss lights before. Lights are sent again after the start.
- Master tempo is on and quantize is off by default. Existing settings are
  changed once.
- A hot cue plays on when the deck was stopped. UTILITY has the old behaviour,
  which only plays while the pad is held.
- The outer ring of the jog bends about a tenth as much, and no longer depends
  on the sound buffer. LIGHT, NORMAL and STRONG are on the UTILITY page.
- A stick with My Settings asks whether to load them when it is plugged in.
  UTILITY can load them without asking.
- Beat FX panel beside the waveforms, usable by touch. The layout follows the
  idea of marcmonka's XDJ OPEN SOURCE skin. None of its files are used.
- Master level meter and loop size on screen.
- Tracks that rekordbox has not analysed no longer go missing from the list.
- `Start with controller log.bat` records what the controller sends.
- Buttons can be tested in the running app without an FLX10.

## v0.4

- Keys that mix with the master deck are green in the track list. KEY and BPM
  show only tracks in a matching key, or within 6% of the tempo.
- Tag List: TAG TRACK or holding VIEW on the FLX10 adds a track or removes it.
  Tagged titles are orange.
- History of the session, for tracks that played for 30 seconds. Played titles
  are green. Both lists are forgotten when the app closes, since nothing is
  written to the stick.
- CUES shows hot cues and memory cues with names and times. Touch one to use it.
- SHIFT and VIEW on the FLX10 switches the KEY filter.

## v0.3

- Phase meter on every deck, and the number of beats to the next cue.
- Pulling a stick no longer stops the music. A playing deck loops its last
  four beats from memory until another track is loaded.
- Utility page for touch: tempo range, master tempo and quantize for each deck,
  time display, sound and controller settings, full screen, exit.
- My Settings: quantize, sync, master tempo, tempo range, time display, jog
  mode and beat jump size can be loaded from the stick. Tempo settings leave a
  playing deck alone.
- Phrases from rekordbox, scrolling with the waveform and under the overview.
- Own effects for Mobius Saw, Mobius Tri, Enigma Jet and Stretch in place of
  the stand-ins, and a real roll for Master, the microphone and single parts.

## v0.2-standalone

- New FLX10 mapping written from AlphaTheta's MIDI list. Lights for every
  button and pad on all four decks, and BPM, time, tempo, key and position on
  the jog dials.
- Beat FX, Sound Color FX, FX Part Select and all eight pad modes.
- The mobimixxx skin with 2, 2/4 and 4 deck views.
- A rekordbox stick opens by itself when it is plugged in.
- rekordbox's own waveforms, exact tempo, and memory cues on CUE/LOOP CALL.
- Stem files in a STEMS folder replace the matching rekordbox track.
- Wider bar lines in the waveform.
- Settings are kept in the user profile. Optional start with Windows.

## v0.1-proof

- Plain Mixxx 2.6 for Windows with stem support and a community FLX10 mapping.
