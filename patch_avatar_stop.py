"""ビルド前に、Avatar::stop が描画タスクの終了を待つようにする。

libdeps は .gitignore なので、クリーンな取り出しではこの修正が消える。
stop() がフラグを下ろすだけだと、描画タスクが DMA の途中でホームの描画と重なり、
画面が真っ黒なまま残ることがある。
"""

import os
import sys

MARKER = "HAKALIEN_AVATAR_STOP_1"
OLD_MARKER = "HEIAN_AVATAR_STOP_1"

OLD_HANDLE = "TaskHandle_t drawTaskHandle;\n"

NEW_HANDLE = """TaskHandle_t drawTaskHandle;
// HAKALIEN_AVATAR_STOP_1
// stop() が戻ったあとに描画タスクが画面を書くと、ホームが真っ黒になる。
static volatile bool sAvatarDrawAlive = false;
static volatile bool sAvatarFaceAlive = false;

"""

OLD_DRAW = """TaskResult_t drawLoop(void *args) {
  DriveContext *ctx = reinterpret_cast<DriveContext *>(args);
  Avatar *avatar = ctx->getAvatar();
  // update drawings in the display
  while (avatar->isDrawing()) {
"""

NEW_DRAW = """TaskResult_t drawLoop(void *args) {
  DriveContext *ctx = reinterpret_cast<DriveContext *>(args);
  Avatar *avatar = ctx->getAvatar();
  sAvatarDrawAlive = true;
  // update drawings in the display
  while (avatar->isDrawing()) {
"""

OLD_DRAW_END = """    TaskDelay(10);
  }
  TaskResult();
}

TaskResult_t facialLoop(void *args) {
"""

NEW_DRAW_END = """    TaskDelay(10);
  }
  sAvatarDrawAlive = false;
  TaskResult();
}

TaskResult_t facialLoop(void *args) {
"""

OLD_FACE = """  init_rand();
  // update facial internal state
  while (avatar->isDrawing()) {
"""

NEW_FACE = """  init_rand();
  sAvatarFaceAlive = true;
  // update facial internal state
  while (avatar->isDrawing()) {
"""

OLD_FACE_END = """    TaskDelay(33);  // approx. 30fps
  }
  TaskResult();
}
"""

NEW_FACE_END = """    TaskDelay(33);  // approx. 30fps
  }
  sAvatarFaceAlive = false;
  TaskResult();
}
"""

OLD_STOP = """void Avatar::stop() { _isDrawing = false; }

void Avatar::suspend() {
#ifndef SDL_h_
  vTaskSuspend(drawTaskHandle);
#endif
}

void Avatar::resume() {
#ifndef SDL_h_
  vTaskResume(drawTaskHandle);
#endif
}

void Avatar::start(int colorDepth) {
  // if the task already started, don't create another task;
  if (_isDrawing) return;
  _isDrawing = true;
"""

NEW_STOP = """void Avatar::stop() {
  // HAKALIEN_AVATAR_STOP_1
  _isDrawing = false;
#ifndef SDL_h_
  if (drawTaskHandle != nullptr && sAvatarDrawAlive) {
    if (eTaskGetState(drawTaskHandle) == eSuspended) {
      vTaskResume(drawTaskHandle);
    }
  }
  const uint32_t deadline = lgfx::millis() + 1000;
  while ((sAvatarDrawAlive || sAvatarFaceAlive) &&
         static_cast<int32_t>(deadline - lgfx::millis()) > 0) {
    lgfx::delay(1);
  }
  if (!sAvatarDrawAlive) {
    drawTaskHandle = nullptr;
  }
#endif
}

void Avatar::suspend() {
#ifndef SDL_h_
  if (drawTaskHandle == nullptr || !sAvatarDrawAlive) {
    return;
  }
  vTaskSuspend(drawTaskHandle);
#endif
}

void Avatar::resume() {
#ifndef SDL_h_
  if (drawTaskHandle == nullptr || !sAvatarDrawAlive) {
    return;
  }
  vTaskResume(drawTaskHandle);
#endif
}

void Avatar::start(int colorDepth) {
  // if the task already started, don't create another task;
  if (_isDrawing) return;
  // HAKALIEN_AVATAR_STOP_1
  if (sAvatarDrawAlive || sAvatarFaceAlive) {
    stop();
  }
  if (sAvatarDrawAlive || sAvatarFaceAlive) {
    return;
  }
  _isDrawing = true;
"""

OLD_INCLUDE = '#include "Avatar.h"\n'
NEW_INCLUDE = """#include "Avatar.h"
#ifndef SDL_h_
#include <freertos/task.h>
#endif
"""


def avatar_cpp(env):
    return os.path.join(
        env.subst("$PROJECT_LIBDEPS_DIR"),
        env.subst("$PIOENV"),
        "M5Stack-Avatar",
        "src",
        "Avatar.cpp",
    )


def main(path=None):
    if path is None:
        root = os.path.dirname(os.path.abspath(__file__))
        path = os.path.join(
            root, ".pio", "libdeps", "stackchan", "M5Stack-Avatar", "src", "Avatar.cpp"
        )
    if not os.path.isfile(path):
        print("avatar stop patch skipped, missing", path)
        return 0
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    migrated = False
    if OLD_MARKER in text:
        text = text.replace(OLD_MARKER, MARKER)
        migrated = True
    if MARKER in text and "sAvatarDrawAlive = false" in text and "eTaskGetState" in text:
        if migrated:
            with open(path, "w", encoding="utf-8") as handle:
                handle.write(text)
            print("avatar stop names aligned")
        else:
            print("avatar stop patch already applied")
        return 0
    for name, old in (
        ("include", OLD_INCLUDE),
        ("handle", OLD_HANDLE),
        ("draw", OLD_DRAW),
        ("draw end", OLD_DRAW_END),
        ("face", OLD_FACE),
        ("face end", OLD_FACE_END),
        ("stop", OLD_STOP),
    ):
        if old not in text:
            print("avatar stop patch did not match", name, file=sys.stderr)
            return 1
    text = text.replace(OLD_INCLUDE, NEW_INCLUDE, 1)
    text = text.replace(OLD_HANDLE, NEW_HANDLE, 1)
    text = text.replace(OLD_DRAW, NEW_DRAW, 1)
    text = text.replace(OLD_DRAW_END, NEW_DRAW_END, 1)
    text = text.replace(OLD_FACE, NEW_FACE, 1)
    text = text.replace(OLD_FACE_END, NEW_FACE_END, 1)
    text = text.replace(OLD_STOP, NEW_STOP, 1)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("avatar stop patch applied")
    return 0


try:
    Import("env")  # noqa: F821  PlatformIO が用意する
except NameError:
    env = None

if env is not None:
    cpp = avatar_cpp(env)
    code = main(cpp)
    if code:
        raise SystemExit(code)
elif __name__ == "__main__":
    sys.exit(main())
