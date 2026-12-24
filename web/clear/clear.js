const statusEl = document.querySelector("#status");
const forgetButton = document.querySelector("#forget");

function setStatus(text) {
    statusEl.textContent = text;
}

async function forgetSite() {
    if (!navigator.bluetooth) {
        setStatus("このブラウザは Web Bluetooth に対応していません。");
        return;
    }
    if (!navigator.bluetooth.getDevices) {
        setStatus(
            "このブラウザは保存済みの許可を一覧できません。Chrome のサイト設定で、いま開いているアドレスの Bluetooth をリセットしてください。",
        );
        return;
    }
    forgetButton.disabled = true;
    setStatus("保存済みの許可を確認しています。");
    try {
        const devices = await navigator.bluetooth.getDevices();
        let forgot = 0;
        let unsupported = 0;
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
        if (unsupported > 0) {
            setStatus(
                `${forgot} 件は忘れました。${unsupported} 件はこのブラウザでは消せません。Chrome のサイト設定で、いま開いているアドレスの Bluetooth をリセットしてください。`,
            );
            return;
        }
        if (devices.length === 0) {
            setStatus("このアドレスに保存された Bluetooth の許可はありません。機体では接続を解除を開いてから、使いたいアプリを開いてください。");
            return;
        }
        setStatus(`${forgot} 件の許可を忘れました。機体で使いたいアプリを開いてから、そのページでスキャンしてください。`);
    } catch (err) {
        setStatus(err && err.message ? err.message : "許可を消せませんでした。");
    } finally {
        forgetButton.disabled = false;
    }
}

forgetButton.addEventListener("click", forgetSite);

if (location.protocol === "file:") {
    setStatus("file:// では Bluetooth を使えません。localhost か 127.0.0.1 で開いてください。");
    forgetButton.disabled = true;
}
