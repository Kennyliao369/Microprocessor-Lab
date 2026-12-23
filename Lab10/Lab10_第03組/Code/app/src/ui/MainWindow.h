// MainWindow：主視窗
//
// 四個分頁：中控台、安全稽核、系統監看、設定
// 每 200ms 取一次 HomeState 快照更新畫面（UI 畫面更新）。
// 「保險室解鎖」按鈕跳出密碼輸入框，送出後交給 VaultController。
#pragma once

#include <QMainWindow>

#include "core/Config.h"

class AuditPage;
class ControlPage;
class HomeState;
class MonitorPage;
class QLabel;
class QTabWidget;
class SettingsPage;
class VaultDevice;

class MainWindow : public QMainWindow {
    Q_OBJECT
public:
    MainWindow(const AppConfig &cfg, HomeState *state, VaultDevice *vault, QWidget *parent = nullptr);

    ControlPage *control() const { return m_control; }
    AuditPage *audit() const { return m_audit; }
    SettingsPage *settings() const { return m_settings; }

public slots:
    void addEvent(const QString &text);
    void addDeviceError(const QString &text);

signals:
    void unlockRequested(const QString &password, const QString &source);

private:
    void refresh();
    void askPassword();

    HomeState *m_state;
    QTabWidget *m_tabs;
    ControlPage *m_control;
    AuditPage *m_audit;
    MonitorPage *m_monitor;
    SettingsPage *m_settings;
    QLabel *m_statusLabel;
};
