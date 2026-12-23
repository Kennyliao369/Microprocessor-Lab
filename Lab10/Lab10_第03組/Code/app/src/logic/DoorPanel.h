// DoorPanel：保險室門口的實體面板（搖桿 + LCD1602，主執行緒）
//
// 選單模式（上下切換頁面，按下執行）：
//   1 Status   目前模式、日夜
//   2 Climate  保險室溫度、濕度（過高時顯示警告）
//   3 Door     門前距離
//   4 Mode     按下循環切換 回家 → 劇院 → 離家
//   5 Unlock   按下進入 PIN 輸入
// PIN 輸入模式：上下改數字、左右移游標（最左再按左 = 返回）、按下送出
//   送出後走跟中控台一樣的遠端授權流程
// 保險室流程進行中，LCD 改顯示 VaultController 的提示。
#pragma once

#include <QElapsedTimer>
#include <QObject>
#include <QVector>

#include "core/Config.h"
#include "core/Types.h"

class HomeState;
class QTimer;

class DoorPanel : public QObject {
    Q_OBJECT
public:
    DoorPanel(const AppConfig &cfg, HomeState *state, QObject *parent = nullptr);

public slots:
    void onJoystick(JoyDir dir);
    void onVaultPhase(VaultPhase phase);
    void onVaultHint(const QString &line1, const QString &line2);

signals:
    void show(const QString &line1, const QString &line2);
    void unlockRequested(const QString &pin, const QString &source);
    void modeRequested(Mode mode);
    void beep(int times, int ms);

private:
    enum class State { Menu, Pin, Vault, Message };

    void render();
    void handleMenu(JoyDir dir);
    void handlePin(JoyDir dir);
    void showMessage(const QString &l1, const QString &l2, int ms);

    int m_pinLength;
    HomeState *m_state;
    State m_view = State::Menu;
    int m_page = 0;
    QVector<int> m_pin;
    int m_cursor = 0;
    QString m_hint[2];
    QElapsedTimer m_lastInput;
    QElapsedTimer m_messageUntil;
    int m_messageMs = 0;
    QTimer *m_refresh;
};
