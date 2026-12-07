// StackChan Dual Tank
//
// 2 台を向かい合わせに置いた M5Stack 製品版スタックチャン (K151 / CoreS3) 用。
// 左右の輪は、各機のヨーサーボを連続回転させて回す。ピッチは 0° を保つ。
// Web Bluetooth から {"yaw_speed": 0.3, "face": "normal"} を受け取る。
//
// ヨーは連続回転だけにする。Motion.stop() / goHome() / moveX() / moveYaw() は
// 原点の角度まで戻そうとするので使わない。動かすときは rotateX、止めるときはトルクを切る。
// トルクを入れたまま rotateX(0) やピッチ 0° を繰り返すと、原点が端にある機体は鳴り続ける。
// NVS のサーボ原点 (名前空間 servo) は読みも消しもしない。BSP の初期化が参照するだけ。

#include <Arduino.h>
#include <Avatar.h>
#include <BLE.h>
#include <M5StackChan.h>
#include <esp_mac.h>

#include <atomic>
#include <cmath>
#include <cstring>
#include <mutex>

#include "app_tank.h"
#include "command.h"
#include "side_label.h"

#include "../home_bar.h"

namespace {

constexpr char kServiceUuid[] = "e2e5e5e0-1234-5678-1234-56789abcdef0";
constexpr char kWriteUuid[] = "e2e5e5e1-1234-5678-1234-56789abcdef0";
constexpr uint32_t kCommandTimeoutMs = 800;
constexpr uint32_t kYawRefreshMs = 250;
constexpr uint32_t kPitchRefreshMs = 1500;
constexpr int kPitchHoldSpeed = 400;
constexpr int kLookOffsetPx = 7;
constexpr float kDizzyMouth = 0.35f;
constexpr size_t kRxCap = 256;

std::mutex gMu;
char gRx[kRxCap + 1];
size_t gRxLen = 0;
uint32_t gRxAtMs = 0;
bool gRxFresh = false;
bool gStopRequested = false;
bool gLinked = false;

std::atomic<uint8_t> gFaceMode{static_cast<uint8_t>(FaceId::Normal)};
std::atomic<uint16_t> gDizzyPhase{0};
std::atomic<uint8_t> gSide{static_cast<uint8_t>(SideId::None)};
char gDeviceName[24] = "StackChanTank-????";

m5avatar::Avatar gAvatar;
FaceId gAppliedFace = FaceId::Normal;
int gAppliedVelocity = 0;
bool gHolding = false;
uint32_t gLastCommandMs = 0;
uint32_t gLastYawMs = 0;
uint32_t gLastPitchMs = 0;

uint16_t inkOf(m5avatar::DrawContext* ctx) {
    if (ctx->getColorDepth() == 1) {
        return 1;
    }
    return ctx->getColorPalette()->get(COLOR_PRIMARY);
}

void drawChrome(M5Canvas* spi, m5avatar::DrawContext* ctx) {
    const uint16_t ink = inkOf(ctx);
    spi->setTextSize(1);
    spi->setFont(&lgfx::fonts::Font2);
    spi->setTextColor(ink);
    spi->setTextDatum(lgfx::v1::textdatum::TL_DATUM);
    spi->setTextWrap(false);
    spi->drawString(gDeviceName, 4, 220);

    const uint8_t side = gSide.load();
    const uint8_t* bits = nullptr;
    int width = 0;
    int height = 0;
    if (side == static_cast<uint8_t>(SideId::Left)) {
        bits = kPortLabelBits;
        width = kPortLabelW;
        height = kPortLabelH;
    } else if (side == static_cast<uint8_t>(SideId::Right)) {
        bits = kStarboardLabelBits;
        width = kStarboardLabelW;
        height = kStarboardLabelH;
    }
    if (bits != nullptr) {
        spi->drawXBitmap((320 - width) / 2, 10, bits, width, height, ink);
    }
    drawHomeBar(spi, ink);
}

void applySide(SideId side) {
    const uint8_t next = static_cast<uint8_t>(side);
    if (gSide.exchange(next) == next) {
        return;
    }
    const char* label = "none";
    if (side == SideId::Left) {
        label = "left";
    } else if (side == SideId::Right) {
        label = "right";
    }
    Serial.printf("[tank] side=%s\n", label);
}

class TankEye : public m5avatar::Drawable {
public:
    explicit TankEye(bool isLeft) : isLeft_(isLeft) {}

