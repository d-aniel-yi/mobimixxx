// Runs the FLX10 mapping against a small stand-in for the Mixxx engine.
// Usage: node tools/mobimixxx/test_flx10_mapping.js
const fs = require("fs");
const path = require("path");
const vm = require("vm");
const assert = require("assert");

const file = path.join(__dirname, "../../res/controllers/mobimixxx-DDJ-FLX10-scripts.js");
const values = new Map();
const watchers = new Map();
const inputs = new Map();
const lights = new Map();
const used = new Set();
let timers = [];
const id = (group, key) => `${group},${key}`;
// As the app starts: controls that are 1 at first
const ONE_AT_FIRST = ["rate_ratio", "jog_mode", "jog_bend", "hotcue_color", "fader_curve"];
const defaults = key => /hotcue_\d+_position/.test(key) ? -1 : (ONE_AT_FIRST.includes(key) ? 1 : 0);

const engine = {
    getValue: (g, k) => { used.add(id(g, k)); return values.has(id(g, k)) ? values.get(id(g, k)) : defaults(k); },
    setValue: (g, k, v) => {
        used.add(id(g, k));
        assert(typeof v === "number" && !Number.isNaN(v), `${id(g, k)} set to ${v}`);
        values.set(id(g, k), v);
        (watchers.get(id(g, k)) || []).forEach(f => f(v, g, k));
    },
    setParameter: (g, k, v) => engine.setValue(g, k, v),
    softTakeover: () => {},
    makeConnection: (g, k, f) => {
        used.add(id(g, k));
        if (!watchers.has(id(g, k))) { watchers.set(id(g, k), []); }
        watchers.get(id(g, k)).push(f);
        return {trigger: () => f(engine.getValue(g, k), g, k)};
    },
    beginTimer: (ms, f, once) => { timers.push({f, once}); return timers.length; },
    stopTimer: () => {},
    scratchEnable: d => { engine.scratching = d; }, scratchDisable: () => { engine.scratching = 0; },
    isScratching: d => engine.scratching === d, scratchTick: (d, v) => { engine.ticks = (engine.ticks || 0) + v; },
    brake: () => {}, spinback: () => {},
};
const midi = {
    makeInputHandler: (status, number, f) => {
        const key = (status << 8) | number;
        assert(!inputs.has(key), `input ${status.toString(16)} ${number.toString(16)} bound twice`);
        inputs.set(key, f);
    },
    sendSysexMsg: (data, length) => {
        assert(data[0] === 0xF0 && data[length - 1] === 0xF7 && data.length === length);
        midi.sysex = data;
    },
    sendShortMsg: (status, number, value) => {
        [number, value].forEach(v => assert(Number.isInteger(v) && v >= 0 && v < 128, `bad MIDI ${status} ${number} ${value}`));
        lights.set((status << 8) | number, value);
    },
};
// Every look at the clock is a tenth of a second later
const clock = {time: 1000, step: 100, now: () => { clock.time += clock.step; return clock.time; }};
const context = vm.createContext({engine, midi, console, Map, Set, Math, Date: clock, Object, Array});
vm.runInContext(`${fs.readFileSync(file, "utf8")}\nthis.M = MobiFLX10;`, context);
const M = context.M;

const press = (status, number, value = 0x7F) => {
    const f = inputs.get((status << 8) | number);
    assert(f, `no input for ${status.toString(16)} ${number.toString(16)}`);
    f(status & 0xF, number, value, status, "");
};
const tap = (status, number) => { press(status, number, 0x7F); press(status, number, 0); };
const lit = (status, number) => lights.get((status << 8) | number) > 0;
const runTimers = () => { const now = timers; timers = now.filter(t => !t.once); now.forEach(t => t.f()); };
const tests = [];
const test = (name, f) => tests.push([name, f]);

M.init();

