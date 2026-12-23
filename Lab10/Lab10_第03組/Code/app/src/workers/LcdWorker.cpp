// LcdWorker 實作
#include "workers/LcdWorker.h"

#include "core/HomeState.h"
#include "core/ThreadStats.h"
#include "hw/Lcd1602.h"

LcdWorker::LcdWorker(const AppConfig &cfg, HomeState *state) : m_cfg(cfg), m_state(state)
{
    m_stat = ThreadStats::instance().add("LcdWorker", "I2C LCD1602 門口顯示");
}

LcdWorker::~LcdWorker() = default;

void LcdWorker::start()
{
    m_lcd.reset(new Lcd1602(m_cfg.device.i2c, m_cfg.device.lcdAddr));
    if (!m_lcd->isOpen())
        emit deviceError(m_lcd->error());
}

// ---------------------------------------------------------------
// 只重寫有變化的那一行，並把內容鏡像到 HomeState 給 GUI 顯示
// ---------------------------------------------------------------
void LcdWorker::show(const QString &line1, const QString &line2)
{
    LoopTimer loop(m_stat);
    const QString lines[2] = {line1.left(16), line2.left(16)};

    for (int row = 0; row < 2; row++) {
        if (lines[row] == m_lines[row])
            continue;
        m_lines[row] = lines[row];
        if (m_lcd)
            m_lcd->writeLine(row, lines[row]);
    }

    m_state->update([&](HomeData &h) {
        h.lcd[0] = m_lines[0];
        h.lcd[1] = m_lines[1];
    });
}
