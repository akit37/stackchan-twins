import {
    CHARACTERISTIC_UUID,
    SEND_INTERVAL_MS,
    SERVICE_UUID,
    buddyAct,
    currentLine,
    dutyEntered,
    encodePose,
    encodeRole,
    nextSay,
    playerAct,
    poseFor,
    beginHold,
} from "./pose.js?v=9";

const DIR_LABEL = { n: "北", e: "東", w: "西", s: "南" };
const ACT_LABEL = {
    idle: "待機",
    dig: "掘る",
    fill: "埋める",
    walk: "移動",
    cheer: "喜び",
    roll: "回転",
    bow: "うなだれ",
    nod: "うなずき",
    nod2: "うなずき×2",
};
const FACE_LABEL = {
    neutral: "平常",
    happy: "喜び",
    angry: "力み",
    sad: "悲しみ",
    doubt: "集中",
    sleepy: "居眠り",
    heart: "ハート",
    dizzy: "目回し",
};

const statusEl = document.querySelector("#status");
const scanButton = document.querySelector("#scan");
const disconnectButton = document.querySelector("#disconnect");
const forgetButton = document.querySelector("#forget");
const deviceList = document.querySelector("#devices");
const emptyEl = document.querySelector("#empty");
const liveEl = document.querySelector("#live");
const frame = document.querySelector("#game");
const toGameButton = document.querySelector("#to-game");
const llmCheckButton = document.querySelector("#llm-check");
const llmStatusEl = document.querySelector("#llm-status");

const found = [];
const duty = { playing: false, stage: null };
const hold = {
    blue: { holdNorth: false, spawnKey: "n" },
    red: { holdNorth: false, spawnKey: "n" },
};
let sayMemory = { n: 0, text: "", until: 0 };
let busy = false;
let timer = 0;
let linkFault = "";
let llmReady = false;
let llmBase = "";

// Same-origin /v1 first (web/serve.py), then direct LM Studio if CORS is enabled.
const LLM_CANDIDATES = ["", "http://127.0.0.1:1234", "http://localhost:1234"];

function setStatus(text) {
    statusEl.textContent = text;
}

function roleLabel(role) {
    if (role === "blue") {
        return "青帯";
    }
    if (role === "red") {
        return "赤帯";
    }
    return "未割り当て";
}

function whoLabel(role) {
    return role === "blue" ? "検非違使" : "副使";
}

function entryByRole(role) {
    return found.find((entry) => entry.role === role) || null;
}

function game() {
    try {
        return frame.contentWindow && frame.contentWindow.gameInstance;
    } catch (_err) {
        return null;
    }
}

function describe(role, pose, line) {
    const head = `${roleLabel(role)} ${whoLabel(role)} ${DIR_LABEL[pose.dir]} ${ACT_LABEL[pose.act]} ${FACE_LABEL[pose.face]}`;
    if (role === "red" && line) {
        return `${head} 「${line}」`;
    }
    return head;
}

function snapshot() {
    const instance = game();
    if (!instance) {
        return {
            blue: { dir: "n", act: "idle", face: "sleepy" },
            red: { dir: "n", act: "idle", face: "sleepy" },
            say: null,
            line: "",
        };
    }
    const nextDuty = dutyEntered(duty, instance.state, instance.stage);
    if (nextDuty.entered && instance.player && instance.buddy) {
        hold.blue = beginHold(instance.player.dir);
        hold.red = beginHold(instance.buddy.dir);
    }
    duty.playing = nextDuty.playing;
    duty.stage = nextDuty.stage;

    const line = currentLine(instance.bubble, instance.time);
    const said = nextSay(sayMemory, line.text, line.until);
    sayMemory = said.memory;
    const fxOf = (unit) => {
        if (!unit || !unit.poseFx) return null;
        if (instance.time > unit.poseFx.until) {
            unit.poseFx = null;
            return null;
        }
        if (typeof unit.poseFx.from === "number" && instance.time < unit.poseFx.from) {
            return null;
        }
        return unit.poseFx.kind;
    };
    const clearElapsed =
        instance.state === "STAGE_CLEAR" && typeof instance.clearAt === "number"
            ? instance.time - instance.clearAt
            : 0;
    const blue = poseFor({
        state: instance.state,
        time: instance.time,
        goAt: instance.goPoseAt || 0,
        clearElapsed,
        fx: fxOf(instance.player),
        saying: false,
        dir: instance.player && instance.player.dir,
        moving: !!(instance.player && instance.player.moving),
        act: playerAct(instance.keys, instance.player && instance.player.moving),
        holdNorth: hold.blue.holdNorth,
        spawnKey: hold.blue.spawnKey,
    });
    const red = poseFor({
        state: instance.state,
        time: instance.time,
        goAt: instance.goPoseAt || 0,
        clearElapsed,
        fx: fxOf(instance.buddy),
        saying: !!said.say,
        dir: instance.buddy && instance.buddy.dir,
        moving: !!(instance.buddy && instance.buddy.moving),
        act: buddyAct(instance.buddy && instance.buddy.work, instance.buddy && instance.buddy.moving),
        holdNorth: hold.red.holdNorth,
        spawnKey: hold.red.spawnKey,
    });
    hold.blue.holdNorth = blue.holdNorth;
    hold.red.holdNorth = red.holdNorth;
    return { blue, red, say: said.say, line: said.say ? said.say.text : "" };
}

