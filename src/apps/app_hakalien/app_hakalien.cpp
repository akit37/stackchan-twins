// stackchan-HAKAlien
//
// 2 台を、青帯の検非違使と赤帯の副使に割り当てる。
// 正面（ヨー 0）を北とする。左右は 45°。
// 待機は少し上（30°）。南北移動だけ ±15°。掘る／埋めるは従来どおり正面↔上。
// cheer / roll / bow と heart / dizzy の表情を受け取る。
// 副使の台詞は画面の吹き出しと口の動きで出す。ブラウザでは読み上げない。
//
// ヨーは角度指令のみ（rotateX / ホイールは使わない。個体が落ちたり動かなくなるため）。
// Tank のあとでは、開いたときにホイールの角度制限を位置モードへ戻す。

#include <Arduino.h>
#include <Avatar.h>
#include <BLE.h>
#include <M5StackChan.h>
#include <esp_mac.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include "app_hakalien.h"
#include "command.h"
#include "yaw_position.h"

#include "../home_bar.h"

namespace {

constexpr char kServiceUuid[] = "e2e5e5e2-1234-5678-1234-56789abcdef0";
constexpr char kWriteUuid[] = "e2e5e5e3-1234-5678-1234-56789abcdef0";
constexpr uint32_t kCommandTimeoutMs = 1500;
constexpr uint32_t kSayMs = 3200;
constexpr int kYawSpeed = 800;
constexpr int kPitchSpeed = 900;
constexpr int kAngleUnset = 100000;
constexpr size_t kRxCap = 192;

std::mutex gMu;
char gRx[kRxCap + 1];
size_t gRxLen = 0;
bool gRxFresh = false;
bool gStopRequested = false;
bool gLinked = false;

std::atomic<uint8_t> gRole{static_cast<uint8_t>(RoleId::None)};
std::mutex gSayMu;
char gSay[kSayCap + 1] = {};
uint16_t gSayN = 0;
uint32_t gSayUntil = 0;
char gDeviceName[24] = "StackChanHakalien-????";
bool gBadgeInstalled = false;

m5avatar::Avatar gAvatar;
FaceId gAppliedFace = FaceId::Neutral;
std::atomic<uint8_t> gFaceMode{static_cast<uint8_t>(FaceId::Neutral)};
std::atomic<uint16_t> gDizzyPhase{0};
bool gHolding = false;
bool gMouthLive = false;
ActId gAct = ActId::Idle;
DirId gDir = DirId::North;
int gHeldYaw = kAngleUnset;
int gHeldPitch = kAngleUnset;
uint32_t gLastCommandMs = 0;
uint32_t gActStartedMs = 0;
uint32_t gHomeUntilMs = 0;
constexpr float kDizzyMouth = 0.35f;

uint16_t inkOf(m5avatar::DrawContext* ctx) {
    if (ctx->getColorDepth() == 1) {
        return 1;
    }
    return ctx->getColorPalette()->get(COLOR_PRIMARY);
}

const char* roleText(uint8_t role) {
    if (role == static_cast<uint8_t>(RoleId::Blue)) {
        return "検非違使";
    }
    if (role == static_cast<uint8_t>(RoleId::Red)) {
        return "副使";
    }
    return "";
}

void drawSpiral(M5Canvas* spi, int cx, int cy, uint16_t ink) {
    const float phase = gDizzyPhase.load() * (2.0f * 3.14159265f / 256.0f);
    for (int i = 0; i < 16; ++i) {
        const float t = static_cast<float>(i) / 15.0f;
        const float ang = phase + t * 2.0f * 6.2831853f;
        const float rad = 1.5f + t * 6.5f;
        const int x = cx + static_cast<int>(lroundf(cosf(ang) * rad));
        const int y = cy + static_cast<int>(lroundf(sinf(ang) * rad));
        spi->fillCircle(x, y, 2, ink);
    }
}

void drawHeart(M5Canvas* spi, int cx, int cy, int s, uint16_t ink) {
    spi->fillCircle(cx - s / 2, cy - s / 4, s / 2, ink);
    spi->fillCircle(cx + s / 2, cy - s / 4, s / 2, ink);
    spi->fillTriangle(cx - s, cy - s / 6, cx + s, cy - s / 6, cx, cy + s, ink);
}

void drawOverlay(M5Canvas* spi, m5avatar::DrawContext* ctx) {
    const uint16_t ink = inkOf(ctx);
    const char* role = roleText(gRole.load());
    char say[kSayCap + 1];
    {
        std::lock_guard<std::mutex> lock(gSayMu);
        memcpy(say, gSay, sizeof(say));
    }

    spi->setTextSize(1);
    spi->setTextColor(ink);
    spi->setTextWrap(false);
    if (gFaceMode.load() == static_cast<uint8_t>(FaceId::Heart) && ctx->getColorDepth() > 1) {
        const uint16_t pink = lgfx::color565(255, 105, 140);
        drawHeart(spi, 90, 100, 14, pink);
        drawHeart(spi, 230, 100, 14, pink);
        drawHeart(spi, 160, 150, 18, pink);
    }
    if (role[0] != '\0') {
        spi->setFont(&fonts::lgfxJapanGothic_16);
        spi->setTextDatum(lgfx::v1::textdatum::middle_center);
        if (ctx->getColorDepth() > 1) {
            const bool blue = gRole.load() == static_cast<uint8_t>(RoleId::Blue);
            const uint16_t band = blue ? lgfx::color565(42, 122, 230) : lgfx::color565(214, 62, 52);
            spi->fillRect(0, 0, 320, 32, band);
            spi->setTextColor(lgfx::color565(255, 255, 255));
            spi->drawString(role, 160, 16);
        } else {
            spi->setTextDatum(lgfx::v1::textdatum::top_center);
            spi->drawString(role, 160, 6);
        }
        spi->setTextColor(ink);
    }
    if (say[0] != '\0') {
        spi->setFont(&fonts::lgfxJapanGothic_12);
        spi->setTextDatum(lgfx::v1::textdatum::bottom_center);
        spi->drawString(say, 160, 214);
    }
    spi->setFont(&lgfx::fonts::Font2);
    spi->setTextDatum(lgfx::v1::textdatum::bottom_left);
    spi->drawString(gDeviceName, 4, 236);
    drawHomeBar(spi, ink);
}

class BadgeEye : public m5avatar::Drawable {
public:
    explicit BadgeEye(m5avatar::Drawable* inner) : inner_(inner) {}
    ~BadgeEye() override { delete inner_; }

