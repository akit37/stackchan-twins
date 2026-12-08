#include "command.h"

#include <cstdint>
#include <cstring>

namespace {

bool isSpace(char c) {
    return c == ' ' || c == '\t' || c == '\r' || c == '\n';
}

const char* skipSpace(const char* p, const char* end) {
    while (p < end && isSpace(*p)) {
        ++p;
    }
    return p;
}

bool parseNumber(const char*& p, const char* end, int* out) {
    if (p >= end || *p < '0' || *p > '9') {
        return false;
    }
    int value = 0;
    while (p < end && *p >= '0' && *p <= '9') {
        const int digit = *p - '0';
        if (value > (100000 - digit) / 10) {
            return false;
        }
        value = value * 10 + digit;
        ++p;
    }
    if (p < end && (*p == '.' || *p == 'e' || *p == 'E')) {
        return false;
    }
    *out = value;
    return true;
}

bool parseString(const char*& p, const char* end, char* dest, size_t destCap) {
    if (p >= end || *p != '"') {
        return false;
    }
    ++p;
    size_t n = 0;
    while (p < end && *p != '"') {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 0x20 || c == '\\') {
            return false;
        }
        if (n + 1 >= destCap) {
            return false;
        }
        dest[n++] = *p++;
    }
    if (p >= end || *p != '"') {
        return false;
    }
    ++p;
    dest[n] = '\0';
    return true;
}

bool skipString(const char*& p, const char* end) {
    if (p >= end || *p != '"') {
        return false;
    }
    ++p;
    while (p < end && *p != '"') {
        const unsigned char c = static_cast<unsigned char>(*p);
        if (c < 0x20 || c == '\\') {
            return false;
        }
        ++p;
    }
    if (p >= end || *p != '"') {
        return false;
    }
    ++p;
    return true;
}

bool skipValue(const char*& p, const char* end) {
    if (p >= end) {
        return false;
    }
    if (*p == '"') {
        return skipString(p, end);
    }
    int ignored = 0;
    if (*p >= '0' && *p <= '9') {
        return parseNumber(p, end, &ignored);
    }
    if (end - p >= 4 && memcmp(p, "true", 4) == 0) {
        p += 4;
        return true;
    }
    if (end - p >= 5 && memcmp(p, "false", 5) == 0) {
        p += 5;
        return true;
    }
    if (end - p >= 4 && memcmp(p, "null", 4) == 0) {
        p += 4;
        return true;
    }
    return false;
}

bool roleFromName(const char* name, RoleId* role) {
    if (strcmp(name, "blue") == 0) {
        *role = RoleId::Blue;
        return true;
    }
    if (strcmp(name, "red") == 0) {
        *role = RoleId::Red;
        return true;
    }
    return false;
}

bool dirFromName(const char* name, DirId* dir) {
    if (strcmp(name, "n") == 0) {
        *dir = DirId::North;
        return true;
    }
    if (strcmp(name, "e") == 0) {
        *dir = DirId::East;
        return true;
    }
    if (strcmp(name, "w") == 0) {
        *dir = DirId::West;
        return true;
    }
    if (strcmp(name, "s") == 0) {
        *dir = DirId::South;
        return true;
    }
    return false;
}

bool actFromName(const char* name, ActId* act) {
    if (strcmp(name, "idle") == 0) {
        *act = ActId::Idle;
        return true;
    }
    if (strcmp(name, "dig") == 0) {
        *act = ActId::Dig;
        return true;
    }
    if (strcmp(name, "fill") == 0) {
        *act = ActId::Fill;
        return true;
    }
    if (strcmp(name, "walk") == 0) {
        *act = ActId::Walk;
        return true;
    }
    if (strcmp(name, "cheer") == 0) {
        *act = ActId::Cheer;
        return true;
    }
    if (strcmp(name, "roll") == 0) {
        *act = ActId::Roll;
        return true;
    }
    if (strcmp(name, "bow") == 0) {
        *act = ActId::Bow;
        return true;
    }
    if (strcmp(name, "nod") == 0) {
        *act = ActId::Nod;
        return true;
    }
    if (strcmp(name, "nod2") == 0) {
        *act = ActId::Nod2;
        return true;
    }
    return false;
}

