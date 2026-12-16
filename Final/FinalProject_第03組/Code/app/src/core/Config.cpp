// AppConfig::load：用 QSettings 讀 ini
#include "core/Config.h"

#include <QDir>
#include <QFileInfo>
#include <QSettings>

namespace {

const char *kDefaultPipeline =
    "nvarguscamerasrc ! video/x-raw(memory:NVMM), width=1280, height=720, framerate=30/1 "
    "! nvvidconv flip-method=0 ! video/x-raw, width=640, height=360, format=BGRx "
    "! videoconvert ! video/x-raw, format=BGR ! appsink drop=1 max-buffers=1";

// 相對路徑轉成以 ini 目錄為基準的絕對路徑
QString resolve(const QDir &base, const QString &p)
{
    if (p.isEmpty() || QFileInfo(p).isAbsolute())
        return p;
    return base.absoluteFilePath(p);
}

} // namespace

AppConfig AppConfig::load(const QString &path)
{
    AppConfig c;
    QSettings s(path, QSettings::IniFormat);
    s.setIniCodec("UTF-8");
    const QDir base = QFileInfo(path).absoluteDir();

    // [device]
    s.beginGroup("device");
    c.device.vault = s.value("vault", c.device.vault).toString();
    c.device.alpha = s.value("alpha", c.device.alpha).toString();
    c.device.spi = s.value("spi", c.device.spi).toString();
    c.device.spiSpeedHz = s.value("spi_speed_hz", c.device.spiSpeedHz).toInt();
    c.device.i2c = s.value("i2c", c.device.i2c).toString();
    c.device.lcdAddr = s.value("lcd_addr", "0").toString().toInt(nullptr, 0);
    s.endGroup();

    // [adc]
    s.beginGroup("adc");
    c.adc.lightCh = s.value("light_ch", c.adc.lightCh).toInt();
    c.adc.joyXCh = s.value("joy_x_ch", c.adc.joyXCh).toInt();
    c.adc.joyYCh = s.value("joy_y_ch", c.adc.joyYCh).toInt();
    c.adc.joySwCh = s.value("joy_sw_ch", c.adc.joySwCh).toInt();
    s.endGroup();

    // [light]
    s.beginGroup("light");
    c.light.darkHigh = s.value("dark_high", c.light.darkHigh).toBool();
    c.light.nightOn = s.value("night_on", c.light.nightOn).toInt();
    c.light.nightOff = s.value("night_off", c.light.nightOff).toInt();
    c.light.veryDark = s.value("very_dark", c.light.veryDark).toInt();
    s.endGroup();

    // [joystick]
    s.beginGroup("joystick");
    c.joystick.swapXY = s.value("swap_xy", c.joystick.swapXY).toBool();
    c.joystick.invertX = s.value("invert_x", c.joystick.invertX).toBool();
    c.joystick.invertY = s.value("invert_y", c.joystick.invertY).toBool();
    c.joystick.low = s.value("low", c.joystick.low).toInt();
    c.joystick.high = s.value("high", c.joystick.high).toInt();
    c.joystick.pressedBelow = s.value("pressed_below", c.joystick.pressedBelow).toInt();
    c.joystick.repeatMs = s.value("repeat_ms", c.joystick.repeatMs).toInt();
    s.endGroup();

    // [camera]
    s.beginGroup("camera");
    c.camera.pipeline = s.value("pipeline", kDefaultPipeline).toString();
    c.camera.uiFps = s.value("ui_fps", c.camera.uiFps).toInt();
    s.endGroup();

    // [vision]
    s.beginGroup("vision");
    c.vision.cfg = resolve(base, s.value("cfg", "models/yolov3-tiny.cfg").toString());
    c.vision.weights = resolve(base, s.value("weights", "models/yolov3-tiny.weights").toString());
    c.vision.inputSize = s.value("input_size", c.vision.inputSize).toInt();
    c.vision.confThreshold = s.value("conf", c.vision.confThreshold).toFloat();
    c.vision.nmsThreshold = s.value("nms", c.vision.nmsThreshold).toFloat();
    c.vision.workers = qMax(1, s.value("workers", c.vision.workers).toInt());
    c.vision.badgeHLow = s.value("badge_h_low", c.vision.badgeHLow).toInt();
    c.vision.badgeHHigh = s.value("badge_h_high", c.vision.badgeHHigh).toInt();
    c.vision.badgeSLow = s.value("badge_s_low", c.vision.badgeSLow).toInt();
    c.vision.badgeVLow = s.value("badge_v_low", c.vision.badgeVLow).toInt();
    c.vision.badgeRatio = s.value("badge_ratio", c.vision.badgeRatio).toDouble();
    c.vision.motionRatio = s.value("motion_ratio", c.vision.motionRatio).toDouble();
    s.endGroup();

    // [vault]
    s.beginGroup("vault");
    c.vault.approachMm = s.value("approach_mm", c.vault.approachMm).toInt();
    c.vault.holdMs = s.value("hold_ms", c.vault.holdMs).toInt();
    c.vault.verifyTimeoutS = s.value("verify_timeout_s", c.vault.verifyTimeoutS).toInt();
    c.vault.openSecs = s.value("open_secs", c.vault.openSecs).toInt();
    c.vault.failLimit = s.value("fail_limit", c.vault.failLimit).toInt();
    c.vault.lockoutS = s.value("lockout_s", c.vault.lockoutS).toInt();
    c.vault.requirePerson = s.value("require_person", c.vault.requirePerson).toBool();
    c.vault.pinLength = qBound(1, s.value("pin_length", c.vault.pinLength).toInt(), 8);
    s.endGroup();

    // [server]
    s.beginGroup("server");
    c.server.url = s.value("url", c.server.url).toString();
    c.server.pollMs = s.value("poll_ms", c.server.pollMs).toInt();
    s.endGroup();

    // [humidity]
    s.beginGroup("humidity");
    c.humidity.highPct = s.value("high_pct", c.humidity.highPct).toDouble();
    c.humidity.okPct = s.value("ok_pct", c.humidity.okPct).toDouble();
    s.endGroup();

    // [alarm]
    s.beginGroup("alarm");
    c.alarm.durationS = s.value("duration_s", c.alarm.durationS).toInt();
    c.alarm.cooldownS = s.value("cooldown_s", c.alarm.cooldownS).toInt();
    s.endGroup();

    return c;
}