    void draw(M5Canvas* spi, m5avatar::BoundingRect rect, m5avatar::DrawContext* ctx) override {
        const auto face = static_cast<FaceId>(gFaceMode.load());
        if (face == FaceId::Dizzy) {
            drawSpiral(spi, rect.getCenterX(), rect.getCenterY(), inkOf(ctx));
            drawOverlay(spi, ctx);
            return;
        }
        inner_->draw(spi, rect, ctx);
        drawOverlay(spi, ctx);
    }

private:
    m5avatar::Drawable* inner_;
};

m5avatar::Expression expressionOf(FaceId face) {
    switch (face) {
        case FaceId::Happy:
        case FaceId::Heart:
            return m5avatar::Expression::Happy;
        case FaceId::Angry:
            return m5avatar::Expression::Angry;
        case FaceId::Sad:
            return m5avatar::Expression::Sad;
        case FaceId::Doubt:
        case FaceId::Dizzy:
            return m5avatar::Expression::Doubt;
        case FaceId::Sleepy:
            return m5avatar::Expression::Sleepy;
        case FaceId::Neutral:
            break;
    }
    return m5avatar::Expression::Neutral;
}

void applyGaze(DirId dir) {
    float horizontal = 0.0f;
    float vertical = 0.0f;
    if (dir == DirId::West) {
        horizontal = 0.85f;
    } else if (dir == DirId::East) {
        horizontal = -0.85f;
    }
    if (!gAvatar.isDrawing()) {
        return;
    }
    gAvatar.setLeftGaze(vertical, horizontal);
    gAvatar.setRightGaze(vertical, horizontal);
}

void applyFace(FaceId face) {
    const bool changed = face != gAppliedFace;
    gAppliedFace = face;
    gFaceMode.store(static_cast<uint8_t>(face));
    if (!changed || !gAvatar.isDrawing()) {
        return;
    }
    if (face == FaceId::Dizzy) {
        gDizzyPhase.store(0);
        gAvatar.setIsAutoBlink(false);
        gAvatar.setEyeOpenRatio(1.0f);
        gAvatar.setMouthOpenRatio(kDizzyMouth);
        gAvatar.setExpression(expressionOf(face));
        return;
    }
    gAvatar.setIsAutoBlink(face != FaceId::Sleepy);
    gAvatar.setEyeOpenRatio(1.0f);
    if (face != FaceId::Heart) {
        gAvatar.setMouthOpenRatio(0.0f);
    }
    gAvatar.setExpression(expressionOf(face));
}

void applyRole(RoleId role) {
    const uint8_t next = static_cast<uint8_t>(role);
    if (gRole.exchange(next) == next) {
        return;
    }
    const char* label = "none";
    if (role == RoleId::Blue) {
        label = "blue";
    } else if (role == RoleId::Red) {
        label = "red";
    }
    Serial.printf("[hakalien] role=%s\n", label);
}

void clearSay() {
    std::lock_guard<std::mutex> lock(gSayMu);
    gSay[0] = '\0';
    gSayUntil = 0;
}

void latchSay(const char* text, uint16_t sayN, uint32_t now) {
    if (sayN == gSayN) {
        return;
    }
    {
        std::lock_guard<std::mutex> lock(gSayMu);
        strncpy(gSay, text, kSayCap);
        gSay[kSayCap] = '\0';
        gSayUntil = now + kSayMs;
    }
    gSayN = sayN;
    Serial.printf("[hakalien] say n=%u\n", static_cast<unsigned>(sayN));
}

void releaseTorque() {
    M5StackChan.Motion.setTorqueEnabled(false);
}

void moveHead(int yaw, int pitch) {
    if (yaw != gHeldYaw) {
        gHeldYaw = yaw;
        M5StackChan.Motion.moveYaw(yaw, kYawSpeed);
    }
    if (pitch != gHeldPitch) {
        gHeldPitch = pitch;
        M5StackChan.Motion.movePitch(pitch, kPitchSpeed);
    }
}

void applyIdle() {
    gHolding = false;
    gAct = ActId::Idle;
    gDir = DirId::North;
    gHeldYaw = kAngleUnset;
    gHeldPitch = kAngleUnset;
    gActStartedMs = 0;
    gHomeUntilMs = 0;
    gSayN = 0;
    releaseTorque();
    applyFace(FaceId::Neutral);
    applyGaze(DirId::North);
    if (gAvatar.isDrawing() && gMouthLive) {
        gAvatar.setMouthOpenRatio(0.0f);
    }
    gMouthLive = false;
    clearSay();
}

bool isLocomotion(ActId act) {
    return act == ActId::Idle || act == ActId::Walk || act == ActId::Dig || act == ActId::Fill;
}

void applyPose(const PoseCommand& cmd, uint32_t now) {
    gHolding = true;
    // 壁時計。受信時刻だと処理遅れで直後にタイムアウトして動かなくなる。
    gLastCommandMs = now;
    const bool actChanged = cmd.act != gAct;
    const bool dirChanged = cmd.dir != gDir;
    if (actChanged || dirChanged) {
        // 同じ向きの移動／掘り／埋めの連続では初期姿勢へ戻さない。
        const bool keepFacing = !dirChanged && isLocomotion(cmd.act) && isLocomotion(gAct);
        if (cmd.act == ActId::Roll) {
            // やられ演出は位置モードのまま左右へ激しく振る（ホイールは使わない）。
            gHomeUntilMs = 0;
            gActStartedMs = now;
        } else if (!keepFacing) {
            gHomeUntilMs = now + kHomeMs;
            gActStartedMs = gHomeUntilMs;
        } else if (actChanged) {
            gHomeUntilMs = 0;
            gActStartedMs = now;
        }
    }
    gAct = cmd.act;
    gDir = cmd.dir;
    if (cmd.hasRole) {
        applyRole(cmd.role);
    }
    if (cmd.hasSay) {
        latchSay(cmd.say, cmd.sayN, now);
    }
    applyFace(cmd.face);
    M5StackChan.Motion.setTorqueEnabled(true);
    if (gHomeUntilMs != 0 && static_cast<int32_t>(gHomeUntilMs - now) > 0) {
        applyGaze(DirId::North);
        moveHead(kYawNorth, kPitchRest);
        return;
    }
    applyGaze(cmd.dir);
    moveHead(yawAngleFor(cmd.dir, cmd.act, now, gActStartedMs),
             pitchAngleFor(cmd.act, cmd.dir, now, gActStartedMs));
}

void refreshMotion(uint32_t now) {
    if (!gHolding) {
        return;
    }
    if (gAppliedFace == FaceId::Dizzy) {
        gDizzyPhase.store(static_cast<uint16_t>(gDizzyPhase.load() + 10));
    }
    if (gHomeUntilMs != 0 && static_cast<int32_t>(gHomeUntilMs - now) > 0) {
        applyGaze(DirId::North);
        moveHead(kYawNorth, kPitchRest);
        return;
    }
    const int yaw = yawAngleFor(gDir, gAct, now, gActStartedMs);
    const int pitch = pitchAngleFor(gAct, gDir, now, gActStartedMs);
    moveHead(yaw, pitch);
}

void refreshMouth(uint32_t now) {
    if (!gAvatar.isDrawing()) {
        return;
    }
    uint32_t until = 0;
    {
        std::lock_guard<std::mutex> lock(gSayMu);
        until = gSayUntil;
    }
    if (until != 0 && static_cast<int32_t>(until - now) > 0) {
        const float wave = fabsf(sinf(static_cast<float>(now) * 0.02f));
        gAvatar.setMouthOpenRatio(0.12f + 0.75f * wave);
        gMouthLive = true;
        return;
    }
    if (!gMouthLive) {
        return;
    }
    gAvatar.setMouthOpenRatio(0.0f);
    gMouthLive = false;
    clearSay();
}

void installBadge() {
    if (gBadgeInstalled) {
        return;
    }
    m5avatar::Face* face = gAvatar.getFace();
    face->setLeftEye(new BadgeEye(face->getLeftEye()));
    gBadgeInstalled = true;
}

void loadDeviceName() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_BT);
    snprintf(gDeviceName, sizeof(gDeviceName), "StackChanHakalien-%02X%02X", mac[4], mac[5]);
}

