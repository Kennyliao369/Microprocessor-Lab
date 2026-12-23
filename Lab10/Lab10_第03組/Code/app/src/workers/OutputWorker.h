// OutputWorker：LED 燈號與蜂鳴器執行緒（任務平行之一）
//
// 每 50ms 從 HomeState 算出 6 顆 LED 與蜂鳴器該有的輸出，
// 有變化才寫進 /dev/alpha。
//   LED0 綠：恆亮 = 系統正常
//   LED1 黃：閃爍 = 等待遠端授權 / AI 驗證中
//   LED2 藍：恆亮 = 驗證通過、已開鎖
//   LED3 紅：閃爍 = 異常警告（入侵、密碼錯誤、鎖定、保險室濕度過高）
//   LED4、LED5：情境照明，依天色亮 0~2 顆
// 蜂鳴器：警報時間歇鳴叫；beep() 可插入短提示音
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <deque>

class AlphaDevice;
class HomeState;
class QTimer;
struct WorkerStat;

class OutputWorker : public QObject {
    Q_OBJECT
public:
    OutputWorker(HomeState *state, AlphaDevice *alpha);

public slots:
    void start();
    void stop();
    void beep(int times, int ms);   // 例：beep(3, 100) 嗶三聲

private:
    struct Segment {
        bool on;
        int ms;
    };

    void tick();
    bool buzzerFromQueue(bool *on);

    HomeState *m_state;
    AlphaDevice *m_alpha;
    QTimer *m_timer = nullptr;
    WorkerStat *m_stat;
    QElapsedTimer m_clock;

    std::deque<Segment> m_beeps;
    qint64 m_segmentEnd = 0;

    int m_lastLeds = -1;
    int m_lastBuzzer = -1;
};
