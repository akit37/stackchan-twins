import assert from "node:assert/strict";
import test from "node:test";

import {
    beginHold,
    buddyAct,
    currentLine,
    dirKey,
    dutyEntered,
    encodePose,
    encodeRole,
    nextSay,
    playerAct,
    poseFor,
    sanitizeSay,
    utteranceChanged,
} from "./pose.js";

const POSE_RE =
    /^\{"role":"(?:blue|red)","dir":"[news]","act":"(?:idle|dig|fill)","face":"(?:neutral|happy|angry|sad|doubt|sleepy)"(?:,"say":"[^"]*","n":\d+)?\}$/;

test("screen directions map onto north east west south", () => {
    assert.equal(dirKey({ x: 0, y: -1 }), "n");
    assert.equal(dirKey({ x: 1, y: 0 }), "e");
    assert.equal(dirKey({ x: -1, y: 0 }), "w");
    assert.equal(dirKey({ x: 0, y: 1 }), "s");
    assert.equal(dirKey(null), "n");
});

test("start faces north until the officer moves, turns, or digs", () => {
    const hold = beginHold({ x: 1, y: 0 });
    assert.deepEqual(hold, { holdNorth: true, spawnKey: "e" });
    const waiting = poseFor({
        state: "PLAYING",
        dir: { x: 1, y: 0 },
        moving: false,
        act: "idle",
        holdNorth: true,
        spawnKey: "e",
    });
    assert.equal(waiting.dir, "n");
    assert.equal(waiting.face, "neutral");
    assert.equal(waiting.holdNorth, true);

    const stepped = poseFor({
        state: "PLAYING",
        dir: { x: 1, y: 0 },
        moving: true,
        act: "idle",
        holdNorth: true,
        spawnKey: "e",
    });
    assert.equal(stepped.dir, "e");
    assert.equal(stepped.act, "idle");
    assert.equal(stepped.holdNorth, false);

    const dug = poseFor({
        state: "PLAYING",
        dir: { x: 1, y: 0 },
        moving: false,
        act: "dig",
        holdNorth: true,
        spawnKey: "e",
    });
    assert.equal(dug.dir, "e");
    assert.equal(dug.act, "dig");
    assert.equal(dug.face, "doubt");
});

test("faces follow the action", () => {
    assert.equal(poseFor({ state: "TITLE" }).face, "sleepy");
    assert.equal(poseFor({ state: "TITLE", saying: true }).face, "happy");
    assert.equal(poseFor({ state: "GAMEOVER" }).face, "sad");
    assert.equal(poseFor({ state: "STAGE_CLEAR" }).face, "happy");
    assert.equal(poseFor({ state: "STAGE_CLEAR" }).dir, "n");
    const filling = poseFor({
        state: "PLAYING",
        dir: { x: 0, y: 1 },
        act: "fill",
        moving: false,
        holdNorth: false,
        spawnKey: "e",
    });
    assert.equal(filling.dir, "s");
    assert.equal(filling.face, "angry");
    const hit = poseFor({
        state: "PLAYING",
        dir: { x: -1, y: 0 },
        act: "dig",
        hit: true,
        moving: false,
        holdNorth: false,
        spawnKey: "e",
    });
    assert.equal(hit.face, "sad");
    assert.equal(hit.dir, "w");
});

test("dig and fill are read from the keys and the buddy work", () => {
    assert.equal(playerAct({ KeyZ: true }, false), "dig");
    assert.equal(playerAct({ Space: true, KeyX: true }, false), "idle");
    assert.equal(playerAct({ KeyX: true }, false), "fill");
    assert.equal(playerAct({ KeyZ: true }, true), "idle");
    assert.equal(buddyAct({ mode: "dig" }, false), "dig");
    assert.equal(buddyAct({ mode: "fill" }, false), "fill");
    assert.equal(buddyAct({ mode: "dig" }, true), "idle");
    assert.equal(buddyAct(null, false), "idle");
});

test("a new stage and the first start both face north again", () => {
    assert.equal(dutyEntered({ playing: false, stage: 1 }, "PLAYING", 1).entered, true);
    assert.equal(dutyEntered({ playing: true, stage: 1 }, "PLAYING", 1).entered, false);
    assert.equal(dutyEntered({ playing: true, stage: 1 }, "PLAYING", 2).entered, true);
    assert.equal(dutyEntered({ playing: true, stage: 1 }, "STAGE_CLEAR", 1).entered, false);
});

test("a line is fresh when the text or its deadline changes", () => {
    const first = nextSay({ n: 0, text: "", until: 0 }, "参ります", 3.2);
    assert.equal(first.fresh, true);
    assert.equal(first.say.n, 1);
    assert.equal(first.say.text, "参ります");
    const again = nextSay(first.memory, "参ります", 3.2);
    assert.equal(again.fresh, false);
    assert.equal(again.say.n, 1);
    const repeat = nextSay(again.memory, "参ります", 8);
    assert.equal(repeat.fresh, true);
    assert.equal(repeat.say.n, 2);
    const cleared = nextSay(repeat.memory, "", 0);
    assert.equal(cleared.say, null);
    assert.equal(utteranceChanged("参ります", 3.2, "参ります", 8), true);
    assert.equal(utteranceChanged("参ります", 3.2, "参ります", 3.2), false);
    assert.deepEqual(currentLine({ text: "埋めました", until: 4 }, 3), {
        text: "埋めました",
        until: 4,
    });
    assert.deepEqual(currentLine({ text: "埋めました", until: 4 }, 5), { text: "", until: 0 });
});

test("quotes are stripped and the JSON stays inside one BLE write", () => {
    assert.equal(sanitizeSay('穴を"掘れ"'), "穴を掘れ");
    const long = "あ".repeat(40);
    assert.equal(sanitizeSay(long).length, 20);
    const pose = encodePose("red", "n", "idle", "happy", { n: 1, text: "参ります。埋めは拙者が引き受けます" });
    assert.match(pose, POSE_RE);
    assert.ok(new TextEncoder().encode(pose).length <= 180);
    assert.equal(encodeRole("blue"), '{"role":"blue"}');
    assert.throws(() => encodePose("blue", "n", "idle", "look"));
    assert.throws(() => encodeRole("left"));
});
