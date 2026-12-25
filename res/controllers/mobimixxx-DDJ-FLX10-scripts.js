// mobimixxx mapping for the AlphaTheta / Pioneer DJ DDJ-FLX10.
//
// Written from AlphaTheta's published "DDJ-FLX10 List of MIDI message" (E1).
// The comments use that document's names. Button behaviour follows the
// rekordbox column of the DDJ-FLX10 manual where Mixxx can do the same thing.
//
// Pad colour numbers were measured on real hardware by Victor Pineda (Veezuhz),
// https://github.com/Veezuhz/Mixxx_FLX10_Controller_Mapping
// Scratch constants come from Loui1979's public domain mapping,
// https://github.com/Loui1979/MIXXX-FLX10

// eslint-disable-next-line no-var
var MobiFLX10 = {};

MobiFLX10.config = {
    // Jog wheel
    ticksPerRevolution: 5760,
    rpm: 33 + 1 / 3,
    alpha: 1 / 32,
    beta: 1 / 32 / 64,
    // How far one turn of the outer ring moves a playing track, in seconds.
    // LIGHT, NORMAL and STRONG on the utility page.
    bendSecondsPerTurn: [0.06, 0.12, 0.24],
    fastSearchScale: 2, // +4 BEAT JUMP and turn
    // Show BPM, time, tempo, key and position on the jog dials
    jogInfo: true,
    remainingTime: true,
    // The mobimixxx skin shows pad modes and Beat FX settings
    skinInfo: true,
    blinkMs: 250,
    // Seconds until a deck stands still after PLAY/PAUSE, for each step of VINYL BRAKE
    brakeSeconds: [0, 0.5, 1, 2],
    // Seconds of "track ending" warning on the jog ring
    endWarning: 30,
};

const ON = 0x7F;
const OFF = 0x00;
const DECKS = [1, 2, 3, 4];
const NOTE = 0x90;
const CC = 0xB0;
const FX = 4; // channel nibble of the BEAT FX section
const GLOBAL = 6; // channel nibble of the browser, mixer and COLOR FX section
const OUT = 0xF; // channel nibble for display and illumination output

const grp = deck => `[Channel${deck}]`;
const stemGrp = (deck, stem) => `[Channel${deck}_Stem${stem}]`;
const quickFx = deck => `[QuickEffectRack1_${grp(deck)}]`;
const stemFx = (deck, stem) => `[QuickEffectRack1_${stemGrp(deck, stem)}]`;
const BEAT_UNIT = "[EffectRack1_EffectUnit1]";
const PAD_UNIT = "[EffectRack1_EffectUnit2]";

// Presets pinned by mobimixxx to fixed positions in the chain preset list.
// Keep in step with res/effects/mobimixxx.
const BEAT_FX = [
    {name: "Low Cut Echo", sizes: "delay_time", slot: 2},
    {name: "Echo", sizes: "delay_time", slot: 1},
    {name: "MT Delay", sizes: "delay_time", slot: 1},
    {name: "Spiral", sizes: "delay_time", slot: 1},
    {name: "Reverb"},
    {name: "Trans", rate: true, slot: 1},
    {name: "Enigma Jet", sizes: "period", slot: 1},
    {name: "Flanger", sizes: "period", slot: 1},
    {name: "Phaser", sizes: "period", slot: 1},
    {name: "Stretch", sizes: "period", slot: 1, mix: true},
    {name: "Slip Roll", sizes: "period", slot: 1, mix: true, roll: true},
    {name: "Roll", sizes: "period", slot: 1, mix: true, roll: true},
    {name: "Mobius Saw", sizes: "period", slot: 1},
    {name: "Mobius Tri", sizes: "period", slot: 1},
];
const COLOR_FX_FIRST_PRESET = BEAT_FX.length + 1; // Space, D.Echo, Crush, Pitch, Noise, Filter
const COLOR_FX_COUNT = 6;
const COLOR_FX_FILTER = 5;
const BEATS = [1 / 16, 1 / 8, 1 / 4, 1 / 2, 3 / 4, 1, 2, 4, 8, 16, 32];

// NI stem order as written by the common tools: drums, bass, other, vocals
const PARTS = {
    drums: {note: 0x0D, twice: 0x24, stems: [1], fxNote: 0x1C},
    vocal: {note: 0x0E, twice: 0x28, stems: [4], fxNote: 0x1B},
    inst: {note: 0x0F, twice: 0x2C, stems: [2, 3], fxNote: 0x1D},
};

const COLORS = {
    blue: 1, sky: 13, teal: 17, green: 21, lime: 25, yellow: 29, amber: 33,
    orange: 37, red: 41, pink: 53, magenta: 57, purple: 61, white: 127,
};
const PALETTE = [
    [1, 240], [5, 228], [9, 216], [13, 200], [17, 180], [21, 120], [25, 85], [29, 60],
    [33, 45], [37, 30], [41, 0], [45, 350], [49, 340], [53, 330], [57, 300], [61, 275],
];

// Pads send (mode * 0x10) + (page * 8) + pad
const MODE = {HOT_CUE: 0, PAD_FX1: 1, BEAT_JUMP: 2, SAMPLER: 3, KEYBOARD: 4, PAD_FX2: 5, BEAT_LOOP: 6, KEY_SHIFT: 7};
// [mode button, its note on the unshifted or shifted layer]
const MODE_NOTES = [0x1B, 0x1E, 0x20, 0x22, 0x69, 0x6B, 0x6D, 0x6F];
const PAGE1_NOTES = [0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B];
const PAGE2_NOTES = [0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33];

const ROLL_SIZES = [[1 / 32, 1 / 16, 1 / 8, 1 / 4, 1 / 2, 1], [1 / 16, 1 / 8, 1 / 4, 1 / 2, 1, 2]];
const LOOP_SIZES = [[1 / 4, 1 / 2, 1, 2, 4, 8, 16, 32], [1 / 32, 1 / 16, 1 / 8, 1 / 4, 1 / 2, 1, 2, 64]];
const JUMP_SIZES = [[1, 2, 4, 8], [16, 32, 64, 128]];
// PAD FX 2: hold a pad for one of the pinned beat effects
const PAD_FX2 = [[2, 5, 6, 8, 9, 4, 7, 3], [1, 2, 10, 12, 13, 14, 5, 8]];
const TEMPO_RANGES = [0.06, 0.10, 0.16, 1.0];

const HOTCUES = 16; // pads A to P
const FIRST_MEMORY_CUE = 17; // mobimixxx loads rekordbox memory cues here
const LAST_MEMORY_CUE = 36;

const state = {};

// ---------------------------------------------------------------------------
// Output. Every value is cached, so a light is only sent when it changes and
// can be sent again in full with MobiFLX10.refresh().
// ---------------------------------------------------------------------------
const sent = new Map();
const send = function(status, number, value) {
    const key = (status << 7) | number;
    if (sent.get(key) === value) { return; }
    sent.set(key, value);
    midi.sendShortMsg(status, number, value);
    if (isButtonLight(key)) { changed.add(key); }
};
// A button light that missed a message would show the opposite of what the
// next press does. So every change is sent twice, and all button lights are
// sent again in turn, which takes a few seconds for a round.
const isButtonLight = key => (key >> 7) >= NOTE && (key >> 7) <= NOTE + GLOBAL;
const changed = new Set();
let repeatAt = 0;
const repeatLights = function() {
    const keys = Array.from(sent.keys()).filter(isButtonLight);
    for (let i = 0; i < 10 && keys.length > 0; i++) {
        repeatAt = (repeatAt + 1) % keys.length;
        changed.add(keys[repeatAt]);
    }
    changed.forEach(key => midi.sendShortMsg(key >> 7, key & 0x7F, sent.get(key)));
    changed.clear();
};
// A few at a time: a controller can drop messages from a long burst
MobiFLX10.refresh = function() {
    const keys = Array.from(sent.keys());
    const timer = engine.beginTimer(20, () => {
        keys.splice(0, 40).forEach(key => midi.sendShortMsg(key >> 7, key & 0x7F, sent.get(key)));
        if (keys.length === 0) { engine.stopTimer(timer); }
    });
};
const light = (channel, notes, on) => [].concat(notes).forEach(note => send(NOTE + channel, note, on ? ON : OFF));
const send14 = function(msb, value) {
    send(CC + OUT, msb, (value >> 7) & 0x7F);
    send(CC + OUT, msb + 0x20, value & 0x7F);
};

