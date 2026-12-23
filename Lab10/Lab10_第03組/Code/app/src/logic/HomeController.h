// HomeController：居家情境邏輯（主執行緒）
//
//   模式切換   回家 / 劇院 / 離家警戒（GUI 快捷鍵或門口搖桿選單）
//   日夜判斷   光敏電阻暗度加遲滯，天黑進入「夜間守護」
//   情境照明   回家模式依暗度亮 0~2 顆 LED；劇院、離家全關
//   攝影機     夜間、離家警戒、保險室流程進行中才開啟
//   入侵警報   離家警戒時，有人靠近保險室（超音波）或畫面出現動態，推送手機並抓拍
//   保險室防潮 DHT11 濕度超過門檻時紅燈閃爍、推送手機，回到門檻以下自動解除
#pragma once

#include <QElapsedTimer>
#include <QObject>

#include "core/Config.h"
#include "core/Types.h"

class CameraWorker;
class FrameBuffer;
class HomeState;
class QTimer;

class HomeController : public QObject {
    Q_OBJECT
public:
    HomeController(const AppConfig &cfg, HomeState *state, FrameBuffer *frames,
                   CameraWorker *camera, QObject *parent = nullptr);

    Mode mode() const { return m_mode; }

public slots:
    void setMode(Mode mode);
    void silenceAlarm();
    void flashWarning(int ms);
    void setLightThresholds(int nightOn, int nightOff, int veryDark);
    void setHumidityThresholds(double highPct, double okPct);
    void setApproachMm(int mm) { m_approachMm = mm; }

    void onSensors(const SensorData &d);
    void onVision(const VisionResult &r);
    void onVaultPhase(VaultPhase phase);

signals:
    void modeChanged(Mode mode);
    void nightChanged(bool night);
    void alert(const QString &kind, const QString &message, const QByteArray &jpeg);
    void beep(int times, int ms);
    void message(const QString &text);

private:
    bool awayArmed() const;
    void updateNight(const SensorData &d);
    void updateHumidity(const SensorData &d);
    void updateApproach(const SensorData &d);
    void triggerIntrusion(const QString &reason);
    void refreshOutputs();

    LightConfig m_light;
    HumidityConfig m_humidity;
    AlarmConfig m_alarmCfg;
    int m_approachMm;
    HomeState *m_state;
    FrameBuffer *m_frames;
    CameraWorker *m_camera;

    Mode m_mode = Mode::Home;
    bool m_night = false;
    int m_darkness = 0;
    bool m_humid = false;
    int m_nearCount = 0;            // 連續幾次讀到有人靠近（濾掉超音波雜訊）
    VaultPhase m_vault = VaultPhase::Idle;

    QElapsedTimer m_armedSince;     // 離家警戒的出門延遲
    QElapsedTimer m_lastAlert;      // 入侵警報推送冷卻
    QTimer *m_alarmTimer;
    QTimer *m_warningTimer;
};
