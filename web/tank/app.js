import {
    CHARACTERISTIC_UUID,
    SEND_INTERVAL_MS,
    SERVICE_UUID,
    encodeCommand,
    encodeSide,
    knobCenterRatio,
    mixTank,
    planCommands,
    projectStick,
    speedAlongAxis,
    unmixTank,
} from "./drive.js?v=5";

const FACE_LABEL = {
    normal: "通常",
    look: "旋回",
    dizzy: "信地",
};

const statusEl = document.querySelector("#status");
const driveStatusEl = document.querySelector("#drive-status");
const scanButton = document.querySelector("#scan");
const deviceList = document.querySelector("#devices");
const emptyEl = document.querySelector("#empty");
const connectScreen = document.querySelector("#connect");
const driveScreen = document.querySelector("#drive");
const disconnectButton = document.querySelector("#disconnect");
const safetyInput = document.querySelector("#safety");
const faceLabel = document.querySelector("#face-label");
const faceToken = document.querySelector("#face-token");

const joystick = document.querySelector("#joystick");
const joyKnob = document.querySelector("#joy-knob");
const sticks = {
    left: {
        track: document.querySelector("#track-left"),
        knob: document.querySelector("#knob-left"),
        read: document.querySelector("#read-left"),
    },
    right: {
        track: document.querySelector("#track-right"),
        knob: document.querySelector("#knob-right"),
        read: document.querySelector("#read-right"),
    },
};

const found = [];
const raw = { left: 0, right: 0 };
const joy = { x: 0, y: 0 };
const held = { left: false, right: false };
const pointerIds = { left: null, right: null };
let joyHeld = false;
let joyPointer = null;
let screen = "connect";
let busy = false;
let linkFault = "";
let timer = 0;
let stopRetry = 0;

let sendFault = "";

function setStatus(text) {
    statusEl.textContent = text;
}

function showSendFault(text) {
    sendFault = text;
    setStatus(text);
    if (screen === "drive") {
        updateDriveStatus();
    }
}

function clearSendFault() {
    if (!sendFault) {
        return;
    }
    sendFault = "";
    if (screen === "drive") {
        updateDriveStatus();
    }
}

function roleLabel(role) {
    if (role === "left") {
        return "左舷";
    }
    if (role === "right") {
        return "右舷";
    }
    return "未割り当て";
}

function entryByRole(role) {
    return found.find((entry) => entry.role === role) || null;
}

function bothConnected() {
    const left = entryByRole("left");
    const right = entryByRole("right");
    return !!(left && left.connected && right && right.connected);
}

function planned() {
    return planCommands(raw.left, raw.right, safetyInput.checked);
}

function markerCenter(el) {
    const rect = el.getBoundingClientRect();
    return { x: rect.left + rect.width / 2, y: rect.top + rect.height / 2 };
}

function joyAxes() {
    const rect = joystick.getBoundingClientRect();
    const cx = rect.left + rect.width / 2;
    const cy = rect.top + rect.height / 2;
    const up = markerCenter(joystick.querySelector(".y-origin"));
    const right = markerCenter(joystick.querySelector(".x-origin"));
    let upX = up.x - cx;
    let upY = up.y - cy;
    let rightX = right.x - cx;
    let rightY = right.y - cy;
    if (!(Math.hypot(upX, upY) > 1) || !(Math.hypot(rightX, rightY) > 1)) {
        const radius = Math.min(rect.width, rect.height) / 2;
        upX = 0;
        upY = -radius;
        rightX = radius;
        rightY = 0;
    }
    return { cx, cy, upX, upY, rightX, rightY };
}

function inputHeld() {
    return joyHeld || held.left || held.right;
}

function knobInset(track, knob) {
    const height = knob.offsetHeight;
    if (height > 0) {
        return height / 2;
    }
    return track.offsetHeight > 180 ? 32 : 26;
}

function trackAxis(track) {
    const rect = track.getBoundingClientRect();
    const originEl = track.querySelector(".y-origin");
    const originRect = originEl.getBoundingClientRect();
    const originX = originRect.left + originRect.width / 2;
    const originY = originRect.top + originRect.height / 2;
    const dx = rect.left + rect.width / 2 - originX;
    const dy = rect.top + rect.height / 2 - originY;
    const half = Math.hypot(dx, dy);
    if (!(half > 1)) {
        return { originX: rect.left, originY: rect.top, unitX: 0, unitY: 1, span: rect.height };
    }
    return {
        originX,
        originY,
        unitX: dx / half,
        unitY: dy / half,
        span: track.offsetHeight || half * 2,
    };
}

