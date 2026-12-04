// ファームウェア (src/command.cpp) が受け付けるコマンドだけを作る。
// {"yaw_speed":0.30,"face":"normal"}
// yaw_speed は -1〜1。face は normal / look / dizzy。指数表記は使わない。

export const SERVICE_UUID = "e2e5e5e0-1234-5678-1234-56789abcdef0";
export const CHARACTERISTIC_UUID = "e2e5e5e1-1234-5678-1234-56789abcdef0";

export const SEND_INTERVAL_MS = 100;

// 表情は、安全モード適用後の左右速度で決める。左右へ同じ顔を送る。
// dizzy を先に見る。逆向きで、両方の絶対値が dizzyMin 以上（信地旋回）。
// 次に look。片方の絶対値が lookSmall 未満、もう片方が lookLarge 以上（大きな旋回）。
export const FACE = {
    dizzyMin: 0.2,
    lookSmall: 0.2,
    lookLarge: 0.35,
};

const FACE_NAMES = new Set(["normal", "look", "dizzy"]);

export function commandSpeed(raw, safetyOn) {
    if (!Number.isFinite(raw)) {
        return 0;
    }
    let value = raw;
    if (value > 1) {
        value = 1;
    } else if (value < -1) {
        value = -1;
    }
    value = Math.round(value * 100) / 100;
    if (value > 1) {
        value = 1;
    } else if (value < -1) {
        value = -1;
    }
    if (safetyOn) {
        if (value > 0.5) {
            value = 0.5;
        } else if (value < -0.5) {
            value = -0.5;
        }
    }
    return value === 0 ? 0 : value;
}

export function faceFor(left, right) {
    const l = Number.isFinite(left) ? left : 0;
    const r = Number.isFinite(right) ? right : 0;
    const opposite = (l > 0 && r < 0) || (l < 0 && r > 0);
    if (opposite && Math.abs(l) >= FACE.dizzyMin && Math.abs(r) >= FACE.dizzyMin) {
        return "dizzy";
    }
    const absL = Math.abs(l);
    const absR = Math.abs(r);
    const wideTurn =
        (absL < FACE.lookSmall && absR >= FACE.lookLarge) ||
        (absR < FACE.lookSmall && absL >= FACE.lookLarge);
    if (wideTurn) {
        return "look";
    }
    return "normal";
}

export function formatYaw(speed) {
    if (!Number.isFinite(speed)) {
        return "0";
    }
    let value = Math.round(speed * 100) / 100;
    if (value > 1) {
        value = 1;
    } else if (value < -1) {
        value = -1;
    }
    if (value === 0) {
        return "0";
    }
    const text = value.toFixed(2);
    return text === "-0.00" ? "0" : text;
}

export function encodeCommand(yawSpeed, face, side) {
    if (!FACE_NAMES.has(face)) {
        throw new Error("unknown face");
    }
    let sideText = "";
    if (side != null) {
        if (side !== "left" && side !== "right") {
            throw new Error("unknown side");
        }
        sideText = `,"side":"${side}"`;
    }
    const text = `{"yaw_speed":${formatYaw(yawSpeed)},"face":"${face}"${sideText}}`;
    if (text.length === 0 || text.length > 256) {
        throw new Error("command length");
    }
    return text;
}

export function encodeSide(side) {
    if (side !== "left" && side !== "right") {
        throw new Error("unknown side");
    }
    return `{"side":"${side}"}`;
}

function invertYaw(speed) {
    return speed === 0 ? 0 : -speed;
}

// left / right と表情はスティックの向き。2台は向かい合わせなので、
// 右舷へ送る yaw_speed だけ符号を反転する。0 はそのまま 0。
// leftCommand / rightCommand は各機体へ送る値。side はおでこの左舷・右舷。
export function planCommands(leftRaw, rightRaw, safetyOn) {
    const left = commandSpeed(leftRaw, safetyOn);
    const right = commandSpeed(rightRaw, safetyOn);
    const face = faceFor(left, right);
    const rightCommand = invertYaw(right);
    return {
        left,
        right,
        face,
        leftCommand: left,
        rightCommand,
        leftJson: encodeCommand(left, face, "left"),
        rightJson: encodeCommand(rightCommand, face, "right"),
    };
}

// トラック上端が +1、下端が -1。inset はノブ半径で、ノブ中心の可動範囲。
export function speedFromClientY(rectTop, rectHeight, clientY, inset = 0) {
    const span = rectHeight - inset * 2;
    if (!(span > 0)) {
        return 0;
    }
    let ratio = (clientY - (rectTop + inset)) / span;
    if (ratio < 0) {
        ratio = 0;
    } else if (ratio > 1) {
        ratio = 1;
    }
    const speed = 1 - 2 * ratio;
    if (speed > 1) {
        return 1;
    }
    if (speed < -1) {
        return -1;
    }
    return speed;
}

// 上端中心から下向きの軸へ画面上の点を射影する。操作画面を回転しても上で前進になる。
export function speedAlongAxis(originX, originY, unitX, unitY, span, clientX, clientY, inset = 0) {
    const length = Math.hypot(unitX, unitY);
    if (!(span > 0) || !(length > 0)) {
        return 0;
    }
    const along = ((clientX - originX) * unitX + (clientY - originY) * unitY) / length;
    return speedFromClientY(0, span, along, inset);
}

export function knobCenterRatio(speed) {
    const value = Math.max(-1, Math.min(1, Number.isFinite(speed) ? speed : 0));
    return (1 - value) / 2;
}

// 中心付近はこの割合まで速度 0。縁では 1 に届く。
export const JOY_DEADZONE = 0.08;

export function clampStick(x, y) {
    if (!Number.isFinite(x) || !Number.isFinite(y)) {
        return { x: 0, y: 0 };
    }
    const mag = Math.hypot(x, y);
    if (mag > 1) {
        return { x: x / mag, y: y / mag };
    }
    return { x, y };
}

// 画面上の変位を、パッドの上方向と右方向へ射影する。y は上で正、x は右で正。
export function projectStick(vx, vy, upX, upY, rightX, rightY) {
    const upLen2 = upX * upX + upY * upY;
    const rightLen2 = rightX * rightX + rightY * rightY;
    if (!(upLen2 > 1) || !(rightLen2 > 1)) {
        return { x: 0, y: 0 };
    }
    return clampStick((vx * rightX + vy * rightY) / rightLen2, (vx * upX + vy * upY) / upLen2);
}

function shapeStick(x, y) {
    const stick = clampStick(x, y);
    const mag = Math.hypot(stick.x, stick.y);
    if (!(mag > JOY_DEADZONE)) {
        return { x: 0, y: 0 };
    }
    const scaled = (mag - JOY_DEADZONE) / (1 - JOY_DEADZONE);
    return { x: (stick.x / mag) * scaled, y: (stick.y / mag) * scaled };
}

// 上で両舷とも前進、右で左舷前進・右舷後退。はみ出す分は比率を保って縮める。
export function mixTank(x, y) {
    const stick = shapeStick(x, y);
    let left = stick.y + stick.x;
    let right = stick.y - stick.x;
    const peak = Math.max(1, Math.abs(left), Math.abs(right));
    left /= peak;
    right /= peak;
    return {
        left: left === 0 ? 0 : left,
        right: right === 0 ? 0 : right,
    };
}

// 左右の前進速度からジョイスティック位置へ戻す。y は前進、x は右旋回。
export function unmixTank(left, right) {
    const l = Number.isFinite(left) ? left : 0;
    const r = Number.isFinite(right) ? right : 0;
    return clampStick((l - r) / 2, (l + r) / 2);
}
