// OutputWorker 實作
#include "workers/OutputWorker.h"

#include <QTimer>

#include "core/HomeState.h"
#include "core/ThreadStats.h"
#include "hw/AlphaDevice.h"

OutputWorker::OutputWorker(HomeState *state, AlphaDevice *alpha)
    : m_state(state), m_alpha(alpha)
{
    m_stat = ThreadStats::instance().add("OutputWorker", "GPIO LED 燈號、蜂鳴器 20Hz");
}

void OutputWorker::start()
{
    m_clock.start();
    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &OutputWorker::tick);
    m_timer->start(50);
}

void OutputWorker::stop()
{
    if (m_timer)
        m_timer->stop();
    m_alpha->setLeds(0);
    m_alpha->setBuzzer(false);
}

void OutputWorker::beep(int times, int ms)
{
    for (int i = 0; i < times; i++) {
        m_beeps.push_back({true, ms});
        m_beeps.push_back({false, ms});
    }
}

// ---------------------------------------------------------------
// 提示音佇列：目前片段時間到就換下一段，佇列空了回傳 false
// ---------------------------------------------------------------
bool OutputWorker::buzzerFromQueue(bool *on)
{
    const qint64 now = m_clock.elapsed();
    while (!m_beeps.empty() && now >= m_segmentEnd) {
        if (m_segmentEnd != 0)
            m_beeps.pop_front();
        if (m_beeps.empty()) {
            m_segmentEnd = 0;
            return false;
        }
        m_segmentEnd = now + m_beeps.front().ms;
    }
    if (m_beeps.empty())
        return false;
    *on = m_beeps.front().on;
    return true;
}

// ---------------------------------------------------------------
// 依狀態計算輸出
// ---------------------------------------------------------------
void OutputWorker::tick()
{
    LoopTimer loop(m_stat);
    const HomeData h = m_state->snapshot();
    const qint64 t = m_clock.elapsed();
    const bool blinkSlow = (t / 500) % 2 == 0;
    const bool blinkFast = (t / 250) % 2 == 0;

    const bool waiting = h.vault == VaultPhase::WaitRemote || h.vault == VaultPhase::Verifying;
    const bool abnormal = h.alarm || h.warning || h.humid || h.vault == VaultPhase::Lockout;

    int leds = 0;
    if (!abnormal)
        leds |= 1 << 0;
    if (waiting && blinkSlow)
        leds |= 1 << 1;
    if (h.vault == VaultPhase::Open)
        leds |= 1 << 2;
    if (abnormal && blinkFast)
        leds |= 1 << 3;
    if (h.sceneLights >= 1)
        leds |= 1 << 4;
    if (h.sceneLights >= 2)
        leds |= 1 << 5;

    bool buzzer = false;
    if (!buzzerFromQueue(&buzzer))
        buzzer = h.alarm && (t / 300) % 2 == 0;

    if (leds != m_lastLeds && m_alpha->setLeds(quint8(leds)))
        m_lastLeds = leds;
    if (int(buzzer) != m_lastBuzzer && m_alpha->setBuzzer(buzzer))
        m_lastBuzzer = int(buzzer);
}
