#pragma once

#include "../app.h"

// 起動時の画面。左右に滑らしてアプリを選び、タッチで開く。
class AppHome : public App {
public:
    const char* name() const override;
    const char* label() const override;

    void onOpen() override;
    void onRunning() override;
};
