// HomeController 實作
#include "logic/HomeController.h"

#include <QTimer>

#include "core/FrameBuffer.h"
#include "core/HomeState.h"
#include "workers/CameraWorker.h"

namespace {
constexpr int kArmDelayMs = 5000;   // 按下離家警戒後 5 秒才開始偵測，讓人有時間離開
constexpr int kNearSamples = 3;     // 超音波連續 3 次在範圍內才算有人靠近
} // namespace

HomeController::HomeController(const AppConfig &cfg, HomeState *state, FrameBuffer *frames,
                               CameraWorker *camera, QObject *parent)
    : QObject(parent), m_light(cfg.light), m_humidity(cfg.humidity), m_alarmCfg(cfg.alarm),
      m_approachMm(cfg.vault.approachMm), m_state(state), m_frames(frames), m_camera(camera)
{
    m_alarmTimer = new QTimer(this);
    m_alarmTimer->setSingleShot(true);
    connect(m_alarmTimer, &QTimer::timeout, this, &HomeController::silenceAlarm);

    m_warningTimer = new QTimer(this);
    m_warningTimer->setSingleShot(true);
    connect(m_warningTimer, &QTimer::timeout, this, [this]() {
        m_state->update([](HomeData &h) { h.warning = false; });
    });

    refreshOutputs();
}

// ---------------------------------------------------------------
// 模式切換
// ---------------------------------------------------------------
void HomeController::setMode(Mode mode)
{
    if (mode == m_mode)
        return;
    m_mode = mode;
    m_nearCount = 0;
    if (mode == Mode::Away) {
        m_armedSince.start();
        emit message(QStringLiteral("離家警戒：%1 秒後開始偵測").arg(kArmDelayMs / 1000));
    } else {
        emit message(QStringLiteral("切換到%1").arg(modeText(mode)));
        silenceAlarm();
    }

    emit beep(1, 80);
    emit modeChanged(mode);
    refreshOutputs();
}

// 離家警戒生效：過了出門延遲，且不在授權的保險室流程中
bool HomeController::awayArmed() const
{
    return m_mode == Mode::Away && m_vault == VaultPhase::Idle &&
           m_armedSince.isValid() && m_armedSince.elapsed() >= kArmDelayMs;
}

// ---------------------------------------------------------------
// 門檻調整（設定頁）
// ---------------------------------------------------------------
void HomeController::setLightThresholds(int nightOn, int nightOff, int veryDark)
{
    m_light.nightOn = nightOn;
    m_light.nightOff = nightOff;
    m_light.veryDark = veryDark;
    refreshOutputs();
}

void HomeController::setHumidityThresholds(double highPct, double okPct)
{
    m_humidity.highPct = highPct;
    m_humidity.okPct = okPct;
}

// ---------------------------------------------------------------
// 警報與警告
// ---------------------------------------------------------------
void HomeController::silenceAlarm()
{
    m_alarmTimer->stop();
    m_state->update([](HomeData &h) { h.alarm = false; });
}

void HomeController::flashWarning(int ms)
{
    m_state->update([](HomeData &h) { h.warning = true; });
    m_warningTimer->start(ms);
}

void HomeController::triggerIntrusion(const QString &reason)
{
    m_state->update([](HomeData &h) { h.alarm = true; });
    m_alarmTimer->start(m_alarmCfg.durationS * 1000);

    // 有冷卻時間，避免手機被洗版
    if (!m_lastAlert.isValid() || m_lastAlert.elapsed() > m_alarmCfg.cooldownS * 1000) {
        m_lastAlert.start();
        const QString text = QStringLiteral("離家警戒：%1").arg(reason);
        emit message(text);
        emit alert("intrusion", text, m_frames->jpeg());
    }
}

// ---------------------------------------------------------------
// 感測器更新：每種感測器各自判斷，某個裝置失效不影響其他判斷
// ---------------------------------------------------------------
void HomeController::onSensors(const SensorData &d)
{
    if (d.adcOk)
        updateNight(d);
    if (d.alphaOk) {
        updateHumidity(d);
        updateApproach(d);
    }
    refreshOutputs();
}

// 日夜：暗度加遲滯
void HomeController::updateNight(const SensorData &d)
{
    m_darkness = d.darkness;

    bool night = m_night;
    if (!m_night && d.darkness >= m_light.nightOn)
        night = true;
    else if (m_night && d.darkness <= m_light.nightOff)
        night = false;

    if (night != m_night) {
        m_night = night;
        emit message(night ? QStringLiteral("天色變暗，夜間守護啟動：開啟攝影機與情境照明")
                           : QStringLiteral("天亮了，夜間守護關閉"));
        emit nightChanged(night);
    }
}

// 防潮：濕度加遲滯，超過門檻時推送一次
void HomeController::updateHumidity(const SensorData &d)
{
    if (!d.dhtOk)
        return;

    bool humid = m_humid;
    if (!m_humid && d.humidity >= m_humidity.highPct)
        humid = true;
    else if (m_humid && d.humidity <= m_humidity.okPct)
        humid = false;
    if (humid == m_humid)
        return;

    m_humid = humid;
    m_state->update([humid](HomeData &h) { h.humid = humid; });
    if (humid) {
        const QString text = QStringLiteral("保險室濕度過高：%1%（門檻 %2%），請開啟除濕")
                                 .arg(d.humidity, 0, 'f', 1).arg(m_humidity.highPct, 0, 'f', 0);
        emit message(text);
        emit alert("humidity", text, QByteArray());
        emit beep(2, 150);
    } else {
        emit message(QStringLiteral("保險室濕度恢復正常：%1%").arg(d.humidity, 0, 'f', 1));
    }
}

// 離家警戒：有人靠近保險室門口
void HomeController::updateApproach(const SensorData &d)
{
    const bool near = d.distanceMm > 0 && d.distanceMm <= m_approachMm;
    m_nearCount = near ? m_nearCount + 1 : 0;
    if (awayArmed() && m_nearCount == kNearSamples)
        triggerIntrusion(QStringLiteral("有人靠近保險室（%1 cm）").arg(d.distanceMm / 10));
}

void HomeController::onVision(const VisionResult &r)
{
    if (awayArmed() && r.motion)
        triggerIntrusion(QStringLiteral("攝影機偵測到異常動態"));
}

void HomeController::onVaultPhase(VaultPhase phase)
{
    m_vault = phase;
    refreshOutputs();
}

// ---------------------------------------------------------------
// 依目前狀態更新：情境燈顆數、攝影機開關
// ---------------------------------------------------------------
void HomeController::refreshOutputs()
{
    int scene = 0;
    if (m_mode == Mode::Home && m_night)
        scene = m_darkness >= m_light.veryDark ? 2 : 1;

    const bool cameraActive = m_night || m_mode == Mode::Away || m_vault != VaultPhase::Idle;
    m_camera->setActive(cameraActive);

    const Mode mode = m_mode;
    const bool night = m_night;
    m_state->update([=](HomeData &h) {
        h.mode = mode;
        h.night = night;
        h.sceneLights = scene;
        h.cameraActive = cameraActive;
    });
}