const get = engine.getValue;
const set = engine.setValue;
const pulse = function(group, key) {
    set(group, key, 1);
    set(group, key, 0);
};
const toggle = (group, key) => set(group, key, get(group, key) ? 0 : 1);
const loaded = deck => get(grp(deck), "track_loaded") > 0;
const clamp = (value, low, high) => Math.min(high, Math.max(low, value));
const watch = function(group, key, callback) {
    const connection = engine.makeConnection(group, key, callback);
    if (connection) { connection.trigger(); }
    return connection;
};

// ---------------------------------------------------------------------------
// Input helpers
// ---------------------------------------------------------------------------
// Mixxx keeps handlers after a script stops. If it starts again, for example
// when the settings are saved, each button would work twice and every toggle
// would cancel itself out. So they are taken off in shutdown().
let handlers = [];
const onMessage = (status, number, callback) => handlers.push(midi.makeInputHandler(status, number, callback));
const onNote = (channel, note, callback) =>
    onMessage(NOTE + channel, note, (_c, _n, value) => callback(value > 0));
// A worn contact can send a second press within a few milliseconds, which
// would undo a toggle. Nobody presses twice that fast.
const BOUNCE_MS = 30;
const onPress = function(channel, note, callback) {
    let last = 0;
    onNote(channel, note, pressed => {
        if (!pressed) { return; }
        const now = Date.now();
        if (now - last < BOUNCE_MS) { return; }
        last = now;
        callback();
    });
};
// Buttons with a second function when held have a note of their own for that.
// The press acts on release, and only if the button was not held meanwhile.
const onTapOrHold = function(channel, tapNote, holdNote, tap, hold) {
    let down = false;
    onNote(channel, tapNote, pressed => {
        if (!pressed && down) { tap(); }
        down = pressed;
    });
    onPress(channel, holdNote, () => {
        down = false;
        hold();
    });
};
const onTurn = (channel, number, callback) =>
    onMessage(CC + channel, number, (_c, _n, value) => callback(value));
// Nobody moves this many knobs in the first seconds, so from here on the
// controller must have answered the question for its positions.
const ALL_READ = 20;
// 14-bit knobs and faders send MSB then LSB. Acting on the LSB alone gives one
// update for each movement.
const positions = new Set();
const onFader = function(channel, msb, callback) {
    let high = 0;
    onTurn(channel, msb, value => { high = value; });
    onTurn(channel, msb + 0x20, value => {
        if (!positions.has(channel * 128 + msb)) {
            positions.add(channel * 128 + msb);
            if (positions.size === ALL_READ) { publish("controller", 2); }
        }
        callback((high * 128 + value) / 16383);
    });
};
const bindFader = function(channel, msb, group, key) {
    onFader(channel, msb, value => engine.setParameter(group, key, value));
};

// ---------------------------------------------------------------------------
// Hot cue colours
// ---------------------------------------------------------------------------
const padColor = function(rgb) {
    if (rgb < 0 || rgb === undefined) { return COLORS.green; }
    const r = (rgb >> 16) & 0xFF;
    const g = (rgb >> 8) & 0xFF;
    const b = rgb & 0xFF;
    const max = Math.max(r, g, b);
    const range = max - Math.min(r, g, b);
    if (max === 0 || range / max < 0.2) { return COLORS.white; }
    let hue;
    if (max === r) {
        hue = ((g - b) / range + 6) % 6;
    } else if (max === g) {
        hue = (b - r) / range + 2;
    } else {
        hue = (r - g) / range + 4;
    }
    hue *= 60;
    let best = PALETTE[0];
    let bestDistance = 360;
    PALETTE.forEach(entry => {
        const apart = Math.abs(entry[1] - hue);
        const distance = Math.min(apart, 360 - apart);
        if (distance < bestDistance) {
            bestDistance = distance;
            best = entry;
        }
    });
    return best[0];
};
MobiFLX10.padColor = padColor;

// ---------------------------------------------------------------------------
// Decks
// ---------------------------------------------------------------------------
const otherDeck = function(deck) {
    // The sync leader if there is one, then any playing deck, then the far side
    const others = DECKS.filter(d => d !== deck && loaded(d));
    return others.find(d => get(grp(d), "sync_leader") > 0) ||
        others.find(d => get(grp(d), "play") > 0) ||
        others[0];
};

const memoryCues = function(deck) {
    const cues = [];
    for (let i = FIRST_MEMORY_CUE; i <= LAST_MEMORY_CUE; i++) {
        const position = get(grp(deck), `hotcue_${i}_position`);
        if (position >= 0) { cues.push({number: i, position}); }
    }
    return cues.sort((a, b) => a.position - b.position);
};

const callMemoryCue = function(deck, direction) {
    const group = grp(deck);
    const here = get(group, "playposition") * get(group, "track_samples");
    const margin = get(group, "track_samplerate") * 0.1;
    const cues = memoryCues(deck);
    const target = direction > 0 ?
        cues.find(cue => cue.position > here + margin) :
        cues.reverse().find(cue => cue.position < here - margin);
    if (!target) { return; }
    state[deck].calledCue = target.number;
    // As on a CDJ, calling a cue makes it the current cue point and waits there
    pulse(group, `hotcue_${target.number}_gotoandstop`);
    engine.beginTimer(60, () => pulse(group, "cue_set"), true);
};

const saveMemoryCue = function(deck) {
    for (let i = FIRST_MEMORY_CUE; i <= LAST_MEMORY_CUE; i++) {
        if (get(grp(deck), `hotcue_${i}_position`) < 0) {
            pulse(grp(deck), `hotcue_${i}_set`);
            state[deck].calledCue = i;
            return;
        }
    }
};

const deleteMemoryCue = function(deck) {
    if (!state[deck].calledCue) { return; }
    pulse(grp(deck), `hotcue_${state[deck].calledCue}_clear`);
    state[deck].calledCue = 0;
};

const toggleSync = function(deck) {
    toggle(grp(deck), "sync_enabled");
};

const instantDouble = function(deck) {
    const source = otherDeck(deck);
    if (source) { set(grp(deck), "CloneFromDeck", source); }
    return source;
};

// Vinyl brake: PLAY/PAUSE slows the deck down evenly like a turntable. "play"
// stays on until it stands still. Everything else that starts, stops or moves
// the deck ends the brake first.
const endBrake = function(deck, stop) {
    const s = state[deck];
    if (!s.brake) { return false; }
    engine.stopTimer(s.brake);
    s.brake = 0;
    if (stop) { set(grp(deck), "play", 0); }
    set(grp(deck), "scratch2_enable", 0);
    set(grp(deck), "scratch2", 0);
    s.playLight();
    return true;
};
const playPause = function(deck) {
    const group = grp(deck);
    const s = state[deck];
    // Pressed again while it slows down: play on. While it speeds up: stop.
    if (s.brake) {
        const starting = s.starting;
        s.starting = false;
        endBrake(deck, starting);
        return;
    }
    const steps = MobiFLX10.config.brakeSeconds;
    const startSeconds = steps[clamp(Math.round(get("[mobimixxx]", "vinyl_start")), 0, steps.length - 1)];
    if (!get(group, "play") && s.vinyl && startSeconds && !engine.isScratching(deck)) {
        // Vinyl start: the deck speeds up to its tempo, as a turntable does
        const to = get(group, "rate_ratio") * (get(group, "reverse") ? -1 : 1);
        const begin = Date.now();
        set(group, "scratch2", 0);
        set(group, "scratch2_enable", 1);
        set(group, "play", 1);
        s.starting = true;
        s.brake = engine.beginTimer(20, () => {
            const done = (Date.now() - begin) / 1000 / startSeconds;
            if (done >= 1 || !get(group, "play")) {
                s.starting = false;
                endBrake(deck, false);
            } else {
                set(group, "scratch2", to * done);
            }
        });
        s.playLight();
        return;
    }
    const seconds = steps[clamp(Math.round(get("[mobimixxx]", "vinyl_brake")), 0, steps.length - 1)];
    if (!get(group, "play") || !s.vinyl || !seconds || engine.isScratching(deck)) {
        toggle(group, "play");
        return;
    }
    const from = get(group, "rate_ratio") * (get(group, "reverse") ? -1 : 1);
    const start = Date.now();
    set(group, "scratch2", from);
    set(group, "scratch2_enable", 1);
    s.brake = engine.beginTimer(20, () => {
        const left = 1 - (Date.now() - start) / 1000 / seconds;
        if (left <= 0 || !get(group, "play")) {
            endBrake(deck, true);
        } else {
            set(group, "scratch2", from * left);
        }
    });
    s.playLight();
};

