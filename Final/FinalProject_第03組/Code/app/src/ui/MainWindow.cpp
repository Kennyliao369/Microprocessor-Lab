// MainWindow 實作
#include "ui/MainWindow.h"

#include <QInputDialog>
#include <QLabel>
#include <QStatusBar>
#include <QTabWidget>
#include <QTimer>

#include "core/HomeState.h"
#include "ui/AuditPage.h"
#include "ui/ControlPage.h"
#include "ui/MonitorPage.h"
#include "ui/SettingsPage.h"

MainWindow::MainWindow(const AppConfig &cfg, HomeState *state, VaultDevice *vault, QWidget *parent)
    : QMainWindow(parent), m_state(state)
{
    setWindowTitle(QStringLiteral("阿爾法智慧宅 中控台"));
    resize(1280, 760);

    // ---- 分頁 ----
    m_control = new ControlPage;
    m_audit = new AuditPage(vault);
    m_monitor = new MonitorPage(cfg, state);
    m_settings = new SettingsPage(cfg);

    m_tabs = new QTabWidget;
    m_tabs->addTab(m_control, QStringLiteral("中控台"));
    m_tabs->addTab(m_audit, QStringLiteral("安全稽核"));
    m_tabs->addTab(m_monitor, QStringLiteral("系統監看"));
    m_tabs->addTab(m_settings, QStringLiteral("設定"));
    setCentralWidget(m_tabs);

    m_statusLabel = new QLabel;
    statusBar()->addWidget(m_statusLabel);

    // ---- 頁面之間的切換 ----
    connect(m_control, &ControlPage::unlockClicked, this, &MainWindow::askPassword);
    connect(m_control, &ControlPage::auditClicked, this, [this]() {
        m_audit->refresh();
        m_tabs->setCurrentWidget(m_audit);
    });

    // ---- UI 更新計時器 ----
    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MainWindow::refresh);
    timer->start(200);

    m_audit->refresh();
}

void MainWindow::refresh()
{
    const HomeData h = m_state->snapshot();
    m_control->refresh(h);
    m_statusLabel->setText(QStringLiteral("%1 ・ %2 ・ 保險室：%3")
                               .arg(modeText(h.mode))
                               .arg(h.night ? QStringLiteral("夜間守護") : QStringLiteral("白天"))
                               .arg(vaultText(h.vault)));
}

// ---------------------------------------------------------------
// 保險室解鎖：跳出密碼輸入框
// ---------------------------------------------------------------
void MainWindow::askPassword()
{
    bool ok = false;
    const QString pw = QInputDialog::getText(this, QStringLiteral("保險室解鎖"),
                                             QStringLiteral("請輸入保險室密碼："),
                                             QLineEdit::Password, QString(), &ok);
    if (ok && !pw.isEmpty())
        emit unlockRequested(pw, "panel");
}

void MainWindow::addEvent(const QString &text)
{
    m_control->addEvent(text);
}

void MainWindow::addDeviceError(const QString &text)
{
    m_control->addEvent(QStringLiteral("裝置錯誤：") + text);
    m_settings->addDeviceError(text);
}
