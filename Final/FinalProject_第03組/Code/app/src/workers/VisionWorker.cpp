// VisionWorker 實作
#include "workers/VisionWorker.h"

#include <QElapsedTimer>
#include <opencv2/imgproc.hpp>

#include "core/FrameBuffer.h"
#include "core/HomeState.h"
#include "core/ThreadStats.h"
#include "vision/ParallelScan.h"
#include "vision/PersonDetector.h"

namespace {

QRect toQRect(const cv::Rect &r)
{
    return QRect(r.x, r.y, r.width, r.height);
}

} // namespace

VisionWorker::VisionWorker(const AppConfig &cfg, HomeState *state, FrameBuffer *frames)
    : m_cfg(cfg), m_state(state), m_frames(frames)
{
    m_stat = ThreadStats::instance().add("VisionWorker", "YOLO 人物偵測、顏色、動態");
}

void VisionWorker::run()
{
    const VisionConfig &vc = m_cfg.vision;

    // ---- 模型在這個執行緒載入（載入要幾秒，不能卡 GUI）----
    PersonDetector detector(vc.cfg, vc.weights, vc.inputSize, vc.confThreshold, vc.nmsThreshold);
    emit detectorStatus(detector.isReady(),
                        detector.isReady() ? QStringLiteral("YOLOv3-tiny 已載入") : detector.error());

    const ParallelScan scan(vc.workers);
    const HsvRange badgeRange{vc.badgeHLow, vc.badgeHHigh, vc.badgeSLow, vc.badgeVLow};

    cv::Mat frame, small, gray, prevGray;
    qint64 lastSeq = -1;
    QElapsedTimer fpsClock;
    fpsClock.start();
    double fps = 0.0;

    while (!isInterruptionRequested()) {
        // ---- 等新影像；攝影機關閉時清空結果 ----
        qint64 seq = 0;
        const bool got = m_frames->latest(frame, &seq);
        if (!got && lastSeq != -1) {
            lastSeq = -1;
            prevGray.release();
            VisionResult idle;
            idle.detectorReady = detector.isReady();
            m_state->update([&idle](HomeData &h) { h.vision = idle; });
            emit visionUpdated(idle);
        }
        if (!got || seq == lastSeq) {
            msleep(20);
            continue;
        }
        lastSeq = seq;

        LoopTimer loop(m_stat);
        QElapsedTimer infer;
        infer.start();
        VisionResult r;
        r.frameSeq = seq;
        r.frameSize = QSize(frame.cols, frame.rows);
        r.detectorReady = detector.isReady();

        // ---- 1. 人物偵測 ----
        std::vector<cv::Rect> persons = detector.detect(frame);
        if (detector.isReady())
            r.personCount = int(persons.size());
        for (const cv::Rect &p : persons)
            r.persons.push_back(toQRect(p));

        // ---- 2. 識別證顏色：有偵測到人就只看人的框，沒有模型就看整張 ----
        std::vector<cv::Rect> regions = persons;
        if (!detector.isReady())
            regions.push_back(cv::Rect(0, 0, frame.cols, frame.rows));
        for (const cv::Rect &roi : regions) {
            const double ratio = scan.countBadge(frame, roi, badgeRange);
            r.badgeRatio = std::max(r.badgeRatio, ratio);
            if (ratio >= vc.badgeRatio)
                r.badgeRegions.push_back(toQRect(roi));
        }
        r.badge = !r.badgeRegions.isEmpty();

        // ---- 3. 動態偵測：縮成 160 寬的灰階再比較 ----
        cv::resize(frame, small, cv::Size(160, 160 * frame.rows / frame.cols));
        cv::cvtColor(small, gray, cv::COLOR_BGR2GRAY);
        cv::GaussianBlur(gray, gray, cv::Size(5, 5), 0);
        r.motionRatio = scan.countMotion(prevGray, gray);
        r.motion = r.motionRatio >= vc.motionRatio;
        gray.copyTo(prevGray);

        // ---- 統計 ----
        r.inferMs = infer.nsecsElapsed() / 1e6;
        const double dt = fpsClock.restart() / 1000.0;
        if (dt > 0)
            fps = fps * 0.8 + (1.0 / dt) * 0.2;
        r.fps = fps;

        m_state->update([&r](HomeData &h) { h.vision = r; });
        emit visionUpdated(r);
    }
}
