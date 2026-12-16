// PersonDetector 實作
#include "vision/PersonDetector.h"

#include <QFileInfo>

PersonDetector::PersonDetector(const QString &cfg, const QString &weights,
                               int inputSize, float confThreshold, float nmsThreshold)
    : m_inputSize(inputSize), m_conf(confThreshold), m_nms(nmsThreshold)
{
    if (!QFileInfo::exists(cfg) || !QFileInfo::exists(weights)) {
        m_error = QStringLiteral("找不到模型檔（請先執行 tools/get_model.sh）");
        return;
    }

    try {
        m_net = cv::dnn::readNetFromDarknet(cfg.toStdString(), weights.toStdString());
        m_net.setPreferableBackend(cv::dnn::DNN_BACKEND_OPENCV);
        m_net.setPreferableTarget(cv::dnn::DNN_TARGET_CPU);
        m_outNames = m_net.getUnconnectedOutLayersNames();
        m_ready = !m_net.empty();
    } catch (const cv::Exception &e) {
        m_error = QString::fromStdString(e.what());
    }
}

// ---------------------------------------------------------------
// 推論：blob -> forward -> 篩出 person -> NMS 去除重疊框
// YOLO 輸出每列：[cx, cy, w, h, objectness, class0, class1, ...]（皆為比例）
// ---------------------------------------------------------------
std::vector<cv::Rect> PersonDetector::detect(const cv::Mat &bgr)
{
    std::vector<cv::Rect> result;
    if (!m_ready || bgr.empty())
        return result;

    cv::Mat blob = cv::dnn::blobFromImage(bgr, 1.0 / 255.0, cv::Size(m_inputSize, m_inputSize),
                                          cv::Scalar(), true, false);
    m_net.setInput(blob);
    std::vector<cv::Mat> outs;
    m_net.forward(outs, m_outNames);

    std::vector<cv::Rect> boxes;
    std::vector<float> scores;
    for (const cv::Mat &out : outs) {
        for (int i = 0; i < out.rows; i++) {
            const float *row = out.ptr<float>(i);
            const float score = row[5];   // class 0 = person
            if (score < m_conf)
                continue;
            const int cx = int(row[0] * bgr.cols);
            const int cy = int(row[1] * bgr.rows);
            const int w = int(row[2] * bgr.cols);
            const int h = int(row[3] * bgr.rows);
            boxes.emplace_back(cx - w / 2, cy - h / 2, w, h);
            scores.push_back(score);
        }
    }

    std::vector<int> keep;
    cv::dnn::NMSBoxes(boxes, scores, m_conf, m_nms, keep);
    for (int idx : keep)
        result.push_back(boxes[size_t(idx)] & cv::Rect(0, 0, bgr.cols, bgr.rows));
    return result;
}
