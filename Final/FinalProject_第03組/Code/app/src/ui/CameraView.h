// CameraView：顯示攝影機畫面並疊上 AI 辨識結果
//
// 綠框 = YOLO 偵測到的人，藍框 = 偵測到識別證顏色的區域
// 左上角顯示人數、識別證比例、動態比例、推論時間
#pragma once

#include <QImage>
#include <QWidget>

#include "core/Types.h"

class CameraView : public QWidget {
    Q_OBJECT
public:
    explicit CameraView(QWidget *parent = nullptr);

public slots:
    void setImage(const QImage &image);
    void setVision(const VisionResult &result);
    void setActive(bool active);

protected:
    void paintEvent(QPaintEvent *event) override;

private:
    QImage m_image;
    VisionResult m_vision;
    bool m_active = false;
};
