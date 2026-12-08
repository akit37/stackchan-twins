#!/bin/bash
# ダブルクリックでサーバ起動 + 通常 Chrome で開く。
# 専用プロファイルは使わない（Web Bluetooth スキャナが空になる）。
# 終了: この窓で Enter。

set -euo pipefail
cd "$(dirname "$0")"

PORT=8000
URL="http://127.0.0.1:${PORT}/hakalien/"

open_chrome() {
  # 通常プロファイルの Chrome。これが Web Bluetooth で一番確実。
  open -a "Google Chrome" "$URL"
}

if lsof -nP -iTCP:"$PORT" -sTCP:LISTEN >/dev/null 2>&1; then
  echo "port $PORT は既に起動中です。Chrome だけ開き直します。"
  open_chrome || open "$URL" || true
  echo "HAKAlien  $URL"
  echo "スキャンするタブは http://127.0.0.1:8000/hakalien/ です（専用プロファイルの窓ではないこと）。"
  read -r -p "Enter で閉じる…"
  exit 0
fi

open_browser() {
  local i
  for i in $(seq 1 40); do
    if curl -sf -o /dev/null "$URL"; then
      break
    fi
    sleep 0.15
  done
  if [[ -d "/Applications/Google Chrome.app" ]]; then
    open_chrome || open "$URL" || true
  else
    echo "Google Chrome が見つかりません。Bluetooth には Chrome が必要です。"
    open "$URL" || true
  fi
}

open_browser &
echo "HAKAlien  $URL"
echo "通常の Chrome で開きます。ハードリロードしてからスキャンしてください。"
echo "終了: この窓で Enter。"
echo
python3 serve.py --port "$PORT" &
SERVER_PID=$!
trap 'kill "$SERVER_PID" 2>/dev/null || true' EXIT
wait "$SERVER_PID" &
read -r -p "Enter で終了…"
kill "$SERVER_PID" 2>/dev/null || true
wait "$SERVER_PID" 2>/dev/null || true