// macOS Chrome は古い BLE アドレスを「壊れた既知デバイス」として一覧から外すことがある。
// salt を変えるとアドレスが変わり、スキャナに新規として出る（Forgot 相当）。
void bindBleAddress() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_BT);
    uint8_t rnd[6] = {};
    // LSB-first。rev を上げると Chrome に別機体として見える。
    const uint8_t salt[6] = {0x03, 'H', 'A', 'K', 'A', '2'};
    for (int i = 0; i < 6; ++i) {
        rnd[i] = mac[5 - i] ^ salt[i];
    }
    rnd[5] = static_cast<uint8_t>((rnd[5] & 0x3F) | 0xC0);
    const BTAddress addr(rnd, BTAddress::Random);
    if (!BLE.setOwnAddress(addr)) {
        Serial.println("[hakalien] ble set address failed");
        return;
    }
    if (!BLE.setOwnAddressType(BTAddress::Random)) {
        Serial.println("[hakalien] ble set address type failed");
        return;
    }
    Serial.printf("[hakalien] ble addr %s\n", addr.toString().c_str());
}

void startBle() {
    if (!BLE.begin(gDeviceName)) {
        Serial.println("[hakalien] ble begin failed");
        return;
    }
    bindBleAddress();
    BLE.setMTU(185);

    static const BLEUUID serviceUuid(kServiceUuid);
    static const BLEUUID writeUuid(kWriteUuid);
    BLEServer server = BLE.createServer();
    server.onConnect([](BLEServer&, const BLEConnInfo&) {
        {
            std::lock_guard<std::mutex> lock(gMu);
            gLinked = true;
        }
        Serial.println("[hakalien] ble connected");
    });
    server.onDisconnect([](BLEServer&, const BLEConnInfo&, uint8_t) {
        {
            std::lock_guard<std::mutex> lock(gMu);
            gLinked = false;
            gStopRequested = true;
            gRxFresh = false;
        }
        Serial.println("[hakalien] ble disconnected");
    });
    server.advertiseOnDisconnect(true);

    BLEService service = server.createService(serviceUuid);
    BLECharacteristic rx = service.createCharacteristic(
        writeUuid, BLEProperty::Write | BLEProperty::WriteNR, BLEPermission::WriteOpen);
    rx.onWrite([](BLECharacteristic& chr, const BLEConnInfo&) {
        const String value = chr.getStringValue();
        const size_t n = value.length();
        if (n == 0 || n > kRxCap) {
            return;
        }
        std::lock_guard<std::mutex> lock(gMu);
        // 接続フラグより書き込み到達を優先（個体によって onConnect と順序がずれることがある）。
        gLinked = true;
        memcpy(gRx, value.c_str(), n);
        gRx[n] = '\0';
        gRxLen = n;
        gRxFresh = true;
    });

    if (!server.start()) {
        Serial.println("[hakalien] ble server start failed");
        return;
    }
    BLEAdvertising advertising = BLE.getAdvertising();
    // Tank と同じく名前 + UUID + scan response。
    // macOS Chrome は UUID 付き広告の方が Devices に出しやすい。
    advertising.setName(gDeviceName);
    advertising.addServiceUUID(serviceUuid);
    advertising.setScanResponse(true);
    if (!BLE.startAdvertising()) {
        Serial.println("[hakalien] ble advertise failed");
        return;
    }
    Serial.printf("[hakalien] advertising %s\n", gDeviceName);
}

