#pragma once

#include <stddef.h>
#include <stdint.h>

// HAKAlien。Web Bluetooth の JSON。
// {"role":"blue","dir":"n","act":"idle","face":"neutral"}
// 副使の台詞があるときだけ say と n を足す。n は 1..999 で、台詞が変わるたびに増える。
// {"role":"red","dir":"e","act":"dig","face":"doubt","say":"穴を掘ります","n":3}
// 接続直後の {"role":"blue"} は、おでこの表示だけを変える。
//
// 正面（ヨー 0）を北とする。正のヨーは反時計回りで、北を向いたときの左、つまり西。
// 画面が見える範囲に収める。左右は 45°。前後はどちらも正面（ヨー 0）。
// 掘る・埋めるあいだ、ピッチは 0（正面）と約 28° 上を交互に向く。

enum class DirId : uint8_t { North = 0, East = 1, West = 2, South = 3 };
enum class ActId : uint8_t { Idle = 0, Dig = 1, Fill = 2 };
enum class FaceId : uint8_t { Neutral = 0, Happy = 1, Angry = 2, Sad = 3, Doubt = 4, Sleepy = 5 };
enum class RoleId : uint8_t { None = 0, Blue = 1, Red = 2 };

constexpr int kYawNorth = 0;
constexpr int kYawEast = -450;
constexpr int kYawWest = 450;
constexpr int kYawSouth = 0;
constexpr int kPitchRest = 0;
constexpr int kPitchNod = 280;
constexpr uint32_t kNodHalfMs = 160;
constexpr size_t kSayCap = 60;

struct PoseCommand {
    DirId dir;
    ActId act;
    FaceId face;
    bool hasRole;
    RoleId role;
    bool hasSay;
    uint16_t sayN;
    char say[kSayCap + 1];
};

// 姿勢コマンドなら true。欠落・範囲外は false で、out は変えない。
bool parsePoseCommand(const char* json, size_t length, PoseCommand* out);

// {"role":"blue"} か {"role":"red"}。姿勢のフィールドが含まれるものは false。
bool parseRoleAssignment(const char* json, size_t length, RoleId* out);

// 0.1° 単位。東は右 45°、西は左 45°、北と南は正面。
int yawAngleFor(DirId dir);

// 掘る・埋めるは 160ms ごとに正面と上を往復する。待機は正面。
int pitchAngleFor(ActId act, uint32_t nowMs);
