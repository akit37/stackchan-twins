#pragma once

#include <M5GFX.h>

#include <stdint.h>

// 画面 320x240 の下端。アバターが毎フレーム全面を描き直すので、
// ボタンは各アプリの顔の描画から drawHomeBar する。
// タッチの判定はメインループ、表示の有無はアバターのタスクから読む。
constexpr int kHomeBarX = 90;
constexpr int kHomeBarY = 192;
constexpr int kHomeBarW = 140;
constexpr int kHomeBarH = 40;
constexpr int kHomeBarBandTop = 184;

bool homeBarOpen();
void setHomeBarOpen(bool open);
bool homeBarContains(int x, int y);
void drawHomeBar(M5Canvas* canvas, uint16_t ink);
