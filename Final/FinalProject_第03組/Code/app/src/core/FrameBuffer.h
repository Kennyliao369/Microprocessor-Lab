// FrameBuffer：攝影機最新一張影像
//
// CameraWorker 寫入、VisionWorker 與 VaultController（抓拍）讀取，
// 用 QMutex 保護；每次寫入 seq 加一，讀取端藉此判斷是否有新影像。
#pragma once

#include <QByteArray>
#include <QMutex>
#include <opencv2/core.hpp>

class FrameBuffer {
public:
    void put(const cv::Mat &bgr);
    void clear();

    // 取最新影像的複本；沒有影像回傳 false
    bool latest(cv::Mat &out, qint64 *seq = nullptr) const;
    qint64 seq() const;

    // 最新影像壓成 JPEG（抓拍上傳用），沒有影像回傳空
    QByteArray jpeg(int quality = 80) const;

private:
    mutable QMutex m_mutex;
    cv::Mat m_frame;
    qint64 m_seq = 0;
};
