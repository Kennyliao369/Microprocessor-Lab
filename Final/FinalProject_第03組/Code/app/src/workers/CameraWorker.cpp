// CameraWorker 實作
#include "workers/CameraWorker.h"

#include <QElapsedTimer>
#include <opencv2/imgproc.hpp>
#include <opencv2/videoio.hpp>

#include "core/FrameBuffer.h"
#include "core/HomeState.h"
#include "core/ThreadStats.h"

CameraWorker::CameraWorker(const AppConfig &cfg, HomeState *state, FrameBuffer *frames)
    : m_cfg(cfg), m_state(state), m_frames(frames)
{
    m_stat = ThreadStats::instance().add("CameraWorker", "CSI 攝影機擷取（GStreamer）");
}

void CameraWorker::run()
{
    cv::VideoCapture cap;
    cv::Mat frame, rgb;
    QElapsedTimer inactiveFor, uiClock;
    inactiveFor.start();
    uiClock.start();
    bool reportedError = false;
    const qint64 uiIntervalMs = 1000 / qMax(1, m_cfg.camera.uiFps);

    auto setOk = [this](bool ok) { m_state->update([ok](HomeData &h) { h.cameraOk = ok; }); };

    while (!isInterruptionRequested()) {
        // ---- 不需要攝影機：等一下，關閉超過 3 秒就釋放 ----
        if (!m_active) {
            if (cap.isOpened() && inactiveFor.elapsed() > 3000) {
                cap.release();
                m_frames->clear();
                setOk(false);
            }
            msleep(100);
            continue;
        }
        inactiveFor.restart();

        // ---- 開啟攝影機（失敗就每 2 秒重試）----
        if (!cap.isOpened()) {
            if (!cap.open(m_cfg.camera.pipeline.toStdString(), cv::CAP_GSTREAMER)) {
                setOk(false);
                if (!reportedError)
                    emit cameraError(QStringLiteral("攝影機開啟失敗，請確認 GStreamer pipeline"));
                reportedError = true;
                msleep(2000);
                continue;
            }
            reportedError = false;
            setOk(true);
        }

        // ---- 擷取一張 ----
        LoopTimer loop(m_stat);
        if (!cap.read(frame) || frame.empty()) {
            cap.release();
            setOk(false);
            continue;
        }
        m_frames->put(frame);

        // ---- 依 ui_fps 節流送給 GUI ----
        if (uiClock.elapsed() >= uiIntervalMs) {
            uiClock.restart();
            cv::cvtColor(frame, rgb, cv::COLOR_BGR2RGB);
            QImage img(rgb.data, rgb.cols, rgb.rows, int(rgb.step), QImage::Format_RGB888);
            emit frameReady(img.copy());
        }
    }

    cap.release();
    setOk(false);
}
