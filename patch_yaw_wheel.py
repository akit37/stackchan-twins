"""ビルド前に、StackChan-BSP のヨーサーボをホイールモードで回すよう差し替える。

libdeps は .gitignore なので、クリーンな取り出しではこの修正が消える。
ビルドのたびに同じ差分を当てる。元の rotate() は角度制限の EEPROM を、
トルクが入ったまま・ロックを外さずに書こうとする。書けなくても PWM 扱いにして
GOAL_TIME へ速度を書くので、位置モードのまま輪が回らない。
位置アニメも 20ms ごとに角度指令を出し、ホイールモードを戻してしまう。

HAKAlien は stackchanYawUsePosition() を呼ぶ。次の update() で、
ヨーの EEPROM 角度制限が 0,0（ホイール）なら NVS の控えへ戻し、位置アニメを再開する。
ホイール中（_wheel_ready）は、これまでどおり位置指令を出さない。
"""

import os
import sys

MARKER = "TANK_WHEEL_MODE_2"
PREVIOUS = "TANK_WHEEL_MODE_1"

NEW = """    // TANK_WHEEL_MODE_2
    void update() override
    {
        if (_config.enablePwmMode && gYawPositionRequest.load()) {
            restore_position_mode();
            gYawPositionRequest.store(false);
        }
        // ホイール中の位置アニメは角度制限を戻し、連続回転が切れる。
        if (_config.enablePwmMode && _wheel_ready) {
            return;
        }
        Servo::update();
    }

    void rotate(int velocity) override
    {
        velocity = uitk_intl::clamp(velocity, -1000, 1000);
        if (!_config.enablePwmMode) {
            return;
        }
        // HAKAlien が位置モードを要求していても、Tank の回転が優先する。
        gYawPositionRequest.store(false);
        if (!ensure_wheel_mode()) {
            return;
        }

        int pwm = 0;
        if (velocity != 0) {
            const int sign = velocity < 0 ? -1 : 1;
            const int mag = velocity < 0 ? -velocity : velocity;
            // 1..1000 を 100..1000 にする。Feetech はこれ未満の PWM では回り始めない。
            pwm = sign * (100 + (mag - 1) * 900 / 999);
            _scs_bus.EnableTorque(_config.id, 1);
        }
        _scs_bus.WritePWM(_config.id, pwm);
    }

private:
    enum class Mode { Position = 0, PWM = 1 };

    bool is_raw_pos_valid(int raw_pos) const
    {
        return raw_pos >= _config.rawPosLimit.x && raw_pos <= _config.rawPosLimit.y;
    }

    int raw_pos_to_angle(int raw_pos) const
    {
        return (raw_pos - _zero_pos) * 5 * 10 / 16;
    }

    ServoConfig_t _config;
    int _zero_pos            = 0;
    Mode _current_mode       = Mode::Position;
    bool _wheel_ready        = false;
    unsigned long _wheel_log_ms = 0;

    void log_wheel_fail(int id, int min_angle, int max_angle)
    {
        const unsigned long now = millis();
        if (_wheel_log_ms != 0 && static_cast<unsigned long>(now - _wheel_log_ms) < 2000UL) {
            return;
        }
        _wheel_log_ms = now;
        Serial.printf("[tank] yaw id=%d wheel mode failed min=%d max=%d\\n", id, min_angle, max_angle);
    }

    bool ensure_wheel_mode()
    {
        if (_wheel_ready) {
            return true;
        }

        const int id = _config.id;
        _scs_bus.EnableTorque(id, 0);
        delay(5);

        const int saved_min = _scs_bus.readWord(id, SCSCL_MIN_ANGLE_LIMIT_L);
        const int saved_max = _scs_bus.readWord(id, SCSCL_MAX_ANGLE_LIMIT_L);
        if (saved_min < 0 || saved_max < 0) {
            log_wheel_fail(id, saved_min, saved_max);
            return false;
        }
        if (saved_min == 0 && saved_max == 0) {
            _wheel_ready = true;
            Serial.printf("[tank] yaw id=%d already wheel mode\\n", id);
            return true;
        }

        {
            // 公式ファームへ戻すとき、サーボ EEPROM の角度制限を書き戻すための控え。
            // 名前空間 servo（原点）には書かない。
            Settings settings("tank", true);
            settings.SetInt("yaw_min", saved_min);
            settings.SetInt("yaw_max", saved_max);
            settings.SetInt("yaw_ok", 1);
        }

        _scs_bus.unLockEprom(id);
        const int wrote = _scs_bus.PWMMode(id);
        _scs_bus.LockEprom(id);
        delay(50);

        int now_min = _scs_bus.readWord(id, SCSCL_MIN_ANGLE_LIMIT_L);
        int now_max = _scs_bus.readWord(id, SCSCL_MAX_ANGLE_LIMIT_L);
        if (now_min < 0 || now_max < 0) {
            delay(50);
            now_min = _scs_bus.readWord(id, SCSCL_MIN_ANGLE_LIMIT_L);
            now_max = _scs_bus.readWord(id, SCSCL_MAX_ANGLE_LIMIT_L);
        }
        if (now_min != 0 || now_max != 0) {
            log_wheel_fail(id, now_min, now_max);
            Serial.printf("[tank] yaw id=%d wheel write=%d saved %d..%d\\n", id, wrote, saved_min, saved_max);
            return false;
        }

        _wheel_ready = true;
        Serial.printf("[tank] yaw id=%d wheel mode %d..%d -> 0\\n", id, saved_min, saved_max);
        return true;
    }

    // HAKAlien が首の角度を使うとき。ホイールの 0,0 制限を位置モードへ戻す。
    void restore_position_mode()
    {
        _wheel_ready = false;
        const int id = _config.id;
        int min_angle = _scs_bus.readWord(id, SCSCL_MIN_ANGLE_LIMIT_L);
        int max_angle = _scs_bus.readWord(id, SCSCL_MAX_ANGLE_LIMIT_L);
        if (min_angle < 0 || max_angle < 0) {
            Serial.printf("[hakalien] yaw id=%d angle limit read failed\\n", id);
            _current_mode = Mode::Position;
            return;
        }
        if (min_angle != 0 || max_angle != 0) {
            _current_mode = Mode::Position;
            Serial.printf("[hakalien] yaw id=%d position %d..%d\\n", id, min_angle, max_angle);
            return;
        }

        int restore_min = 0;
        int restore_max = 1000;
        const char* source = "full";
        {
            Settings settings("tank", false);
            if (settings.GetInt("yaw_ok", 0) == 1) {
                const int saved_min = settings.GetInt("yaw_min", -1);
                const int saved_max = settings.GetInt("yaw_max", -1);
                if (saved_min >= 0 && saved_max > saved_min && saved_max <= 1023) {
                    restore_min = saved_min;
                    restore_max = saved_max;
                    source = "nvs";
                }
            }
        }

        _scs_bus.EnableTorque(id, 0);
        delay(5);
        _scs_bus.unLockEprom(id);
        const int wrote_min = _scs_bus.writeWord(id, SCSCL_MIN_ANGLE_LIMIT_L, static_cast<u16>(restore_min));
        const int wrote_max = _scs_bus.writeWord(id, SCSCL_MAX_ANGLE_LIMIT_L, static_cast<u16>(restore_max));
        _scs_bus.LockEprom(id);
        delay(20);
        _current_mode = Mode::Position;
        Serial.printf("[hakalien] yaw id=%d restore %d..%d %s write %d %d\\n", id, restore_min, restore_max, source,
                      wrote_min, wrote_max);
    }

"""


