// AlphaDevice 實作
#include "hw/AlphaDevice.h"

#include <QMutexLocker>
#include <cerrno>
#include <cstdio>
#include <cstring>
#include <fcntl.h>
#include <unistd.h>

AlphaDevice::AlphaDevice(const QString &path)
{
    m_fd = ::open(path.toLocal8Bit().constData(), O_RDWR);
    if (m_fd < 0)
        m_error = QString("%1: %2").arg(path, QString::fromLocal8Bit(strerror(errno)));
}

AlphaDevice::~AlphaDevice()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

// ---------------------------------------------------------------
// 讀狀態：pread 從 offset 0 讀一行，再用 sscanf 拆欄位
// 格式 "dist_mm=532 temp=25.3 hum=61.0 dht=1 lock=1 armed=0 leds=0x01 buzzer=0"
// ---------------------------------------------------------------
bool AlphaDevice::readStatus(AlphaStatus &out)
{
    QMutexLocker lock(&m_mutex);
    if (m_fd < 0)
        return false;

    char buf[128] = {0};
    ssize_t n = ::pread(m_fd, buf, sizeof(buf) - 1, 0);
    if (n <= 0)
        return false;

    int mm, dht, locked, armed, buzzer;
    double temp, hum;
    unsigned int leds;
    if (std::sscanf(buf, "dist_mm=%d temp=%lf hum=%lf dht=%d lock=%d armed=%d leds=%x buzzer=%d",
                    &mm, &temp, &hum, &dht, &locked, &armed, &leds, &buzzer) != 8)
        return false;

    out.distanceMm = mm;
    out.dhtOk = dht != 0;
    out.temperature = temp;
    out.humidity = hum;
    out.locked = locked != 0;
    out.armed = armed != 0;
    out.leds = quint8(leds);
    out.buzzer = buzzer != 0;
    return true;
}

// ---------------------------------------------------------------
// 輸出：寫文字命令給 driver
// ---------------------------------------------------------------
bool AlphaDevice::setLeds(quint8 mask)
{
    return writeCommand(QByteArray("leds 0x") + QByteArray::number(mask, 16));
}

bool AlphaDevice::setBuzzer(bool on)
{
    return writeCommand(on ? "buzzer 1" : "buzzer 0");
}

bool AlphaDevice::writeCommand(const QByteArray &cmd)
{
    QMutexLocker lock(&m_mutex);
    if (m_fd < 0)
        return false;
    return ::write(m_fd, cmd.constData(), size_t(cmd.size())) == cmd.size();
}
