#include "command.h"

#include <cmath>
#include <cstdio>
#include <cstring>

namespace {

int g_failed = 0;

void expect(bool cond, const char* name) {
    if (!cond) {
        std::printf("FAIL %s\n", name);
        ++g_failed;
    }
}

void expectPose(const char* json, bool ok, DirId dir = DirId::North, ActId act = ActId::Idle,
                FaceId face = FaceId::Neutral, bool hasRole = false, RoleId role = RoleId::None,
                bool hasSay = false, uint16_t sayN = 0, const char* say = "") {
    PoseCommand cmd{};
    cmd.dir = DirId::South;
    cmd.act = ActId::Fill;
    cmd.face = FaceId::Angry;
    cmd.hasRole = true;
    cmd.role = RoleId::Red;
    cmd.hasSay = true;
    cmd.sayN = 7;
    std::strcpy(cmd.say, "stay");
    const bool got = parsePoseCommand(json, std::strlen(json), &cmd);
    expect(got == ok, json);
    if (ok && got) {
        expect(cmd.dir == dir, json);
        expect(cmd.act == act, json);
        expect(cmd.face == face, json);
        expect(cmd.hasRole == hasRole, json);
        expect(!hasRole || cmd.role == role, json);
        expect(cmd.hasSay == hasSay, json);
        expect(!hasSay || cmd.sayN == sayN, json);
        expect(!hasSay || std::strcmp(cmd.say, say) == 0, json);
    }
    if (!ok) {
        expect(cmd.dir == DirId::South && cmd.act == ActId::Fill && cmd.face == FaceId::Angry && cmd.hasRole &&
                   cmd.role == RoleId::Red && cmd.hasSay && cmd.sayN == 7 && std::strcmp(cmd.say, "stay") == 0,
               "untouched");
    }
}

void expectRole(const char* json, bool ok, RoleId role = RoleId::None) {
    RoleId got = RoleId::Red;
    const bool parsed = parseRoleAssignment(json, std::strlen(json), &got);
    expect(parsed == ok, json);
    if (ok && parsed) {
        expect(got == role, json);
    }
    if (!ok) {
        expect(got == RoleId::Red, "untouched role");
    }
}

}  // namespace

int main() {
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\"}", true);
    expectPose("{\"role\":\"blue\",\"dir\":\"e\",\"act\":\"dig\",\"face\":\"doubt\"}", true, DirId::East, ActId::Dig,
               FaceId::Doubt, true, RoleId::Blue);
    expectPose("{\"face\":\"angry\",\"act\":\"fill\",\"dir\":\"w\",\"role\":\"red\"}", true, DirId::West, ActId::Fill,
               FaceId::Angry, true, RoleId::Red);
    expectPose("{\"dir\":\"s\",\"act\":\"idle\",\"face\":\"sleepy\"}", true, DirId::South, ActId::Idle, FaceId::Sleepy);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"happy\",\"say\":\"参ります\",\"n\":1}", true, DirId::North,
               ActId::Idle, FaceId::Happy, false, RoleId::None, true, 1, "参ります");
    expectPose("  { \"dir\" : \"n\" , \"act\" : \"idle\" , \"face\" : \"sad\" } ", true, DirId::North, ActId::Idle,
               FaceId::Sad);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\",\"extra\":1}", true);

    expectPose("{\"act\":\"idle\",\"face\":\"neutral\"}", false);
    expectPose("{\"dir\":\"north\",\"act\":\"idle\",\"face\":\"neutral\"}", false);
    expectPose("{\"dir\":\"n\",\"act\":\"dig\",\"face\":\"happy\"", false);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\",\"say\":\"穴\"}", false);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\",\"n\":1}", false);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\",\"say\":\"\",\"n\":1}", false);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\",\"say\":\"穴\",\"n\":0}", false);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\",\"say\":\"穴\",\"n\":1000}", false);
    expectPose("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"look\"}", false);
    expectPose("{\"role\":\"blue\"}", false);

    expectRole("{\"role\":\"blue\"}", true, RoleId::Blue);
    expectRole("{\"role\":\"red\"}", true, RoleId::Red);
    expectRole("  { \"role\" : \"blue\" } ", true, RoleId::Blue);
    expectRole("{\"role\":\"left\"}", false);
    expectRole("{\"role\":\"blue\",\"dir\":\"n\"}", false);
    expectRole("{\"dir\":\"n\",\"act\":\"idle\",\"face\":\"neutral\",\"role\":\"blue\"}", false);
    expectRole("{}", false);

    expect(yawAngleFor(DirId::North) == 0, "yaw n");
    expect(yawAngleFor(DirId::East) == -450, "yaw e");
    expect(yawAngleFor(DirId::West) == 450, "yaw w");
    expect(yawAngleFor(DirId::South) == 0, "yaw s");
    expect(pitchAngleFor(ActId::Idle, 0) == 0, "pitch idle");
    expect(pitchAngleFor(ActId::Dig, 0) == 280, "pitch dig up");
    expect(pitchAngleFor(ActId::Dig, 159) == 280, "pitch dig hold");
    expect(pitchAngleFor(ActId::Fill, 160) == 0, "pitch fill down");
    expect(pitchAngleFor(ActId::Fill, 320) == 280, "pitch fill up again");

    if (g_failed != 0) {
        std::printf("%d failed\n", g_failed);
        return 1;
    }
    std::printf("ok\n");
    return 0;
}
