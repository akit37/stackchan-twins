#pragma once

#include <stddef.h>
#include <stdint.h>

// HAKAlien。Web Bluetooth の JSON。
// {"role":"blue","dir":"n","act":"idle","face":"neutral"}
// 副使の台詞があるときだけ say と n を足す。n は 1..999 で、台詞が変わるたびに増える。
// {"role":"red","dir":"e","act":"dig","face":"doubt","say":"穴を掘ります","n":3}
// 接続直後の {"role":"blue"} は、おでこの表示だけを変える。
//
// ヨー 0 を正面。正のヨーは反時計回り（北を向いたときの左＝西）。
// ピッチはサーボ可動 0..90°。待機は上 45°なので、そこから ±45° で下=0°・上=90°。
// act: idle dig fill walk cheer roll bow nod nod2
// face: neutral happy angry sad doubt sleepy heart dizzy

enum class DirId : uint8_t { North = 0, East = 1, West = 2, South = 3 };
enum class ActId : uint8_t {
    Idle = 0,
    Dig = 1,
    Fill = 2,
    Walk = 3,
    Cheer = 4,
    Roll = 5,
    Bow = 6,
    Nod = 7,
    Nod2 = 8
};
enum class FaceId : uint8_t {
    Neutral = 0,
    Happy = 1,
    Angry = 2,
    Sad = 3,
    Doubt = 4,
    Sleepy = 5,
    Heart = 6,
    Dizzy = 7
};
enum class RoleId : uint8_t { None = 0, Blue = 1, Red = 2 };

constexpr int kYawNorth = 0;
constexpr int kYawEast = -450;   // 右 45°
constexpr int kYawWest = 450;    // 左 45°
constexpr int kYawSouth = 0;
constexpr int kPitchFront = 450;     // 接続・待機: 上 45°（可動 0..90 内で下に振れる）
constexpr int kPitchRest = 450;      // 同上
constexpr int kPitchNsDelta = 450;   // 待機から ±45° → 上90° / 下0°
constexpr int kPitchNod = 700;       // 掘る／埋めるの上
constexpr int kPitchBow = 0;         // うなだれ（可動下限）
constexpr int kPitchRollLow = 50;    // ロールの下端
constexpr uint32_t kNodHalfMs = 160;
constexpr uint32_t kCheerStepMs = 220;
constexpr uint32_t kRollMs = 1200;  // やられ: 左右へ素早く振る（位置モード）
constexpr uint32_t kHomeMs = 280;   // 向き変更・演出切替の前に初期姿勢へ戻す
constexpr uint32_t kNodOnceMs = 720;    // 深い「うん」1回（埋め成功）
constexpr uint32_t kNodTwiceMs = 1440;  // 「うんうん」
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

// 0.1° 単位。東は右 45°、西は左 45°、北と南はヨー正面。cheer / roll は左右に振る。
int yawAngleFor(DirId dir, ActId act, uint32_t nowMs, uint32_t actStartedMs);

// dig/fill は正面↔上。idle/walk は北=+45°・南=-45°・東西=正面。roll は上下も振る。
int pitchAngleFor(ActId act, DirId dir, uint32_t nowMs, uint32_t actStartedMs);
