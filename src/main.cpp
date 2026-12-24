// StackChan Twins
//
// 起動時はホーム。左右に滑らしてアプリを選び、タッチすると開く。
// アプリの中で下端から上へ滑らすと「ホーム」ボタンが出る。それをタッチすると戻る。
// 次のアプリは src/apps/app_<名前>/ を足し、ここへ installApp を 1 行足す。
//
// Tank のヨーは連続回転だけにする。HAKAlien は moveYaw / movePitch で首の角度を使う。
// Tank は Motion.stop() / goHome() / moveX() / moveYaw() を使わない。
// NVS のサーボ原点 (名前空間 servo) は読みも消しもしない。BSP の初期化が参照するだけ。

#include <Arduino.h>
#include <M5StackChan.h>

#include <memory>

#include "apps/app.h"
#include "apps/app_clear/app_clear.h"
#include "apps/app_hakalien/app_hakalien.h"
#include "apps/app_home/app_home.h"
#include "apps/app_tank/app_tank.h"
#include "apps/app_tcp/app_tcp.h"

void setup() {
    M5StackChan.begin();
    M5.Display.setBrightness(120);
    Serial.begin(115200);

    M5StackChan.Motion.setAutoTorqueReleaseEnabled(false);

    installApp(std::make_unique<AppHome>());
    installApp(std::make_unique<AppTank>());
    installApp(std::make_unique<AppHakalien>());
    installApp(std::make_unique<AppTcp>());
    installApp(std::make_unique<AppClear>());
    openApp("home");
}

void loop() {
    M5StackChan.update();
    updateApps();
    delay(10);
}