function placeSide(side) {
    const stick = sticks[side];
    const localHeight = stick.track.offsetHeight;
    const inset = knobInset(stick.track, stick.knob);
    const span = Math.max(0, localHeight - inset * 2);
    const y = inset + knobCenterRatio(raw[side]) * span;
    const top = localHeight > 0 ? (y / localHeight) * 100 : 50;
    stick.knob.style.top = `${top}%`;
    const shown = planned();
    const value = side === "left" ? shown.left : shown.right;
    stick.read.textContent = value.toFixed(2);
    stick.track.setAttribute("aria-valuenow", value.toFixed(2));
    stick.track.classList.toggle("held", held[side]);
}

function placeJoy() {
    const travel = Math.max(0, (joystick.clientWidth - (joyKnob.offsetWidth || 72)) / 2);
    const x = joy.x * travel;
    const y = -joy.y * travel;
    joyKnob.style.transform = `translate(calc(-50% + ${x}px), calc(-50% + ${y}px))`;
    joystick.classList.toggle("held", joyHeld);
}

function updateHud() {
    const shown = planned();
    placeSide("left");
    placeSide("right");
    placeJoy();
    driveScreen.classList.toggle("following", inputHeld());
    faceLabel.textContent = FACE_LABEL[shown.face];
    faceToken.textContent = shown.face;
}

const portraitStageQuery = window.matchMedia("(orientation: portrait)");

function syncStage() {
    const driving = screen === "drive";
    document.body.classList.toggle("portrait-stage", driving && portraitStageQuery.matches);
    if (driving) {
        updateHud();
    }
}

function lockLandscape() {
    const orientation = window.screen.orientation;
    if (!orientation || typeof orientation.lock !== "function") {
        return;
    }
    orientation.lock("landscape").catch(() => {});
}

function unlockOrientation() {
    const orientation = window.screen.orientation;
    if (!orientation || typeof orientation.unlock !== "function") {
        return;
    }
    try {
        orientation.unlock();
    } catch (_err) {
        // ロックしていないブラウザでは拒否される。
    }
}

function showScreen(next) {
    screen = next;
    const driving = next === "drive";
    document.body.classList.toggle("driving", driving);
    connectScreen.hidden = driving;
    driveScreen.hidden = !driving;
    if (!driving) {
        unlockOrientation();
    }
    syncStage();
    if (driving) {
        updateDriveStatus();
        lockLandscape();
    }
}

