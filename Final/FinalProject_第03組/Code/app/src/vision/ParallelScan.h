// ParallelScan：資料平行的影像統計
//
// 把影像依列切成 N 條，每條交給一個 std::thread 處理，
// 各執行緒算完自己那條的像素數後，在 std::mutex 保護下加總。
//   countBadge   HSV 範圍內（識別證顏色）的像素比例
//   countMotion  與前一張灰階影像差異超過門檻的像素比例
#pragma once

#include <opencv2/core.hpp>

struct HsvRange {
    int hLow, hHigh, sLow, vLow;
};

class ParallelScan {
public:
    explicit ParallelScan(int workers) : m_workers(workers) {}

    // roi 內符合顏色的像素比例 0~1
    double countBadge(const cv::Mat &bgr, const cv::Rect &roi, const HsvRange &range) const;

    // 兩張同尺寸灰階影像的差異像素比例 0~1
    double countMotion(const cv::Mat &prevGray, const cv::Mat &gray, int diffThreshold = 25) const;

    int workers() const { return m_workers; }

private:
    int m_workers;
};