    void draw(M5Canvas* spi, m5avatar::BoundingRect rect, m5avatar::DrawContext* ctx) override {
        if (isLeft_) {
            drawChrome(spi, ctx);
        }
        const int cx = rect.getCenterX();
        const int cy = rect.getCenterY();
        const uint16_t ink = inkOf(ctx);
        const float open = isLeft_ ? ctx->getLeftEyeOpenRatio() : ctx->getRightEyeOpenRatio();
        const auto face = static_cast<FaceId>(gFaceMode.load());

        if (face != FaceId::Dizzy && open <= 0.05f) {
            spi->fillRect(cx - 8, cy - 2, 16, 4, ink);
            return;
        }
        if (face == FaceId::Dizzy) {
            drawSpiral(spi, cx, cy, ink);
            return;
        }
        const int dx = face == FaceId::Look ? kLookOffsetPx : 0;
        spi->fillCircle(cx + dx, cy, 8, ink);
    }

private:
    bool isLeft_;

    static void drawSpiral(M5Canvas* spi, int cx, int cy, uint16_t ink) {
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
};

void writeYaw(int velocity) {
    M5StackChan.Motion.setTorqueEnabled(true);
    M5StackChan.Motion.rotateX(velocity);
    gLastYawMs = millis();
}

void releaseTorque() {
    // 出力 0 のあとで切る。トルクが残っても回転指令は残さない。
    M5StackChan.Motion.rotateX(0);
    M5StackChan.Motion.setTorqueEnabled(false);
}

void holdPitch() {
    M5StackChan.Motion.movePitch(0, kPitchHoldSpeed);
    gLastPitchMs = millis();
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
        gAvatar.setExpression(m5avatar::Expression::Doubt);
        return;
    }
    gAvatar.setIsAutoBlink(true);
    gAvatar.setEyeOpenRatio(1.0f);
    gAvatar.setMouthOpenRatio(0.0f);
    gAvatar.setExpression(m5avatar::Expression::Neutral);
}

void applyIdle() {
    gHolding = false;
    gAppliedVelocity = 0;
    releaseTorque();
    applyFace(FaceId::Normal);
}

void applyCommand(const DriveCommand& cmd, uint32_t atMs) {
    gHolding = true;
    gLastCommandMs = atMs;
    gAppliedVelocity = yawSpeedToVelocity(cmd.yawSpeed);
    writeYaw(gAppliedVelocity);
    applyFace(cmd.face);
    holdPitch();
}

void installEyes() {
    m5avatar::Face* face = gAvatar.getFace();
    delete face->getLeftEye();
    delete face->getRightEye();
    face->setLeftEye(new TankEye(true));
    face->setRightEye(new TankEye(false));
}

void loadDeviceName() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_BT);
    snprintf(gDeviceName, sizeof(gDeviceName), "StackChanTank-%02X%02X", mac[4], mac[5]);
}

void bindBleAddress() {
    uint8_t mac[6] = {};
    esp_read_mac(mac, ESP_MAC_BT);
    uint8_t rnd[6] = {};
    const uint8_t salt[6] = {0x01, '1', 'K', 'N', 'A', 'T'};
    for (int i = 0; i < 6; ++i) {
        rnd[i] = mac[5 - i] ^ salt[i];
    }
    rnd[5] = static_cast<uint8_t>((rnd[5] & 0x3F) | 0xC0);
    const BTAddress addr(rnd, BTAddress::Random);
    if (!BLE.setOwnAddress(addr)) {
        Serial.println("[tank] ble set address failed");
        return;
    }
    if (!BLE.setOwnAddressType(BTAddress::Random)) {
        Serial.println("[tank] ble set address type failed");
        return;
    }
    Serial.printf("[tank] ble addr %s\n", addr.toString().c_str());
}

