// Lcd1602 實作
#include "hw/Lcd1602.h"

#include <QThread>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <linux/i2c-dev.h>
#include <sys/ioctl.h>
#include <unistd.h>

namespace {
constexpr quint8 RS = 0x01;
constexpr quint8 EN = 0x04;
constexpr quint8 BACKLIGHT = 0x08;
} // namespace

Lcd1602::Lcd1602(const QString &busPath, int addr)
{
    m_fd = ::open(busPath.toLocal8Bit().constData(), O_RDWR);
    if (m_fd < 0) {
        m_error = QString("%1: %2").arg(busPath, QString::fromLocal8Bit(strerror(errno)));
        return;
    }

    // 指定位址就只試那個，否則依序試常見的兩個
    const int candidates[] = {addr, 0x27, 0x3F};
    for (int a : candidates) {
        if (a > 0 && probe(a)) {
            m_addr = a;
            init();
            return;
        }
        if (addr > 0)
            break;
    }
    m_error = QStringLiteral("LCD1602 not found on %1").arg(busPath);
    ::close(m_fd);
    m_fd = -1;
}

Lcd1602::~Lcd1602()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

// ---------------------------------------------------------------
// 位址探測：設定 slave 位址後寫一個 byte，沒有 ACK 會失敗
// ---------------------------------------------------------------
bool Lcd1602::probe(int addr)
{
    if (::ioctl(m_fd, I2C_SLAVE, addr) < 0)
        return false;
    quint8 v = BACKLIGHT;
    return ::write(m_fd, &v, 1) == 1;
}

// ---------------------------------------------------------------
// HD44780 初始化：先送三次 0x3 切到 8-bit，再送 0x2 進 4-bit
// ---------------------------------------------------------------
void Lcd1602::init()
{
    QThread::msleep(50);
    writeNibble(0x30);
    QThread::msleep(5);
    writeNibble(0x30);
    QThread::msleep(5);
    writeNibble(0x30);
    QThread::usleep(150);
    writeNibble(0x20);

    command(0x28);   // 4-bit、2 行、5x8 字型
    command(0x0C);   // 顯示開、游標關
    command(0x06);   // 寫入後游標右移
    clear();
}

void Lcd1602::clear()
{
    if (m_fd < 0)
        return;
    command(0x01);
    QThread::msleep(2);
}

void Lcd1602::writeLine(int row, const QString &text)
{
    if (m_fd < 0)
        return;
    command(quint8(0x80 | (row ? 0x40 : 0x00)));   // 移到該行開頭
    const QByteArray ascii = text.toLatin1().leftJustified(16, ' ', true);
    for (char ch : ascii)
        data(quint8(ch));
}

// ---------------------------------------------------------------
// 低階傳送：一個 byte = 高 nibble + 低 nibble，每個 nibble 拉一次 EN
// ---------------------------------------------------------------
void Lcd1602::command(quint8 cmd) { sendByte(cmd, false); }
void Lcd1602::data(quint8 value) { sendByte(value, true); }

void Lcd1602::sendByte(quint8 value, bool isData)
{
    const quint8 mode = isData ? RS : 0;
    writeNibble(quint8((value & 0xF0) | mode));
    writeNibble(quint8(((value << 4) & 0xF0) | mode));
}

void Lcd1602::writeNibble(quint8 nibble)
{
    i2cWrite(nibble | BACKLIGHT | EN);
    QThread::usleep(1);
    i2cWrite(nibble | BACKLIGHT);
    QThread::usleep(50);
}

void Lcd1602::i2cWrite(quint8 value)
{
    if (::write(m_fd, &value, 1) != 1)
        m_error = QStringLiteral("I2C write failed");
}