// Pressing the browse knob loads a track. In a list of playlists, artists and
// so on it opens the entry, as on a player.
const LISTS_FOCUSED = [2, 7]; // the sidebar and WBrowseList
const load = function(deck) {
    if (get("[Skin]", "show_maximized_library") && LISTS_FOCUSED.includes(get("[Library]", "focused_widget"))) {
        pulse("[Library]", "GoToItem");
        return;
    }
    endBrake(deck, true);
    const now = Date.now();
    if (now - state[deck].lastLoad < 500) {
        instantDouble(deck);
        state[deck].lastLoad = 0;
        return;
    }
    state[deck].lastLoad = now;
    pulse(grp(deck), "LoadSelectedTrack");
};

const cycleTempoRange = function(deck) {
    const now = get(grp(deck), "rateRange");
    const index = TEMPO_RANGES.findIndex(range => range > now + 0.001);
    set(grp(deck), "rateRange", TEMPO_RANGES[Math.max(index, 0)]);
};

const setUpDeck = function(deck) {
    const n = deck - 1;
    const group = grp(deck);
    const s = state[deck];

    // --- Transport
    onNote(n, 0x0B, pressed => { if (pressed) { playPause(deck); } });
    onNote(n, 0x47, pressed => { if (pressed) { playPause(deck); } });
    onNote(n, 0x0C, pressed => {
        // Right after the brake Mixxx still takes the platter as touched, and
        // "cue_default" would set a new cue point instead of returning to it
        if (pressed && endBrake(deck, true)) {
            pulse(group, "cue_gotoandstop");
            return;
        }
        set(group, "cue_default", pressed ? 1 : 0);
    });
    onPress(n, 0x48, () => {
        endBrake(deck, false);
        pulse(group, "start_stop");
    });
    s.playLight = () => light(n, [0x0B, 0x47], !s.brake && get(group, "play_indicator"));
    watch(group, "play_indicator", s.playLight);
    watch(group, "cue_indicator", value => light(n, [0x0C, 0x48], value));

    // --- Sync and tempo
    onPress(n, 0x58, () => toggleSync(deck));
    onPress(n, 0x5C, () => set(group, "sync_leader", 1));
    // Hold during sync: step through original, double and half tempo
    onPress(n, 0x78, () => {
        set(group, "sync_enabled", 1);
        // 0 original, 1 double, 2 half
        s.syncRate = (s.syncRate + 1) % 3;
        if (s.syncRate === 2) {
            pulse(group, "beats_set_halve");
            pulse(group, "beats_set_halve");
        } else {
            pulse(group, "beats_set_double");
        }
    });
    watch(group, "sync_enabled", value => light(n, [0x58, 0x78], value));
    watch(group, "sync_leader", value => light(n, 0x5C, value));
    onPress(n, 0x41, () => {
        set(group, "sync_enabled", 0);
        // Not set(group, "rate", 0): soft takeover would ignore a large jump
        pulse(group, "rate_set_default");
    });
    onPress(n, 0x60, () => cycleTempoRange(deck));
    const tempoLights = () => {
        light(n, 0x41, Math.abs(get(group, "rate_ratio") - 1) < 0.00005);
        light(n, 0x60, get(group, "rateRange") > 0.11);
    };
    watch(group, "rate_ratio", tempoLights);
    watch(group, "rateRange", tempoLights);
    // Two decks share each TEMPO slider, so it has to catch up after a change
    engine.softTakeover(group, "rate", true);
    let rateKnown = false;
    // The slider sends more towards the + side, at the bottom. Whether a larger
    // "rate" is faster depends on a setting in Mixxx.
    const toRate = value => get(group, "rate_dir") < 0 ? 1 - value : value;
    onFader(n, 0x00, position => {
        const value = toRate(position);
        if (!rateKnown) {
            // Where the slider is at the start counts, however far that is
            rateKnown = true;
            engine.softTakeover(group, "rate", false);
            engine.setParameter(group, "rate", value);
            engine.softTakeover(group, "rate", true);
            // It ignores the first value it gets, so that is not the next move
            engine.setParameter(group, "rate", value);
            return;
        }
        engine.setParameter(group, "rate", value);
    });
    onFader(n, 0x05, position => engine.setParameter(group, "rate", toRate(position)));

    // --- Key
    // Holding KEY SYNC is MASTER TEMPO
    onTapOrHold(n, 0x65, 0x1A, () => pulse(group, "sync_key"), () => toggle(group, "keylock"));
    onPress(n, 0x64, () => pulse(group, "reset_key"));
    onPress(n, 0x59, () => pulse(group, "pitch_down"));
    onPress(n, 0x5A, () => pulse(group, "pitch_up"));
    watch(group, "pitch", value => light(n, [0x65, 0x1A, 0x64], Math.abs(value) > 0.005));
    // MIX POINT LINK is a rekordbox feature. It works as MASTER TEMPO too, as
    // it does in Serato.
    onPress(n, 0x4A, () => toggle(group, "keylock"));
    onPress(n, 0x43, () => toggle(group, "keylock"));
    watch(group, "keylock", value => light(n, [0x4A, 0x43], value));

    // --- Loops
    const looping = () => get(group, "loop_enabled") > 0;
    onPress(n, 0x10, () => looping() ? pulse(group, "loop_halve") : pulse(group, "loop_in"));
    onPress(n, 0x11, () => looping() ? pulse(group, "loop_double") : pulse(group, "loop_out"));
    onPress(n, 0x14, () => looping() ? pulse(group, "reloop_toggle") : pulse(group, "beatloop_4_activate"));
    onPress(n, 0x50, () => pulse(group, "reloop_toggle"));
    onPress(n, 0x4C, () => { s.adjust = s.adjust === "loop_in" ? null : "loop_in"; s.loopLights(); });
    onPress(n, 0x4D, () => {
        if (looping()) {
            s.adjust = s.adjust === "loop_out" ? null : "loop_out";
            s.loopLights();
        } else {
            pulse(group, "reloop_toggle");
        }
    });
    s.loopLights = () => {
        if (!looping()) { s.adjust = null; }
        const ready = loaded(deck);
        light(n, [0x10, 0x4C], looping() ? (s.adjust === "loop_in" || MobiFLX10.blinkOn) : ready);
        light(n, [0x11, 0x4D], looping() ? (s.adjust === "loop_out" || MobiFLX10.blinkOn) : ready);
        light(n, [0x14, 0x50], looping());
    };
    watch(group, "loop_enabled", s.loopLights);

    // --- Memory cues
    onPress(n, 0x51, () => callMemoryCue(deck, -1));
    onPress(n, 0x53, () => callMemoryCue(deck, 1));
    onPress(n, 0x3D, () => saveMemoryCue(deck));
    onPress(n, 0x3E, () => deleteMemoryCue(deck));

    // --- Quantize, slip, reverse
    onPress(n, 0x35, () => toggle(group, "quantize"));
    onPress(n, 0x68, () => pulse(group, "tempo_tap"));
    watch(group, "quantize", value => light(n, [0x35, 0x68], value));
    onPress(n, 0x40, () => toggle(group, "slip_enabled"));
    const setVinyl = on => {
        s.vinyl = on;
        light(n, 0x17, s.vinyl);
        if (!s.vinyl) { engine.scratchDisable(deck); }
    };
    onPress(n, 0x17, () => setVinyl(!s.vinyl));
    // Loading My Settings from the stick sets this for all decks
    watch("[mobimixxx]", "jog_mode", value => setVinyl(value > 0));
    watch(group, "slip_enabled", value => light(n, 0x40, value));
    light(n, 0x17, s.vinyl);
    onNote(n, 0x15, pressed => {
        set(group, "reverseroll", pressed ? 1 : 0);
        s.slipReverse = pressed;
        light(n, 0x15, pressed);
    });
    onPress(n, 0x38, () => toggle(group, "reverse"));
    watch(group, "reverse", value => {
        if (!value) { light(n, 0x15, false); }
        light(n, 0x38, value);
    });

    // --- Beat jump: press 4 beats, hold to search, shift 16 beats
    const jump = beats => set(group, "beatjump", beats);
    onNote(n, 0x5E, pressed => {
        if (pressed) { jump(-4); }
        s.searchHeld = pressed;
        if (!pressed) { set(group, "back", 0); }
    });
    onNote(n, 0x5F, pressed => {
        if (pressed) { jump(4); }
        s.searchHeld = pressed;
        if (!pressed) { set(group, "fwd", 0); }
    });
    onNote(n, 0x70, pressed => set(group, "back", pressed ? 1 : 0));
    onNote(n, 0x71, pressed => set(group, "fwd", pressed ? 1 : 0));
    onPress(n, 0x61, () => jump(-16));
    onPress(n, 0x62, () => jump(16));

    // --- Stems
    Object.keys(PARTS).forEach(name => {
        const part = PARTS[name];
        const hasStems = () => get(group, "stem_count") > 0;
        onPress(n, part.note, () => {
            if (!hasStems()) { return; }
            const muted = part.stems.every(stem => get(stemGrp(deck, stem), "mute") > 0);
            part.stems.forEach(stem => set(stemGrp(deck, stem), "mute", muted ? 0 : 1));
        });
        // SHIFT + press twice: Part Instant Doubles
        onPress(GLOBAL, part.twice + n, () => {
            const source = instantDouble(deck);
            if (!source) { return; }
            engine.beginTimer(600, () => {
                if (!hasStems()) { return; }
                for (let stem = 1; stem <= 4; stem++) {
                    const mine = part.stems.includes(stem);
                    set(stemGrp(deck, stem), "mute", mine ? 0 : 1);
                    if (mine) { set(stemGrp(source, stem), "mute", 1); }
                }
            }, true);
        });
        const update = () => {
            const on = hasStems() && part.stems.some(stem => !get(stemGrp(deck, stem), "mute"));
            light(n, part.note, on);
            light(GLOBAL, part.twice + n, on);
        };
        watch(group, "stem_count", update);
        part.stems.forEach(stem => watch(stemGrp(deck, stem), "mute", update));
    });

    // --- Jog wheel
    const ticks = value => value - 64;
    // VINYL SPEED ADJUST on UTILITY: 1 TOUCH, 2 RELEASE, 3 TOUCH & RELEASE.
    // A touch slows the deck down over the VINYL BRAKE time, letting go speeds
    // it up again over the VINYL START time; off, or with a time of OFF, both
    // happen at once.
    const adjustSeconds = (release) => {
        const mode = Math.round(get("[mobimixxx]", "vinyl_adjust"));
        if (!(mode & (release ? 2 : 1))) { return 0; }
        const steps = MobiFLX10.config.brakeSeconds;
        return steps[clamp(Math.round(get("[mobimixxx]", release ? "vinyl_start" : "vinyl_brake")), 0, steps.length - 1)];
    };
    const endTouchRamp = () => {
        if (!s.touchRamp) { return; }
        engine.stopTimer(s.touchRamp);
        s.touchRamp = 0;
        set(group, "scratch2_enable", 0);
        set(group, "scratch2", 0);
    };
    // From the speed it has now to `to` (the tempo, or 0) over `seconds`
    const ramp = (to, seconds, done) => {
        const from = get(group, "scratch2_enable") ? get(group, "scratch2")
            : (to === 0 ? get(group, "rate_ratio") * (get(group, "reverse") ? -1 : 1) : 0);
        const begin = Date.now();
        set(group, "scratch2", from);
        set(group, "scratch2_enable", 1);
        s.touchRamp = engine.beginTimer(20, () => {
            const part = (Date.now() - begin) / 1000 / seconds;
            if (part >= 1 || !get(group, "play")) {
                endTouchRamp();
                if (done) { done(); }
            } else {
                set(group, "scratch2", from + (to - from) * part);
            }
        });
    };
    s.startScratch = () => {
        endTouchRamp();
        const c = MobiFLX10.config;
        engine.scratchEnable(deck, c.ticksPerRevolution, c.rpm, c.alpha, c.beta, false);
    };
    onNote(n, 0x36, pressed => {
        if (pressed && s.vinyl) {
            endBrake(deck, true);
            const seconds = adjustSeconds(false);
            if (seconds && get(group, "play") && !engine.isScratching(deck)) {
                // Slows down, from where a speed-up left it; held still at
                // the end, and turning the platter scratches from there
                if (s.touchRamp) {
                    engine.stopTimer(s.touchRamp);
                    s.touchRamp = 0;
                }
                s.touched = true;
                ramp(0, seconds, () => { if (s.touched) { s.startScratch(); } });
                return;
            }
            s.touched = true;
            endTouchRamp();
            const c = MobiFLX10.config;
            engine.scratchEnable(deck, c.ticksPerRevolution, c.rpm, c.alpha, c.beta, true);
            return;
        }
        if (!s.touched) { return; }
        s.touched = false;
        const seconds = adjustSeconds(true);
        if (seconds && get(group, "play")) {
            // Back up to the tempo from where the hand left it
            engine.scratchDisable(deck, false);
            const to = get(group, "rate_ratio") * (get(group, "reverse") ? -1 : 1);
            if (!s.touchRamp) {
                set(group, "scratch2", 0);
                set(group, "scratch2_enable", 1);
            } else {
                engine.stopTimer(s.touchRamp);
                s.touchRamp = 0;
            }
            ramp(to, seconds, null);
            return;
        }
        endTouchRamp();
        engine.scratchDisable(deck, true);
    });
    // Mixxx moves by 0.001 seconds for each step of "jog"
    let bendScale = 0;
    watch("[mobimixxx]", "jog_bend", value => {
        const seconds = MobiFLX10.config.bendSecondsPerTurn[clamp(Math.round(value), 0, 2)];
        bendScale = seconds / MobiFLX10.config.ticksPerRevolution / 0.001;
    });
    // Added up, as several messages can arrive before Mixxx uses the value
    const bend = value => set(group, "jog", get(group, "jog") + ticks(value) * bendScale);
    const adjustLoop = value => {
        if (!s.adjust) { return false; }
        const key = s.adjust === "loop_in" ? "loop_start_position" : "loop_end_position";
        set(group, key, get(group, key) + ticks(value) * 2 * Math.round(get(group, "track_samplerate") / 4000));
        return true;
    };
    const platter = value => {
        if (adjustLoop(value)) { return; }
        if (s.touched && s.touchRamp && !engine.isScratching(deck)) {
            // Turned while slowing down: the hand takes over
            s.startScratch();
        }
        if (engine.isScratching(deck)) {
            engine.scratchTick(deck, ticks(value));
        } else {
            bend(value);
        }
    };
    onTurn(n, 0x22, platter);
    onTurn(n, 0x23, platter);
    onTurn(n, 0x21, value => { if (!adjustLoop(value)) { bend(value); } });
    // +4 BEAT JUMP: search quickly
    onTurn(n, 0x29, value => {
        const seconds = ticks(value) / MobiFLX10.config.ticksPerRevolution * 60 * MobiFLX10.config.fastSearchScale;
        const duration = get(group, "duration");
        if (duration > 0) {
            set(group, "playposition", clamp(get(group, "playposition") + seconds / duration, 0, 1));
        }
    });
    // SHIFT: platter changes the beatgrid interval, outer ring slides it
    const gridStep = (key, limit, up, down) => value => {
        s[key] += ticks(value);
        while (Math.abs(s[key]) >= limit) {
            pulse(group, s[key] > 0 ? up : down);
            s[key] -= Math.sign(s[key]) * limit;
        }
    };
    onTurn(n, 0x1F, gridStep("gridTempo", 120, "beats_adjust_slower", "beats_adjust_faster"));
    onTurn(n, 0x26, gridStep("gridSlide", 30, "beats_translate_later", "beats_translate_earlier"));

    // --- Channel strip
    bindFader(n, 0x04, group, "pregain");
    const eq = `[EqualizerRack1_${group}_Effect1]`;
    bindFader(n, 0x07, eq, "parameter3");
    bindFader(n, 0x0B, eq, "parameter2");
    bindFader(n, 0x0F, eq, "parameter1");
    // Closed until the controller has said where the fader is. Mixxx starts with
    // an open one, which is loud if the real fader is down.
    set(group, "volume", 0);
    // CH FADER CURVE on UTILITY: 1 rises late, 2 evenly, 3 at once, as on a DJM
    onFader(n, 0x13, value => {
        const curve = Math.round(get("[mobimixxx]", "fader_curve"));
        const shaped = curve === 0 ? value * value
            : curve === 2 ? 1 - Math.pow(1 - value, 3) : value;
        engine.setParameter(group, "volume", shaped);
    });
    onPress(n, 0x54, () => toggle(group, "pfl"));
    onPress(n, 0x39, () => pulse(group, "tempo_tap"));
    watch(group, "pfl", value => light(n, [0x54, 0x39], value));
    onPress(n, 0x16, () => set(group, "orientation", 0));
    onPress(n, 0x1D, () => set(group, "orientation", 1));
    onPress(n, 0x18, () => set(group, "orientation", 2));
    // Fader start
    onPress(n, 0x66, () => {
        endBrake(deck, false);
        set(group, "play", 1);
    });
    onPress(n, 0x5D, () => set(group, "sync_enabled", 1));
    onPress(n, 0x52, () => {
        endBrake(deck, true);
        pulse(group, "cue_gotoandstop");
    });

    // --- Deck select: tells the skin which deck each side controls
    onNote(n, 0x3C, pressed => {
        if (pressed) { MobiFLX10.setActiveDeck(deck); }
    });

    // --- Load buttons
    onPress(GLOBAL, 0x46 + n, () => load(deck));
    onPress(GLOBAL, [0x5D, 0x6D, 0x5E, 0x6F][n], () => instantDouble(deck));

    watch(group, "track_loaded", () => {
        s.calledCue = 0;
        s.syncRate = 0;
        s.keyCue = 0;
        s.loopLights();
        s.padLights();
        // Follow SOUND COLOR FX and part choices onto the new track
        MobiFLX10.applyBeatFx();
    });
};