test("every documented light is driven", () => {
    // From AlphaTheta's MIDI list: every note with a MIDI-OUT column.
    const deck = [0x0B, 0x47, 0x0C, 0x48, 0x58, 0x78, 0x5C, 0x41, 0x60, 0x65, 0x1A, 0x64, 0x0D, 0x0E, 0x0F, 0x10, 0x4C,
        0x11, 0x4D, 0x14, 0x50, 0x4A, 0x43, 0x15, 0x38, 0x35, 0x68, 0x40, 0x17, 0x54, 0x39, 0x1B, 0x1E, 0x69, 0x20,
        0x6B, 0x22, 0x6D, 0x6F, 0x24, 0x25, 0x26, 0x27, 0x28, 0x29, 0x2A, 0x2B, 0x2C, 0x2D, 0x2E, 0x2F, 0x30, 0x31, 0x32, 0x33];
    const global = [0x69, 0x6E, 0, 8, 1, 9, 2, 10, 3, 11, 4, 12, 5, 13, 0x1B, 0x1E, 0x1C, 0x1F, 0x1D, 0x20];
    for (let i = 0x24; i <= 0x2F; i++) { global.push(i); }
    runTimers();
    const missing = [];
    for (let n = 0; n < 4; n++) {
        deck.forEach(note => { if (!lights.has(((0x90 + n) << 8) | note)) { missing.push(`9${n} ${note.toString(16)}`); } });
        for (let note = 0; note < 128; note++) {
            [0x97, 0x98].forEach(s => {
                if (!lights.has(((s + n * 2) << 8) | note)) { missing.push(`${(s + n * 2).toString(16)} ${note.toString(16)}`); }
            });
        }
    }
    global.forEach(note => { if (!lights.has((0x96 << 8) | note)) { missing.push(`96 ${note.toString(16)}`); } });
    [0x47, 0x43].forEach(note => { if (!lights.has((0x94 << 8) | note)) { missing.push(`94 ${note.toString(16)}`); } });
    assert.deepStrictEqual(missing, []);
});
test("toggle buttons light on every deck", () => {
    for (let n = 0; n < 4; n++) {
        [[0x35, "quantize"], [0x40, "slip_enabled"], [0x58, "sync_enabled"], [0x54, "pfl"], [0x4A, "keylock"]].forEach(([note, key]) => {
            assert(!lit(0x90 + n, note), `${key} starts off`);
            tap(0x90 + n, note);
            assert.strictEqual(values.get(`[Channel${n + 1}],${key}`), 1);
            assert(lit(0x90 + n, note), `${key} lights`);
            tap(0x90 + n, note);
            assert(!lit(0x90 + n, note), `${key} goes out`);
        });
    }
});
test("holding KEY SYNC is master tempo and not key sync", () => {
    let keySyncs = 0;
    engine.makeConnection("[Channel1]", "sync_key", value => { if (value) { keySyncs++; } });
    tap(0x90, 0x65);
    assert.strictEqual(keySyncs, 1);
    // The controller may or may not send the press before the hold
    press(0x90, 0x65);
    tap(0x90, 0x1A);
    press(0x90, 0x65, 0);
    assert.strictEqual(values.get("[Channel1],keylock"), 1);
    tap(0x90, 0x1A);
    assert.strictEqual(values.get("[Channel1],keylock"), 0);
    assert.strictEqual(keySyncs, 1);
});
test("holding VIEW tags and does not change the view", () => {
    const before = engine.getValue("[Skin]", "show_maximized_library");
    press(0x96, 0x7A);
    tap(0x96, 0x67);
    press(0x96, 0x7A, 0);
    assert.strictEqual(engine.getValue("[Skin]", "show_maximized_library"), before);
    tap(0x96, 0x7A);
    assert.notStrictEqual(engine.getValue("[Skin]", "show_maximized_library"), before);
    tap(0x96, 0x7A);
});
test("faders start closed and their positions are asked for", () => {
    assert.strictEqual(values.get("[Channel1],volume"), 0);
    assert.deepStrictEqual(Array.from(midi.sysex.slice(6, 11)), [4, 1, 0, 3, 1]);
});
test("the tempo slider is faster at the bottom whatever Mixxx's slider direction is", () => {
    [[-1, 0], [1, 1]].forEach(([direction, rate]) => {
        values.set("[Channel1],rate_dir", direction);
        press(0xB0, 0x00, 0x7F);
        press(0xB0, 0x20, 0x7F);
        assert.strictEqual(values.get("[Channel1],rate"), rate);
    });
});
test("a gig profile leaves out the hot cues the players do not have", () => {
    engine.setValue("[Channel1]", "hotcue_4_status", 1);
    engine.setValue("[Channel1]", "hotcue_4_color", 0xFF0000);
    engine.setValue("[mobimixxx]", "hotcue_limit", 3);
    assert.strictEqual(lights.get((0x97 << 8) | 3), 0, "D dark, as on a CDJ-2000");
    engine.setValue("[Channel1]", "hotcue_4_activate", 0);
    press(0x97, 3);
    assert.strictEqual(engine.getValue("[Channel1]", "hotcue_4_activate"), 0, "D does nothing");
    press(0x97, 3, 0);
    engine.setValue("[mobimixxx]", "hotcue_limit", 0);
    assert.notStrictEqual(lights.get((0x97 << 8) | 3), 0, "D back");
    engine.setValue("[Channel1]", "hotcue_4_status", 0);
});
test("a hot cue bank on the deck takes over the HOT CUE pads", () => {
    const ownColors = engine.getValue("[mobimixxx]", "hotcue_color");
    for (let pad = 1; pad <= 16; pad++) { engine.setValue("[mobimixxx]", `hot_cue_bank_color_1_${pad}`, -1); }
    engine.setValue("[mobimixxx]", "hot_cue_bank_1", 3);
    engine.setValue("[mobimixxx]", "hot_cue_bank_on_1", 0);
    // Its cues light green with HOT CUE COLOR off, the pads past them are dark
    engine.setValue("[mobimixxx]", "hot_cue_bank_color_1_3", -1);
    engine.setValue("[mobimixxx]", "hotcue_color", 0);
    assert.strictEqual(lights.get((0x97 << 8) | 2), 21);
    assert.strictEqual(lights.get((0x97 << 8) | 3), 0);
    // With it on, in the cue's colour
    engine.setValue("[mobimixxx]", "hotcue_color", 1);
    engine.setValue("[mobimixxx]", "hot_cue_bank_color_1_3", 0xFF0000);
    assert.strictEqual(lights.get((0x97 << 8) | 2), 41);
    engine.setValue("[mobimixxx]", "hot_cue_bank_color_1_3", -1);
    assert.strictEqual(lights.get((0x97 << 8) | 2), 21);
    assert.strictEqual(lights.get((0x97 << 8) | 3), 0);
    engine.setValue("[Channel1]", "hotcue_2_activate", 0);
    press(0x97, 1);
    assert.strictEqual(engine.getValue("[mobimixxx]", "hot_cue_bank_press_1"), 2, "pad B asked for");
    assert.strictEqual(engine.getValue("[Channel1]", "hotcue_2_activate"), 0, "the deck's own cue left alone");
    press(0x97, 1, 0);
    // The pad whose track is on the deck blinks
    engine.setValue("[mobimixxx]", "hot_cue_bank_on_1", 2);
    const seen = new Set();
    for (let i = 0; i < 4; i++) { runTimers(); seen.add(lights.get((0x97 << 8) | 1)); }
    assert(seen.has(0) && seen.has(21), "blinks");
    engine.setValue("[mobimixxx]", "hot_cue_bank_1", 0);
    engine.setValue("[mobimixxx]", "hot_cue_bank_on_1", 0);
    assert.strictEqual(lights.get((0x97 << 8) | 2), 0, "its own cues again: none set");
    engine.setValue("[mobimixxx]", "hotcue_color", ownColors);
});
test("an X-PAD on the screen picks the beat length", () => {
    engine.setValue("[mobimixxx]", "touch_fx_beats", 2);
    assert(engine.getValue("[mobimixxx]", "beat_fx_beats") === 2, "1/4");
    assert(engine.getValue("[mobimixxx]", "touch_fx_beats") === -1, "made ready again");
    engine.setValue("[mobimixxx]", "touch_fx_beats", 7);
    assert(engine.getValue("[mobimixxx]", "beat_fx_beats") === 7, "4 beats");
    engine.setValue("[mobimixxx]", "touch_fx_beats", 5);
});
test("BEAT FX SELECT on the screen picks the effect", () => {
    engine.setValue("[mobimixxx]", "touch_fx_select", 7);
    assert(engine.getValue("[mobimixxx]", "beat_fx_index") === 7, "Flanger");
    assert(engine.getValue("[mobimixxx]", "touch_fx_select") === -1, "made ready again");
    engine.setValue("[mobimixxx]", "touch_fx_select", 1);
    assert(engine.getValue("[mobimixxx]", "beat_fx_index") === 1, "back to Echo");
});

