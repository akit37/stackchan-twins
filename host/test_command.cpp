#include "command.h"

#include <cmath>
#include <cstdio>
#include <cstring>
#include <string>

namespace {

int g_failed = 0;

void expect(bool cond, const char* name) {
    if (!cond) {
        std::printf("FAIL %s\n", name);
        ++g_failed;
    }
}

void expectParse(const char* json, bool ok, float yaw = 0.0f, FaceId face = FaceId::Normal,
                 bool hasSide = false, SideId side = SideId::None) {
    DriveCommand cmd{};
    cmd.yawSpeed = 42.0f;
    cmd.face = FaceId::Look;
    cmd.hasSide = true;
    cmd.side = SideId::Right;
    const bool got = parseDriveCommand(json, std::strlen(json), &cmd);
    expect(got == ok, json);
    if (ok && got) {
        expect(std::fabs(cmd.yawSpeed - yaw) < 0.0001f, json);
        expect(cmd.face == face, json);
        expect(cmd.hasSide == hasSide, json);
        expect(!hasSide || cmd.side == side, json);
    }
    if (!ok) {
        expect(cmd.yawSpeed == 42.0f && cmd.face == FaceId::Look && cmd.hasSide && cmd.side == SideId::Right,
               "untouched");
    }
}

void expectSide(const char* json, bool ok, SideId side = SideId::None) {
    SideId got = SideId::Right;
    const bool parsed = parseSideAssignment(json, std::strlen(json), &got);
    expect(parsed == ok, json);
    if (ok && parsed) {
        expect(got == side, json);
    }
    if (!ok) {
        expect(got == SideId::Right, "untouched side");
    }
}

}  // namespace

int main() {
    expectParse("{\"yaw_speed\": 0.3, \"face\": \"normal\"}", true, 0.3f, FaceId::Normal);
    expectParse("{\"face\":\"look\",\"yaw_speed\":-1}", true, -1.0f, FaceId::Look);
    expectParse("{\"yaw_speed\":0,\"face\":\"dizzy\"}", true, 0.0f, FaceId::Dizzy);
    expectParse("  { \"yaw_speed\" : 1.0 , \"face\" : \"look\" }  ", true, 1.0f, FaceId::Look);
    expectParse("{\"yaw_speed\":-0.5,\"face\":\"normal\",\"extra\":1}", true, -0.5f, FaceId::Normal);
    expectParse("{\"yaw_speed\":0.3,\"face\":\"normal\"}\n", true, 0.3f, FaceId::Normal);

    expectParse("", false);
    expectParse("{}", false);
    expectParse("{\"yaw_speed\":0.3}", false);
    expectParse("{\"face\":\"normal\"}", false);
    expectParse("{\"yaw_speed\":1.5,\"face\":\"normal\"}", false);
    expectParse("{\"yaw_speed\":-1.01,\"face\":\"dizzy\"}", false);
    expectParse("{\"yaw_speed\":0.2,\"face\":\"happy\"}", false);
    expectParse("{\"yaw_speed\":\"0.2\",\"face\":\"normal\"}", false);
    expectParse("not json", false);
    expectParse("{\"yaw_speed\":0.2,\"face\":\"normal\"} trailing", false);
    expectParse("{\"yaw_speed\":0.25,\"face\":\"look\",\"note\":\"sideways-gaze\"}", true, 0.25f, FaceId::Look);
    expectParse("{\"yaw_speed\":1,\"face\":\"dizzy\",}", true, 1.0f, FaceId::Dizzy);
    expectParse("{\"yaw_speed\":0.3,\"face\":\"normal\",\"side\":\"left\"}", true, 0.3f, FaceId::Normal, true,
                SideId::Left);
    expectParse("{\"side\":\"right\",\"face\":\"look\",\"yaw_speed\":-0.2}", true, -0.2f, FaceId::Look, true,
                SideId::Right);
    expectParse("{\"yaw_speed\":0.2,\"face\":\"normal\",\"side\":\"port\"}", false);

    expectSide("{\"side\":\"left\"}", true, SideId::Left);
    expectSide("{\"side\":\"right\"}", true, SideId::Right);
    expectSide("  { \"side\" : \"left\" } ", true, SideId::Left);
    expectSide("{\"side\":\"left\",\"note\":1}", true, SideId::Left);
    expectSide("{\"side\":\"port\"}", false);
    expectSide("{\"side\":\"left\",\"yaw_speed\":0}", false);
    expectSide("{\"yaw_speed\":0.3,\"face\":\"normal\",\"side\":\"left\"}", false);
    expectSide("{}", false);

    expect(yawSpeedToVelocity(0.0f) == 0, "zero");
    expect(yawSpeedToVelocity(1.0f) == 1000, "full+");
    expect(yawSpeedToVelocity(-1.0f) == -1000, "full-");
    expect(yawSpeedToVelocity(0.3f) == 300, "0.3");
    expect(yawSpeedToVelocity(-0.3f) == -300, "-0.3");
    expect(yawSpeedToVelocity(2.0f) == 1000, "clamp+");
    expect(yawSpeedToVelocity(NAN) == 0, "nan");

    if (g_failed != 0) {
        std::printf("%d failed\n", g_failed);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
