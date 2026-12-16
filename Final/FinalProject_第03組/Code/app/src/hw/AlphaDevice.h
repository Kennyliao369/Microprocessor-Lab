// AlphaDevice：/dev/alpha 的封裝
//
// read：超音波距離、DHT11 溫濕度、門鎖狀態、LED/蜂鳴器輸出
// write：LED 遮罩、蜂鳴器開關
// SensorWorker（讀）與 OutputWorker（寫）在不同執行緒使用同一個 fd，
// 所以每次存取都用 QMutex 保護。
#pragma once

#include <QMutex>
#include <QString>

struct AlphaStatus {
    int distanceMm = -1;
    bool dhtOk = false;
    double temperature = 0.0;
    double humidity = 0.0;
    bool locked = true;
    bool armed = false;
    quint8 leds = 0;
    bool buzzer = false;
};

class AlphaDevice {
public:
    explicit AlphaDevice(const QString &path);
    ~AlphaDevice();

    bool isOpen() const { return m_fd >= 0; }
    QString error() const { return m_error; }

    bool readStatus(AlphaStatus &out);
    bool setLeds(quint8 mask);
    bool setBuzzer(bool on);

private:
    bool writeCommand(const QByteArray &cmd);

    QMutex m_mutex;
    int m_fd = -1;
    QString m_error;
};
