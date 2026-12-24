# StackChan Twins

M5Stack 製品版スタックチャン (K151 / CoreS3) 用のファームウェアです。1台のmacから、2台のスタックチャンにBluetoothで同時接続して制御します。

ホームからアプリを 1 つ開きます。接続が混ざったときは、ホームの **接続を解除** が Bluetooth を止めます。サーボの原点は消しません。

<p>
<img src="resources/icon_tank_2x.png" alt="stackchan-DualTank" width="180">
<img src="resources/icon_hakalien_2x.png" alt="stackchan-HAKAlien" width="180">
<img src="resources/icon_tcp_2x.png" alt="stackchan-TCP" width="180">
</p>

stackchan-DualTank は 2 台を向かい合わせに置き、それぞれのヨーサーボの連続回転で左右の輪を回します。stackchan-HAKAlien は、検非違使と副使の向きを、2 台の首の角度で出します。

<img src="resources/app_icon.JPG" alt="ホームに並んだ DualTank と HAKAlien" width="480">

起動するとホームを表示する。サーボはトルクを切ったままにする。左右に滑らしてアプリを選び、タッチすると開く。開いたアプリでは、画面の下端から上へ滑らすと下に「ホーム」ボタンが出る。そのボタンをタッチするとホームに戻り、アドバタイズをやめて顔を消し、トルクを切る。ボタンの外をタッチするか、下へ滑らすとボタンは消える。

2台のスタックチャンで同じアプリを起動し、mac側でwebサービスを起動し、ブラウザから制御アプリを起動して、2台のスタックチャンをBluetoothで接続して役割をアサインしてください。

