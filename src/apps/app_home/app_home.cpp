#include "app_home.h"

#include <M5Unified.h>

#include <cstdlib>
#include <cstring>

namespace {

constexpr int kPages = 8;

App* gPages[kPages];
int gPageCount = 0;
int gPage = 0;
bool gDrag = false;
int gDragX = 0;
int gDragY = 0;
// 顔の描画タスクが終えた直後は、1 フレームだけ画面が負けることがある。
int gRepaint = 0;

void collect() {
    gPageCount = 0;
    for (int i = 0; i < appCount() && gPageCount < kPages; ++i) {
        App* app = appAt(i);
        if (app == nullptr || std::strcmp(app->name(), "home") == 0) {
            continue;
        }
        gPages[gPageCount] = app;
        ++gPageCount;
    }
    if (gPageCount == 0) {
        gPage = 0;
    } else if (gPage >= gPageCount) {
        gPage = gPageCount - 1;
    }
}

template <typename Display>
void drawLabel(Display& display, const char* label, int center, int y) {
    const int limit = display.width() - 8;
    display.setFont(&fonts::lgfxJapanGothic_28);
    if (display.textWidth(label) > limit) {
        display.setFont(&fonts::lgfxJapanGothic_24);
    }
    if (display.textWidth(label) > limit) {
        display.setFont(&fonts::lgfxJapanGothic_20);
    }
    display.setTextDatum(textdatum_t::middle_center);
    display.setTextColor(display.color888(0xd5, 0xe3, 0x6a));
    display.drawString(label, center, y);
}

void draw() {
    collect();
    auto& display = M5.Display;
    const int width = display.width();
    const int center = width / 2;
    display.fillScreen(display.color888(0x14, 0x16, 0x0f));

    if (gPageCount == 0) {
        return;
    }

    // 公式ランチャーと同じく、大きい絵と名前だけ。見出しは出さない。
    constexpr int kLabelY = 198;
    constexpr int kDotsY = 228;
    constexpr int kBandTop = 2;
    constexpr int kBandBottom = kLabelY - 22;

    App* app = gPages[gPage];
    const AppIcon* icon = app->icon();
    if (icon != nullptr && icon->pixels != nullptr && icon->width > 0 && icon->height > 0) {
        const int x = center - icon->width / 2;
        int y = kBandTop + (kBandBottom - kBandTop - icon->height) / 2;
        if (y < 0) {
            y = 0;
        }
        // 配列は RGB565。省略すると LovyanGFX はバイト反転済みとして読む。
        const bool swap = display.getSwapBytes();
        display.setSwapBytes(true);
        display.pushImage(x, y, icon->width, icon->height, icon->pixels);
        display.setSwapBytes(swap);
    } else {
        const int cy = (kBandTop + kBandBottom) / 2;
        display.fillCircle(center, cy, 52, display.color888(0x22, 0x26, 0x1a));
        display.drawCircle(center, cy, 52, display.color888(0xd5, 0xe3, 0x6a));
    }

    drawLabel(display, app->label(), center, kLabelY);

    const int gap = 16;
    const int origin = center - (gPageCount - 1) * gap / 2;
    for (int i = 0; i < gPageCount; ++i) {
        const int radius = i == gPage ? 4 : 2;
        const uint16_t color = i == gPage ? display.color888(0xd5, 0xe3, 0x6a)
                                          : display.color888(0x6a, 0x6e, 0x5c);
        display.fillCircle(origin + i * gap, kDotsY, radius, color);
    }
}

}  // namespace

const char* AppHome::name() const {
    return "home";
}

const char* AppHome::label() const {
    return "ホーム";
}

void AppHome::onOpen() {
    gDrag = false;
    gRepaint = 4;
    draw();
    Serial.println("[home] ready");
}

void AppHome::onRunning() {
    if (gRepaint > 0) {
        --gRepaint;
        draw();
    }
    if (!M5.Touch.isEnabled()) {
        return;
    }
    const auto& touch = M5.Touch.getDetail();
    if (touch.wasPressed()) {
        gDrag = true;
        gDragX = touch.x;
        gDragY = touch.y;
    }
    if (!gDrag || !touch.wasReleased()) {
        return;
    }
    gDrag = false;
    if (gPageCount == 0) {
        return;
    }
    const int dx = touch.x - gDragX;
    const int dy = touch.y - gDragY;
    if (std::abs(dx) > 40 && std::abs(dx) > std::abs(dy)) {
        if (dx < 0 && gPage + 1 < gPageCount) {
            ++gPage;
        } else if (dx > 0 && gPage > 0) {
            --gPage;
        }
        draw();
        return;
    }
    if (std::abs(dx) < 24 && std::abs(dy) < 24) {
        openApp(gPages[gPage]->name());
    }
}
