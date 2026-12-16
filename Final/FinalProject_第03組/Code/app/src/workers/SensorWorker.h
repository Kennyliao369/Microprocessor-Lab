// SensorWorker：硬體感測器讀取執行緒（任務平行之一）
//
// 每 50ms：
//   1. MCP3008 讀光敏電阻與搖桿 X/Y/SW
//   2. /dev/alpha 讀超音波距離、DHT11 溫濕度、門鎖狀態
//   3. 寫進 HomeState，並發出 sensorsUpdated
//   4. 搖桿推動/按下時發出 joystick 事件（推住不放會重複）
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <memory>

#include "core/Config.h"
#include "core/Types.h"

class AlphaDevice;
class HomeState;
class Mcp3008;
class QTimer;
struct WorkerStat;

class SensorWorker : public QObject {
    Q_OBJECT
public:
    SensorWorker(const AppConfig &cfg, HomeState *state, AlphaDevice *alpha);
    ~SensorWorker() override;

public slots:
    void start();   // 在所屬執行緒內呼叫（QThread::started）
    void stop();

signals:
    void sensorsUpdated(const SensorData &data);
    void joystick(JoyDir dir);
    void deviceError(const QString &message);

private:
    void tick();
    void handleJoystick(const SensorData &d);

    AppConfig m_cfg;
    HomeState *m_state;
    AlphaDevice *m_alpha;
    std::unique_ptr<Mcp3008> m_adc;
    QTimer *m_timer = nullptr;
    WorkerStat *m_stat;

    // 搖桿方向的邊緣偵測與重複
    int m_heldDir = -1;
    QElapsedTimer m_heldSince;
    bool m_wasPressed = false;
};