const char* dirName(DirId dir) {
    switch (dir) {
        case DirId::North:
            return "n";
        case DirId::East:
            return "e";
        case DirId::West:
            return "w";
        case DirId::South:
            return "s";
    }
    return "?";
}

const char* actName(ActId act) {
    switch (act) {
        case ActId::Idle:
            return "idle";
        case ActId::Dig:
            return "dig";
        case ActId::Fill:
            return "fill";
        case ActId::Walk:
            return "walk";
        case ActId::Cheer:
            return "cheer";
        case ActId::Roll:
            return "roll";
        case ActId::Bow:
            return "bow";
        case ActId::Nod:
            return "nod";
        case ActId::Nod2:
            return "nod2";
    }
    return "?";
}

}  // namespace

const char* AppHakalien::name() const {
    return "hakalien";
}

const char* AppHakalien::label() const {
    return "stackchan-HAKAlien";
}

void AppHakalien::onOpen() {
    releaseTorque();
    // Tank／以前の roll 実験あとでヨーがホイールのままだと動かない。位置モードへ戻す。
    stackchanYawUsePosition();
    delay(300);
    stackchanYawUsePosition();
    delay(300);
    gHolding = false;
    gAct = ActId::Idle;
    gDir = DirId::North;
    gHeldYaw = kAngleUnset;
    gHeldPitch = kAngleUnset;
    gSayN = 0;
    clearSay();
    gMouthLive = false;
    gAppliedFace = FaceId::Neutral;
    loadDeviceName();
    installBadge();
    // 顔より先に広告する。スキャンで名前が出るようにする。
    startBle();
    // 16bit にすると、おでこの帯を青と赤で描ける。顔の地は白、背景は黒のまま。
    gAvatar.start(16);
    applyFace(FaceId::Sleepy);
    Serial.println("[hakalien] ready");
}

