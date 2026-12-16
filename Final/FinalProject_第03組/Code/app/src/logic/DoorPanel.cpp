// DoorPanel 實作
#include "logic/DoorPanel.h"

#include <QTimer>

#include "core/HomeState.h"

namespace {
constexpr int kPages = 5;
constexpr int kModePage = 3;
constexpr int kUnlockPage = 4;
constexpr int kIdleBackMs = 30000;   // 30 秒沒操作回到第一頁
} // namespace

DoorPanel::DoorPanel(const AppConfig &cfg, HomeState *state, QObject *parent)
    : QObject(parent), m_pinLength(cfg.vault.pinLength), m_state(state)
{
    m_lastInput.start();
    // 選單裡的數值（距離、模式）會變，每 500ms 重畫一次
    m_refresh = new QTimer(this);
    connect(m_refresh, &QTimer::timeout, this, &DoorPanel::render);
    m_refresh->start(500);
}

// ---------------------------------------------------------------
// 搖桿輸入分派
// ---------------------------------------------------------------
void DoorPanel::onJoystick(JoyDir dir)
{
    m_lastInput.restart();
    switch (m_view) {
    case State::Menu:
        handleMenu(dir);
        break;
    case State::Pin:
        handlePin(dir);
        break;
    case State::Message:
        m_view = State::Menu;   // 任意操作關閉訊息
        break;
    case State::Vault:
        break;                    // 流程進行中不接受輸入
    }
    render();
}

void DoorPanel::handleMenu(JoyDir dir)
{
    if (dir == JoyDir::Up)
        m_page = (m_page + kPages - 1) % kPages;
    else if (dir == JoyDir::Down)
        m_page = (m_page + 1) % kPages;
    else if (dir == JoyDir::Press && m_page == kModePage) {
        const Mode cur = m_state->snapshot().mode;
        const Mode next = cur == Mode::Home ? Mode::Theater
                        : cur == Mode::Theater ? Mode::Away : Mode::Home;
        emit modeRequested(next);
    } else if (dir == JoyDir::Press && m_page == kUnlockPage) {
        m_pin = QVector<int>(m_pinLength, 0);
        m_cursor = 0;
        m_view = State::Pin;
        emit beep(1, 50);
    }
}

void DoorPanel::handlePin(JoyDir dir)
{
    switch (dir) {
    case JoyDir::Up:
        m_pin[m_cursor] = (m_pin[m_cursor] + 1) % 10;
        break;
    case JoyDir::Down:
        m_pin[m_cursor] = (m_pin[m_cursor] + 9) % 10;
        break;
    case JoyDir::Right:
        m_cursor = qMin(m_cursor + 1, m_pinLength - 1);
        break;
    case JoyDir::Left:
        if (m_cursor == 0)
            m_view = State::Menu;   // 最左邊再按左 = 返回選單
        else
            m_cursor--;
        break;
    case JoyDir::Press: {
        QString pin;
        for (int d : m_pin)
            pin += QChar('0' + d);
        m_view = State::Vault;
        emit beep(1, 50);
        emit unlockRequested(pin, "joystick");
        break;
    }
    }
}

// ---------------------------------------------------------------
// 保險室流程：進行中顯示提示，結束後提示再留 4 秒
// ---------------------------------------------------------------
void DoorPanel::onVaultPhase(VaultPhase phase)
{
    if (phase == VaultPhase::Idle)
        showMessage(m_hint[0], m_hint[1], 4000);
    else
        m_view = State::Vault;
    render();
}

void DoorPanel::onVaultHint(const QString &line1, const QString &line2)
{
    m_hint[0] = line1;
    m_hint[1] = line2;
    if (m_view == State::Vault || m_view == State::Message)
        render();
}

void DoorPanel::showMessage(const QString &l1, const QString &l2, int ms)
{
    m_hint[0] = l1;
    m_hint[1] = l2;
    m_messageMs = ms;
    m_messageUntil.start();
    m_view = State::Message;
}

// ---------------------------------------------------------------
// 畫面：依狀態組出兩行 16 字
// ---------------------------------------------------------------
void DoorPanel::render()
{
    const HomeData h = m_state->snapshot();

    if (m_view == State::Message && m_messageUntil.elapsed() >= m_messageMs)
        m_view = State::Menu;
    if ((m_view == State::Menu || m_view == State::Pin) && m_lastInput.elapsed() > kIdleBackMs) {
        m_view = State::Menu;
        m_page = 0;
    }

    QString l1, l2;
    switch (m_view) {
    case State::Vault:
    case State::Message:
        l1 = m_hint[0];
        l2 = m_hint[1];
        break;
    case State::Pin: {
        l1 = "PIN  <Back P:OK";
        for (int i = 0; i < m_pin.size(); i++)
            l2 += i == m_cursor ? QString("[%1]").arg(m_pin[i]) : QString("*");
        break;
    }
    case State::Menu:
        if (h.alarm) {
            l1 = "!! INTRUSION !!";
            l2 = "Alarm active";
            break;
        }
        switch (m_page) {
        case 0:
            l1 = "1 Status";
            l2 = QString("%1 %2").arg(modeShort(h.mode), h.night ? "Night" : "Day");
            break;
        case 1:
            l1 = h.humid ? "2 Climate  HIGH!" : "2 Climate";
            l2 = h.sensors.dhtOk ? QString("T:%1C H:%2%")
                                       .arg(h.sensors.temperature, 0, 'f', 1)
                                       .arg(h.sensors.humidity, 0, 'f', 0)
                                 : QString("T:-- H:--");
            break;
        case 2:
            l1 = "3 Door";
            l2 = h.sensors.distanceMm > 0 ? QString("Dist %1cm").arg(h.sensors.distanceMm / 10)
                                          : QString("Dist --");
            break;
        case kModePage:
            l1 = "4 Mode  P:next";
            l2 = "> " + modeShort(h.mode);
            break;
        default:
            l1 = "5 Unlock vault";
            l2 = h.vault == VaultPhase::Lockout ? "Locked out" : "Press to enter";
            break;
        }
        break;
    }
    emit show(l1, l2);
}
