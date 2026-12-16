// stackchan-TCP
//
// 2 台を、青帯の青役と赤帯の赤役に割り当てる。
// 正面（ヨー 0）を北とする。左右は 45°。
// 待機は少し上（30°）。南北移動だけ ±15°。掘る／埋めるは従来どおり正面↔上。
// cheer / roll / bow と heart / dizzy の表情を受け取る。
// 赤役の台詞は画面の吹き出しと口の動きで出す。ブラウザでは読み上げない。
//
// ヨーは角度指令のみ（rotateX / ホイールは使わない。個体が落ちたり動かなくなるため）。
// Tank のあとでは、開いたときにホイールの角度制限を位置モードへ戻す。

#include <Arduino.h>
#include <Avatar.h>
#include <BLE.h>
#include <M5StackChan.h>
#include <M5Unified.h>
#include <esp_mac.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include "app_tcp.h"
#include "../app_hakalien/command.h"
#include "../app_hakalien/yaw_position.h"

#include "../home_bar.h"

namespace {

constexpr char kServiceUuid[] = "e2e5e5e4-1234-5678-1234-56789abcdef0";
constexpr char kWriteUuid[] = "e2e5e5e5-1234-5678-1234-56789abcdef0";
constexpr char kNotifyUuid[] = "e2e5e5e6-1234-5678-1234-56789abcdef0";
constexpr uint32_t kCommandTimeoutMs = 2200;
constexpr uint32_t kAutoIntervalMs = 5000;
constexpr uint32_t kPetCooldownMs = 900;
constexpr uint32_t kSayMs = 3200;
constexpr int kYawSpeed = 700;
constexpr int kPitchSpeed = 800;
constexpr int kYawSpeedFloat = 55;
constexpr int kPitchSpeedFloat = 50;
constexpr int kYawSpeedSlow = 70;    // 赤: 重力に引かれる感じ
constexpr int kPitchSpeedSlow = 65;
constexpr int kYawSpeedNormal = 320;
constexpr int kPitchSpeedNormal = 300;
constexpr int kYawSpeedSnap = 1400;
constexpr int kPitchSpeedSnap = 1200;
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
char gDeviceName[24] = "StackChanTcp-????";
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
bool gFloatMode = false;
bool gTrembleMode = false;
bool gSnapOnce = false;
bool gLockFront = false;  // 接続直後など、向きコマンドまで正面固定
bool gAutoMode = false;
constexpr int kYawSpeedTremble = 900;
constexpr int kPitchSpeedTremble = 850;
uint8_t gAutoIdx = 0;
uint32_t gAutoNextMs = 0;
uint32_t gLastPetMs = 0;
BLECharacteristic gTx;
constexpr float kDizzyMouth = 0.35f;

uint16_t inkOf(m5avatar::DrawContext* ctx) {
    if (ctx->getColorDepth() == 1) {
        return 1;
    }
    return ctx->getColorPalette()->get(COLOR_PRIMARY);
}

const char* roleText(uint8_t role) {
    if (role == static_cast<uint8_t>(RoleId::Blue)) {
        return "青役";
    }
    if (role == static_cast<uint8_t>(RoleId::Red)) {
        return "赤役";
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
    } else if (dir == DirId::North) {
        vertical = -0.55f;  // 上
    } else if (dir == DirId::South) {
        vertical = 0.55f;  // 下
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

void moveHead(int yaw, int pitch, int yawSpeed, int pitchSpeed);

void faceFront(uint32_t now, bool snap) {
    gHolding = true;
    gLastCommandMs = now;
    gFloatMode = false;
    gTrembleMode = false;
    gSnapOnce = snap;
    gLockFront = true;
    gAct = ActId::Idle;
    gDir = DirId::East;  // angle fn 上は東西=ピッチ0。実ヨーは下で正面固定
    gHomeUntilMs = 0;
    gActStartedMs = now;
    applyFace(FaceId::Neutral);
    if (gAvatar.isDrawing()) {
        gAvatar.setLeftGaze(0.0f, 0.0f);
        gAvatar.setRightGaze(0.0f, 0.0f);
    }
    M5StackChan.Motion.setTorqueEnabled(true);
    const int yawSp = snap ? kYawSpeedSnap : kYawSpeedNormal;
    const int pitchSp = snap ? kPitchSpeedSnap : kPitchSpeedNormal;
    // ピッチ正面 0・ヨー 0。下向きが使える原点。
    gHeldYaw = kAngleUnset;
    gHeldPitch = kAngleUnset;
    moveHead(kYawNorth, kPitchFront, yawSp, pitchSp);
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
    Serial.printf("[tcp] role=%s\n", label);
    if (role != RoleId::None) {
        faceFront(millis(), true);
    }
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
    Serial.printf("[tcp] say n=%u\n", static_cast<unsigned>(sayN));
}

void releaseTorque() {
    M5StackChan.Motion.setTorqueEnabled(false);
}

void moveHead(int yaw, int pitch, int yawSpeed, int pitchSpeed) {
    if (yaw != gHeldYaw) {
        gHeldYaw = yaw;
        M5StackChan.Motion.moveYaw(yaw, yawSpeed);
    }
    if (pitch != gHeldPitch) {
        gHeldPitch = pitch;
        M5StackChan.Motion.movePitch(pitch, pitchSpeed);
    }
}

bool isFloatPose(ActId act, FaceId face) {
    // dizzy の画面ぐるぐるは負荷・落ちの原因になりやすいので漂い対象外
    return act == ActId::Idle && face == FaceId::Sleepy;
}

void applyFloatGaze(uint32_t now) {
    if (!gAvatar.isDrawing()) {
        return;
    }
    const float phase = static_cast<float>(gRole.load()) * 2.37f + 0.4f;
    const float t = static_cast<float>(now) * 0.001f;
    const float gh = sinf(t * 0.33f + phase) * 0.7f + sinf(t * 0.19f + phase * 1.4f) * 0.35f;
    const float gv = cosf(t * 0.27f + phase * 0.8f) * 0.45f;
    gAvatar.setLeftGaze(gv, gh);
    gAvatar.setRightGaze(gv, gh);
}

void floatHeadTarget(uint32_t now, int* yawOut, int* pitchOut) {
    // 2台で位相をずらしてバラバラにゆっくり漂う（待機 45° 付近、0..90 内）
    const float phase = static_cast<float>(gRole.load()) * 2.37f + 0.55f;
    const float t = static_cast<float>(now) * 0.001f;
    const float yaw =
        sinf(t * 0.29f + phase) * 160.0f + sinf(t * 0.13f + phase * 1.7f) * 90.0f;
    float pitch = static_cast<float>(kPitchRest) +
                  sinf(t * 0.21f + phase * 0.9f) * 120.0f + cosf(t * 0.11f + phase * 1.3f) * 70.0f;
    if (pitch < 20.0f) pitch = 20.0f;
    if (pitch > 880.0f) pitch = 880.0f;
    *yawOut = static_cast<int>(lroundf(yaw));
    *pitchOut = static_cast<int>(lroundf(pitch));
}

void trembleHeadTarget(uint32_t now, int* yawOut, int* pitchOut) {
    // 初期位置付近で細かく震える（BH中）。可動域内・振幅小さめ。
    const float phase = static_cast<float>(gRole.load()) * 1.7f;
    const float t = static_cast<float>(now) * 0.001f;
    const float yaw = sinf(t * 16.0f + phase) * 28.0f + sinf(t * 27.5f + phase * 1.3f) * 14.0f;
    float pitch = static_cast<float>(kPitchRest) + sinf(t * 19.0f + phase * 0.8f) * 22.0f +
                  cosf(t * 31.0f + phase) * 10.0f;
    if (pitch < 80.0f) pitch = 80.0f;
    if (pitch > 820.0f) pitch = 820.0f;
    *yawOut = static_cast<int>(lroundf(yaw));
    *pitchOut = static_cast<int>(lroundf(pitch));
}

bool isRedRole() {
    return gRole.load() == static_cast<uint8_t>(RoleId::Red);
}

void applyIdle() {
    gHolding = false;
    gFloatMode = false;
    gTrembleMode = false;
    gSnapOnce = false;
    gLockFront = false;
    gAct = ActId::Idle;
    gDir = DirId::North;
    gHeldYaw = kAngleUnset;
    gHeldPitch = kAngleUnset;
    gActStartedMs = 0;
    gHomeUntilMs = 0;
    gSayN = 0;
    releaseTorque();
    applyFace(FaceId::Neutral);
    if (gAvatar.isDrawing()) {
        gAvatar.setLeftGaze(0.0f, 0.0f);
        gAvatar.setRightGaze(0.0f, 0.0f);
    }
    if (gAvatar.isDrawing() && gMouthLive) {
        gAvatar.setMouthOpenRatio(0.0f);
    }
    gMouthLive = false;
    clearSay();
}

bool isLocomotion(ActId act) {
    return act == ActId::Idle || act == ActId::Walk || act == ActId::Dig || act == ActId::Fill;
}

void applyPose(const PoseCommand& cmd, uint32_t now, bool wantFloat, bool wantSnap, bool wantTremble) {
    gHolding = true;
    // 壁時計。受信時刻だと処理遅れで直後にタイムアウトして動かなくなる。
    gLastCommandMs = now;
    gLockFront = false;
    gTrembleMode = wantTremble;
    gFloatMode = !wantTremble && (wantFloat || isFloatPose(cmd.act, cmd.face));
    gSnapOnce = wantSnap;
    const bool actChanged = cmd.act != gAct;
    const bool dirChanged = cmd.dir != gDir;
    if (actChanged || dirChanged || wantTremble) {
        const bool keepFacing = !dirChanged && isLocomotion(cmd.act) && isLocomotion(gAct);
        if (gTrembleMode) {
            // BH: いったん初期位置へ戻してから震える
            gHomeUntilMs = now + 180;
            gActStartedMs = gHomeUntilMs;
            gSnapOnce = true;
        } else if (gFloatMode) {
            // 無重力: 初期姿勢リセットせず、ゆっくり漂う
            gHomeUntilMs = 0;
            if (actChanged || !gActStartedMs) {
                gActStartedMs = now;
            }
        } else if (cmd.act == ActId::Roll) {
            gHomeUntilMs = 0;
            gActStartedMs = now;
        } else if (isRedRole() && dirChanged) {
            // 赤: 原点（正面）から 45° までゆっくり引かれる
            gHomeUntilMs = now + 280;
            gActStartedMs = gHomeUntilMs;
            gSnapOnce = false;
        } else if (wantSnap) {
            // 青など: 正面へ一瞬戻してからびしっと ±45°
            gHomeUntilMs = now + 120;
            gActStartedMs = gHomeUntilMs;
        } else if (!keepFacing) {
            gHomeUntilMs = 0;
            gActStartedMs = now;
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
    if (gTrembleMode) {
        if (gAvatar.isDrawing()) {
            gAvatar.setLeftGaze(0.0f, 0.0f);
            gAvatar.setRightGaze(0.0f, 0.0f);
        }
        if (gHomeUntilMs != 0 && static_cast<int32_t>(gHomeUntilMs - now) > 0) {
            moveHead(kYawNorth, kPitchRest, kYawSpeedSnap, kPitchSpeedSnap);
            return;
        }
        int yaw = 0;
        int pitch = 0;
        trembleHeadTarget(now, &yaw, &pitch);
        moveHead(yaw, pitch, kYawSpeedTremble, kPitchSpeedTremble);
        return;
    }
    if (gFloatMode) {
        applyFloatGaze(now);
        int yaw = 0;
        int pitch = 0;
        floatHeadTarget(now, &yaw, &pitch);
        moveHead(yaw, pitch, kYawSpeedFloat, kPitchSpeedFloat);
        return;
    }
    const bool red = isRedRole();
    const int yawSp = wantSnap && !red ? kYawSpeedSnap : (red ? kYawSpeedSlow : kYawSpeedNormal);
    const int pitchSp = wantSnap && !red ? kPitchSpeedSnap : (red ? kPitchSpeedSlow : kPitchSpeedNormal);
    if (gHomeUntilMs != 0 && static_cast<int32_t>(gHomeUntilMs - now) > 0) {
        if (gAvatar.isDrawing()) {
            gAvatar.setLeftGaze(0.0f, 0.0f);
            gAvatar.setRightGaze(0.0f, 0.0f);
        }
        moveHead(kYawNorth, kPitchRest, yawSp, pitchSp);
        return;
    }
    applyGaze(cmd.dir);
    moveHead(yawAngleFor(cmd.dir, cmd.act, now, gActStartedMs),
             pitchAngleFor(cmd.act, cmd.dir, now, gActStartedMs), yawSp, pitchSp);
    gSnapOnce = false;
}

void refreshMotion(uint32_t now) {
    if (!gHolding) {
        return;
    }
    if (gAppliedFace == FaceId::Dizzy) {
        gDizzyPhase.store(static_cast<uint16_t>(gDizzyPhase.load() + 10));
    }
    if (gLockFront) {
        moveHead(kYawNorth, kPitchRest, kYawSpeedNormal, kPitchSpeedNormal);
        return;
    }
    if (gTrembleMode) {
        if (gHomeUntilMs != 0 && static_cast<int32_t>(gHomeUntilMs - now) > 0) {
            moveHead(kYawNorth, kPitchRest, kYawSpeedSnap, kPitchSpeedSnap);
            return;
        }
        int yaw = 0;
        int pitch = 0;
        trembleHeadTarget(now, &yaw, &pitch);
        moveHead(yaw, pitch, kYawSpeedTremble, kPitchSpeedTremble);
        return;
    }
    if (gFloatMode) {
        applyFloatGaze(now);
        int yaw = 0;
        int pitch = 0;
        floatHeadTarget(now, &yaw, &pitch);
        moveHead(yaw, pitch, kYawSpeedFloat, kPitchSpeedFloat);
        return;
    }
    const bool red = isRedRole();
    const int yawSp = gSnapOnce && !red ? kYawSpeedSnap : (red ? kYawSpeedSlow : kYawSpeedNormal);
    const int pitchSp = gSnapOnce && !red ? kPitchSpeedSnap : (red ? kPitchSpeedSlow : kPitchSpeedNormal);
    if (gHomeUntilMs != 0 && static_cast<int32_t>(gHomeUntilMs - now) > 0) {
        if (gAvatar.isDrawing()) {
            gAvatar.setLeftGaze(0.0f, 0.0f);
            gAvatar.setRightGaze(0.0f, 0.0f);
        }
        moveHead(kYawNorth, kPitchFront, yawSp, pitchSp);
        return;
    }
    gSnapOnce = false;
    const int yaw = yawAngleFor(gDir, gAct, now, gActStartedMs);
    const int pitch = pitchAngleFor(gAct, gDir, now, gActStartedMs);
    moveHead(yaw, pitch, yawSp, pitchSp);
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
    snprintf(gDeviceName, sizeof(gDeviceName), "StackChanTcp-%02X%02X", mac[4], mac[5]);
}

void notifyJson(const char* json) {
    if (!gTx || !gLinked || json == nullptr || json[0] == '\0') {
        return;
    }
    if (gTx.getSubscribedCount() == 0) {
        return;
    }
    gTx.setValue(json);
    const BTStatus st = gTx.notify();
    if (!st) {
        Serial.printf("[tcp] notify fail %s\n", st.toString());
    } else {
        Serial.printf("[tcp] notify %s\n", json);
    }
}

const char* gravityNameFor(DirId dir) {
    switch (dir) {
        case DirId::North:
            return "up";
        case DirId::East:
            return "right";
        case DirId::West:
            return "left";
        case DirId::South:
            return "down";
    }
    return "down";
}

FaceId autoFaceFor(uint8_t idx) {
    switch (idx % 4) {
        case 0:
            return FaceId::Doubt;
        case 1:
            return FaceId::Happy;
        case 2:
            return FaceId::Neutral;
        default:
            return FaceId::Doubt;
    }
}

void applyAutoLook(uint32_t now, bool announce) {
    static const DirId kCycle[4] = {DirId::South, DirId::East, DirId::North, DirId::West};
    const DirId dir = kCycle[gAutoIdx % 4];
    const FaceId face = autoFaceFor(gAutoIdx);
    const ActId act = (dir == DirId::East || dir == DirId::West) ? ActId::Walk : ActId::Idle;
    PoseCommand cmd{};
    cmd.dir = dir;
    cmd.act = act;
    cmd.face = face;
    cmd.hasRole = false;
    cmd.hasSay = false;
    applyPose(cmd, now, false, true, false);
    if (announce) {
        char buf[48];
        snprintf(buf, sizeof(buf), "{\"evt\":\"grav\",\"dir\":\"%s\"}", gravityNameFor(dir));
        notifyJson(buf);
    }
}

void refreshAuto(uint32_t now) {
    if (!gAutoMode || gRole.load() != static_cast<uint8_t>(RoleId::Blue)) {
        return;
    }
    if (gTrembleMode) {
        // BH 震え中はオート重力切替を止める
        gLastCommandMs = now;
        return;
    }
    if (gAutoNextMs != 0 && static_cast<int32_t>(now - gAutoNextMs) < 0) {
        // Mac からの姿勢が止まってもタイムアウトしない
        gLastCommandMs = now;
        return;
    }
    applyAutoLook(now, true);
    gAutoIdx = static_cast<uint8_t>((gAutoIdx + 1) % 4);
    gAutoNextMs = now + kAutoIntervalMs;
}

void pollPet(uint32_t now) {
    if (!M5.Touch.isEnabled() || !gLinked) {
        return;
    }
    const auto& touch = M5.Touch.getDetail();
    if (!touch.wasPressed()) {
        return;
    }
    // ホームバー帯はホスト側ジェスチャに譲る
    if (touch.y >= kHomeBarBandTop) {
        return;
    }
    if (gLastPetMs != 0 && static_cast<int32_t>(now - gLastPetMs) < static_cast<int32_t>(kPetCooldownMs)) {
        return;
    }
    gLastPetMs = now;
    notifyJson("{\"evt\":\"pet\"}");
    applyFace(FaceId::Heart);
    if (gAvatar.isDrawing()) {
        gAvatar.setMouthOpenRatio(0.45f);
        gMouthLive = true;
    }
}

bool parseAutoCommand(const char* json, size_t /*length*/, bool* outOn) {
    if (strstr(json, "\"auto\":1") != nullptr || strstr(json, "\"auto\":true") != nullptr) {
        *outOn = true;
        return true;
    }
    if (strstr(json, "\"auto\":0") != nullptr || strstr(json, "\"auto\":false") != nullptr) {
        *outOn = false;
        return true;
    }
    return false;
}

// macOS Chrome は古い BLE アドレスを「壊れた既知デバイス」として一覧から外すことがある。
// salt を変えるとアドレスが変わり、スキャナに新規として出る（Forgot 相当）。
void bindBleAddress() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_BT);
    uint8_t rnd[6] = {};
    // LSB-first。rev を上げると Chrome に別機体として見える。
    const uint8_t salt[6] = {0x04, 'H', 'A', 'K', 'A', '2'};
    for (int i = 0; i < 6; ++i) {
        rnd[i] = mac[5 - i] ^ salt[i];
    }
    rnd[5] = static_cast<uint8_t>((rnd[5] & 0x3F) | 0xC0);
    const BTAddress addr(rnd, BTAddress::Random);
    if (!BLE.setOwnAddress(addr)) {
        Serial.println("[tcp] ble set address failed");
        return;
    }
    if (!BLE.setOwnAddressType(BTAddress::Random)) {
        Serial.println("[tcp] ble set address type failed");
        return;
    }
    Serial.printf("[tcp] ble addr %s\n", addr.toString().c_str());
}

void startBle() {
    if (!BLE.begin(gDeviceName)) {
        Serial.println("[tcp] ble begin failed");
        return;
    }
    bindBleAddress();
    BLE.setMTU(185);

    static const BLEUUID serviceUuid(kServiceUuid);
    static const BLEUUID writeUuid(kWriteUuid);
    static const BLEUUID notifyUuid(kNotifyUuid);
    BLEServer server = BLE.createServer();
    server.onConnect([](BLEServer&, const BLEConnInfo&) {
        {
            std::lock_guard<std::mutex> lock(gMu);
            gLinked = true;
        }
        Serial.println("[tcp] ble connected");
    });
    server.onDisconnect([](BLEServer&, const BLEConnInfo&, uint8_t) {
        {
            std::lock_guard<std::mutex> lock(gMu);
            gLinked = false;
            gStopRequested = true;
            gRxFresh = false;
        }
        gAutoMode = false;
        Serial.println("[tcp] ble disconnected");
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
    gTx = service.createCharacteristic(notifyUuid, BLEProperty::Read | BLEProperty::Notify,
                                       BLEPermission::ReadOpen);
    gTx.setValue("{}");

    if (!server.start()) {
        Serial.println("[tcp] ble server start failed");
        return;
    }
    BLEAdvertising advertising = BLE.getAdvertising();
    // Tank と同じく名前 + UUID + scan response。
    // macOS Chrome は UUID 付き広告の方が Devices に出しやすい。
    advertising.setName(gDeviceName);
    advertising.addServiceUUID(serviceUuid);
    advertising.setScanResponse(true);
    if (!BLE.startAdvertising()) {
        Serial.println("[tcp] ble advertise failed");
        return;
    }
    Serial.printf("[tcp] advertising %s\n", gDeviceName);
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

const char* AppTcp::name() const {
    return "tcp";
}

const char* AppTcp::label() const {
    return "stackchan-TCP";
}

void AppTcp::onOpen() {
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
    Serial.println("[tcp] ready");
}

void AppTcp::onRunning() {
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
        gAutoMode = false;
        applyIdle();
        Serial.println("[tcp] stop (disconnect)");
    } else if (rxFresh) {
        PoseCommand cmd{};
        RoleId role = RoleId::None;
        bool autoOn = false;
        if (parseAutoCommand(rx, rxLen, &autoOn)) {
            // 重力オートは Mac 側駆動。機体は正面リセットのみ。
            gAutoMode = false;
            gAutoNextMs = 0;
            gTrembleMode = false;
            gFloatMode = false;
            faceFront(now, true);
            Serial.println(autoOn ? "[tcp] auto faceFront (mac-driven)" : "[tcp] auto off faceFront");
            logged = true;
        } else if (parsePoseCommand(rx, rxLen, &cmd)) {
            const bool wantTremble =
                strstr(rx, "\"tremble\":1") != nullptr || strstr(rx, "\"tremble\":true") != nullptr;
            {
                const bool wantFloat =
                    strstr(rx, "\"float\":1") != nullptr || strstr(rx, "\"float\":true") != nullptr;
                const bool wantSnap =
                    strstr(rx, "\"snap\":1") != nullptr || strstr(rx, "\"snap\":true") != nullptr;
                const bool changed = !gHolding || cmd.dir != gDir || cmd.act != gAct ||
                                     cmd.face != gAppliedFace || wantFloat != gFloatMode ||
                                     wantTremble != gTrembleMode || wantSnap;
                applyPose(cmd, now, wantFloat, wantSnap, wantTremble);
                if (changed) {
                    Serial.printf("[tcp] dir=%s act=%s face=%u float=%d tremble=%d snap=%d yaw=%d\n",
                                  dirName(cmd.dir), actName(cmd.act), static_cast<unsigned>(cmd.face),
                                  wantFloat ? 1 : 0, wantTremble ? 1 : 0, wantSnap ? 1 : 0, gHeldYaw);
                }
                logged = true;
            }
        } else if (parseRoleAssignment(rx, rxLen, &role)) {
            applyRole(role);
            logged = true;
        }
        if (!logged) {
            Serial.printf("[tcp] reject %u bytes\n", static_cast<unsigned>(rxLen));
        }
    } else if (!gAutoMode && gHolding &&
               static_cast<uint32_t>(now - gLastCommandMs) > kCommandTimeoutMs) {
        applyIdle();
        Serial.println("[tcp] stop (timeout)");
    }

    pollPet(now);
    refreshAuto(now);
    refreshMotion(now);
    refreshMouth(now);
}

void AppTcp::onClose() {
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
    Serial.println("[tcp] closed");
}
