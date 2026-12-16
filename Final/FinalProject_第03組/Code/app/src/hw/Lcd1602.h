// Lcd1602：I2C 背板（PCF8574）驅動 HD44780 LCD
//
// 背板腳位慣例：P0=RS P1=RW P2=EN P3=背光 P4~P7=D4~D7
// 使用 4-bit 模式，每個 byte 分高低兩個 nibble 送出。
// 位址 0 表示自動嘗試 0x27、0x3F。只顯示 ASCII。
#pragma once

#include <QString>

class Lcd1602 {
public:
    Lcd1602(const QString &busPath, int addr);
    ~Lcd1602();

    bool isOpen() const { return m_fd >= 0; }
    QString error() const { return m_error; }
    int address() const { return m_addr; }

    void clear();
    // 寫一整行（自動補空白到 16 字）
    void writeLine(int row, const QString &text);

private:
    bool probe(int addr);
    void init();
    void command(quint8 cmd);
    void data(quint8 value);
    void sendByte(quint8 value, bool isData);
    void writeNibble(quint8 nibble);
    void i2cWrite(quint8 value);

    int m_fd = -1;
    int m_addr = 0;
    QString m_error;
};