bool faceFromName(const char* name, FaceId* face) {
    if (strcmp(name, "neutral") == 0) {
        *face = FaceId::Neutral;
        return true;
    }
    if (strcmp(name, "happy") == 0) {
        *face = FaceId::Happy;
        return true;
    }
    if (strcmp(name, "angry") == 0) {
        *face = FaceId::Angry;
        return true;
    }
    if (strcmp(name, "sad") == 0) {
        *face = FaceId::Sad;
        return true;
    }
    if (strcmp(name, "doubt") == 0) {
        *face = FaceId::Doubt;
        return true;
    }
    if (strcmp(name, "sleepy") == 0) {
        *face = FaceId::Sleepy;
        return true;
    }
    if (strcmp(name, "heart") == 0) {
        *face = FaceId::Heart;
        return true;
    }
    if (strcmp(name, "dizzy") == 0) {
        *face = FaceId::Dizzy;
        return true;
    }
    return false;
}

bool isPoseKey(const char* key) {
    return strcmp(key, "dir") == 0 || strcmp(key, "act") == 0 || strcmp(key, "face") == 0 ||
           strcmp(key, "say") == 0 || strcmp(key, "n") == 0;
}

}  // namespace

namespace {

int lerpAngle(int a, int b, uint32_t t, uint32_t span) {
    if (span == 0) {
        return b;
    }
    if (t >= span) {
        return b;
    }
    return a + static_cast<int>((static_cast<int64_t>(b - a) * static_cast<int64_t>(t)) / static_cast<int64_t>(span));
}

}  // namespace

int yawAngleFor(DirId dir, ActId act, uint32_t nowMs, uint32_t actStartedMs) {
    if (act == ActId::Nod || act == ActId::Nod2) {
        return kYawNorth;
    }
    if (act == ActId::Cheer) {
        switch ((nowMs / kCheerStepMs) % 4) {
            case 0:
                return kYawWest;
            case 1:
                return kYawEast;
            case 2:
                return kYawNorth;
            default:
                return kYawNorth;
        }
    }
    if (act == ActId::Roll) {
        // 可動範囲いっぱいを高速で往復（ホイール一周は個体を壊すので使わない）。
        uint32_t t = nowMs - actStartedMs;
        if (t >= kRollMs) {
            return kYawNorth;
        }
        switch ((t / 200) % 6) {
            case 0:
                return kYawWest;
            case 1:
                return kYawEast;
            case 2:
                return kYawWest;
            case 3:
                return kYawEast;
            case 4:
                return kYawWest;
            default:
                return kYawNorth;
        }
    }
    switch (dir) {
        case DirId::North:
            return kYawNorth;
        case DirId::East:
            return kYawEast;
        case DirId::West:
            return kYawWest;
        case DirId::South:
            return kYawSouth;
    }
    return kYawNorth;
}

int pitchAngleFor(ActId act, DirId dir, uint32_t nowMs, uint32_t actStartedMs) {
    if (act == ActId::Dig || act == ActId::Fill) {
        // 掘る／埋めるは従来どおり正面と上を往復。
        return ((nowMs / kNodHalfMs) % 2 == 0) ? kPitchNod : kPitchFront;
    }
    if (act == ActId::Bow) {
        return kPitchBow;
    }
    if (act == ActId::Roll) {
        uint32_t t = nowMs - actStartedMs;
        if (t >= kRollMs) {
            return kPitchRest;
        }
        // 上下も振って目回し感を出す。
        return ((t / 200) % 2 == 0) ? kPitchRest : kPitchRollLow;
    }
    if (act == ActId::Cheer) {
        // 左右に振るだけ。上下は動かさない（掘る／うなずきと区別）。
        return kPitchRest;
    }
    if (act == ActId::Walk) {
        if (dir == DirId::North) {
            return kPitchRest + kPitchNsDelta;
        }
        if (dir == DirId::South) {
            return kPitchRest - kPitchNsDelta;
        }
        return kPitchRest;
    }
    if (act == ActId::Nod || act == ActId::Nod2) {
        const uint32_t span = act == ActId::Nod ? kNodOnceMs : kNodTwiceMs;
        uint32_t t = nowMs - actStartedMs;
        if (t >= span) {
            return kPitchRest;
        }
        // 少し上 → うなだれまで深く → 少し上（埋め成功の「うん」）。掘る動作と区別する。
        const uint32_t cycle = kNodOnceMs;
        const uint32_t local = t % cycle;
        if (local < 300) {
            return lerpAngle(kPitchRest, kPitchBow, local, 300);
        }
        return lerpAngle(kPitchBow, kPitchRest, local - 300, cycle - 300);
    }
    return kPitchRest;
}

