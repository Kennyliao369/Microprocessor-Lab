// Mcp3008：透過 spidev 讀 MCP3008（改寫自 mcp3008.rs）
//
// 每次傳 3 bytes：0x01、(0x08 | ch) << 4、0x00
// 回傳的後 10 bits 就是 ADC 值 0~1023
// 只由 SensorWorker 使用，不需要另外加鎖。
#pragma once

#include <QString>

class Mcp3008 {
public:
    Mcp3008(const QString &path, int speedHz);
    ~Mcp3008();

    bool isOpen() const { return m_fd >= 0; }
    QString error() const { return m_error; }

    // 失敗回傳 -1
    int read(int channel);

private:
    int m_fd = -1;
    int m_speedHz;
    QString m_error;
};