test("vinyl speed adjust slows on touch and speeds up on release", () => {
    const v = key => engine.getValue("[Channel1]", key);
    const before = timers;
    const touch = on => press(0x90, 0x36, on ? 0x7F : 0);
    values.set("[Channel1],play", 1);
    values.set("[Channel1],rate_ratio", 1);
    // Off: a touch holds the record at once, as before
    timers = [];
    touch(true);
    assert(engine.isScratching(1) && !v("scratch2_enable"));
    touch(false);
    assert(!engine.isScratching(1));
    // TOUCH & RELEASE over 1 s each
    values.set("[mobimixxx],vinyl_adjust", 3);
    values.set("[mobimixxx],vinyl_brake", 2);
    values.set("[mobimixxx],vinyl_start", 2);
    timers = [];
    touch(true);
    assert(!engine.isScratching(1) && v("scratch2_enable"));
    runTimers();
    const slowing = v("scratch2");
    assert(slowing < 1 && slowing > 0, `slowing ${slowing}`);
    // Let go half way: speeds up again from there
    touch(false);
    assert(v("scratch2_enable") && v("scratch2") <= slowing + 0.2);
    runTimers();
    assert(v("scratch2") > slowing, "speeds up");
    for (let i = 0; i < 12; i++) { runTimers(); }
    assert(!v("scratch2_enable") && v("play"), "back to normal play");
    // Held until it stands still: then the hand holds it, and it speeds up after
    timers = [];
    touch(true);
    for (let i = 0; i < 12; i++) { runTimers(); }
    assert(engine.isScratching(1) && !v("scratch2_enable"), "held after slowing down");
    touch(false);
    assert(!engine.isScratching(1) && v("scratch2_enable") && v("scratch2") < 0.2);
    for (let i = 0; i < 12; i++) { runTimers(); }
    assert(!v("scratch2_enable"));
    // Turning the platter while it slows down scratches
    timers = [];
    touch(true);
    runTimers();
    press(0xB0, 0x22, 0x41);
    assert(engine.isScratching(1) && !v("scratch2_enable"), "turned: scratching");
    touch(false);
    // RELEASE only: a touch holds at once
    values.set("[mobimixxx],vinyl_adjust", 2);
    timers = [];
    touch(true);
    assert(engine.isScratching(1) && !v("scratch2_enable"));
    touch(false);
    assert(v("scratch2_enable"));
    for (let i = 0; i < 12; i++) { runTimers(); }
    values.set("[mobimixxx],vinyl_adjust", 0);
    values.set("[mobimixxx],vinyl_brake", 0);
    values.set("[mobimixxx],vinyl_start", 0);
    values.set("[Channel1],play", 0);
    timers = before;
});

