// ゲームの向きと動作を、HAKAlien のファームウェアの JSON にする。
// {"role":"blue","dir":"n","act":"idle","face":"neutral"}
// 台詞があるときだけ say と n を足す。n は台詞が変わるたびに 1..999 を回る。

export const SERVICE_UUID = "e2e5e5e2-1234-5678-1234-56789abcdef0";
export const CHARACTERISTIC_UUID = "e2e5e5e3-1234-5678-1234-56789abcdef0";
export const SEND_INTERVAL_MS = 100;
export const SAY_BYTES = 60;
export const JSON_BYTES = 180;

const ROLES = new Set(["blue", "red"]);
const DIRS = new Set(["n", "e", "w", "s"]);
const ACTS = new Set(["idle", "dig", "fill"]);
const FACES = new Set(["neutral", "happy", "angry", "sad", "doubt", "sleepy"]);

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

export function poseFor(input) {
    const state = input.state || "TITLE";
    const saying = !!input.saying;
    if (state === "STAGE_CLEAR") {
        return { dir: "n", act: "idle", face: "happy", holdNorth: false };
    }
    if (state !== "PLAYING") {
        return {
            dir: "n",
            act: "idle",
            face: saying ? "happy" : state === "GAMEOVER" ? "sad" : "sleepy",
            holdNorth: false,
        };
    }
    let hold = !!input.holdNorth;
    const key = dirKey(input.dir);
    const act = input.moving ? "idle" : input.act || "idle";
    if (hold && (input.moving || key !== input.spawnKey || act !== "idle")) {
        hold = false;
    }
    let face = "neutral";
    if (input.hit) {
        face = "sad";
    } else if (act === "dig") {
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