// GIG PROFILE: a hot cue past those of the players being practised on (0: none)
const beyondHotcueLimit = number => {
    const limit = engine.getValue("[mobimixxx]", "hotcue_limit");
    return limit > 0 && number > limit;
};

// Tells the mobimixxx skin what the controller is doing
const publish = (key, value) => { if (MobiFLX10.config.skinInfo) { set("[mobimixxx]", key, value); } };

MobiFLX10.setActiveDeck = function(deck) {
    const side = deck % 2 === 1 ? "left" : "right";
    state[side] = deck;
    publish(`${side}_deck`, deck);
    publish(`pad_mode_${side}`, state[deck].mode);
};

// ---------------------------------------------------------------------------
// Performance pads
// ---------------------------------------------------------------------------
const sizeName = beats => String(beats);

const padFx = function(deck, preset, pressed) {
    DECKS.forEach(d => set(PAD_UNIT, `group_${grp(d)}_enable`, d === deck && pressed ? 1 : 0));
    if (pressed) {
        set(PAD_UNIT, "loaded_chain_preset", preset);
        set(PAD_UNIT, "mix", 1);
        set(PAD_UNIT, "super1", 0.75);
        set(PAD_UNIT, "enabled", 1);
    } else {
        set(PAD_UNIT, "enabled", 0);
    }
};