test("vinyl brake slows down, then stops, and can be taken back", () => {
    const v = key => engine.getValue("[Channel1]", key);
    const before = timers;
    values.set("[Channel1],play", 1);
    engine.setValue("[Channel1]", "play_indicator", 1);
    tap(0x90, 0x0B);
    assert.strictEqual(v("play"), 0); // off by default
    values.set("[mobimixxx],vinyl_brake", 2);
    const start = () => { timers = []; values.set("[Channel1],play", 1); tap(0x90, 0x0B); };
    start();
    assert(v("play") && v("scratch2_enable") && !lit(0x90, 0x0B));
    runTimers();
    assert(v("scratch2") < 1 && v("scratch2") > 0);
    tap(0x90, 0x0B); // again: plays on
    assert(v("play") && !v("scratch2_enable") && lit(0x90, 0x0B));
    start();
    for (let i = 0; i < 12; i++) { runTimers(); }
    assert(!v("play") && !v("scratch2_enable"));
    start();
    press(0x90, 0x0C); // CUE returns to the cue point and must not set a new one
    assert(!v("play") && !v("cue_default"));
    press(0x90, 0x0C, 0);
    start();
    press(0x97, 0); // a hot cue plays at full speed
    assert(v("play") && !v("scratch2_enable"));
    press(0x97, 0, 0);
    start();
    press(0x90, 0x36); // a hand on the platter keeps it stopped
    assert(!v("play") && !v("scratch2_enable"));
    press(0x90, 0x36, 0);
    values.set("[mobimixxx],vinyl_brake", 0);
    timers = before;
});
test("a lost light message is made up for", () => {
    tap(0x90, 0x54);
    tap(0x90, 0x54);
    lights.set((0x90 << 8) | 0x54, 0x7F); // as if "off" never arrived
    for (let i = 0; i < 2; i++) { runTimers(); }
    assert(!lit(0x90, 0x54));
    lights.set((0x92 << 8) | 0x54, 0x7F);
    for (let i = 0; i < 60; i++) { runTimers(); }
    assert(!lit(0x92, 0x54));
});
test("a bouncing contact counts once", () => {
    clock.time += 1000;
    clock.step = 5;
    tap(0x90, 0x54);
    tap(0x90, 0x54);
    assert.strictEqual(values.get("[Channel1],pfl"), 1);
    clock.step = 100;
    tap(0x90, 0x54);
    assert.strictEqual(values.get("[Channel1],pfl"), 0);
});
test("sync does not change key", () => {
    values.delete("[Channel1],sync_key");
    tap(0x90, 0x58);
    assert(!values.has("[Channel1],sync_key"));
    tap(0x90, 0x58);
});
test("loop lights blink while looping", () => {
    engine.setValue("[Channel2]", "track_loaded", 1);
    assert(lit(0x91, 0x10));
    engine.setValue("[Channel2]", "loop_enabled", 1);
    assert(lit(0x91, 0x14));
    const seen = new Set();
    for (let i = 0; i < 4; i++) { runTimers(); seen.add(lit(0x91, 0x10)); }
    assert.strictEqual(seen.size, 2);
    engine.setValue("[Channel2]", "loop_enabled", 0);
    assert(!lit(0x91, 0x14));
});
test("hot cue pads show the cue colour", () => {
    engine.setValue("[Channel1]", "hotcue_3_color", 0xFF0000);
    engine.setValue("[Channel1]", "hotcue_3_status", 1);
    assert.strictEqual(lights.get((0x97 << 8) | 2), 41);
    // HOT CUE COLOR off: green cues, as a player
    engine.setValue("[mobimixxx]", "hotcue_color", 0);
    assert.strictEqual(lights.get((0x97 << 8) | 2), 21);
    engine.setValue("[mobimixxx]", "hotcue_color", 1);
    assert.strictEqual(lights.get((0x97 << 8) | 2), 41);
    assert.strictEqual(M.padColor(0x0000FF), 1);
    assert.strictEqual(M.padColor(0x00FF00), 21);
    assert.strictEqual(M.padColor(0xFFFFFF), 127);
});
test("stem buttons mute parts and light", () => {
    tap(0x90, 0x0F);
    assert(!values.get("[Channel1_Stem2],mute"), "no effect without stems");
    engine.setValue("[Channel1]", "stem_count", 4);
    assert(lit(0x90, 0x0D) && lit(0x90, 0x0E) && lit(0x90, 0x0F));
    tap(0x90, 0x0F);
    assert.strictEqual(values.get("[Channel1_Stem2],mute"), 1);
    assert.strictEqual(values.get("[Channel1_Stem3],mute"), 1);
    assert(!lit(0x90, 0x0F) && lit(0x90, 0x0D));
    tap(0x90, 0x0F);
    assert(lit(0x90, 0x0F));
});
test("colour effects are exclusive and toggle", () => {
    assert(lit(0x96, 5), "filter is the default");
    tap(0x96, 0);
    assert(lit(0x96, 0) && !lit(0x96, 5));
    assert.strictEqual(values.get("[QuickEffectRack1_[Channel4]],loaded_chain_preset"), 15);
    tap(0x96, 0);
    assert(!lit(0x96, 0));
    assert.strictEqual(values.get("[QuickEffectRack1_[Channel4]],enabled"), 0);
    tap(0x96, 5);
});
test("beat effects follow select, channel, depth and part", () => {
    tap(0x94, 0x25 - 1); // Reverb
    tap(0x94, 0x11); // CH 2
    tap(0x94, 0x47);
    assert.strictEqual(values.get("[EffectRack1_EffectUnit1],loaded_chain_preset"), 5);
    assert.strictEqual(values.get("[EffectRack1_EffectUnit1],enabled"), 1);
    assert.strictEqual(values.get("[EffectRack1_EffectUnit1],group_[Channel2]_enable"), 1);
    assert.strictEqual(values.get("[EffectRack1_EffectUnit1],group_[Channel1]_enable"), 0);
    tap(0x94, 0x10); // CH 1, which has stems
    tap(0x96, 0x1B); // vocal only
    assert.strictEqual(values.get("[EffectRack1_EffectUnit1],enabled"), 0);
    assert.strictEqual(values.get("[QuickEffectRack1_[Channel1_Stem4]],enabled"), 1);
    tap(0x96, 0x1B);
    assert.strictEqual(values.get("[QuickEffectRack1_[Channel1_Stem4]],enabled"), 0);
    tap(0x94, 0x47);
    assert.strictEqual(values.get("[EffectRack1_EffectUnit1],enabled"), 0);
});
test("roll uses the deck's slip loop", () => {
    engine.setValue("[Channel1]", "play", 1);
    tap(0x94, 0x2B);
    tap(0x94, 0x47);
    assert.strictEqual(values.get("[Channel1],beatlooproll_1_activate"), 1);
    tap(0x94, 0x4A);
    assert.strictEqual(values.get("[Channel1],beatlooproll_1_activate"), 0);
    assert.strictEqual(values.get("[Channel1],beatlooproll_0.5_activate"), 1, "3/4 is not a roll size");
    tap(0x94, 0x47);
    assert.strictEqual(values.get("[Channel1],beatlooproll_0.5_activate"), 0);
});
test("memory cues are called in order", () => {
    engine.setValue("[Channel3]", "track_samples", 1000000);
    engine.setValue("[Channel3]", "track_samplerate", 44100);
    engine.setValue("[Channel3]", "playposition", 0.5);
    [[17, 900000], [18, 100000], [19, 700000]].forEach(([c, p]) => engine.setValue("[Channel3]", `hotcue_${c}_position`, p));
    const calls = [];
    [17, 18, 19].forEach(c => watchers.set(`[Channel3],hotcue_${c}_gotoandstop`, [v => { if (v) { calls.push(c); } }]));
    tap(0x92, 0x53);
    tap(0x92, 0x51);
    assert.deepStrictEqual(calls, [19, 18]);
});
test("jog dial shows time, BPM and position", () => {
    engine.setValue("[Channel1]", "track_loaded", 1);
    engine.setValue("[Channel1]", "track_samplerate", 44100);
    engine.setValue("[Channel1]", "track_samples", 44100 * 2 * 300);
    engine.setValue("[Channel1]", "duration", 300);
    engine.setValue("[Channel1]", "playposition", 0.1); // 30 s
    engine.setValue("[Channel1]", "bpm", 128.5);
    runTimers();
    assert.strictEqual(lights.get((0xBF << 8) | 0x42), 4);
    assert.strictEqual(lights.get((0xBF << 8) | 0x43), 30);
    assert.strictEqual(lights.get((0xBF << 8) | 0x14) * 128 + lights.get((0xBF << 8) | 0x34), 1285);
    assert.strictEqual(lights.get((0x9F << 8) | 0x5D), 0);
});
test("every pad in every mode can be pressed", () => {
    for (let s = 0x97; s <= 0x9E; s++) { for (let note = 0; note < 128; note++) { tap(s, note); } }
});
test("every button, knob and fader can be used", () => {
    inputs.forEach((_f, key) => [0x7F, 0x00, 0x41].forEach(value => press(key >> 8, key & 0xFF, value)));
    runTimers();
});
test("shutdown turns lights off", () => {
    M.shutdown();
    lights.forEach((value, key) => {
        if (key >> 8 !== 0x9F) { assert.strictEqual(value, 0, key.toString(16)); }
    });
});

let failed = 0;
tests.forEach(([name, f]) => {
    try { f(); console.log(`ok   ${name}`); } catch (e) { failed++; console.log(`FAIL ${name}\n     ${e.message.split("\n").slice(0, 6).join(" ")}`); }
});
// Lists every Mixxx control the mapping touched, to compare with a running app
if (process.argv.includes("--controls")) { console.log([...used].sort().join("\n")); }
console.log(`${inputs.size} inputs, ${lights.size} outputs`);
process.exit(failed ? 1 : 0);
