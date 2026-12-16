#pragma once

#include "../app.h"

// HAKAlien 由来の Twin 制御。TCP ハッカソン用。Web は /tcp/。
class AppTcp : public App {
public:
    const char* name() const override;
    const char* label() const override;
    const AppIcon* icon() const override;

    void onOpen() override;
    void onRunning() override;
    void onClose() override;
};