function renderLive(shot) {
    const blue = describe("blue", shot.blue, "");
    const red = describe("red", shot.red, shot.line);
    liveEl.textContent = `${blue}　／　${red}`;
    try {
        frame.contentWindow && frame.contentWindow.postMessage({
            type: "hakalien-live",
            blue,
            red,
        }, "*");
    } catch (_err) {}
}

function showGame() {
    document.body.classList.add("playing");
    syncLlmToGame();
    renderLive(snapshot());
    frame.focus();
}

function showSetup() {
    document.body.classList.remove("playing");
}

function setLlmStatus(text, kind) {
    llmStatusEl.textContent = text;
    llmStatusEl.classList.remove("ok", "ng");
    if (kind) {
        llmStatusEl.classList.add(kind);
    }
}

function syncLlmToGame() {
    const instance = game();
    if (instance && typeof instance.setLlmAvailable === "function") {
        instance.setLlmAvailable(llmReady, llmBase);
    }
}

function llmLabel(base) {
    return base ? base : "このページ経由（/v1）";
}

async function probeLlm(base) {
    const ctrl = new AbortController();
    const timerId = setTimeout(() => ctrl.abort(), 2500);
    try {
        const res = await fetch(`${base}/v1/models`, { signal: ctrl.signal });
        if (!res.ok) {
            throw new Error("http " + res.status);
        }
        await res.json();
        return true;
    } finally {
        clearTimeout(timerId);
    }
}

async function checkLlm() {
    llmCheckButton.disabled = true;
    setLlmStatus("確認中…", null);
    llmReady = false;
    llmBase = "";
    try {
        for (const base of LLM_CANDIDATES) {
            try {
                await probeLlm(base);
                llmReady = true;
                llmBase = base;
                setLlmStatus("接続OK（" + llmLabel(base) + "）", "ok");
                return;
            } catch (_err) {
                // try next candidate
            }
        }
        setLlmStatus(
            "接続できません。LM Studio を起動したうえで、cd web && python3 serve.py で開き直すか、LM Studio の Server Settings で Enable CORS をオンにしてください。",
            "ng"
        );
    } finally {
        llmCheckButton.disabled = false;
        syncLlmToGame();
        llmCheckButton.blur();
    }
}

function payloadFor(role, pose, say) {
    return encodePose(role, pose.dir, pose.act, pose.face, role === "red" ? say : null);
}

function sendPoses() {
    const shot = snapshot();
    renderLive(shot);
    for (const role of ["blue", "red"]) {
        const entry = entryByRole(role);
        if (!entry || !entry.connected) {
            continue;
        }
        try {
            flush(entry, payloadFor(role, shot[role], shot.say));
        } catch (err) {
            setStatus(err && err.message ? err.message : "コマンドを作れませんでした。");
        }
    }
}

function ensureTimer() {
    const live = found.some((entry) => entry.connected);
    if (live && !timer && document.visibilityState !== "hidden") {
        timer = setInterval(sendPoses, SEND_INTERVAL_MS);
        sendPoses();
    } else if ((!live || document.visibilityState === "hidden") && timer) {
        clearInterval(timer);
        timer = 0;
    }
}

