// CameraView 實作
#include "ui/CameraView.h"

#include <QPainter>

CameraView::CameraView(QWidget *parent) : QWidget(parent)
{
    setMinimumSize(480, 270);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Expanding);
}

void CameraView::setImage(const QImage &image)
{
    m_image = image;
    update();
}

void CameraView::setVision(const VisionResult &result)
{
    m_vision = result;
    update();
}

void CameraView::setActive(bool active)
{
    if (active == m_active)
        return;
    m_active = active;
    if (!active)
        m_image = QImage();
    update();
}

// ---------------------------------------------------------------
// 繪製：等比例縮放影像置中，辨識框依同一比例換算
// ---------------------------------------------------------------
void CameraView::paintEvent(QPaintEvent *)
{
    QPainter p(this);
    p.fillRect(rect(), QColor(16, 20, 26));

    if (m_image.isNull()) {
        p.setPen(QColor(140, 150, 160));
        p.drawText(rect(), Qt::AlignCenter,
                   m_active ? QStringLiteral("攝影機啟動中…")
                            : QStringLiteral("攝影機待機\n天黑、離家警戒或保險室流程時自動開啟"));
        return;
    }

    const QSize scaled = m_image.size().scaled(size(), Qt::KeepAspectRatio);
    const QRect target(QPoint((width() - scaled.width()) / 2, (height() - scaled.height()) / 2), scaled);
    p.drawImage(target, m_image);

    const double sx = double(target.width()) / m_image.width();
    const double sy = double(target.height()) / m_image.height();
    auto map = [&](const QRect &r) {
        return QRect(target.x() + int(r.x() * sx), target.y() + int(r.y() * sy),
                     int(r.width() * sx), int(r.height() * sy));
    };

    p.setBrush(Qt::NoBrush);
    p.setPen(QPen(QColor(47, 191, 113), 2));
    for (const QRect &r : m_vision.persons)
        p.drawRect(map(r));
    p.setPen(QPen(QColor(59, 130, 246), 3, Qt::DashLine));
    for (const QRect &r : m_vision.badgeRegions)
        p.drawRect(map(r).adjusted(4, 4, -4, -4));

    // 左上角資訊
    const QString info = QStringLiteral("人數 %1  識別證 %2%  動態 %3%  %4 ms  %5 fps")
        .arg(m_vision.personCount < 0 ? QStringLiteral("?") : QString::number(m_vision.personCount))
        .arg(m_vision.badgeRatio * 100, 0, 'f', 1)
        .arg(m_vision.motionRatio * 100, 0, 'f', 1)
        .arg(m_vision.inferMs, 0, 'f', 0)
        .arg(m_vision.fps, 0, 'f', 1);
    const QRect box(target.x() + 6, target.y() + 6, target.width() - 12, 24);
    p.fillRect(box, QColor(0, 0, 0, 150));
    p.setPen(Qt::white);
    p.drawText(box.adjusted(8, 0, -8, 0), Qt::AlignVCenter | Qt::AlignLeft, info);
}
