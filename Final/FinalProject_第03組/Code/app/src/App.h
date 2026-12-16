// App：建立所有元件並接線
//
// 執行緒配置：
//   main          UI、HomeController、VaultController、DoorPanel
//   SensorWorker  感測器讀取（QThread + QTimer）
//   OutputWorker  LED 與蜂鳴器（QThread + QTimer）
//   NetWorker     伺服器通訊（QThread + 事件迴圈）
//   LcdWorker     LCD 顯示（QThread + 事件迴圈）
//   CameraWorker  攝影機擷取（QThread::run 迴圈）
//   VisionWorker  AI 視覺（QThread::run 迴圈，內部再開資料平行執行緒）
// 跨執行緒一律用 signal/slot（queued）或有 mutex 保護的共用物件。
#pragma once

#include <QObject>
#include <memory>

#include "core/Config.h"
#include "core/FrameBuffer.h"
#include "core/HomeState.h"

class AlphaDevice;
class CameraWorker;
class DoorPanel;
class HomeController;
class LcdWorker;
class MainWindow;
class NetWorker;
class OutputWorker;
class QThread;
class SensorWorker;
class VaultController;
class VaultDevice;
class VisionWorker;

class App : public QObject {
    Q_OBJECT
public:
    explicit App(const QString &configPath);
    ~App() override;

    void start();

private:
    void moveWorker(QObject *worker, QThread *thread, const char *startSlot);
    void wire();
    void reportDevices();

    AppConfig m_cfg;
    HomeState m_state;
    FrameBuffer m_frames;

    // 硬體（多執行緒共用，內部有 mutex）
    std::unique_ptr<AlphaDevice> m_alpha;
    std::unique_ptr<VaultDevice> m_vault;

    // 執行緒與 worker（worker 在執行緒結束時 deleteLater）
    QThread *m_sensorThread;
    QThread *m_outputThread;
    QThread *m_netThread;
    QThread *m_lcdThread;
    SensorWorker *m_sensor;
    OutputWorker *m_output;
    NetWorker *m_net;
    LcdWorker *m_lcd;
    CameraWorker *m_camera;
    VisionWorker *m_vision;

    // 主執行緒邏輯與畫面
    HomeController *m_home;
    VaultController *m_vaultCtl;
    DoorPanel *m_door;
    std::unique_ptr<MainWindow> m_window;
};
