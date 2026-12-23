// FrameBuffer 實作
#include "core/FrameBuffer.h"

#include <QMutexLocker>
#include <opencv2/imgcodecs.hpp>
#include <vector>

void FrameBuffer::put(const cv::Mat &bgr)
{
    QMutexLocker lock(&m_mutex);
    bgr.copyTo(m_frame);
    m_seq++;
}

void FrameBuffer::clear()
{
    QMutexLocker lock(&m_mutex);
    m_frame.release();
}

bool FrameBuffer::latest(cv::Mat &out, qint64 *seq) const
{
    QMutexLocker lock(&m_mutex);
    if (m_frame.empty())
        return false;
    m_frame.copyTo(out);
    if (seq)
        *seq = m_seq;
    return true;
}

qint64 FrameBuffer::seq() const
{
    QMutexLocker lock(&m_mutex);
    return m_seq;
}

QByteArray FrameBuffer::jpeg(int quality) const
{
    cv::Mat frame;
    if (!latest(frame))
        return QByteArray();

    // 壓縮在鎖外做，避免卡住攝影機執行緒
    std::vector<uchar> buf;
    std::vector<int> params = {cv::IMWRITE_JPEG_QUALITY, quality};
    if (!cv::imencode(".jpg", frame, buf, params))
        return QByteArray();
    return QByteArray(reinterpret_cast<const char *>(buf.data()), int(buf.size()));
}
