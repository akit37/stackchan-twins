import assert from "node:assert/strict";
import test from "node:test";

import {
    commandSpeed,
    encodeCommand,
    faceFor,
    formatYaw,
    knobCenterRatio,
    encodeSide,
    mixTank,
    planCommands,
    projectStick,
    unmixTank,
    speedAlongAxis,
    speedFromClientY,
} from "./drive.js";

const JSON_RE =
    /^\{"yaw_speed":(?:-1\.00|-0\.\d\d|0|0\.\d\d|1\.00),"face":"(?:normal|look|dizzy)","side":"(?:left|right)"\}$/;

test("speed is finite, two decimals, and inside the firmware range", () => {
    assert.equal(commandSpeed(0, false), 0);
    assert.equal(commandSpeed(0.3, false), 0.3);
    assert.equal(commandSpeed(1, false), 1);
    assert.equal(commandSpeed(-1, false), -1);
    assert.equal(commandSpeed(1.4, false), 1);
    assert.equal(commandSpeed(-2, false), -1);
    assert.equal(commandSpeed(Number.NaN, false), 0);
    assert.equal(commandSpeed(Number.POSITIVE_INFINITY, true), 0);
    assert.equal(commandSpeed(0.996, false), 1);
    assert.equal(commandSpeed(-0.004, false), 0);
    assert.equal(Object.is(commandSpeed(-0, false), -0), false);
});

test("safety mode clamps to ±0.5 and defaults to leaving full speed", () => {
    assert.equal(commandSpeed(1, true), 0.5);
    assert.equal(commandSpeed(-1, true), -0.5);
    assert.equal(commandSpeed(0.5, true), 0.5);
    assert.equal(commandSpeed(0.49, true), 0.49);
    assert.equal(commandSpeed(-0.2, true), -0.2);
    assert.equal(commandSpeed(0.8, false), 0.8);
});

test("face follows opposite spin, then a wide turn, otherwise normal", () => {
    assert.equal(faceFor(0.3, -0.3), "dizzy");
    assert.equal(faceFor(-0.2, 0.2), "dizzy");
    assert.equal(faceFor(1, -1), "dizzy");
    assert.equal(faceFor(0.19, -0.8), "look");
    assert.equal(faceFor(0, 0.35), "look");
    assert.equal(faceFor(-0.1, -1), "look");
    assert.equal(faceFor(0.2, 0.35), "normal");
    assert.equal(faceFor(0.3, 0), "normal");
    assert.equal(faceFor(0.34, 0.02), "normal");
    assert.equal(faceFor(1, 1), "normal");
    assert.equal(faceFor(-0.8, -0.4), "normal");
    assert.equal(faceFor(0, 0), "normal");
    assert.equal(faceFor(0.1, -0.1), "normal");
});

test("safety clamp is applied before the face decision", () => {
    const spun = planCommands(1, -1, true);
    assert.deepEqual([spun.left, spun.right, spun.face], [0.5, -0.5, "dizzy"]);
    const turn = planCommands(1, 0, true);
    assert.deepEqual([turn.left, turn.right, turn.face], [0.5, 0, "look"]);
    const mild = planCommands(0.3, 0, false);
    assert.equal(mild.face, "normal");
});

test("both sides get the same face and a parser-sized JSON object", () => {
    const planned = planCommands(0.3, -0.8, false);
    assert.equal(planned.face, "dizzy");
    assert.deepEqual([planned.left, planned.right], [0.3, -0.8]);
    assert.equal(planned.leftJson, '{"yaw_speed":0.30,"face":"dizzy","side":"left"}');
    assert.equal(planned.rightJson, '{"yaw_speed":0.80,"face":"dizzy","side":"right"}');
    for (const text of [planned.leftJson, planned.rightJson]) {
        assert.match(text, JSON_RE);
        assert.ok(text.length < 64);
        assert.equal(JSON.parse(text).face, "dizzy");
    }
    assert.equal(encodeCommand(0, "normal"), '{"yaw_speed":0,"face":"normal"}');
    assert.equal(encodeCommand(1, "look"), '{"yaw_speed":1.00,"face":"look"}');
    assert.equal(encodeCommand(-1, "normal"), '{"yaw_speed":-1.00,"face":"normal"}');
    assert.equal(formatYaw(-0), "0");
    assert.throws(() => encodeCommand(0, "happy"));
    assert.throws(() => encodeCommand(0, "normal", "port"));
    assert.equal(encodeSide("left"), '{"side":"left"}');
    assert.equal(encodeSide("right"), '{"side":"right"}');
    assert.throws(() => encodeSide("port"));
});