function renderList() {
    deviceList.replaceChildren();
    emptyEl.hidden = found.length > 0;
    for (const entry of found) {
        const item = document.createElement("li");
        const who = document.createElement("div");
        who.className = "who";
        const name = document.createElement("strong");
        name.textContent = entry.name;
        const state = document.createElement("span");
        state.className = "link-state";
        const bits = [roleLabel(entry.role)];
        if (entry.role) {
            bits.push(whoLabel(entry.role));
        }
        bits.push(linkLabel(entry));
        state.textContent = bits.join(" · ");
        who.append(name, state);

        const roles = document.createElement("div");
        roles.className = "roles";
        for (const role of ["blue", "red"]) {
            const button = document.createElement("button");
            button.type = "button";
            button.dataset.role = role;
            button.textContent = roleLabel(role);
            button.setAttribute("aria-pressed", entry.role === role ? "true" : "false");
            button.disabled = busy;
            button.addEventListener("click", () => {
                assign(entry, role);
            });
            roles.append(button);
        }
        item.append(who, roles);
        deviceList.append(item);
    }
}

function remember(device) {
    let entry = found.find((item) => item.id === device.id);
    if (entry) {
        entry.device = device;
        if (device.name) {
            entry.name = device.name;
        }
        if (!gattUp(entry)) {
            entry.connected = false;
            entry.characteristic = null;
        }
        return entry;
    }
    entry = {
        device,
        id: device.id,
        name: device.name || "名前なし",
        role: null,
        connected: false,
        characteristic: null,
        canWithout: false,
        canWith: false,
        inflight: false,
        dirty: false,
        desired: null,
        closing: false,
    };
    device.addEventListener("gattserverdisconnected", () => {
        onGattDisconnect(entry);
    });
    found.push(entry);
    return entry;
}

function isHakalienName(name) {
    return !!(name && String(name).startsWith("StackChanHakalien"));
}

function gattUp(entry) {
    return !!(entry.device && entry.device.gatt && entry.device.gatt.connected);
}

function linkReady(entry) {
    return !!(entry.connected && entry.characteristic && gattUp(entry));
}

function linkLabel(entry) {
    if (linkReady(entry)) {
        return "接続済み";
    }
    if (gattUp(entry)) {
        return "未確認";
    }
    return "未接続";
}

function sleep(ms) {
    return new Promise((resolve) => {
        setTimeout(resolve, ms);
    });
}

async function pullKnownDevices() {
    if (!navigator.bluetooth.getDevices) {
        return 0;
    }
    const known = await navigator.bluetooth.getDevices();
    let added = 0;
    for (const device of known) {
        // 保存名がこのアプリのものだけ戻す。戻した行は未接続のままにする。
        if (!isHakalienName(device.name)) {
            continue;
        }
        const entry = remember(device);
        entry.connected = false;
        entry.characteristic = null;
        added += 1;
    }
    if (added > 0) {
        renderList();
    }
    return added;
}

async function scan() {
    if (!navigator.bluetooth) {
        setStatus("このブラウザは Web Bluetooth に対応していません。");
        return;
    }
    if (location.protocol === "file:") {
        setStatus("file:// では Bluetooth を使えません。localhost か HTTPS で開いてください。");
        return;
    }
    scanButton.disabled = true;
    setStatus("スキャン中… 本体は居眠り画面のままにしてください。");
    try {
        // macOS Chrome の namePrefix は空振りしやすい。以前許可した機体は先に拾う。
        const known = await pullKnownDevices();
        if (known > 0) {
            setStatus(
                `以前つないだ機体が ${known} 台あります。青帯／赤帯を押すか、別の機体はダイアログで選んでください。`,
            );
        } else {
            setStatus("一覧から StackChanHakalien-xxxx を選んでください。");
        }
        // フィルタ付き requestDevice は使わない（空ダイアログになりやすい）。
        const device = await navigator.bluetooth.requestDevice({
            acceptAllDevices: true,
            optionalServices: [SERVICE_UUID],
        });
        const entry = remember(device);
        entry.connected = false;
        entry.characteristic = null;
        renderList();
        const name = device && device.name ? device.name : "";
        if (!isHakalienName(name)) {
            setStatus(
                `「${name || "名前なし"}」を一覧に入れました。接続するとき HAKAlien のサービスを確認します。機体では stackchan-HAKAlien を開いてください。`,
            );
            return;
        }
        setStatus("青帯か赤帯を押してください。一覧はまだ未接続です。もう 1 台は、もう一度スキャンします。");
    } catch (err) {
        if (err && err.name === "NotFoundError") {
            const known = found.length;
            if (known > 0) {
                setStatus("ダイアログは閉じました。一覧の機体に青帯／赤帯を割り当ててください。");
            } else {
                setStatus(
                    "StackChan が出ないときは chrome://bluetooth-internals で両機を Forgot → ハードリロード → 再スキャンです（他デバイスだけ見える状態）。",
                );
            }
        } else if (err && err.name === "SecurityError") {
            setStatus("このページは Bluetooth を使えません。HTTPS か localhost で開いてください。");
        } else {
            setStatus(err && err.message ? err.message : "スキャンに失敗しました。");
        }
    } finally {
        scanButton.disabled = false;
        scanButton.blur();
    }
}

