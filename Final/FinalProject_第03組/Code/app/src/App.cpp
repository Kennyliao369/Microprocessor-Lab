// App 實作
#include "App.h"

#include <QMetaObject>
#include <QThread>

#include "hw/AlphaDevice.h"
#include "hw/VaultDevice.h"
#include "logic/DoorPanel.h"
#include "logic/HomeController.h"
#include "logic/VaultController.h"
#include "ui/AuditPage.h"
#include "ui/CameraView.h"
#include "ui/ControlPage.h"
#include "ui/MainWindow.h"
#include "ui/SettingsPage.h"
#include "workers/CameraWorker.h"
#include "workers/LcdWorker.h"
#include "workers/NetWorker.h"
#include "workers/OutputWorker.h"
#include "workers/SensorWorker.h"
#include "workers/VisionWorker.h"

App::App(const QString &configPath) : m_cfg(AppConfig::load(configPath))
{
    qRegisterMetaType<SensorData>("SensorData");
    qRegisterMetaType<VisionResult>("VisionResult");
    qRegisterMetaType<JoyDir>("JoyDir");

    // ---- 硬體 ----
    m_alpha.reset(new AlphaDevice(m_cfg.device.alpha));
    m_vault.reset(new VaultDevice(m_cfg.device.vault));

    // ---- worker 與執行緒 ----
    m_sensorThread = new QThread(this);
    m_outputThread = new QThread(this);
    m_netThread = new QThread(this);
    m_lcdThread = new QThread(this);
    m_sensor = new SensorWorker(m_cfg, &m_state, m_alpha.get());
    m_output = new OutputWorker(&m_state, m_alpha.get());
    m_net = new NetWorker(m_cfg, &m_state);
    m_lcd = new LcdWorker(m_cfg, &m_state);
    moveWorker(m_sensor, m_sensorThread, SLOT(start()));
    moveWorker(m_output, m_outputThread, SLOT(start()));
    moveWorker(m_net, m_netThread, SLOT(start()));
    moveWorker(m_lcd, m_lcdThread, SLOT(start()));

    m_camera = new CameraWorker(m_cfg, &m_state, &m_frames);
    m_vision = new VisionWorker(m_cfg, &m_state, &m_frames);

    // ---- 主執行緒 ----
    m_home = new HomeController(m_cfg, &m_state, &m_frames, m_camera, this);
    m_vaultCtl = new VaultController(m_cfg, &m_state, &m_frames, m_vault.get(), this);
    m_door = new DoorPanel(m_cfg, &m_state, this);
    m_window.reset(new MainWindow(m_cfg, &m_state, m_vault.get()));

    wire();
}

// worker 搬到執行緒：執行緒開始時呼叫 startSlot，結束時刪除 worker
void App::moveWorker(QObject *worker, QThread *thread, const char *startSlot)
{
    worker->moveToThread(thread);
    connect(thread, SIGNAL(started()), worker, startSlot);
    connect(thread, &QThread::finished, worker, &QObject::deleteLater);
}