const PAD_HANDLERS = {
    [MODE.HOT_CUE]: function(deck, page, pad, pressed, shift) {
        const number = page * 8 + pad + 1;
        if (shift) {
            if (pressed) { pulse(grp(deck), `hotcue_${number}_clear`); }
            return;
        }
        if (pressed) { endBrake(deck, false); }
        // GIG PROFILE with MATCH THE PLAYERS: only the players' hot cues
        if (beyondHotcueLimit(number)) { return; }
        // A hot cue bank on the deck: its cues, from any track
        if (get("[mobimixxx]", `hot_cue_bank_${deck}`) > 0) {
            if (pressed) { set("[mobimixxx]", `hot_cue_bank_press_${deck}`, number); }
            return;
        }
        set(grp(deck), `hotcue_${number}_activate`, pressed ? 1 : 0);
        if (pressed) { state[deck].keyCue = number; }
    },
    [MODE.PAD_FX1]: function(deck, page, pad, pressed) {
        const group = grp(deck);
        if (pressed) { endBrake(deck, false); }
        if (pad < 6) {
            set(group, `beatlooproll_${sizeName(ROLL_SIZES[page][pad])}_activate`, pressed ? 1 : 0);
        } else if (pad === 6) {
            engine.brake(deck, pressed);
        } else {
            engine.spinback(deck, pressed);
        }
    },
    [MODE.BEAT_JUMP]: function(deck, page, pad, pressed) {
        if (!pressed) { return; }
        const size = JUMP_SIZES[page][pad >> 1];
        set(grp(deck), "beatjump", pad % 2 ? size : -size);
    },
    [MODE.SAMPLER]: function(_deck, page, pad, pressed, shift) {
        if (!pressed) { return; }
        const group = `[Sampler${page * 8 + pad + 1}]`;
        if (shift) {
            if (get(group, "play")) {
                pulse(group, "cue_gotoandstop");
            } else {
                pulse(group, "eject");
            }
        } else if (get(group, "track_loaded")) {
            pulse(group, "cue_gotoandplay");
        } else {
            pulse(group, "LoadSelectedTrack");
        }
    },
    [MODE.PAD_FX2]: function(deck, page, pad, pressed) {
        padFx(deck, PAD_FX2[page][pad], pressed);
    },
    [MODE.BEAT_LOOP]: function(deck, page, pad, pressed) {
        if (pressed) { pulse(grp(deck), `beatloop_${sizeName(LOOP_SIZES[page][pad])}_toggle`); }
    },
    [MODE.KEY_SHIFT]: function(deck, page, pad, pressed) {
        if (pressed) { set(grp(deck), "pitch", MobiFLX10.keyShift(page, pad)); }
    },
};

// Page 1: 0 to +3 on the lower row, +4 to +7 on the upper. Page 2 goes down.
MobiFLX10.keyShift = function(page, pad) {
    const step = pad < 4 ? pad + 4 : pad - 4;
    return page ? -step : step;
};
// Keep the keyboard on the same layout idea: page 1 is the lower octave.
const keyboardPitch = (page, pad) => (page ? 1 : -7) + (pad < 4 ? pad + 4 : pad - 4);
PAD_HANDLERS[MODE.KEYBOARD] = function(deck, page, pad, pressed, shift) {
    const group = grp(deck);
    const s = state[deck];
    if (shift) {
        if (pressed) { pulse(group, "reset_key"); }
        return;
    }
    const cue = s.keyCue || 1;
    if (pressed) { endBrake(deck, false); }
    if (pressed) { set(group, "pitch", clamp(keyboardPitch(page, pad), -6, 6)); }
    set(group, `hotcue_${cue}_activate`, pressed ? 1 : 0);
};