function characteristicFlags(characteristic) {
    const props = characteristic.properties || {};
    const knowsWrite = "write" in props || "writeWithoutResponse" in props;
    if (!knowsWrite) {
        return {
            canWithout: typeof characteristic.writeValueWithoutResponse === "function",
            canWith:
                typeof characteristic.writeValueWithResponse === "function" ||
                typeof characteristic.writeValue === "function",
        };
    }
    return {
        canWithout: !!props.writeWithoutResponse,
        canWith: !!props.write,
    };
}

async function openAppLink(entry) {
    entry.connected = false;
    entry.characteristic = null;
    if (gattUp(entry)) {
        entry.device.gatt.disconnect();
        await sleep(200);
    }
    const server = await entry.device.gatt.connect();
    const service = await server.getPrimaryService(SERVICE_UUID);
    const characteristic = await service.getCharacteristic(CHARACTERISTIC_UUID);
    const flags = characteristicFlags(characteristic);
    if (!flags.canWithout && !flags.canWith) {
        throw new Error("書き込みできるキャラクタリスティックがありません。");
    }
    if (!gattUp(entry)) {
        throw new Error("GATT が切れました。");
    }
    entry.characteristic = characteristic;
    entry.canWithout = flags.canWithout;
    entry.canWith = flags.canWith;
    entry.connected = true;
    entry.closing = false;
    entry.inflight = false;
    entry.dirty = false;
    entry.desired = null;
}

async function connectEntry(entry) {
    try {
        await openAppLink(entry);
    } catch (err) {
        closeLink(entry);
        await sleep(250);
        await openAppLink(entry);
    }
}

async function writePayload(entry, text) {
    const data = new TextEncoder().encode(text);
    const characteristic = entry.characteristic;
    // 2 台同時は Write Without Response を優先（With Response だと詰まりやすい）。
    if (entry.canWithout && characteristic.writeValueWithoutResponse) {
        await characteristic.writeValueWithoutResponse(data);
        return;
    }
    if (entry.canWith) {
        if (characteristic.writeValueWithResponse) {
            await characteristic.writeValueWithResponse(data);
            return;
        }
        if (characteristic.writeValue) {
            await characteristic.writeValue(data);
            return;
        }
    }
    throw new Error("write できないキャラクタリスティックです。");
}

function flush(entry, payload) {
    if (!entry.connected || !entry.characteristic) {
        return;
    }
    entry.desired = payload;
    if (entry.inflight) {
        entry.dirty = true;
        return;
    }
    pump(entry);
}

function pump(entry) {
    if (!entry.connected || !entry.characteristic || entry.desired == null) {
        return;
    }
    const payload = entry.desired;
    entry.inflight = true;
    entry.dirty = false;
    writePayload(entry, payload)
        .catch((err) => {
            if (entry.closing || !entry.connected) {
                return;
            }
            const name = err && err.name;
            if (name === "NetworkError" || name === "NotConnectedError") {
                return;
            }
            setStatus(err && err.message ? err.message : "送信に失敗しました。");
        })
        .finally(() => {
            entry.inflight = false;
            if (entry.dirty && entry.connected && entry.desired !== payload) {
                pump(entry);
            } else {
                entry.dirty = false;
            }
        });
}

function closeLink(entry) {
    entry.closing = true;
    entry.connected = false;
    entry.characteristic = null;
    entry.inflight = false;
    entry.dirty = false;
    entry.desired = null;
    if (entry.device.gatt && entry.device.gatt.connected) {
        entry.device.gatt.disconnect();
    } else {
        entry.closing = false;
    }
}

function connectErrorText(err) {
    if (err && err.name === "NotFoundError") {
        return "HAKAlien のサービスが見つかりません。機体で stackchan-HAKAlien を開いてください。";
    }
    if (err && err.name === "NetworkError") {
        return "接続できませんでした。機体の電源と距離を確認してください。";
    }
    return err && err.message ? err.message : "接続に失敗しました。";
}