// ---------------------------------------------------------------
// 接線：資料流向
// ---------------------------------------------------------------
void App::wire()
{
    MainWindow *w = m_window.get();
    ControlPage *control = w->control();

    // 感測器 -> 邏輯
    connect(m_sensor, &SensorWorker::sensorsUpdated, m_home, &HomeController::onSensors);
    connect(m_sensor, &SensorWorker::sensorsUpdated, m_vaultCtl, &VaultController::onSensors);
    connect(m_sensor, &SensorWorker::joystick, m_door, &DoorPanel::onJoystick);

    // 攝影機 / 視覺 -> 畫面與邏輯
    connect(m_camera, &CameraWorker::frameReady, control->camera(), &CameraView::setImage);
    connect(m_vision, &VisionWorker::visionUpdated, control->camera(), &CameraView::setVision);
    connect(m_vision, &VisionWorker::visionUpdated, m_home, &HomeController::onVision);
    connect(m_vision, &VisionWorker::visionUpdated, m_vaultCtl, &VaultController::onVision);
    connect(m_vision, &VisionWorker::detectorStatus, w, [w](bool ready, const QString &msg) {
        ready ? w->addEvent(msg) : w->addDeviceError(msg);
    });

    // 保險室 <-> 網路
    connect(m_vaultCtl, &VaultController::createRequest, m_net, &NetWorker::createRequest);
    connect(m_vaultCtl, &VaultController::stopPolling, m_net, &NetWorker::stopPolling);
    connect(m_net, &NetWorker::requestCreated, m_vaultCtl, &VaultController::onRequestCreated);
    connect(m_net, &NetWorker::requestFailed, m_vaultCtl, &VaultController::onRequestFailed);
    connect(m_net, &NetWorker::requestStatus, m_vaultCtl, &VaultController::onRequestStatus);
    connect(m_vaultCtl, &VaultController::alert, m_net, &NetWorker::postAlert);
    connect(m_home, &HomeController::alert, m_net, &NetWorker::postAlert);

    // 保險室 -> 其他元件
    connect(m_vaultCtl, &VaultController::phaseChanged, m_home, &HomeController::onVaultPhase);
    connect(m_vaultCtl, &VaultController::phaseChanged, m_door, &DoorPanel::onVaultPhase);
    connect(m_vaultCtl, &VaultController::lcdHint, m_door, &DoorPanel::onVaultHint);
    connect(m_vaultCtl, &VaultController::warning, m_home, &HomeController::flashWarning);
    connect(m_vaultCtl, &VaultController::logChanged, w->audit(), &AuditPage::refresh);
    connect(m_vaultCtl, &VaultController::passwordChangeResult,
            w->settings(), &SettingsPage::showPasswordResult);

    // 蜂鳴器提示音
    connect(m_home, &HomeController::beep, m_output, &OutputWorker::beep);
    connect(m_vaultCtl, &VaultController::beep, m_output, &OutputWorker::beep);
    connect(m_door, &DoorPanel::beep, m_output, &OutputWorker::beep);

    // 門口面板
    connect(m_door, &DoorPanel::show, m_lcd, &LcdWorker::show);
    connect(m_door, &DoorPanel::unlockRequested, m_vaultCtl, &VaultController::requestUnlock);
    connect(m_door, &DoorPanel::modeRequested, m_home, &HomeController::setMode);

    // GUI 操作
    connect(control, &ControlPage::modeClicked, m_home, &HomeController::setMode);
    connect(control, &ControlPage::silenceClicked, m_home, &HomeController::silenceAlarm);
    connect(control, &ControlPage::lockClicked, m_vaultCtl, &VaultController::lockNow);
    connect(w, &MainWindow::unlockRequested, m_vaultCtl, &VaultController::requestUnlock);
    connect(w->settings(), &SettingsPage::changePassword,
            m_vaultCtl, &VaultController::requestPasswordChange);
    connect(w->settings(), &SettingsPage::lightThresholdsChanged,
            m_home, &HomeController::setLightThresholds);
    connect(w->settings(), &SettingsPage::humidityThresholdsChanged,
            m_home, &HomeController::setHumidityThresholds);
    connect(w->settings(), &SettingsPage::approachChanged, m_vaultCtl, &VaultController::setApproachMm);
    connect(w->settings(), &SettingsPage::approachChanged, m_home, &HomeController::setApproachMm);

    // 事件紀錄與錯誤
    connect(m_home, &HomeController::message, w, &MainWindow::addEvent);
    connect(m_vaultCtl, &VaultController::message, w, &MainWindow::addEvent);
    connect(m_sensor, &SensorWorker::deviceError, w, &MainWindow::addDeviceError);
    connect(m_lcd, &LcdWorker::deviceError, w, &MainWindow::addDeviceError);
    connect(m_camera, &CameraWorker::cameraError, w, &MainWindow::addDeviceError);
}

void App::reportDevices()
{
    if (!m_vault->isOpen())
        m_window->addDeviceError(m_vault->error());
}

void App::start()
{
    reportDevices();
    m_sensorThread->start();
    m_outputThread->start();
    m_netThread->start();
    m_lcdThread->start();
    m_camera->start();
    m_vision->start();
    m_window->show();
    m_window->addEvent(QStringLiteral("系統啟動"));
}

// ---------------------------------------------------------------
// 關閉：先停迴圈型執行緒，再讓 worker 執行 stop、結束事件迴圈
// ---------------------------------------------------------------
App::~App()
{
    m_camera->requestInterruption();
    m_vision->requestInterruption();
    m_camera->wait();
    m_vision->wait();
    delete m_camera;
    delete m_vision;

    QMetaObject::invokeMethod(m_sensor, "stop", Qt::BlockingQueuedConnection);
    QMetaObject::invokeMethod(m_output, "stop", Qt::BlockingQueuedConnection);
    for (QThread *t : {m_sensorThread, m_outputThread, m_netThread, m_lcdThread}) {
        t->quit();
        t->wait();
    }
    m_window.reset();
}
