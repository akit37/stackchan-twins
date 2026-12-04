#include "command.h"

#include <cmath>
#include <cstdlib>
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

bool parseNumber(const char*& p, const char* end, float* out) {
    const char* start = p;
    if (p < end && (*p == '-' || *p == '+')) {
        ++p;
    }
    bool digit = false;
    while (p < end && *p >= '0' && *p <= '9') {
        digit = true;
        ++p;
    }
    if (p < end && *p == '.') {
        ++p;
        while (p < end && *p >= '0' && *p <= '9') {
            digit = true;
            ++p;
        }
    }
    if (!digit || (p < end && (*p == 'e' || *p == 'E'))) {
        return false;
    }
    const size_t n = static_cast<size_t>(p - start);
    if (n == 0 || n >= 32) {
        return false;
    }
    char buf[32];
    memcpy(buf, start, n);
    buf[n] = '\0';
    char* parsedEnd = nullptr;
    const float value = strtof(buf, &parsedEnd);
    if (parsedEnd != buf + n || !std::isfinite(value)) {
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
        if (*p == '\\') {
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
        if (*p == '\\') {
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
    if (*p == '-' || *p == '+' || (*p >= '0' && *p <= '9')) {
        float ignored = 0.0f;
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

bool sideFromName(const char* name, SideId* side) {
    if (strcmp(name, "left") == 0) {
        *side = SideId::Left;
        return true;
    }
    if (strcmp(name, "right") == 0) {
        *side = SideId::Right;
        return true;
    }
    return false;
}

bool faceFromName(const char* name, FaceId* face) {
    if (strcmp(name, "normal") == 0) {
        *face = FaceId::Normal;
        return true;
    }
    if (strcmp(name, "look") == 0) {
        *face = FaceId::Look;
        return true;
    }
    if (strcmp(name, "dizzy") == 0) {
        *face = FaceId::Dizzy;
        return true;
    }
    return false;
}

}  // namespace

int yawSpeedToVelocity(float yawSpeed) {
    if (!std::isfinite(yawSpeed)) {
        return 0;
    }
    if (yawSpeed > 1.0f) {
        yawSpeed = 1.0f;
    } else if (yawSpeed < -1.0f) {
        yawSpeed = -1.0f;
    }
    int velocity = static_cast<int>(std::lround(yawSpeed * 1000.0f));
    if (velocity > 1000) {
        return 1000;
    }
    if (velocity < -1000) {
        return -1000;
    }
    return velocity;
}

bool parseDriveCommand(const char* json, size_t length, DriveCommand* out) {
    if (json == nullptr || out == nullptr || length == 0 || length > 256) {
        return false;
    }
    const char* p = json;
    const char* end = json + length;
    p = skipSpace(p, end);
    if (p >= end || *p != '{') {
        return false;
    }
    ++p;

    bool gotYaw = false;
    bool gotFace = false;
    bool gotSide = false;
    float yaw = 0.0f;
    FaceId face = FaceId::Normal;
    SideId side = SideId::None;

    while (true) {
        p = skipSpace(p, end);
        if (p < end && *p == '}') {
            ++p;
            break;
        }
        char key[24];
        if (!parseString(p, end, key, sizeof(key))) {
            return false;
        }
        p = skipSpace(p, end);
        if (p >= end || *p != ':') {
            return false;
        }
        ++p;
        p = skipSpace(p, end);

        if (strcmp(key, "yaw_speed") == 0) {
            if (!parseNumber(p, end, &yaw) || yaw < -1.0f || yaw > 1.0f) {
                return false;
            }
            gotYaw = true;
        } else if (strcmp(key, "face") == 0) {
            char name[16];
            if (!parseString(p, end, name, sizeof(name)) || !faceFromName(name, &face)) {
                return false;
            }
            gotFace = true;
        } else if (strcmp(key, "side") == 0) {
            char name[16];
            if (!parseString(p, end, name, sizeof(name)) || !sideFromName(name, &side)) {
                return false;
            }
            gotSide = true;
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
    if (p != end || !gotYaw || !gotFace) {
        return false;
    }
    out->yawSpeed = yaw;
    out->face = face;
    out->hasSide = gotSide;
    out->side = gotSide ? side : SideId::None;
    return true;
}

bool parseSideAssignment(const char* json, size_t length, SideId* out) {
    if (json == nullptr || out == nullptr || length == 0 || length > 256) {
        return false;
    }
    const char* p = json;
    const char* end = json + length;
    p = skipSpace(p, end);
    if (p >= end || *p != '{') {
        return false;
    }
    ++p;

    bool gotSide = false;
    SideId side = SideId::None;
    while (true) {
        p = skipSpace(p, end);
        if (p < end && *p == '}') {
            ++p;
            break;
        }
        char key[24];
        if (!parseString(p, end, key, sizeof(key))) {
            return false;
        }
        p = skipSpace(p, end);
        if (p >= end || *p != ':') {
            return false;
        }
        ++p;
        p = skipSpace(p, end);

        if (strcmp(key, "yaw_speed") == 0 || strcmp(key, "face") == 0) {
            return false;
        }
        if (strcmp(key, "side") == 0) {
            char name[16];
            if (!parseString(p, end, name, sizeof(name)) || !sideFromName(name, &side)) {
                return false;
            }
            gotSide = true;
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
    if (p != end || !gotSide) {
        return false;
    }
    *out = side;
    return true;
}