void startBle() {
    // Arduino-ESP32 4 の BLE は BLEDevice ではなく BLE シングルトン。
    if (!BLE.begin(gDeviceName)) {
        Serial.println("[tank] ble begin failed");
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
        Serial.println("[tank] ble connected");
    });
    server.onDisconnect([](BLEServer&, const BLEConnInfo&, uint8_t) {
        {
            std::lock_guard<std::mutex> lock(gMu);
            gLinked = false;
            gStopRequested = true;
            gRxFresh = false;
        }
        Serial.println("[tank] ble disconnected");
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
        if (!gLinked) {
            return;
        }
        memcpy(gRx, value.c_str(), n);
        gRx[n] = '\0';
        gRxLen = n;
        gRxAtMs = millis();
        gRxFresh = true;
    });

    if (!server.start()) {
        Serial.println("[tank] ble server start failed");
        return;
    }
    BLEAdvertising advertising = BLE.getAdvertising();
    advertising.setName(gDeviceName);
    advertising.addServiceUUID(serviceUuid);
    advertising.setScanResponse(true);
    if (!BLE.startAdvertising()) {
        Serial.println("[tank] ble advertise failed");
        return;
    }
    Serial.printf("[tank] advertising %s\n", gDeviceName);
}

}  // namespace

const char* AppTank::name() const {
    return "tank";
}

const char* AppTank::label() const {
    return "stackchan-DualTank";
}

void AppTank::onOpen() {
    releaseTorque();
    loadDeviceName();
    installEyes();
    gAvatar.start();
    applyFace(FaceId::Normal);
    startBle();
    Serial.println("[tank] ready");
}

void AppTank::onRunning() {
    const uint32_t now = millis();

    bool stopRequested = false;
    bool rxFresh = false;
    char rx[kRxCap + 1];
    size_t rxLen = 0;
    uint32_t rxAt = 0;
    {
        std::lock_guard<std::mutex> lock(gMu);
        stopRequested = gStopRequested;
        gStopRequested = false;
        if (gRxFresh) {
            rxFresh = true;
            rxLen = gRxLen;
            memcpy(rx, gRx, rxLen);
            rx[rxLen] = '\0';
            rxAt = gRxAtMs;
            gRxFresh = false;
        }
    }

    if (stopRequested) {
        applySide(SideId::None);
        applyIdle();
        Serial.println("[tank] stop (disconnect)");
    } else if (rxFresh) {
        DriveCommand cmd{};
        SideId side = SideId::None;
        if (parseDriveCommand(rx, rxLen, &cmd)) {
            applyCommand(cmd, rxAt);
            if (cmd.hasSide) {
                applySide(cmd.side);
            }
            Serial.printf("[tank] yaw_m=%d vel=%d face=%u\n", static_cast<int>(lroundf(cmd.yawSpeed * 1000.0f)),
                          gAppliedVelocity, static_cast<unsigned>(cmd.face));
        } else if (parseSideAssignment(rx, rxLen, &side)) {
            applySide(side);
        } else {
            Serial.printf("[tank] reject %u bytes\n", static_cast<unsigned>(rxLen));
        }
    } else if (gHolding && static_cast<uint32_t>(now - gLastCommandMs) > kCommandTimeoutMs) {
        applyIdle();
        Serial.println("[tank] stop (timeout)");
    }

    if (gFaceMode.load() == static_cast<uint8_t>(FaceId::Dizzy)) {
        gDizzyPhase.store(static_cast<uint16_t>(gDizzyPhase.load() + 10));
    }

    if (gHolding && static_cast<uint32_t>(now - gLastYawMs) >= kYawRefreshMs) {
        writeYaw(gAppliedVelocity);
    }
    if (gHolding && static_cast<uint32_t>(now - gLastPitchMs) >= kPitchRefreshMs) {
        holdPitch();
    }
}

void AppTank::onClose() {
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
    applySide(SideId::None);
    applyIdle();
    if (BLE) {
        BLE.end();
    }
    Serial.println("[tank] closed");
}