const setUpPads = function(deck) {
    const n = deck - 1;
    const channel = 7 + n * 2;
    const group = grp(deck);
    const s = state[deck];
    const pads = [0, 1, 2, 3, 4, 5, 6, 7];

    const setLight = (mode, page, pad, value) => {
        const note = mode * 0x10 + page * 8 + pad;
        send(NOTE + channel, note, value);
        send(NOTE + channel + 1, note, value ? ON : OFF);
    };

    // The controller picks the mode itself and reports it with these notes
    const modeLights = () => {
        MODE_NOTES.forEach((note, mode) => light(n, note, mode === s.mode));
        PAGE1_NOTES.forEach(note => light(n, note, s.page[s.mode] === 0));
        PAGE2_NOTES.forEach(note => light(n, note, s.page[s.mode] === 1));
        const side = deck % 2 === 1 ? "left" : "right";
        if (state[side] === deck) { publish(`pad_mode_${side}`, s.mode); }
    };
    MODE_NOTES.forEach((note, mode) => onPress(n, note, () => {
        s.mode = mode;
        modeLights();
        s.padLights();
    }));
    [PAGE1_NOTES, PAGE2_NOTES].forEach((notes, page) => notes.forEach((note, mode) => onPress(n, note, () => {
        s.mode = mode;
        s.page[mode] = page;
        modeLights();
    })));

    for (let mode = 0; mode < 8; mode++) {
        for (let page = 0; page < 2; page++) {
            pads.forEach(pad => {
                const note = mode * 0x10 + page * 8 + pad;
                [false, true].forEach(shift => onNote(channel + (shift ? 1 : 0), note, pressed => {
                    PAD_HANDLERS[mode](deck, page, pad, pressed, shift);
                    s.held[note] = pressed;
                    s.padLights(mode);
                }));
            });
        }
    }

    const looping = d => get(grp(d), "loop_enabled") > 0;
    // Hot cue lights: the cue's colour, blinking while a saved loop runs
    const hotcueLight = number => {
        const page = number > 8 ? 1 : 0;
        if (beyondHotcueLimit(number)) {
            setLight(MODE.HOT_CUE, page, (number - 1) % 8, 0);
            return;
        }
        // A hot cue bank: each cue in its colour (green with HOT CUE COLOR off
        // or none set), the one whose track is on the deck blinking
        const bankCues = get("[mobimixxx]", `hot_cue_bank_${deck}`);
        if (bankCues > 0) {
            const on = get("[mobimixxx]", `hot_cue_bank_on_${deck}`) === number;
            const rgb = get("[mobimixxx]", `hot_cue_bank_color_${deck}_${number}`);
            const color = get("[mobimixxx]", "hotcue_color") > 0 && rgb >= 0 ? padColor(rgb) : COLORS.green;
            const value = number > bankCues || (on && !MobiFLX10.blinkOn) ? 0 : color;
            setLight(MODE.HOT_CUE, page, (number - 1) % 8, value);
            return;
        }
        const status = get(group, `hotcue_${number}_status`);
        let value = 0;
        if (status > 0) {
            const isLoop = get(group, `hotcue_${number}_type`) === 4;
            const running = isLoop && status === 2 && looping(deck);
            // HOT CUE COLOR on UTILITY: each cue's own colour, or green cues
            // and orange loops, as a player does with it off
            const own = get("[mobimixxx]", "hotcue_color") > 0;
            const color = own ? padColor(get(group, `hotcue_${number}_color`))
                : (isLoop ? COLORS.orange : COLORS.green);
            value = running && !MobiFLX10.blinkOn ? 0 : color;
        }
        setLight(MODE.HOT_CUE, page, (number - 1) % 8, value);
        setLight(MODE.KEYBOARD, page, (number - 1) % 8, value);
    };
    for (let number = 1; number <= HOTCUES; number++) {
        watch(group, `hotcue_${number}_status`, () => s.padLights(MODE.HOT_CUE));
        watch(group, `hotcue_${number}_color`, () => s.padLights(MODE.HOT_CUE));
    }
    watch("[mobimixxx]", "hotcue_color", () => s.padLights(MODE.HOT_CUE));
    watch("[mobimixxx]", `hot_cue_bank_${deck}`, () => s.padLights(MODE.HOT_CUE));
    watch("[mobimixxx]", "hotcue_limit", () => s.padLights(MODE.HOT_CUE));
    watch("[mobimixxx]", `hot_cue_bank_on_${deck}`, () => s.padLights(MODE.HOT_CUE));
    for (let number = 1; number <= HOTCUES; number++) {
        watch("[mobimixxx]", `hot_cue_bank_color_${deck}_${number}`, () => s.padLights(MODE.HOT_CUE));
    }

    s.padLights = only => {
        const ready = loaded(deck);
        const held = (mode, page, pad) => s.held[mode * 0x10 + page * 8 + pad];
        const draw = (mode, callback) => {
            if (only !== undefined && only !== mode) { return; }
            [0, 1].forEach(page => pads.forEach(pad => setLight(mode, page, pad, callback(page, pad))));
        };
        if (only === undefined || only === MODE.HOT_CUE) {
            for (let number = 1; number <= HOTCUES; number++) { hotcueLight(number); }
        }
        draw(MODE.PAD_FX1, (page, pad) => {
            if (!ready) { return 0; }
            return held(MODE.PAD_FX1, page, pad) ? COLORS.white : (pad < 6 ? COLORS.amber : COLORS.red);
        });
        draw(MODE.BEAT_JUMP, (page, pad) => {
            if (!ready) { return 0; }
            return held(MODE.BEAT_JUMP, page, pad) ? COLORS.white : (pad % 2 ? COLORS.sky : COLORS.blue);
        });
        draw(MODE.SAMPLER, (page, pad) => {
            const sampler = `[Sampler${page * 8 + pad + 1}]`;
            if (!get(sampler, "track_loaded")) { return 0; }
            return get(sampler, "play") ? COLORS.green : COLORS.purple;
        });
        const pitch = Math.round(get(group, "pitch"));
        draw(MODE.KEYBOARD, (page, pad) => {
            const semitone = keyboardPitch(page, pad);
            if (!ready || semitone < -6 || semitone > 6) { return 0; }
            if (held(MODE.KEYBOARD, page, pad)) { return COLORS.white; }
            return semitone === 0 ? COLORS.green : COLORS.magenta;
        });
        draw(MODE.PAD_FX2, (page, pad) => {
            if (!ready) { return 0; }
            return held(MODE.PAD_FX2, page, pad) ? COLORS.white : COLORS.orange;
        });
        draw(MODE.BEAT_LOOP, (page, pad) => {
            if (!ready) { return 0; }
            const size = sizeName(LOOP_SIZES[page][pad]);
            return get(group, `beatloop_${size}_enabled`) ? COLORS.white : COLORS.green;
        });
        draw(MODE.KEY_SHIFT, (page, pad) => {
            const step = MobiFLX10.keyShift(page, pad);
            if (!ready || Math.abs(step) > 6) { return 0; }
            return step === pitch ? COLORS.white : COLORS.pink;
        });
    };
    watch(group, "loop_enabled", () => s.padLights(MODE.BEAT_LOOP));
    watch(group, "loop_end_position", () => s.padLights(MODE.BEAT_LOOP));
    watch(group, "pitch", () => s.padLights(MODE.KEY_SHIFT));
    modeLights();
};

// ---------------------------------------------------------------------------
// Browser, crossfader and headphones
// ---------------------------------------------------------------------------
const setUpBrowser = function() {
    const signed = value => value > 64 ? value - 128 : value;
    onTurn(GLOBAL, 0x40, value => set("[Library]", "MoveVertical", signed(value)));
    // Clockwise zooms in, as on a player. In Mixxx a higher zoom shows more.
    onTurn(GLOBAL, 0x64, value => DECKS.forEach(deck =>
        pulse(grp(deck), signed(value) > 0 ? "waveform_zoom_down" : "waveform_zoom_up")));
    onPress(GLOBAL, 0x65, () => pulse("[mobimixxx]", "browse_back"));
    onPress(GLOBAL, 0x66, () => pulse("[Library]", "sort_focused_column"));
    // Holding VIEW adds the track to the tag list, or removes it
    onTapOrHold(GLOBAL, 0x7A, 0x67,
        () => toggle("[Skin]", "show_maximized_library"),
        () => pulse("[mobimixxx]", "tag_track"));
    // SHIFT and VIEW: only tracks that go with the one that plays
    onPress(GLOBAL, 0x68, () => toggle("[mobimixxx]", "filter_key"));
    bindFader(GLOBAL, 0x1F, "[Master]", "crossfader");
    bindFader(GLOBAL, 0x0C, "[Master]", "headMix");

    const samplers = [];
    for (let i = 1; i <= 16; i++) { samplers.push(`[Sampler${i}]`); }
    onFader(GLOBAL, 0x03, value => samplers.forEach(group => engine.setParameter(group, "volume", value)));
    onPress(GLOBAL, 0x69, () => {
        state.samplerCue = !state.samplerCue;
        samplers.forEach(group => set(group, "pfl", state.samplerCue ? 1 : 0));
        light(GLOBAL, [0x69, 0x6E], state.samplerCue);
    });
    light(GLOBAL, [0x69, 0x6E], false);
    samplers.forEach(group => ["play", "track_loaded"].forEach(key =>
        watch(group, key, () => DECKS.forEach(deck => state[deck].padLights(MODE.SAMPLER)))));
};

