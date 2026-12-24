#pragma once

#include <stdint.h>

// アプリを切り替えるたびに BLE を一度止め、このアプリ専用の名前とアドレスで開き直す。
// この core ではアドレスは begin のあとで渡す。実際のアドレスが一致しなければ広告しない。
// 前のアプリのスタックが残ると、名前とサービスが混ざる。NVS は触らない。

void bleLinkStop();
bool bleLinkBegin(const char* name, const uint8_t salt[6], const char* tag);
