// ParallelScan 實作
#include "vision/ParallelScan.h"

#include <functional>
#include <mutex>
#include <opencv2/imgproc.hpp>
#include <thread>
#include <vector>

namespace {

// ---------------------------------------------------------------
// 把 [0, rows) 切成 workers 條，每條開一個執行緒執行 fn(r0, r1)
// ---------------------------------------------------------------
void forEachStrip(int rows, int workers, const std::function<void(int, int)> &fn)
{
    workers = std::max(1, std::min(workers, rows));
    std::vector<std::thread> pool;
    pool.reserve(size_t(workers));
    for (int i = 0; i < workers; i++) {
        const int r0 = rows * i / workers;
        const int r1 = rows * (i + 1) / workers;
        pool.emplace_back(fn, r0, r1);
    }
    for (auto &t : pool)
        t.join();
}

} // namespace

double ParallelScan::countBadge(const cv::Mat &bgr, const cv::Rect &roi, const HsvRange &range) const
{
    const cv::Rect area = roi & cv::Rect(0, 0, bgr.cols, bgr.rows);
    if (area.area() <= 0)
        return 0.0;

    const cv::Mat region = bgr(area);
    long total = 0;
    std::mutex totalMutex;   // 保護 total（公共資源）

    forEachStrip(region.rows, m_workers, [&](int r0, int r1) {
        cv::Mat hsv, mask;
        cv::cvtColor(region.rowRange(r0, r1), hsv, cv::COLOR_BGR2HSV);
        cv::inRange(hsv, cv::Scalar(range.hLow, range.sLow, range.vLow),
                    cv::Scalar(range.hHigh, 255, 255), mask);
        const int count = cv::countNonZero(mask);

        std::lock_guard<std::mutex> lock(totalMutex);
        total += count;
    });

    return double(total) / double(area.area());
}

double ParallelScan::countMotion(const cv::Mat &prevGray, const cv::Mat &gray, int diffThreshold) const
{
    if (prevGray.empty() || prevGray.size() != gray.size())
        return 0.0;

    long total = 0;
    std::mutex totalMutex;

    forEachStrip(gray.rows, m_workers, [&](int r0, int r1) {
        cv::Mat diff, mask;
        cv::absdiff(prevGray.rowRange(r0, r1), gray.rowRange(r0, r1), diff);
        cv::threshold(diff, mask, diffThreshold, 255, cv::THRESH_BINARY);
        const int count = cv::countNonZero(mask);

        std::lock_guard<std::mutex> lock(totalMutex);
        total += count;
    });

    return double(total) / double(gray.total());
}
