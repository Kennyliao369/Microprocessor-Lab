// PersonDetector：YOLOv3-tiny（OpenCV dnn，CPU）偵測畫面中的人
//
// TX2 的 OpenCV 是 4.1.1，不支援 YOLOv4，所以用 YOLOv3-tiny 的
// Darknet cfg/weights。只保留 COCO 類別 0（person）。
#pragma once

#include <QString>
#include <opencv2/core.hpp>
#include <opencv2/dnn.hpp>
#include <vector>

class PersonDetector {
public:
    PersonDetector(const QString &cfg, const QString &weights,
                   int inputSize, float confThreshold, float nmsThreshold);

    bool isReady() const { return m_ready; }
    QString error() const { return m_error; }

    std::vector<cv::Rect> detect(const cv::Mat &bgr);

private:
    cv::dnn::Net m_net;
    std::vector<cv::String> m_outNames;
    int m_inputSize;
    float m_conf;
    float m_nms;
    bool m_ready = false;
    QString m_error;
};
