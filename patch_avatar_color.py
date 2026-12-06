"""ビルド前に、アバターの顔スプライトを PSRAM に置く。

libdeps は .gitignore なので、クリーンな取り出しではこの修正が消える。
16bit の顔は約 150KB あり、内部 RAM だと確保に失敗する。
setColorDepth はバッファがあると毎フレーム確保し直すので、深さが変わるときだけ呼ぶ。
"""

import os
import sys

MARKER = "HAKALIEN_COLOR_FACE_1"
OLD_MARKER = "HEIAN_COLOR_FACE_1"

OLD_CANVAS = """           new BoundingRect(0, 0, 320, 240),
           new M5Canvas(&M5.Lcd), new M5Canvas(&M5.Lcd)) {}
"""

NEW_CANVAS = """           new BoundingRect(0, 0, 320, 240),
           hakalienColorCanvas(), hakalienColorCanvas()) {}
"""

HELPER = """
// HAKALIEN_COLOR_FACE_1
// 16bit の顔は約 150KB。内部 RAM ではなく PSRAM に置く。
static M5Canvas* hakalienColorCanvas() {
    auto* canvas = new M5Canvas(&M5.Lcd);
    canvas->setPsram(true);
    return canvas;
}

"""

OLD_DRAW = """void Face::draw(DrawContext *ctx) {
  sprite->createSprite(boundingRect->getWidth(), boundingRect->getHeight());
  sprite->setColorDepth(ctx->getColorDepth());
"""

NEW_DRAW = """void Face::draw(DrawContext *ctx) {
  // HAKALIEN_COLOR_FACE_1
  // setColorDepth はバッファがあると毎フレーム確保し直す。深さが違うときだけ変える。
  if (static_cast<int>(sprite->getColorDepth()) != ctx->getColorDepth()) {
    sprite->setColorDepth(ctx->getColorDepth());
  }
  sprite->createSprite(boundingRect->getWidth(), boundingRect->getHeight());
"""


def face_cpp(env):
    return os.path.join(
        env.subst("$PROJECT_LIBDEPS_DIR"),
        env.subst("$PIOENV"),
        "M5Stack-Avatar",
        "src",
        "Face.cpp",
    )


def main(path=None):
    if path is None:
        root = os.path.dirname(os.path.abspath(__file__))
        path = os.path.join(
            root,
            ".pio",
            "libdeps",
            "stackchan",
            "M5Stack-Avatar",
            "src",
            "Face.cpp",
        )
    if not os.path.isfile(path):
        print("avatar face not found, skip:", path)
        return 0
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    migrated = False
    if OLD_MARKER in text or "heianColorCanvas" in text:
        text = text.replace(OLD_MARKER, MARKER).replace("heianColorCanvas", "hakalienColorCanvas")
        migrated = True
    if MARKER in text and "hakalienColorCanvas()" in text and "深さが違うときだけ" in text:
        if migrated:
            with open(path, "w", encoding="utf-8") as handle:
                handle.write(text)
            print("avatar color names aligned")
        else:
            print("avatar color patch already applied")
        return 0
    if OLD_CANVAS not in text or OLD_DRAW not in text:
        print("avatar color patch did not match Face.cpp", file=sys.stderr)
        return 1
    anchor = "Face::Face(Drawable *mouth, BoundingRect *mouthPos, Drawable *eyeR,"
    at = text.find(anchor)
    if at < 0:
        print("avatar color patch missed the canvas constructor", file=sys.stderr)
        return 1
    text = text[:at] + HELPER + text[at:]
    text = text.replace(OLD_CANVAS, NEW_CANVAS, 1)
    text = text.replace(OLD_DRAW, NEW_DRAW, 1)
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(text)
    print("avatar color patch applied")
    return 0


try:
    Import("env")  # noqa: F821  PlatformIO が用意する
except NameError:
    env = None

if env is not None:
    cpp = face_cpp(env)
    if not os.path.isfile(cpp):
        print("avatar color patch skipped, missing", cpp)
    else:
        code = main(cpp)
        if code:
            raise SystemExit(code)
elif __name__ == "__main__":
    sys.exit(main())
