#pragma once

#include "../app.h"

// Bluetooth の接続と広告を止める。サーボ原点の NVS は消さない。
class AppClear : public App {
public:
    const char* name() const override;
    const char* label() const override;

    void onOpen() override;
    void onRunning() override;
    void onClose() override;
};
