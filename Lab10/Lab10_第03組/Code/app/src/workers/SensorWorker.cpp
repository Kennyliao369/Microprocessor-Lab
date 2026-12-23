// SensorWorker 實作
#include "workers/SensorWorker.h"

#include <QTimer>

#include "core/HomeState.h"
#include "core/ThreadStats.h"
#include "hw/AlphaDevice.h"
#include "hw/Mcp3008.h"

SensorWorker::SensorWorker(const AppConfig &cfg, HomeState *state, AlphaDevice *alpha)
    : m_cfg(cfg), m_state(state), m_alpha(alpha)
{
    m_stat = ThreadStats::instance().add("SensorWorker", "MCP3008、超音波、DHT11 20Hz");
}

SensorWorker::~SensorWorker() = default;

void SensorWorker::start()
{
    // 物件在這個執行緒建立，計時器的 callback 也在這個執行緒執行
    m_adc.reset(new Mcp3008(m_cfg.device.spi, m_cfg.device.spiSpeedHz));
    if (!m_adc->isOpen())
        emit deviceError(m_adc->error());
    if (!m_alpha->isOpen())
        emit deviceError(m_alpha->error());

    m_timer = new QTimer(this);
    connect(m_timer, &QTimer::timeout, this, &SensorWorker::tick);
    m_timer->start(50);
}

void SensorWorker::stop()
{
    if (m_timer)
        m_timer->stop();
}

// ---------------------------------------------------------------
// 一次讀取：ADC 四個通道 + /dev/alpha 一行
// ---------------------------------------------------------------
void SensorWorker::tick()
{
    LoopTimer loop(m_stat);
    SensorData d;

    const int light = m_adc->read(m_cfg.adc.lightCh);
    d.adcOk = light >= 0;
    if (d.adcOk) {
        d.lightRaw = light;
        d.darkness = m_cfg.light.darkHigh ? light : 1023 - light;

        int x = m_adc->read(m_cfg.adc.joyXCh);
        int y = m_adc->read(m_cfg.adc.joyYCh);
        if (m_cfg.joystick.swapXY)
            std::swap(x, y);
        if (m_cfg.joystick.invertX)
            x = 1023 - x;
        if (m_cfg.joystick.invertY)
            y = 1023 - y;
        d.joyX = x;
        d.joyY = y;
        d.joyPressed = m_adc->read(m_cfg.adc.joySwCh) < m_cfg.joystick.pressedBelow;
    }

    AlphaStatus st;
    d.alphaOk = m_alpha->readStatus(st);
    if (d.alphaOk) {
        d.distanceMm = st.distanceMm;
        d.dhtOk = st.dhtOk;
        d.temperature = st.temperature;
        d.humidity = st.humidity;
        d.locked = st.locked;
        d.armed = st.armed;
        d.leds = st.leds;
        d.buzzer = st.buzzer;
    }

    m_state->update([&](HomeData &h) { h.sensors = d; });
    emit sensorsUpdated(d);

    if (d.adcOk)
        handleJoystick(d);
}

// ---------------------------------------------------------------
// 搖桿：方向剛推下去時發一次，推住超過 repeatMs 再重複
// 按鍵只在按下的瞬間發一次
// ---------------------------------------------------------------
void SensorWorker::handleJoystick(const SensorData &d)
{
    const auto &j = m_cfg.joystick;
    int dir = -1;
    if (d.joyY < j.low)
        dir = int(JoyDir::Up);
    else if (d.joyY > j.high)
        dir = int(JoyDir::Down);
    else if (d.joyX < j.low)
        dir = int(JoyDir::Left);
    else if (d.joyX > j.high)
        dir = int(JoyDir::Right);

    if (dir != m_heldDir) {
        m_heldDir = dir;
        m_heldSince.start();
        if (dir >= 0)
            emit joystick(JoyDir(dir));
    } else if (dir >= 0 && m_heldSince.elapsed() >= j.repeatMs) {
        m_heldSince.restart();
        emit joystick(JoyDir(dir));
    }

    if (d.joyPressed && !m_wasPressed)
        emit joystick(JoyDir::Press);
    m_wasPressed = d.joyPressed;
}