bool parsePoseCommand(const char* json, size_t length, PoseCommand* out) {
    if (json == nullptr || out == nullptr || length == 0 || length > 180) {
        return false;
    }
    const char* p = json;
    const char* end = json + length;
    p = skipSpace(p, end);
    if (p >= end || *p != '{') {
        return false;
    }
    ++p;

    bool gotDir = false;
    bool gotAct = false;
    bool gotFace = false;
    bool gotRole = false;
    bool gotSay = false;
    bool gotN = false;
    DirId dir = DirId::North;
    ActId act = ActId::Idle;
    FaceId face = FaceId::Neutral;
    RoleId role = RoleId::None;
    int sayN = 0;
    char say[kSayCap + 1] = {};

    while (true) {
        p = skipSpace(p, end);
        if (p < end && *p == '}') {
            ++p;
            break;
        }
        char key[16];
        if (!parseString(p, end, key, sizeof(key))) {
            return false;
        }
        p = skipSpace(p, end);
        if (p >= end || *p != ':') {
            return false;
        }
        ++p;
        p = skipSpace(p, end);

        if (strcmp(key, "dir") == 0) {
            char name[8];
            if (!parseString(p, end, name, sizeof(name)) || !dirFromName(name, &dir)) {
                return false;
            }
            gotDir = true;
        } else if (strcmp(key, "act") == 0) {
            char name[8];
            if (!parseString(p, end, name, sizeof(name)) || !actFromName(name, &act)) {
                return false;
            }
            gotAct = true;
        } else if (strcmp(key, "face") == 0) {
            char name[12];
            if (!parseString(p, end, name, sizeof(name)) || !faceFromName(name, &face)) {
                return false;
            }
            gotFace = true;
        } else if (strcmp(key, "role") == 0) {
            char name[8];
            if (!parseString(p, end, name, sizeof(name)) || !roleFromName(name, &role)) {
                return false;
            }
            gotRole = true;
        } else if (strcmp(key, "say") == 0) {
            if (!parseString(p, end, say, sizeof(say)) || say[0] == '\0') {
                return false;
            }
            gotSay = true;
        } else if (strcmp(key, "n") == 0) {
            if (!parseNumber(p, end, &sayN) || sayN < 1 || sayN > 999) {
                return false;
            }
            gotN = true;
        } else if (!skipValue(p, end)) {
            return false;
        }

        p = skipSpace(p, end);
        if (p < end && *p == ',') {
            ++p;
            continue;
        }
        if (p < end && *p == '}') {
            ++p;
            break;
        }
        return false;
    }

    p = skipSpace(p, end);
    if (p != end || !gotDir || !gotAct || !gotFace || gotSay != gotN) {
        return false;
    }
    out->dir = dir;
    out->act = act;
    out->face = face;
    out->hasRole = gotRole;
    out->role = gotRole ? role : RoleId::None;
    out->hasSay = gotSay;
    out->sayN = gotSay ? static_cast<uint16_t>(sayN) : 0;
    if (gotSay) {
        memcpy(out->say, say, sizeof(say));
    } else {
        out->say[0] = '\0';
    }
    return true;
}

bool parseRoleAssignment(const char* json, size_t length, RoleId* out) {
    if (json == nullptr || out == nullptr || length == 0 || length > 180) {
        return false;
    }
    const char* p = json;
    const char* end = json + length;
    p = skipSpace(p, end);
    if (p >= end || *p != '{') {
        return false;
    }
    ++p;

    bool gotRole = false;
    RoleId role = RoleId::None;
    while (true) {
        p = skipSpace(p, end);
        if (p < end && *p == '}') {
            ++p;
            break;
        }
        char key[16];
        if (!parseString(p, end, key, sizeof(key))) {
            return false;
        }
        p = skipSpace(p, end);
        if (p >= end || *p != ':') {
            return false;
        }
        ++p;
        p = skipSpace(p, end);

        if (isPoseKey(key)) {
            return false;
        }
        if (strcmp(key, "role") == 0) {
            char name[8];
            if (!parseString(p, end, name, sizeof(name)) || !roleFromName(name, &role)) {
                return false;
            }
            gotRole = true;
        } else if (!skipValue(p, end)) {
            return false;
        }

        p = skipSpace(p, end);
        if (p < end && *p == ',') {
            ++p;
            continue;
        }
        if (p < end && *p == '}') {
            ++p;
            break;
        }
        return false;
    }

    p = skipSpace(p, end);
    if (p != end || !gotRole) {
        return false;
    }
    *out = role;
    return true;
}
