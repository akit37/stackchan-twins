#!/bin/bash
# ダブルクリックでサーバ起動 + Chrome を新規ウインドウ・全画面で開く。
# 終了: ブラウザを閉じ、この Terminal 窓を閉じる。

set -euo pipefail
cd "$(dirname "$0")"

PORT=8000
URL="http://127.0.0.1:${PORT}/hakalien/"
# 既存 Chrome と分離するため、専用プロファイルで別インスタンス起動する。
PROFILE="$HOME/Library/Application Support/HAKAlien-Chrome"

open_chrome_app() {
  mkdir -p "$PROFILE"
  # open -na で必ず新規インスタンス。通常の open URL だと既存窓のタブになる。
  open -na "Google Chrome" --args \
    --user-data-dir="$PROFILE" \
    --no-first-run \
    --no-default-browser-check \
    --new-window \
    --start-fullscreen \
    --app="$URL"
}

if lsof -nP -iTCP:"$PORT" -sTCP:LISTEN >/dev/null 2>&1; then
  echo "port $PORT は既に起動中です。Chrome だけ開き直します。"
  open_chrome_app || open "$URL" || true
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
    open_chrome_app
  else
    echo "Google Chrome が見つかりません。Bluetooth には Chrome が必要です。"
    open "$URL" || true
  fi
}

open_browser &
echo "HAKAlien  $URL"
echo "Chrome を新規ウインドウ・全画面で開きます。"
echo "この窓を閉じるとサーバも止まります。"
echo
exec python3 serve.py --port "$PORT"
