#pragma once

#include "../app.h"

// 2 台を向かい合わせに置いたときの連続回転。Web は /tank/。
class AppTank : public App {
public:
    const char* name() const override;
    const char* label() const override;
    const AppIcon* icon() const override;

    void onOpen() override;
    void onRunning() override;
    void onClose() override;
};
