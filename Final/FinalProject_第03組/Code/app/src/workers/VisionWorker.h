// VisionWorker：AI 視覺執行緒（任務平行之一，內部再做資料平行）
//
// 有新影像就處理一次：
//   1. YOLOv3-tiny 偵測人（PersonDetector）
//   2. 每個人的框內算識別證顏色比例（ParallelScan，切條平行）
//   3. 縮小灰階後與上一張比較，算動態比例（ParallelScan，切條平行）
// 結果寫進 HomeState 並發出 visionUpdated。
#pragma once

#include <QThread>

#include "core/Config.h"
#include "core/Types.h"

class FrameBuffer;
class HomeState;
struct WorkerStat;

class VisionWorker : public QThread {
    Q_OBJECT
public:
    VisionWorker(const AppConfig &cfg, HomeState *state, FrameBuffer *frames);

signals:
    void visionUpdated(const VisionResult &result);
    void detectorStatus(bool ready, const QString &message);

protected:
    void run() override;

private:
    AppConfig m_cfg;
    HomeState *m_state;
    FrameBuffer *m_frames;
    WorkerStat *m_stat;
};
