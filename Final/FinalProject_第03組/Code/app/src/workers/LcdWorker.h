// LcdWorker：LCD1602 顯示執行緒
//
// I2C 寫一整個畫面要幾十毫秒，放在獨立執行緒避免卡住其他工作。
// show() 經由 queued signal 進來，只重寫內容有變化的那一行。
#pragma once

#include <QObject>
#include <QString>
#include <memory>

#include "core/Config.h"

class HomeState;
class Lcd1602;
struct WorkerStat;

class LcdWorker : public QObject {
    Q_OBJECT
public:
    LcdWorker(const AppConfig &cfg, HomeState *state);
    ~LcdWorker() override;

public slots:
    void start();
    void show(const QString &line1, const QString &line2);

signals:
    void deviceError(const QString &message);

private:
    AppConfig m_cfg;
    HomeState *m_state;
    std::unique_ptr<Lcd1602> m_lcd;
    QString m_lines[2];
    WorkerStat *m_stat;
};
