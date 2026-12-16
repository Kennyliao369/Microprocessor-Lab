// CameraWorker：攝影機擷取執行緒（任務平行之一）
//
// 用 GStreamer（nvarguscamerasrc）開 TX2 板載 CSI 攝影機。
// setActive(true) 才會擷取；關閉超過 3 秒就釋放攝影機。
// 每張影像寫進 FrameBuffer（給視覺與抓拍），
// 另外依 ui_fps 轉成 QImage 發給 GUI 顯示。
#pragma once

#include <QImage>
#include <QThread>
#include <atomic>

#include "core/Config.h"

class FrameBuffer;
class HomeState;
struct WorkerStat;

class CameraWorker : public QThread {
    Q_OBJECT
public:
    CameraWorker(const AppConfig &cfg, HomeState *state, FrameBuffer *frames);

    void setActive(bool active) { m_active = active; }

signals:
    void frameReady(const QImage &image);
    void cameraError(const QString &message);

protected:
    void run() override;

private:
    AppConfig m_cfg;
    HomeState *m_state;
    FrameBuffer *m_frames;
    std::atomic<bool> m_active{false};
    WorkerStat *m_stat;
};