// ---------------------------------------------------------------------------
// SOUND COLOR FX: one effect for all four COLOR knobs, as on a DJM mixer
// ---------------------------------------------------------------------------
const setUpColorFx = function() {
    const choose = index => {
        state.colorFx = index;
        DECKS.forEach(deck => {
            if (index >= 0) { set(quickFx(deck), "loaded_chain_preset", COLOR_FX_FIRST_PRESET + index); }
            set(quickFx(deck), "enabled", index >= 0 ? 1 : 0);
            engine.setParameter(quickFx(deck), "super1", state[deck].color);
        });
        for (let i = 0; i < COLOR_FX_COUNT; i++) { light(GLOBAL, [i, i + 8], i === index); }
    };
    for (let i = 0; i < COLOR_FX_COUNT; i++) {
        [i, i + 8].forEach(note => onPress(GLOBAL, note, () => choose(state.colorFx === i ? -1 : i)));
    }
    DECKS.forEach(deck => onFader(GLOBAL, 0x16 + deck, value => {
        state[deck].color = value;
        engine.setParameter(quickFx(deck), "super1", value);
    }));
    choose(COLOR_FX_FILTER);
};

// ---------------------------------------------------------------------------
// BEAT FX
// ---------------------------------------------------------------------------
const TARGETS = ["ch1", "ch2", "ch3", "ch4", "master", "mic", "sampler"];

// There is no 3/4 beat roll in Mixxx
const rollSize = () => BEATS[state.beats] === 3 / 4 ? 1 / 2 : BEATS[state.beats];

// Beats of the chosen effect. Rolls go through the deck's own slip loop, which
// is what the mixer effect does.
const applyBeats = function(unit) {
    const fx = BEAT_FX[state.beatFx];
    const beats = BEATS[state.beats];
    const effect = `${unit.slice(0, -1)}_Effect${fx.slot}]`;
    if (fx.rate) {
        set(effect, "parameter2", clamp(1 / beats, 0.25, 8));
    } else if (fx.sizes === "delay_time") {
        set(effect, "parameter1", clamp(beats, 1 / 16, 2));
    } else if (fx.sizes === "period") {
        const [shortest, longest] = {Flanger: [0.25, 32], Phaser: [0.25, 4]}[fx.name] || [1 / 16, 32];
        set(effect, "parameter1", clamp(beats, shortest, longest));
    }
};

const targetDecks = () => state.target < 4 ? [state.target + 1] : (state.target === 4 ? DECKS : []);
const partsChosen = () => Object.keys(PARTS).filter(name => state.fxParts[name]);

MobiFLX10.applyBeatFx = function() {
    if (state.beatFx === undefined) { return; }
    const fx = BEAT_FX[state.beatFx];
    const on = state.beatFxOn;
    const parts = partsChosen();
    const onParts = parts.length > 0 && parts.length < 3;
    const rolling = fx.roll && targetDecks().length > 0 && !onParts;

    // Roll: restart the slip loop on the target decks
    DECKS.forEach(deck => {
        const wanted = on && rolling && targetDecks().includes(deck) && get(grp(deck), "play") ? rollSize() : 0;
        if (state[deck].roll !== wanted) {
            if (state[deck].roll) { set(grp(deck), `beatlooproll_${sizeName(state[deck].roll)}_activate`, 0); }
            if (wanted) { set(grp(deck), `beatlooproll_${sizeName(wanted)}_activate`, 1); }
            state[deck].roll = wanted;
        }
    });

    // Part FX: the same preset on the chosen stems only
    DECKS.forEach(deck => {
        for (let stem = 1; stem <= 4; stem++) {
            const chosen = onParts && targetDecks().includes(deck) && get(grp(deck), "stem_count") > 0 &&
                parts.some(name => PARTS[name].stems.includes(stem));
            const group = stemFx(deck, stem);
            if (chosen) {
                set(group, "loaded_chain_preset", state.beatFx + 1);
                set(group, "mix", fx.mix ? state.depth : 1);
                set(group, "super1", state.depth);
                set(group, "enabled", on ? 1 : 0);
                applyBeats(group);
            } else if (state[deck].stemFx[stem]) {
                set(group, "enabled", 0);
            }
            state[deck].stemFx[stem] = chosen;
        }
    });

    publish("beat_fx_target", state.target);
    publish("beat_fx_beats", state.beats);
    publish("beat_fx_on", on ? 1 : 0);
    publish("beat_fx_index", state.beatFx);

    const name = TARGETS[state.target];
    const useUnit = !rolling && !onParts;
    DECKS.forEach(deck => set(BEAT_UNIT, `group_${grp(deck)}_enable`, useUnit && state.target === deck - 1 ? 1 : 0));
    set(BEAT_UNIT, "group_[Master]_enable", useUnit && name === "master" ? 1 : 0);
    set(BEAT_UNIT, "group_[Microphone]_enable", useUnit && name === "mic" ? 1 : 0);
    for (let i = 1; i <= 16; i++) {
        set(BEAT_UNIT, `group_[Sampler${i}]_enable`, useUnit && name === "sampler" ? 1 : 0);
    }
    set(BEAT_UNIT, "mix", fx.mix ? state.depth : 1);
    set(BEAT_UNIT, "super1", state.depth);
    set(BEAT_UNIT, "enabled", on && useUnit ? 1 : 0);
};

const setUpBeatFx = function() {
    const choose = index => {
        state.beatFx = index;
        set(BEAT_UNIT, "loaded_chain_preset", index + 1);
        applyBeats(BEAT_UNIT);
        MobiFLX10.applyBeatFx();
    };
    // Mixxx loads the effect a little later, with the beats of its preset
    engine.makeConnection(BEAT_UNIT, "loaded_chain_preset", () => applyBeats(BEAT_UNIT));
    DECKS.forEach(deck => {
        for (let stem = 1; stem <= 4; stem++) {
            engine.makeConnection(stemFx(deck, stem), "loaded_chain_preset", () => {
                if (state[deck].stemFx[stem]) { applyBeats(stemFx(deck, stem)); }
            });
        }
    });
    BEAT_FX.forEach((_fx, index) => onPress(FX, 0x20 + index, () => choose(index)));
    TARGETS.forEach((_name, index) => onPress(FX, 0x10 + index, () => {
        state.target = index;
        MobiFLX10.applyBeatFx();
    }));
    const step = change => {
        state.beats = clamp(state.beats + change, 0, BEATS.length - 1);
        applyBeats(BEAT_UNIT);
        MobiFLX10.applyBeatFx();
    };
    [0x4A, 0x66].forEach(note => onPress(FX, note, () => step(-1)));
    [0x4B, 0x6B].forEach(note => onPress(FX, note, () => step(1)));
    onFader(FX, 0x02, value => {
        state.depth = value;
        MobiFLX10.applyBeatFx();
    });
    [0x47, 0x43].forEach(note => onPress(FX, note, () => {
        state.beatFxOn = !state.beatFxOn;
        MobiFLX10.applyBeatFx();
    }));
    // The same from the Beat FX panel on the screen
    const touched = (key, callback) =>
        engine.makeConnection("[mobimixxx]", `touch_fx_${key}`, value => { if (value > 0) { callback(); } });
    touched("on", () => {
        state.beatFxOn = !state.beatFxOn;
        MobiFLX10.applyBeatFx();
    });
    touched("previous", () => choose((state.beatFx + BEAT_FX.length - 1) % BEAT_FX.length));
    touched("next", () => choose((state.beatFx + 1) % BEAT_FX.length));
    touched("shorter", () => step(-1));
    touched("longer", () => step(1));
    engine.makeConnection("[mobimixxx]", "touch_fx_target", value => {
        if (value < 0) { return; }
        state.target = clamp(Math.round(value), 0, TARGETS.length - 1);
        MobiFLX10.applyBeatFx();
        set("[mobimixxx]", "touch_fx_target", -1);
    });
    // X-PAD on the screens of all-in-one players: a beat length at once
    engine.makeConnection("[mobimixxx]", "touch_fx_beats", value => {
        if (value < 0) { return; }
        step(clamp(Math.round(value), 0, BEATS.length - 1) - state.beats);
        set("[mobimixxx]", "touch_fx_beats", -1);
    });
    // BEAT FX SELECT on the screens of all-in-one players: an effect at once
    engine.makeConnection("[mobimixxx]", "touch_fx_select", value => {
        if (value < 0) { return; }
        choose(clamp(Math.round(value), 0, BEAT_FX.length - 1));
        set("[mobimixxx]", "touch_fx_select", -1);
    });
    // FX PART SELECT: none or all lit means the whole track
    Object.keys(PARTS).forEach(name => {
        const note = PARTS[name].fxNote;
        const update = () => light(GLOBAL, [note, note + 3], state.fxParts[name]);
        [note, note + 3].forEach(number => onPress(GLOBAL, number, () => {
            state.fxParts[name] = !state.fxParts[name];
            update();
            MobiFLX10.applyBeatFx();
        }));
        update();
    });
    choose(1);
};

