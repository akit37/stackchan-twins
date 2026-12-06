#pragma once

#include "../app.h"

// 検非違使と副使。2 台の首で向きと、掘る・埋めるを出す。Web は /hakalien/。
class AppHakalien : public App {
public:
    const char* name() const override;
    const char* label() const override;
    const AppIcon* icon() const override;

    void onOpen() override;
    void onRunning() override;
    void onClose() override;
};
