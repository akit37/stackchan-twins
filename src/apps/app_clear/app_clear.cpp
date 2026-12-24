// 接続を解除
//
// ホームから開くと、残っている Bluetooth の接続と広告を止める。
// サーボ原点 (NVS 名前空間 servo) と、Tank が残したヨー制限は消さない。

#include "app_clear.h"

#include <M5Unified.h>

#include "../ble_link.h"
#include "../home_bar.h"

namespace {

M5Canvas gCanvas(&M5.Display);
bool gCanvasReady = false;
bool gShownBar = false;
bool gTouch = false;

void draw() {
    if (!gCanvasReady) {
        gCanvas.setColorDepth(16);
        gCanvasReady = gCanvas.createSprite(M5.Display.width(), M5.Display.height());
    }
    if (!gCanvasReady) {
        return;
    }
    const uint16_t bg = lgfx::color565(0x14, 0x16, 0x0f);
    const uint16_t ink = lgfx::color565(0xf4, 0xf2, 0xe8);
    const uint16_t muted = lgfx::color565(0xb4, 0xb6, 0xa4);
    gCanvas.fillSprite(bg);
    gCanvas.setTextWrap(false);
    gCanvas.setFont(&fonts::lgfxJapanGothic_16);
    gCanvas.setTextColor(ink);
    gCanvas.setTextDatum(lgfx::v1::textdatum::top_center);
    gCanvas.drawString("接続を解除", 160, 28);
    gCanvas.setTextColor(muted);
    gCanvas.drawString("Bluetooth を止めました", 160, 78);
    gCanvas.drawString("サーボの原点は残しています", 160, 108);
    gCanvas.drawString("画面をタッチするともう一度止めます", 160, 138);
    gCanvas.drawString("下から上へ滑らすとホームへ戻ります", 160, 168);
    drawHomeBar(&gCanvas, ink);
    gCanvas.pushSprite(0, 0);
    gShownBar = homeBarOpen();
}

}  // namespace

const char* AppClear::name() const {
    return "clear";
}

const char* AppClear::label() const {
    return "接続を解除";
}

void AppClear::onOpen() {
    bleLinkStop();
    gTouch = false;
    draw();
    Serial.println("[clear] ble stopped, servo nvs kept");
}

void AppClear::onRunning() {
    if (homeBarOpen() != gShownBar) {
        draw();
    }
    if (!M5.Touch.isEnabled()) {
        return;
    }
    const auto& touch = M5.Touch.getDetail();
    if (touch.wasPressed()) {
        gTouch = true;
    }
    if (!gTouch || !touch.wasReleased()) {
        return;
    }
    gTouch = false;
    if (homeBarOpen()) {
        return;
    }
    bleLinkStop();
    draw();
    Serial.println("[clear] ble stopped again");
}

void AppClear::onClose() {
    bleLinkStop();
    if (gCanvasReady) {
        gCanvas.deleteSprite();
        gCanvasReady = false;
    }
    Serial.println("[clear] closed");
}
