#pragma once

#include <stddef.h>
#include <stdint.h>

// Web Bluetooth から届く JSON コマンド。
// {"yaw_speed": 0.3, "face": "normal"}
// yaw_speed は -1.0〜1.0。face は normal / look / dizzy。
// 省略できる side は left / right。接続直後の {"side":"left"} は舷の表示だけを変える。

enum class FaceId : uint8_t { Normal = 0, Look = 1, Dizzy = 2 };

enum class SideId : uint8_t { None = 0, Left = 1, Right = 2 };

struct DriveCommand {
    float yawSpeed;
    FaceId face;
    bool hasSide;
    SideId side;
};

// 有効なコマンドなら true。範囲外・欠落・不明な顔は false で、out は変えない。
bool parseDriveCommand(const char* json, size_t length, DriveCommand* out);

// {"side":"left"} か {"side":"right"}。速度や顔が含まれるものは false。
bool parseSideAssignment(const char* json, size_t length, SideId* out);

// yaw_speed (-1〜1) を StackChan-BSP の rotateX 速度 (-1000〜1000) に変換する。
// 0 は 0 のまま。角度には変換しない。
int yawSpeedToVelocity(float yawSpeed);
