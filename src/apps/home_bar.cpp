#include "home_bar.h"

#include <atomic>

namespace {

std::atomic<bool> gOpen{false};

}  // namespace

bool homeBarOpen() {
    return gOpen.load();
}

void setHomeBarOpen(bool open) {
    gOpen.store(open);
}

bool homeBarContains(int x, int y) {
    return x >= kHomeBarX && x < kHomeBarX + kHomeBarW && y >= kHomeBarY && y < kHomeBarY + kHomeBarH;
}

void drawHomeBar(M5Canvas* canvas, uint16_t ink) {
    if (canvas == nullptr || !gOpen.load()) {
        return;
    }
    const uint16_t label = 0;
    canvas->fillRoundRect(kHomeBarX, kHomeBarY, kHomeBarW, kHomeBarH, 8, ink);
    canvas->setTextSize(1);
    canvas->setFont(&fonts::lgfxJapanGothic_16);
    canvas->setTextColor(label);
    canvas->setTextDatum(lgfx::v1::textdatum::middle_center);
    canvas->setTextWrap(false);
    canvas->drawString("ホーム", kHomeBarX + kHomeBarW / 2, kHomeBarY + kHomeBarH / 2);
}