公式ファームウェアのフォークではありません。連続回転の止め方は [@Yeq6X](https://github.com/Yeq6X) 氏の [stackchan-strider](https://github.com/Yeq6X/stackchan-strider) の firmware に合わせています。

## 目次

- [stackchan-DualTank](#stackchan-dualtank) — [機体](#機体)、[動き](#動き)
- [stackchan-HAKAlien](#stackchan-hakalien) — 検非違使と副使の首の向き
- [stackchan-TCP](#stackchan-tcp) — HAKAlien 同系のハッカソン用コピー
- [共通](#共通) — [ビルド](#ビルド)、[書き込み](#書き込み)、[アプリの足し方](#アプリの足し方)、[Webサービスの起動](#webサービスの起動)
- [謝辞](#謝辞)
- [License](#license)
- [AI assistance & disclaimer](#ai-assistance-disclaimer)

---

## stackchan-DualTank

<img src="resources/icon_tank_2x.png" alt="stackchan-DualTank" width="160">

### 機体

2 台を向かい合わせ、レゴの履帯の左右に載せます。各機のヨーにスプロケットを付け、連続回転で片側の履帯を回します。動いている様子は [resources/DualTank/demo_DualTank.mp4](resources/DualTank/demo_DualTank.mp4) です。

#### レディ

左右の履帯に載せ、左舷と右舷を割り当てた状態です。

<img src="resources/DualTank/photo/01.prepared.JPG" alt="レディ状態" width="480">

#### スプロケット

スプロケットは [resources/DualTank/stackchan-legobiggear.stl](resources/DualTank/stackchan-legobiggear.stl) です。Tinkercad で、次の 3 つを組み合わせて作りました。

- メインドライブは [@Yeq6X](https://github.com/Yeq6X) 氏の [stackchan-strider](https://github.com/Yeq6X/stackchan-strider)
- レゴ履帯に合う歯は [Technic sprocket for tracks](https://makerworld.com/ja/models/1044908-technic-sprocket-for-tracks)（MakerWorld）
- 台座に合う穴は [StackChan の構造](https://docs.m5stack.com/en/StackChan#structure)（M5Stack）

<img src="resources/DualTank/stackchan-legobiggear.png" alt="Tinkercad 上のスプロケット" width="480">

サポート付きで印刷します。

<img src="resources/DualTank/photo/02.printedGear.JPG" alt="印刷したスプロケット" width="480">

サポートを外し、ヨーのサーボへ付けます。

<img src="resources/DualTank/photo/03.assembledGear.JPG" alt="ヨーに付けたスプロケット" width="480">

裏面は台座の形に抉ってあり、穴からレゴのピンを出します。

<img src="resources/DualTank/photo/04.jointPin.JPG" alt="台座の穴とピン" width="480">

ピンは側面も通り、車体側へ出ます。

<img src="resources/DualTank/photo/05.JointGear.JPG" alt="側面から出たピン" width="480">

#### シャーシ

2 台の側面からピンが出て、車体のビームに向かいます。

<img src="resources/DualTank/photo/06.jointTwins.JPG" alt="2 台の側面のピン" width="480">

車体はレゴのビームと履帯です。スプロケットを付ける前の状態です。

<img src="resources/DualTank/photo/07.lego.jpg" alt="履帯を外したシャーシ" width="480">

#### 完成とセットアップ

ピンを車体のビームに差して、2 台を固定します。

<img src="resources/DualTank/photo/08.JointBody.JPG" alt="ビームへ差したピン" width="480">

履帯を掛け、2 台を向かい合わせに載せた状態です。

<img src="resources/DualTank/photo/09.body.JPG" alt="履帯を掛けた車体" width="480">

ブラウザから左舷と右舷を割り当てて動かします。

<img src="resources/DualTank/photo/10.setup.JPG" alt="ブラウザでのセットアップ" width="480">

### 動き

Tank を開くと次を行う。

1. ヨーとピッチのトルクを切る。サーボは角度へ戻さない
2. 顔を `normal` にする
3. BLE のアドバタイズを始める

アドバタイズ名は `StackChanTank-XXXX` (Bluetooth MAC の下位 2 バイト) です。2 台は名前で区別できます。

| 項目 | 値 |
| --- | --- |
| Service UUID | `e2e5e5e0-1234-5678-1234-56789abcdef0` |
| Write Characteristic UUID | `e2e5e5e1-1234-5678-1234-56789abcdef0` |
| プロパティ | Write / Write Without Response |

書き込む値は UTF-8 の JSON です。MTU は 185 まで受けます。例の JSON は約 40 バイトあるので、セントラル側で MTU を 64 以上に上げてから書いてください。

```json
{"yaw_speed": 0.3, "face": "normal"}
```

| フィールド | 意味 |
| --- | --- |
| `yaw_speed` | -1.0〜1.0。0 は出力 0 で停止。正は BSP の反時計回り (CCW)、負は時計回り |
| `face` | `normal` (通常) / `look` (横を見る) / `dizzy` (渦巻きの目) |
| `side` | 省略できる。`left` はおでこに「左舷」、`right` は「右舷」。`{"side":"left"}` だけでも表示を変える。切れると消える |

`yaw_speed` は `rotateX` の -1000〜1000 に直線で対応します。1.0 が最大速度です。サーボへ出す PWM は、0 はそのまま停止、0 以外は約 100〜1000 に割り当てます。小さい PWM のままでは Feetech が回り始めません。

ヨーは、角度制限（サーボ EEPROM）を両方 0 にしてから PWM で回します。トルクが入ったままではこの書き込みが無視され、位置モードの移動時間として解釈されるので輪は回りません。書き込む前の角度制限は NVS の名前空間 `tank`（`yaw_min` / `yaw_max`）に残します。名前空間 `servo` の原点は変えません。フラッシュのバックアップを書き戻しても、サーボ内部の角度制限は戻りません。

コマンドを受けているあいだは、ヨーをその速度で回し、約 1.5 秒ごとにピッチへ 0° を送ります。最後に受け取った有効なコマンドから 0.8 秒経つと、ヨーを出力 0 にしてから両方のトルクを切り、顔を `normal` に戻します。BLE が切れたときも同じです。無効な JSON は無視し、タイマーは更新しません。止まっているあいだはトルクを入れ直さないので、原点が端にある機体でもサーボが押し続けません。

ヨーには `goHome` / `stop` / `moveX` / `moveYaw` を使いません。これらは角度指定で、輪が原点まで回ります。

---

## stackchan-HAKAlien

<img src="resources/icon_hakalien_2x.png" alt="stackchan-HAKAlien" width="160">

検非違使（青）と副使（赤）が、画面のキャラクターの向きへ首を向けます。

<img src="resources/HAKAlien/HAKAlien.JPG" alt="画面の向きへ首を向けた検非違使と副使" width="480">

画面のホームから stackchan-HAKAlien を開くと、アドバタイズ名は `StackChanHakalien-XXXX` になります。Web は青帯を検非違使、赤帯を副使に割り当て、このリポジトリの `web/hakalien/hakalien.html` の動きを読みます。スタートで両方とも正面（北）を向き、そのあと移動の向きへ首を向けます。掘る・埋めるあいだはピッチを上下に振り、顔は動作に合わせます。副使の台詞は赤帯の画面の吹き出しと口の動きで出します。ブラウザでは読み上げません。CoreS3 のスピーカーで日本語を話すには、公式の Agent アプリと同じく、本体の音声合成か、サーバで作った音声の再生が要ります。今回は入れていません。

サービス UUID は `e2e5e5e2-1234-5678-1234-56789abcdef0`、書き込み UUID は `e2e5e5e3-1234-5678-1234-56789abcdef0` です。

```json
{"role":"red","dir":"e","act":"dig","face":"doubt","say":"穴を掘ります","n":3}
```

`dir` は `n` `e` `w` `s`、`act` は `idle` `dig` `fill`、`face` は `neutral` `happy` `angry` `sad` `doubt` `sleepy` です。`say` と `n`（1..999）は台詞があるときだけです。ヨーの正は反時計回りで、北を向いたときの左が西です。東は右 45°、西は左 45°、北と南は正面です。画面は 16bit で、割り当てるとおでこに青または赤の帯と役名が出ます。最後のコマンドから 0.8 秒経つか、BLE が切れると、トルクを切って顔を平常に戻します。開き方は [web/hakalien/README.md](web/hakalien/README.md) にあります。

Tank を使った機体は、ヨーの角度制限がホイール用の 0 になっています。stackchan-HAKAlien を開くと、NVS の名前空間 `tank` に残した `yaw_min` / `yaw_max` へ戻してから角度で向けます。控えが無いときは 0..1000 を書きます。

---

## stackchan-TCP

<img src="resources/icon_tcp_2x.png" alt="stackchan-TCP" width="160">

HAKAlien を複製したハッカソン用アプリです。プロトコル（向き・動作・表情・台詞）は同じで、BLE 名と UUID だけ分けています。HAKAlien 本体はそのまま残します。

| 項目 | 値 |
| --- | --- |
| アドバタイズ名 | `StackChanTcp-XXXX` |
| Service UUID | `e2e5e5e4-1234-5678-1234-56789abcdef0` |
| Write Characteristic UUID | `e2e5e5e5-1234-5678-1234-56789abcdef0` |

ホームから **stackchan-TCP** を開き、Web は <http://localhost:8000/tcp/>（`web/TCP起動.command`）です。役割表示は青役／赤役。詳細は [web/tcp/README.md](web/tcp/README.md)。

---

## 共通

ビルド、書き込み、アプリの足し方、Web の起動は、2 つのアプリで共通です。

### ビルド

PlatformIO と、Arduino-ESP32 3 系の pioarduino を使います。StackChan-BSP が ESP-IDF 5 の API を使うためです。

```sh
pio run
```

成果物は `.pio/build/stackchan/firmware.bin` です。

### 書き込み

アプリ本体だけを `0x20000` (出荷時のアプリ領域 `ota_0`) に書きます。ブートローダー、領域配置、NVS は出荷時のまま残します。NVS の名前空間 `servo` にはサーボの原点が入っているので消さないでください。

書き込む前に、機体のフラッシュ (16MB) を読み出して保存しておくと戻せます。

```sh
python -m esptool --chip esp32s3 --port /dev/cu.usbmodemXXXX --baud 921600 read-flash 0x0 0x1000000 backup/stackchan_factory_flash_16MB.bin
```

`python` は PlatformIO の仮想環境 (`~/.platformio/penv/bin/python`) を使ってください。Windows では COM ポート番号に置き換え、ツールの導入は PowerShell で行ってください。

アプリの書き込み:

```sh
pio run
~/.platformio/penv/bin/python -m esptool --chip esp32s3 --port /dev/cu.usbmodemXXXX --baud 921600 write-flash 0x20000 .pio/build/stackchan/firmware.bin
```

`pio run -t upload` と `firmware.factory.bin` は使わないでください。PlatformIO は起動スロット情報を `0xe000` に書きますが、この機体では `0xd000` にあります。全消去もしないでください。NVS が消えます。

出荷時の起動スロットが `ota_0` であることが前提です。公式ファームウェアの更新直後などで `ota_1` から起動している個体は、`0x20000` に書いても出荷時アプリが起動します。その場合は `boot_app0.bin` を `0xd000` に書いて otadata を初期化します。

領域配置は `partitions_stackchan.csv` (出荷時と同じ) です。

シリアルモニタは 115200 bps です。起動ログは `[home] open home` です。Tank を開くと `[tank] advertising StackChanTank-XXXX` と出ます。

### アプリの足し方

ファームウェアは `src/apps/app_<名前>/` に置き、`src/main.cpp` へ `installApp` を 1 行足す。起動時の画面はホームで、左右に滑らしてアプリを選び、タッチして開く。アイコンは `App::icon()` が RGB565 の画像を返すまで、円で出す。戻るボタンは各アプリの顔の描画から `drawHomeBar` する。アバターが画面を毎フレーム描き直すためである。Web は `web/<名前>/` に置き、`web/index.html` の一覧にリンクを足す。Tank の JSON とサーボの動かし方は `src/apps/app_tank/` にある。

### Webサービスの起動

ホームは [`web/`](web/) です。

`cd web && python3 -m http.server 8000` のあと、
Chrome で <http://localhost:8000/> を開く。

Tank は <http://localhost:8000/tank/>、
HAKAlien は <http://localhost:8000/hakalien/>、
TCP は <http://localhost:8000/tcp/>、
接続の許可を消すページは <http://localhost:8000/clear/> です。
起動用の窓は `127.0.0.1` を開きます。`localhost` とは Bluetooth の許可が別です。

機体では使うアプリを開いてからスキャンします。ページの一覧は、選んだだけでは **未接続** です。**接続済み** は GATT とそのアプリのサービスまでつながったあとに出ます。名前が違う、または空でも、選んだ機体は一覧に残し、接続時にサービスを確認します。

接続が混ざったとき、またはスキャンのあと青帯・赤帯が出ないとき:

1. 両方の機体でホームの **接続を解除** を開く。
2. スキャンするときと同じアドレスで接続忘れのページを開き、**このサイトの接続を忘れる** を押す。各アプリの **接続を忘れる** でもよい。
3. ボタンで許可を消せないときは、Chrome のサイト設定でそのアドレスの Bluetooth をリセットする。`chrome://bluetooth-internals` の Forgot では消えない。
4. 使いたいアプリを機体で開き、そのアプリのページでスキャンし直す。

この操作は NVS のサーボ原点を消しません。

Tank の画面は、先にスキャンして左舷と右舷へ接続し、両方つながると操作画面になる。中央のジョイスティックと、左右舷それぞれのスティックがあります。動かした方に、もう一方のノブも追従します。各機体の画面左下に BLE 名が出ます。接続すると、おでこに「左舷」「右舷」が出ます。横向きの画面で上で前進、下で後退、中央スティックの左右で旋回です。画面の数字は両舷とも前進がプラスです。向かい合わせに置くので、右舷へ送る `yaw_speed` だけ符号を反転します。機体側の正は、どちらもヨーの反時計回りです。設定は保存しません。開き方と表情の決まりは [web/tank/README.md](web/tank/README.md) にあります。送る JSON は Tank アプリのコマンドと同じです。

---

## 謝辞

スタックチャンの生みの親であるししかわ氏（[@meganetaaan](https://x.com/meganetaaan)）への最大のリスペクトを。このプロジェクトは、そのオープンな文化の上に立っています。

また、[@Yeq6X](https://github.com/Yeq6X) 氏の [stackchan-strider](https://github.com/Yeq6X/stackchan-strider) および子供の頃にテーブル筐体ゲームで遊んだ「平安京エイリアン」にインスパイアされて作りました。DualTank のスプロケットは、stackchan-strider のメインドライブ、[レゴ履帯用スプロケット](https://makerworld.com/ja/models/1044908-technic-sprocket-for-tracks)、[StackChan の台座の穴](https://docs.m5stack.com/en/StackChan#structure) を Tinkercad で組み合わせたものです。

---

## License

本リポジトリのアプリケーションコードは [Apache License 2.0](LICENSE) です（Copyright 2026 akit37）。スタックチャン本体と同じライセンスです。第三者の部品・モデル・素材は、それぞれの元データの条件に従ってください。

---

## AI assistance & disclaimer

本リポジトリのアプリケーションコードは、主に AI（Grok / Cursor）との対話で生成・実装したものです。
作者は公開時点でソース全体を専門家として監査していません。利用は自己責任でお願いします。
セキュリティ・動作・第三者ライセンスの適合は、利用者自身で確認してください。