REQUEST = """static std::atomic<bool> gYawPositionRequest{false};

void stackchanYawUsePosition()
{
    gYawPositionRequest.store(true);
}

"""


def ensure_request(text):
    if "void stackchanYawUsePosition()" in text:
        return text
    needle = "class ScsServo : public stackchan::motion::Servo {"
    if needle not in text:
        raise SystemExit("yaw wheel patch: ScsServo was not found")
    if "#include <atomic>" not in text:
        old = "#include <esp_log.h>\n"
        if old not in text:
            raise SystemExit("yaw wheel patch: esp_log.h include was not found")
        text = text.replace(old, old + "#include <atomic>\n", 1)
    return text.replace(needle, REQUEST + needle, 1)


def align_names(text):
    updated = text.replace("[heian]", "[hakalien]")
    updated = updated.replace(
        "平安京が位置モードを要求していても",
        "HAKAlien が位置モードを要求していても",
    )
    updated = updated.replace(
        "平安京が首の角度を使うとき",
        "HAKAlien が首の角度を使うとき",
    )
    return updated


def patch_text(text):
    original = text
    text = align_names(text)
    if MARKER in text:
        return text, text != original
    if PREVIOUS in text:
        start = text.find("    // TANK_WHEEL_MODE_1\n")
        end = text.find("    void check_mode(Mode targetMode)")
        if start < 0 or end < 0 or end <= start:
            raise SystemExit("yaw wheel patch: cannot upgrade wheel mode 1")
        text = text[:start] + NEW + text[end:]
        return ensure_request(text), True
    start = text.find("    void rotate(int velocity) override")
    end = text.find("    void check_mode(Mode targetMode)")
    if start < 0 or end < 0 or end <= start:
        raise SystemExit("yaw wheel patch: rotate() or check_mode() was not found")
    body = text[start:end]
    if "check_mode(Mode::PWM)" not in body or "_scs_bus.WritePWM" not in body:
        raise SystemExit("yaw wheel patch: rotate() is not the original BSP body")
    if "private:" not in body:
        raise SystemExit("yaw wheel patch: private section was not inside the replacement range")
    text = text[:start] + NEW + text[end:]
    return ensure_request(text), True


def patch_file(path):
    with open(path, encoding="utf-8") as handle:
        text = handle.read()
    updated, changed = patch_text(text)
    if not changed:
        print(f"yaw wheel patch already applied: {path}")
        return
    with open(path, "w", encoding="utf-8") as handle:
        handle.write(updated)
    print(f"yaw wheel patch applied: {path}")


def lib_cpp(env):
    return os.path.join(
        env.subst("$PROJECT_LIBDEPS_DIR"),
        env.subst("$PIOENV"),
        "M5StackChan",
        "src",
        "M5StackChan.cpp",
    )


try:
    Import("env")  # noqa: F821  PlatformIO が用意する
except NameError:
    env = None

if env is not None:
    cpp = lib_cpp(env)
    if not os.path.isfile(cpp):
        raise SystemExit(f"yaw wheel patch: missing {cpp}")
    patch_file(cpp)
elif __name__ == "__main__":
    if len(sys.argv) != 2:
        raise SystemExit("usage: patch_yaw_wheel.py M5StackChan.cpp")
    patch_file(sys.argv[1])