test("facing mounts invert only the right command", () => {
    const forward = planCommands(0.6, 0.6, false);
    assert.deepEqual([forward.left, forward.right, forward.face], [0.6, 0.6, "normal"]);
    assert.deepEqual([forward.leftCommand, forward.rightCommand], [0.6, -0.6]);
    assert.equal(forward.leftJson, '{"yaw_speed":0.60,"face":"normal","side":"left"}');
    assert.equal(forward.rightJson, '{"yaw_speed":-0.60,"face":"normal","side":"right"}');
    const stopped = planCommands(0, 0, false);
    assert.equal(stopped.leftJson, '{"yaw_speed":0,"face":"normal","side":"left"}');
    assert.equal(stopped.rightJson, '{"yaw_speed":0,"face":"normal","side":"right"}');
    const safety = planCommands(1, 1, true);
    assert.equal(safety.leftJson, '{"yaw_speed":0.50,"face":"normal","side":"left"}');
    assert.equal(safety.rightJson, '{"yaw_speed":-0.50,"face":"normal","side":"right"}');
});

test("stick up is positive and stick down is negative", () => {
    const top = 100;
    const height = 300;
    const inset = 32;
    assert.equal(speedFromClientY(top, height, top + inset, inset), 1);
    assert.equal(speedFromClientY(top, height, top + height - inset, inset), -1);
    assert.equal(speedFromClientY(top, height, top + height / 2, inset), 0);
    assert.equal(speedFromClientY(top, height, top, inset), 1);
    assert.equal(speedFromClientY(top, height, top + height + 40, inset), -1);
    assert.equal(knobCenterRatio(1), 0);
    assert.equal(knobCenterRatio(0), 0.5);
    assert.equal(knobCenterRatio(-1), 1);
});

test("one joystick mixes forward and a right turn", () => {
    assert.deepEqual(mixTank(0, 1), { left: 1, right: 1 });
    assert.deepEqual(mixTank(0, -1), { left: -1, right: -1 });
    assert.deepEqual(mixTank(1, 0), { left: 1, right: -1 });
    assert.deepEqual(mixTank(-1, 0), { left: -1, right: 1 });
    assert.deepEqual(mixTank(0, 0), { left: 0, right: 0 });
    assert.deepEqual(mixTank(0, 0.05), { left: 0, right: 0 });
    const diagonal = mixTank(1, 1);
    assert.equal(diagonal.left, 1);
    assert.equal(diagonal.right, 0);
    const planned = planCommands(diagonal.left, diagonal.right, false);
    assert.equal(planned.face, "look");
    assert.equal(planned.rightCommand, 0);
});

test("side sticks and the joystick describe the same motion", () => {
    for (const point of [
        [0, 1],
        [0, -1],
        [1, 0],
        [-1, 0],
    ]) {
        const mixed = mixTank(point[0], point[1]);
        const back = unmixTank(mixed.left, mixed.right);
        assert.ok(Math.abs(back.x - point[0]) < 1e-9);
        assert.ok(Math.abs(back.y - point[1]) < 1e-9);
    }
    assert.deepEqual(unmixTank(1, 0), { x: 0.5, y: 0.5 });
    assert.deepEqual(unmixTank(0, 1), { x: -0.5, y: 0.5 });
    assert.deepEqual(unmixTank(0, 0), { x: 0, y: 0 });
    const forward = planCommands(1, 1, false);
    assert.equal(forward.right, 1);
    assert.equal(forward.rightCommand, -1);
});

test("joystick projection follows the pad axes", () => {
    assert.deepEqual(projectStick(0, -80, 0, -100, 100, 0), { x: 0, y: 0.8 });
    assert.deepEqual(projectStick(100, 0, 0, -100, 100, 0), { x: 1, y: 0 });
    assert.deepEqual(projectStick(0, 100, 0, -100, 100, 0), { x: 0, y: -1 });
    const past = projectStick(200, -200, 0, -100, 100, 0);
    assert.ok(Math.abs(Math.hypot(past.x, past.y) - 1) < 1e-9);
    assert.deepEqual(projectStick(80, 0, 100, 0, 0, 100), { x: 0, y: 0.8 });
    assert.deepEqual(projectStick(0, 0, 0, 0, 0, 0), { x: 0, y: 0 });
});

test("stick axis follows the track when the screen is rotated", () => {
    const span = 300;
    const inset = 32;
    assert.equal(speedAlongAxis(10, 80, 0, 1, span, 10, 80 + inset, inset), 1);
    assert.equal(speedAlongAxis(10, 80, 0, 1, span, 40, 80 + span / 2, inset), 0);
    assert.equal(speedAlongAxis(10, 80, 0, 1, span, 10, 80 + span - inset, inset), -1);
    assert.equal(speedAlongAxis(20, 40, 1, 0, span, 20 + inset, 90, inset), 1);
    assert.equal(speedAlongAxis(20, 40, 1, 0, span, 20 + span / 2, 10, inset), 0);
    assert.equal(speedAlongAxis(20, 40, 1, 0, span, 20 + span - inset, 40, inset), -1);
    assert.equal(speedAlongAxis(0, 200, 0, -1, span, 15, 200 - inset, inset), 1);
    assert.equal(speedAlongAxis(0, 0, 0, 0, span, 10, 10, inset), 0);
    assert.equal(speedAlongAxis(0, 0, 0, 1, 0, 0, 10, inset), 0);
});
