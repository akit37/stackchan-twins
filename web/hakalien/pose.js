// ゲームの向きと動作を、HAKAlien のファームウェアの JSON にする。
// {"role":"blue","dir":"n","act":"idle","face":"neutral"}
// 台詞があるときだけ say と n を足す。n は台詞が変わるたびに 1..999 を回る。
// act: idle dig fill walk cheer roll bow nod nod2
// face: neutral happy angry sad doubt sleepy heart dizzy

export const SERVICE_UUID = "e2e5e5e2-1234-5678-1234-56789abcdef0";
export const CHARACTERISTIC_UUID = "e2e5e5e3-1234-5678-1234-56789abcdef0";
export const SEND_INTERVAL_MS = 100;
export const SAY_BYTES = 60;
export const JSON_BYTES = 180;

const ROLES = new Set(["blue", "red"]);
const DIRS = new Set(["n", "e", "w", "s"]);
const ACTS = new Set(["idle", "dig", "fill", "walk", "cheer", "roll", "bow", "nod", "nod2"]);
const FACES = new Set(["neutral", "happy", "angry", "sad", "doubt", "sleepy", "heart", "dizzy"]);

const encoder = new TextEncoder();

export function dirKey(dir) {
    if (!dir) {
        return "n";
    }
    if (dir.y < 0) {
        return "n";
    }
    if (dir.y > 0) {
        return "s";
    }
    if (dir.x < 0) {
        return "w";
    }
    if (dir.x > 0) {
        return "e";
    }
    return "n";
}

export function playerAct(keys, moving) {
    if (moving || !keys) {
        return "idle";
    }
    const dig = !!(keys.KeyZ || keys.Space) && !keys.KeyX;
    const fill = !!keys.KeyX && !keys.KeyZ && !keys.Space;
    if (dig) {
        return "dig";
    }
    if (fill) {
        return "fill";
    }
    return "idle";
}

export function buddyAct(work, moving) {
    if (moving || !work) {
        return "idle";
    }
    if (work.mode === "fill") {
        return "fill";
    }
    if (work.mode === "dig") {
        return "dig";
    }
    return "idle";
}

export function beginHold(dir) {
    return { holdNorth: true, spawnKey: dirKey(dir) };
}

// 出仕した瞬間と、面が変わった瞬間に true。そのとき正面（北）から始める。
export function dutyEntered(memory, state, stage) {
    const playing = state === "PLAYING";
    const entered = playing && (!memory.playing || stage !== memory.stage);
    return {
        playing,
        stage,
        entered,
    };
}

// 移動／埋めの直後に演出を重ねないための一拍（秒）。
export const POSE_FX_LEAD = 0.45;

export function poseFor(input) {
    const state = input.state || "TITLE";
    const saying = !!input.saying;
    const fx = input.fx || null;
    const time = typeof input.time === "number" ? input.time : 0;
    const goAt = typeof input.goAt === "number" ? input.goAt : 0;
    const clearElapsed = typeof input.clearElapsed === "number" ? input.clearElapsed : 0;

    if (state === "GAMEOVER") {
        // 両体とも同じタイミングで一拍 → ヨー一周 → うなだれ
        if (goAt > 0 && time < goAt + POSE_FX_LEAD) {
            return { dir: "n", act: "idle", face: "dizzy", holdNorth: false };
        }
        if (goAt > 0 && time < goAt + POSE_FX_LEAD + 1.3) {
            return { dir: "n", act: "roll", face: "dizzy", holdNorth: false };
        }
        return { dir: "n", act: "bow", face: "sad", holdNorth: false };
    }

    if (fx === "roll") {
        return { dir: "n", act: "roll", face: "dizzy", holdNorth: false };
    }
    if (fx === "cheer") {
        return { dir: "n", act: "cheer", face: "happy", holdNorth: false };
    }
    if (state === "STAGE_CLEAR") {
        if (clearElapsed < POSE_FX_LEAD) {
            return { dir: "n", act: "idle", face: "happy", holdNorth: false };
        }
        return { dir: "n", act: "cheer", face: "happy", holdNorth: false };
    }
    // 埋め成功: nod（うん）と nod2（うんうん／連携）は排他。
    if (fx === "nod2") {
        return { dir: "n", act: "nod2", face: "happy", holdNorth: false };
    }
    if (fx === "nod") {
        return { dir: "n", act: "nod", face: "happy", holdNorth: false };
    }
    if (fx === "heart") {
        return { dir: "n", act: "idle", face: "heart", holdNorth: false };
    }

    if (state !== "PLAYING") {
        return {
            dir: "n",
            act: "idle",
            face: saying ? "happy" : "sleepy",
            holdNorth: false,
        };
    }

    let hold = !!input.holdNorth;
    const key = dirKey(input.dir);
    let act = input.moving ? "walk" : input.act || "idle";
    if (hold && (input.moving || key !== input.spawnKey || act !== "idle")) {
        hold = false;
    }
    let face = "neutral";
    if (act === "dig") {
        face = "doubt";
    } else if (act === "fill") {
        face = "angry";
    } else if (saying) {
        face = "happy";
    }
    return { dir: hold ? "n" : key, act, face, holdNorth: hold };
}

export function currentLine(bubble, time) {
    if (!bubble || !bubble.text) {
        return { text: "", until: 0 };
    }
    if (typeof bubble.until === "number" && time > bubble.until) {
        return { text: "", until: 0 };
    }
    return { text: bubble.text, until: bubble.until };
}

export function sanitizeSay(text) {
    const cleaned = String(text == null ? "" : text)
        .replace(/["\\\u0000-\u001f]/g, "")
        .trim();
    if (encoder.encode(cleaned).length <= SAY_BYTES) {
        return cleaned;
    }
    let out = "";
    let used = 0;
    for (const ch of cleaned) {
        const n = encoder.encode(ch).length;
        if (used + n > SAY_BYTES) {
            break;
        }
        out += ch;
        used += n;
    }
    return out;
}

export function nextSay(memory, text, until) {
    const line = sanitizeSay(text);
    if (!line) {
        return { memory: { n: memory.n, text: "", until: 0 }, say: null, fresh: false };
    }
    if (line === memory.text && until === memory.until) {
        return { memory, say: { n: memory.n, text: line }, fresh: false };
    }
    const n = memory.n >= 999 ? 1 : memory.n + 1;
    const next = { n, text: line, until };
    return { memory: next, say: { n, text: line }, fresh: true };
}

export function utteranceChanged(beforeText, beforeUntil, afterText, afterUntil) {
    if (!afterText) {
        return false;
    }
    return afterText !== beforeText || afterUntil !== beforeUntil;
}

export function encodeRole(role) {
    if (!ROLES.has(role)) {
        throw new Error("unknown role");
    }
    return `{"role":"${role}"}`;
}

export function encodePose(role, dir, act, face, say) {
    if (!ROLES.has(role) || !DIRS.has(dir) || !ACTS.has(act) || !FACES.has(face)) {
        throw new Error("unknown pose");
    }
    let body = `{"role":"${role}","dir":"${dir}","act":"${act}","face":"${face}"`;
    if (say) {
        const text = sanitizeSay(say.text);
        const n = say.n;
        if (!text || !Number.isInteger(n) || n < 1 || n > 999) {
            throw new Error("bad say");
        }
        body += `,"say":"${text}","n":${n}`;
    }
    body += "}";
    if (encoder.encode(body).length > JSON_BYTES) {
        throw new Error("pose too long");
    }
    return body;
}
