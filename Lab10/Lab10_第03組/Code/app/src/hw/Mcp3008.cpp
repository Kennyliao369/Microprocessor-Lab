// Mcp3008 實作
#include "hw/Mcp3008.h"

#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/spi/spidev.h>
#include <sys/ioctl.h>
#include <unistd.h>

Mcp3008::Mcp3008(const QString &path, int speedHz) : m_speedHz(speedHz)
{
    m_fd = ::open(path.toLocal8Bit().constData(), O_RDWR);
    if (m_fd < 0) {
        m_error = QString("%1: %2").arg(path, QString::fromLocal8Bit(strerror(errno)));
        return;
    }

    // SPI mode 0、8 bits、最高速度
    quint8 mode = SPI_MODE_0;
    quint8 bits = 8;
    quint32 speed = quint32(speedHz);
    if (::ioctl(m_fd, SPI_IOC_WR_MODE, &mode) < 0 ||
        ::ioctl(m_fd, SPI_IOC_WR_BITS_PER_WORD, &bits) < 0 ||
        ::ioctl(m_fd, SPI_IOC_WR_MAX_SPEED_HZ, &speed) < 0) {
        m_error = QString("%1: configure failed: %2")
                      .arg(path, QString::fromLocal8Bit(strerror(errno)));
        ::close(m_fd);
        m_fd = -1;
    }
}

Mcp3008::~Mcp3008()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

int Mcp3008::read(int channel)
{
    if (m_fd < 0 || channel < 0 || channel > 7)
        return -1;

    quint8 tx[3] = {0x01, quint8((8 + channel) << 4), 0x00};
    quint8 rx[3] = {0, 0, 0};

    spi_ioc_transfer tr;
    std::memset(&tr, 0, sizeof(tr));
    tr.tx_buf = reinterpret_cast<unsigned long>(tx);
    tr.rx_buf = reinterpret_cast<unsigned long>(rx);
    tr.len = 3;
    tr.speed_hz = quint32(m_speedHz);
    tr.bits_per_word = 8;

    if (::ioctl(m_fd, SPI_IOC_MESSAGE(1), &tr) < 0)
        return -1;
    return ((rx[1] & 0x03) << 8) | rx[2];
}