void AppHakalien::onRunning() {
    const uint32_t now = millis();

    bool stopRequested = false;
    bool rxFresh = false;
    char rx[kRxCap + 1];
    size_t rxLen = 0;
    {
        std::lock_guard<std::mutex> lock(gMu);
        stopRequested = gStopRequested;
        gStopRequested = false;
        if (gRxFresh) {
            rxFresh = true;
            rxLen = gRxLen;
            memcpy(rx, gRx, rxLen);
            rx[rxLen] = '\0';
            gRxFresh = false;
        }
    }

    bool logged = false;
    if (stopRequested) {
        applyRole(RoleId::None);
        applyIdle();
        Serial.println("[hakalien] stop (disconnect)");
    } else if (rxFresh) {
        PoseCommand cmd{};
        RoleId role = RoleId::None;
        if (parsePoseCommand(rx, rxLen, &cmd)) {
            const bool changed = !gHolding || cmd.dir != gDir || cmd.act != gAct || cmd.face != gAppliedFace;
            applyPose(cmd, now);
            if (changed) {
                Serial.printf("[hakalien] dir=%s act=%s face=%u yaw=%d\n", dirName(cmd.dir), actName(cmd.act),
                              static_cast<unsigned>(cmd.face), gHeldYaw);
            }
            logged = true;
        } else if (parseRoleAssignment(rx, rxLen, &role)) {
            applyRole(role);
            logged = true;
        }
        if (!logged) {
            Serial.printf("[hakalien] reject %u bytes\n", static_cast<unsigned>(rxLen));
        }
    } else if (gHolding && static_cast<uint32_t>(now - gLastCommandMs) > kCommandTimeoutMs) {
        applyIdle();
        Serial.println("[hakalien] stop (timeout)");
    }

    refreshMotion(now);
    refreshMouth(now);
}

void AppHakalien::onClose() {
    {
        std::lock_guard<std::mutex> lock(gMu);
        gLinked = false;
        gStopRequested = false;
        gRxFresh = false;
        gRxLen = 0;
    }
    // 表情を変える前に描画を止める。止める途中で suspend すると画面が真っ黒になる。
    if (gAvatar.isDrawing()) {
        gAvatar.stop();
    }
    applyRole(RoleId::None);
    applyIdle();
    if (BLE) {
        BLE.end();
    }
    Serial.println("[hakalien] closed");
}
