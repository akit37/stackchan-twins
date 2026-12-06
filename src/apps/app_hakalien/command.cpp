#include "command.h"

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
    return false;
}

bool isPoseKey(const char* key) {
    return strcmp(key, "dir") == 0 || strcmp(key, "act") == 0 || strcmp(key, "face") == 0 ||
           strcmp(key, "say") == 0 || strcmp(key, "n") == 0;
}

}  // namespace

int yawAngleFor(DirId dir) {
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

int pitchAngleFor(ActId act, uint32_t nowMs) {
    if (act == ActId::Idle) {
        return kPitchRest;
    }
    return ((nowMs / kNodHalfMs) % 2 == 0) ? kPitchNod : kPitchRest;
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