function updateDriveStatus() {
    const left = entryByRole("left");
    const right = entryByRole("right");
    const part = (entry, label) => {
        if (!entry) {
            return `${label} なし`;
        }
        return `${label} ${entry.name} ${entry.connected ? "接続" : "切断"}`;
    };
    const live = `${part(left, "左")} / ${part(right, "右")}`;
    driveStatusEl.textContent = linkFault || sendFault || live;
    driveScreen.classList.toggle("broken", !bothConnected());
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
        const id = document.createElement("span");
        id.className = "id";
        id.textContent = entry.id;
        const state = document.createElement("span");
        state.className = entry.connected ? "link-state ok" : "link-state";
        const stateBits = [roleLabel(entry.role)];
        stateBits.push(entry.connected ? "接続済み" : "未接続");
        state.textContent = stateBits.join(" · ");
        who.append(name, id, state);

        const roles = document.createElement("div");
        roles.className = "roles";
        for (const role of ["left", "right"]) {
            const button = document.createElement("button");
            button.type = "button";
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
        entry.name = device.name || entry.name || "名前なし";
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
        forceResponse: false,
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
    try {
        const device = await navigator.bluetooth.requestDevice({
            filters: [
                { services: [SERVICE_UUID] },
                { namePrefix: "StackChanTank" },
            ],
            optionalServices: [SERVICE_UUID],
        });
        remember(device);
        renderList();
        setStatus("左舷か右舷を押してください。もう 1 台は、もう一度スキャンします。");
    } catch (err) {
        if (err && err.name === "NotFoundError") {
            setStatus("スキャンをキャンセルしました。");
        } else if (err && err.name === "SecurityError") {
            setStatus("このページは Bluetooth を使えません。HTTPS か localhost で開いてください。");
        } else {
            setStatus(err && err.message ? err.message : "スキャンに失敗しました。");
        }
    } finally {
        scanButton.disabled = false;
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

async function connectEntry(entry) {
    const server = await entry.device.gatt.connect();
    const service = await server.getPrimaryService(SERVICE_UUID);
    const characteristic = await service.getCharacteristic(CHARACTERISTIC_UUID);
    const flags = characteristicFlags(characteristic);
    if (!flags.canWithout && !flags.canWith) {
        throw new Error("書き込みできるキャラクタリスティックがありません。");
    }
    entry.characteristic = characteristic;
    entry.canWithout = flags.canWithout;
    entry.canWith = flags.canWith;
    entry.forceResponse = !flags.canWithout && flags.canWith;
    entry.forceWithout = false;
    entry.connected = true;
    entry.closing = false;
    entry.inflight = false;
    entry.dirty = false;
    entry.desired = null;
}

async function writePayload(entry, text) {
    const data = new TextEncoder().encode(text);
    const characteristic = entry.characteristic;
    // 応答あり Write を先に使う。約 40 バイトの JSON は、MTU 23 の
    // Write Without Response だと途中で切れてファームウェアが捨てる。
    if (!entry.forceWithout && entry.canWith) {
        try {
            if (characteristic.writeValueWithResponse) {
                await characteristic.writeValueWithResponse(data);
                return;
            }
            if (characteristic.writeValue) {
                await characteristic.writeValue(data);
                return;
            }
        } catch (err) {
            if (!entry.canWithout || !characteristic.writeValueWithoutResponse || !canFallback(err)) {
                throw err;
            }
            entry.forceWithout = true;
        }
    }
    if (entry.canWithout && characteristic.writeValueWithoutResponse) {
        await characteristic.writeValueWithoutResponse(data);
        return;
    }
    throw new Error("write できないキャラクタリスティックです。");
}

function canFallback(err) {
    const name = err && err.name;
    if (name === "NetworkError" || name === "NotConnectedError") {
        return false;
    }
    return (
        name === "NotSupportedError" ||
        name === "InvalidModificationError" ||
        name === "InvalidStateError" ||
        name === "OperationError" ||
        name === "DataError"
    );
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
        .then(() => {
            clearSendFault();
        })
        .catch((err) => {
            if (entry.closing || !entry.connected) {
                return;
            }
            const name = err && err.name;
            if (name === "NetworkError" || name === "NotConnectedError") {
                return;
            }
            showSendFault(err && err.message ? err.message : "送信に失敗しました。");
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

function sendNow() {
    const command = planned();
    const payloads = { left: command.leftJson, right: command.rightJson };
    for (const role of ["left", "right"]) {
        const entry = entryByRole(role);
        if (entry && entry.connected) {
            flush(entry, payloads[role]);
        }
    }
    if (screen === "drive") {
        updateHud();
        updateDriveStatus();
    }
}

function ensureTimer() {
    if (inputHeld() && !timer) {
        timer = setInterval(sendNow, SEND_INTERVAL_MS);
    } else if (!inputHeld() && timer) {
        clearInterval(timer);
        timer = 0;
    }
}

function scheduleStopRetry() {
    clearTimeout(stopRetry);
    stopRetry = setTimeout(() => {
        if (!inputHeld()) {
            sendNow();
        }
    }, SEND_INTERVAL_MS);
}

function releaseCapture() {
    const id = joyPointer;
    joyPointer = null;
    joyHeld = false;
    if (id != null && joystick.hasPointerCapture(id)) {
        joystick.releasePointerCapture(id);
    }
    for (const side of ["left", "right"]) {
        const pointerId = pointerIds[side];
        pointerIds[side] = null;
        held[side] = false;
        const track = sticks[side].track;
        if (pointerId != null && track.hasPointerCapture(pointerId)) {
            track.releasePointerCapture(pointerId);
        }
    }
}

function releaseSticks() {
    joyHeld = false;
    held.left = false;
    held.right = false;
    joy.x = 0;
    joy.y = 0;
    raw.left = 0;
    raw.right = 0;
    releaseCapture();
    ensureTimer();
    if (screen === "drive") {
        updateHud();
    }
    sendNow();
    scheduleStopRetry();
}

function followJoy() {
    const point = unmixTank(raw.left, raw.right);
    joy.x = point.x;
    joy.y = point.y;
}

function setJoy(clientX, clientY) {
    const axes = joyAxes();
    const point = projectStick(
        clientX - axes.cx,
        clientY - axes.cy,
        axes.upX,
        axes.upY,
        axes.rightX,
        axes.rightY,
    );
    joy.x = point.x;
    joy.y = point.y;
    const mixed = mixTank(joy.x, joy.y);
    raw.left = mixed.left;
    raw.right = mixed.right;
    updateHud();
}

function setStick(side, clientX, clientY) {
    const stick = sticks[side];
    const axis = trackAxis(stick.track);
    raw[side] = speedAlongAxis(
        axis.originX,
        axis.originY,
        axis.unitX,
        axis.unitY,
        axis.span,
        clientX,
        clientY,
        knobInset(stick.track, stick.knob),
    );
    if (!joyHeld) {
        followJoy();
    }
    updateHud();
}

function bindJoystick() {
    const end = (event) => {
        if (!joyHeld || event.pointerId !== joyPointer) {
            return;
        }
        joyHeld = false;
        joyPointer = null;
        joy.x = 0;
        joy.y = 0;
        raw.left = 0;
        raw.right = 0;
        ensureTimer();
        updateHud();
        sendNow();
        scheduleStopRetry();
    };
    joystick.addEventListener("pointerdown", (event) => {
        if (!bothConnected() || screen !== "drive") {
            return;
        }
        if (event.pointerType === "mouse" && event.button !== 0) {
            return;
        }
        if (joyHeld || held.left || held.right) {
            return;
        }
        event.preventDefault();
        try {
            joystick.setPointerCapture(event.pointerId);
        } catch (_err) {
            return;
        }
        joyHeld = true;
        joyPointer = event.pointerId;
        setJoy(event.clientX, event.clientY);
        ensureTimer();
        sendNow();
    }, { passive: false });
    joystick.addEventListener("pointermove", (event) => {
        if (!joyHeld || event.pointerId !== joyPointer) {
            return;
        }
        setJoy(event.clientX, event.clientY);
    });
    joystick.addEventListener("pointerup", end);
    joystick.addEventListener("pointercancel", end);
    joystick.addEventListener("lostpointercapture", end);
    joystick.addEventListener("contextmenu", (event) => {
        event.preventDefault();
    });
}

function bindStick(side) {
    const track = sticks[side].track;
    const end = (event) => {
        if (!held[side] || event.pointerId !== pointerIds[side]) {
            return;
        }
        held[side] = false;
        pointerIds[side] = null;
        raw[side] = 0;
        if (!joyHeld) {
            followJoy();
        }
        ensureTimer();
        updateHud();
        sendNow();
        if (!inputHeld()) {
            scheduleStopRetry();
        }
    };
    track.addEventListener("pointerdown", (event) => {
        if (!bothConnected() || screen !== "drive") {
            return;
        }
        if (event.pointerType === "mouse" && event.button !== 0) {
            return;
        }
        if (held[side] || joyHeld) {
            return;
        }
        event.preventDefault();
        try {
            track.setPointerCapture(event.pointerId);
        } catch (_err) {
            return;
        }
        held[side] = true;
        pointerIds[side] = event.pointerId;
        setStick(side, event.clientX, event.clientY);
        ensureTimer();
        sendNow();
    }, { passive: false });
    track.addEventListener("pointermove", (event) => {
        if (!held[side] || event.pointerId !== pointerIds[side]) {
            return;
        }
        setStick(side, event.clientX, event.clientY);
    });
    track.addEventListener("pointerup", end);
    track.addEventListener("pointercancel", end);
    track.addEventListener("lostpointercapture", end);
    track.addEventListener("contextmenu", (event) => {
        event.preventDefault();
    });
}

async function dropRole(entry) {
    entry.role = null;
    if (entry.connected && entry.characteristic) {
        flush(entry, encodeStop(entry.role));
        await Promise.race([
            waitUntilSettled(),
            new Promise((resolve) => {
                setTimeout(resolve, 400);
            }),
        ]);
    }
    closeLink(entry);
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

function encodeStop(role) {
    const planned = planCommands(0, 0, false);
    if (role === "right") {
        return planned.rightJson;
    }
    if (role === "left") {
        return planned.leftJson;
    }
    return encodeCommand(0, "normal");
}

async function assign(entry, role) {
    if (busy || screen !== "connect") {
        return;
    }
    if (entry.role === role && entry.connected) {
        if (bothConnected()) {
            openDrive();
        }
        return;
    }
    busy = true;
    renderList();
    setStatus(`${entry.name} を${roleLabel(role)}に接続しています。`);
    try {
        const previous = entryByRole(role);
        if (previous && previous !== entry) {
            await dropRole(previous);
        }
        if (entry.role && entry.role !== role) {
            entry.role = null;
        }
        entry.role = role;
        if (!entry.device.gatt.connected) {
            entry.connected = false;
        }
        if (!entry.connected) {
            await connectEntry(entry);
        }
        flush(entry, encodeSide(role));
        setStatus(`${roleLabel(role)}に ${entry.name} を接続しました。`);
        if (bothConnected()) {
            openDrive();
            return;
        }
    } catch (err) {
        entry.role = null;
        closeLink(entry);
        setStatus(connectErrorText(err));
    } finally {
        busy = false;
        renderList();
    }
}

function connectErrorText(err) {
    if (err && err.name === "NotFoundError") {
        return "タンク用のサービスが見つかりません。ファームウェアを確認してください。";
    }
    if (err && err.name === "NetworkError") {
        return "接続できませんでした。機体の電源と距離を確認してください。";
    }
    return err && err.message ? err.message : "接続に失敗しました。";
}

function openDrive() {
    linkFault = "";
    raw.left = 0;
    raw.right = 0;
    joy.x = 0;
    joy.y = 0;
    joyHeld = false;
    joyPointer = null;
    held.left = false;
    held.right = false;
    pointerIds.left = null;
    pointerIds.right = null;
    ensureTimer();
    showScreen("drive");
    sendNow();
    requestAnimationFrame(updateHud);
}

function onGattDisconnect(entry) {
    const wasConnected = entry.connected;
    entry.connected = false;
    entry.characteristic = null;
    entry.inflight = false;
    entry.dirty = false;
    if (entry.closing) {
        entry.closing = false;
        renderList();
        return;
    }
    if (!wasConnected) {
        return;
    }
    linkFault = `${roleLabel(entry.role)} (${entry.name}) が切れました。停止しました。`;
    releaseSticks();
    if (screen !== "drive") {
        setStatus(linkFault);
    }
    renderList();
}

function waitUntilSettled() {
    return new Promise((resolve) => {
        const tick = () => {
            if (found.every((entry) => !entry.inflight)) {
                resolve();
            } else {
                setTimeout(tick, 20);
            }
        };
        tick();
    });
}

async function disconnectAll() {
    linkFault = "";
    releaseSticks();
    disconnectButton.disabled = true;
    await Promise.race([
        waitUntilSettled(),
        new Promise((resolve) => {
            setTimeout(resolve, 400);
        }),
    ]);
    clearTimeout(stopRetry);
    for (const entry of found) {
        entry.role = null;
        closeLink(entry);
    }
    disconnectButton.disabled = false;
    showScreen("connect");
    renderList();
    setStatus("切断しました。もう一度スキャンして割り当ててください。");
}

function emergencyStop() {
    if (screen !== "drive" && !found.some((entry) => entry.connected)) {
        return;
    }
    releaseSticks();
}

scanButton.addEventListener("click", scan);
disconnectButton.addEventListener("click", disconnectAll);
safetyInput.addEventListener("change", () => {
    updateHud();
    if (screen === "drive") {
        sendNow();
    }
});

bindJoystick();
bindStick("left");
bindStick("right");
window.addEventListener("resize", syncStage);
portraitStageQuery.addEventListener("change", syncStage);
if (window.visualViewport) {
    window.visualViewport.addEventListener("resize", syncStage);
}
document.addEventListener("visibilitychange", () => {
    if (document.visibilityState === "hidden") {
        emergencyStop();
    }
});
window.addEventListener("pagehide", emergencyStop);

if (!navigator.bluetooth) {
    setStatus("このブラウザは Web Bluetooth に対応していません。Chrome、または対応ブラウザで開いてください。");
    scanButton.disabled = true;
} else if (location.protocol === "file:") {
    setStatus("file:// では Bluetooth を使えません。localhost か HTTPS で開いてください。");
}
