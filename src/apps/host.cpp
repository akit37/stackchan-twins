#include "app.h"
#include "home_bar.h"

#include <M5Unified.h>

#include <cstdlib>
#include <cstring>
#include <utility>
#include <vector>

namespace {

struct Slot {
    std::unique_ptr<App> app;
};

std::vector<Slot> gApps;
App* gFront = nullptr;
bool gSwipe = false;
int gSwipeX = 0;
int gSwipeY = 0;

bool frontIsHome() {
    return gFront != nullptr && std::strcmp(gFront->name(), "home") == 0;
}

enum class HomeGesture { None, Show, Hide, GoHome };

// 下端 20px から 50px 以上上へ滑らすと「ホーム」ボタンを出す。
// その離しではボタンを押したことにしない。ボタンをタッチすると戻る。
// ボタンの外をタッチするか、帯の上から下へ滑らすとボタンを消す。
HomeGesture takeHomeGesture() {
    if (!M5.Touch.isEnabled()) {
        return HomeGesture::None;
    }
    const auto& touch = M5.Touch.getDetail();
    const int height = M5.Display.height();
    if (touch.wasPressed()) {
        gSwipe = true;
        gSwipeX = touch.x;
        gSwipeY = touch.y;
    }
    if (!gSwipe || !touch.wasReleased()) {
        return HomeGesture::None;
    }
    gSwipe = false;
    const bool open = homeBarOpen();
    const int up = gSwipeY - touch.y;
    const int down = touch.y - gSwipeY;
    const int sideways = std::abs(touch.x - gSwipeX);
    if (!open) {
        if (gSwipeY >= height - 20 && up > 50 && up > sideways) {
            return HomeGesture::Show;
        }
        return HomeGesture::None;
    }
    if (gSwipeY >= kHomeBarBandTop && down > 40 && down > sideways) {
        return HomeGesture::Hide;
    }
    if (sideways < 24 && up < 24 && down < 24) {
        if (homeBarContains(touch.x, touch.y)) {
            return HomeGesture::GoHome;
        }
        return HomeGesture::Hide;
    }
    return HomeGesture::None;
}

}  // namespace

void installApp(std::unique_ptr<App> app) {
    if (!app) {
        return;
    }
    app->onCreate();
    gApps.push_back(Slot{std::move(app)});
}

void openApp(const char* name) {
    App* next = nullptr;
    for (const Slot& slot : gApps) {
        if (std::strcmp(slot.app->name(), name) == 0) {
            next = slot.app.get();
            break;
        }
    }
    if (next == nullptr) {
        Serial.printf("[home] unknown app %s\n", name == nullptr ? "" : name);
        return;
    }
    if (next == gFront) {
        return;
    }
    setHomeBarOpen(false);
    if (gFront != nullptr) {
        gFront->onClose();
        gFront = nullptr;
    }
    // アプリの DMA 転送が残っていると、この後のホーム描画が消える。
    M5.Display.waitDMA();
    gSwipe = false;
    gFront = next;
    gFront->onOpen();
    Serial.printf("[home] open %s\n", gFront->name());
}

void updateApps() {
    if (gFront == nullptr) {
        return;
    }
    if (!frontIsHome()) {
        switch (takeHomeGesture()) {
            case HomeGesture::Show:
                setHomeBarOpen(true);
                break;
            case HomeGesture::Hide:
                setHomeBarOpen(false);
                break;
            case HomeGesture::GoHome:
                openApp("home");
                return;
            case HomeGesture::None:
                break;
        }
    }
    gFront->onRunning();
}

int appCount() {
    return static_cast<int>(gApps.size());
}

App* appAt(int index) {
    if (index < 0 || index >= appCount()) {
        return nullptr;
    }
    return gApps[static_cast<size_t>(index)].app.get();
}