// ---------------------------------------------------------------------------
// Jog dial display. These are the documented MIDI messages, so they need no
// special driver mode.
// ---------------------------------------------------------------------------
// Mixxx key 1-24 to the number on the jog dial, from sheet 6 of the MIDI list
const JOG_KEYS = [0, 1, 3, 5, 7, 9, 11, 13, 15, 17, 19, 21, 23, 8, 10, 12, 14, 16, 18, 20, 22, 24, 2, 4, 6];

// Where the platter marker points, in degrees, at 33 1/3 rpm
const jogAngle = function(group, samples) {
    const rate = get(group, "track_samplerate");
    if (!rate) { return 0; }
    const turns = samples / 2 / rate * MobiFLX10.config.rpm / 60;
    return Math.floor((turns - Math.floor(turns)) * 360) % 360;
};

const setUpJogDisplay = function(deck) {
    if (!MobiFLX10.config.jogInfo) { return; }
    const n = deck - 1;
    const group = grp(deck);
    const number = value => clamp(Math.round(value), 0, 9999);
    watch(group, "bpm", value => send14(0x14 + n, number(value * 10)));
    watch(group, "rate_ratio", value => send14(0x18 + n, number((value - 1) * 1000 + 1000)));
    watch(group, "keylock", value => light(OUT, 0x20 + n, value));
    watch(group, "sync_leader", value => light(OUT, 0x18 + n, value));
    watch(group, "sync_enabled", value => light(OUT, 0x1C + n, value));
    watch(group, "key", value => send(CC + n, 0x49, JOG_KEYS[Math.round(value)] || 0));
    watch(group, "pitch", value => send(CC + n, 0x4A, clamp(Math.round(value) + 0x0D, 1, 0x19)));
    watch(group, "cue_point", value => {
        if (value < 0 || !loaded(deck)) {
            send(CC + OUT, 0x1C + n, 0x7F);
            send(CC + OUT, 0x3C + n, 0x7F);
        } else {
            send14(0x1C + n, jogAngle(group, value));
        }
    });

    const showTimeMode = () => light(OUT, 0x14 + n, state[deck].remaining);
    onNote(OUT, 0x14 + n, pressed => {
        state[deck].remaining = pressed;
        showTimeMode();
    });
    showTimeMode();

    watch(group, "track_loaded", value => {
        light(OUT, 0x5D + n, !value); // 0x7F hides the information
        send(CC + OUT, 0x09 + n, value ? 1 : 0);
    });
};

// Polled rather than connected: the position changes with every audio buffer,
// which is far more often than the dial can show.
const updateJogPosition = function(deck) {
    const n = deck - 1;
    const group = grp(deck);
    const s = state[deck];
    send(CC + n, 0x02, clamp(Math.round(get(group, "vu_meter") * 127), 0, 127));
    const duration = get(group, "duration");
    if (!duration || !loaded(deck)) {
        s.ending = false;
        return;
    }
    const value = get(group, "playposition");
    const left = Math.max(0, (1 - value) * duration);
    s.ending = get(group, "play") > 0 && left > 0 && left < MobiFLX10.config.endWarning;
    if (!MobiFLX10.config.jogInfo) { return; }
    send14(0x10 + n, jogAngle(group, value * get(group, "track_samples")));
    const shown = Math.floor(s.remaining ? left : Math.max(0, value * duration));
    send(CC + OUT, 0x42 + n * 2, clamp(Math.floor(shown / 60), 0, 99));
    send(CC + OUT, 0x43 + n * 2, shown % 60);
};

// ---------------------------------------------------------------------------
// Start and stop
// ---------------------------------------------------------------------------
MobiFLX10.blinkOn = true;
const blink = function() {
    MobiFLX10.blinkOn = !MobiFLX10.blinkOn;
    DECKS.forEach(deck => {
        const s = state[deck];
        if (get(grp(deck), "loop_enabled")) {
            s.loopLights();
            s.padLights(MODE.HOT_CUE);
        } else if (get("[mobimixxx]", `hot_cue_bank_on_${deck}`) > 0) {
            s.padLights(MODE.HOT_CUE);
        }
        if (s.ending || s.wasEnding) {
            send(CC + OUT, 0x08 + deck, s.ending && !MobiFLX10.blinkOn ? 0 : 1);
            s.wasEnding = s.ending;
        }
    });
    light(FX, [0x47, 0x43], state.beatFxOn && MobiFLX10.blinkOn);
    repeatLights();
};

// Asks the controller to send the position of every fader and knob. The same
// request as for a DDJ-400 and a DDJ-200, with the model number of the FLX10.
MobiFLX10.queryPositions = function() {
    midi.sendSysexMsg([0xF0, 0x00, 0x40, 0x05, 0x00, 0x00, 0x04, 0x01, 0x00, 0x03, 0x01, 0xF7], 12);
};

MobiFLX10.init = function() {
    sent.clear();
    positions.clear();
    DECKS.forEach(deck => {
        state[deck] = {
            mode: MODE.HOT_CUE, page: [0, 0, 0, 0, 0, 0, 0, 0], held: {},
            vinyl: true, touched: false, touchRamp: 0, startScratch: null, lastLoad: 0, calledCue: 0, keyCue: 0, syncRate: 0, adjust: null,
            gridTempo: 0, gridSlide: 0, color: 0.5, roll: 0, stemFx: {},
            remaining: MobiFLX10.config.remainingTime,
            brake: 0, playLight: () => {},
            padLights: () => {}, loopLights: () => {},
        };
    });
    Object.assign(state, {
        left: 1, right: 2, samplerCue: false, colorFx: COLOR_FX_FILTER,
        beatFx: 1, beatFxOn: false, target: 4, beats: BEATS.indexOf(1), depth: 0.5,
        fxParts: {drums: false, vocal: false, inst: false},
    });

    DECKS.forEach(setUpPads);
    DECKS.forEach(setUpDeck);
    DECKS.forEach(setUpJogDisplay);
    setUpBrowser();
    setUpColorFx();
    setUpBeatFx();
    DECKS.forEach(deck => state[deck].padLights());
    MobiFLX10.blinkTimer = engine.beginTimer(MobiFLX10.config.blinkMs, blink);
    // Once the skin is there and the controller has settled
    engine.beginTimer(2500, () => {
        MobiFLX10.setActiveDeck(state.left);
        MobiFLX10.setActiveDeck(state.right);
        MobiFLX10.refresh();
    }, true);
    publish("controller", 1);
    MobiFLX10.queryPositions();
    // A controller that is still starting up may miss the first question
    [1000, 3000, 6000].forEach(ms => engine.beginTimer(ms, () => {
        if (positions.size < ALL_READ) { MobiFLX10.queryPositions(); }
    }, true));
    MobiFLX10.jogTimer = engine.beginTimer(33, () => DECKS.forEach(updateJogPosition));
};

MobiFLX10.shutdown = function() {
    [MobiFLX10.blinkTimer, MobiFLX10.jogTimer].forEach(timer => { if (timer) { engine.stopTimer(timer); } });
    DECKS.forEach(deck => endBrake(deck, true));
    handlers.forEach(handler => { if (handler) { handler.disconnect(); } });
    handlers = [];
    publish("controller", 0);
    const keys = Array.from(sent.keys());
    keys.forEach(key => send(key >> 7, key & 0x7F, 0));
    // Hide the jog dial information rather than showing zeros
    DECKS.forEach(deck => midi.sendShortMsg(NOTE + OUT, 0x5C + deck, ON));
};