async function assign(entry, role) {
    if (busy) {
        return;
    }
    if (entry.role === role && linkReady(entry)) {
        return;
    }
    busy = true;
    renderList();
    setStatus(`${entry.name} を${roleLabel(role)}に接続しています。`);
    try {
        const previous = entryByRole(role);
        if (previous && previous !== entry) {
            previous.role = null;
            closeLink(previous);
        }
        if (entry.role && entry.role !== role) {
            entry.role = null;
        }
        entry.role = role;
        if (!linkReady(entry)) {
            entry.connected = false;
            await connectEntry(entry);
        }
        flush(entry, encodeRole(role));
        setStatus(`${roleLabel(role)}（${whoLabel(role)}）に ${entry.name} を接続しました。`);
        ensureTimer();
        frame.focus();
    } catch (err) {
        entry.role = null;
        closeLink(entry);
        setStatus(connectErrorText(err));
    } finally {
        busy = false;
        renderList();
    }
}

function onGattDisconnect(entry) {
    const wasConnected = entry.connected;
    entry.connected = false;
    entry.characteristic = null;
    entry.inflight = false;
    entry.dirty = false;
    if (entry.closing) {
        entry.closing = false;
        ensureTimer();
        renderList();
        return;
    }
    if (!wasConnected) {
        return;
    }
    linkFault = `${roleLabel(entry.role)} (${entry.name}) が切れました。`;
    setStatus(linkFault);
    ensureTimer();
    renderList();
}

async function disconnectAll() {
    linkFault = "";
    disconnectButton.disabled = true;
    clearInterval(timer);
    timer = 0;
    for (const entry of found) {
        entry.role = null;
        closeLink(entry);
    }
    disconnectButton.disabled = false;
    renderList();
    setStatus("切断しました。もう一度スキャンして割り当ててください。");
}

async function forgetLinks() {
    await disconnectAll();
    if (!navigator.bluetooth || !navigator.bluetooth.getDevices) {
        found.length = 0;
        renderList();
        setStatus(
            "一覧を空にしました。このブラウザは保存済みの許可を一覧できません。Chrome のサイト設定で、いま開いているアドレス（localhost と 127.0.0.1 は別）の Bluetooth をリセットしてください。",
        );
        return;
    }
    let forgot = 0;
    let unsupported = 0;
    try {
        const devices = await navigator.bluetooth.getDevices();
        for (const device of devices) {
            if (device.gatt && device.gatt.connected) {
                device.gatt.disconnect();
            }
            if (typeof device.forget !== "function") {
                unsupported += 1;
                continue;
            }
            await device.forget();
            forgot += 1;
        }
    } catch (err) {
        found.length = 0;
        renderList();
        setStatus(err && err.message ? err.message : "許可を消せませんでした。");
        return;
    }
    found.length = 0;
    renderList();
    if (unsupported > 0) {
        setStatus(
            `${forgot} 件は忘れました。${unsupported} 件はこのブラウザでは消せません。Chrome のサイト設定で、いま開いているアドレス（localhost と 127.0.0.1 は別）の Bluetooth をリセットしてください。`,
        );
        return;
    }
    setStatus(`接続の許可を ${forgot} 件忘れました。機体で stackchan-HAKAlien を開いてからスキャンしてください。`);
}

scanButton.addEventListener("click", scan);
disconnectButton.addEventListener("click", disconnectAll);
forgetButton.addEventListener("click", forgetLinks);
llmCheckButton.addEventListener("click", checkLlm);
toGameButton.addEventListener("click", showGame);
window.addEventListener("message", (event) => {
    if (event.source !== frame.contentWindow) return;
    if (event.data && event.data.type === "hakalien-setup") showSetup();
});
frame.addEventListener("load", () => {
    syncLlmToGame();
    if (document.body.classList.contains("playing")) {
        renderLive(snapshot());
        frame.focus();
    }
});
document.addEventListener("visibilitychange", ensureTimer);
window.addEventListener("pagehide", () => {
    clearInterval(timer);
    timer = 0;
});

if (!navigator.bluetooth) {
    setStatus("このブラウザは Web Bluetooth に対応していません。Chrome、または対応ブラウザで開いてください。");
    scanButton.disabled = true;
} else if (location.protocol === "file:") {
    setStatus("file:// では Bluetooth を使えません。localhost か HTTPS で開いてください。");
}

renderLive(snapshot());
