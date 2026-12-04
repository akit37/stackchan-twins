#pragma once

#include <stdint.h>

#include <memory>

// RGB565。未設定のあいだ icon() は nullptr を返し、ホームは円を描く。
struct AppIcon {
    const uint16_t* pixels;
    int width;
    int height;
};

// 前面は 1 つのアプリ。公式ファームと同じく、フォルダを足して installApp する。
// onCreate はインストール時、onOpen / onRunning / onClose は前面にいるあいだ。
class App {
public:
    virtual ~App() = default;

    virtual const char* name() const = 0;
    virtual const char* label() const { return name(); }
    virtual const AppIcon* icon() const { return nullptr; }
    virtual void onCreate() {}
    virtual void onOpen() {}
    virtual void onRunning() {}
    virtual void onClose() {}
};

void installApp(std::unique_ptr<App> app);
void openApp(const char* name);
void updateApps();
int appCount();
App* appAt(int index);
