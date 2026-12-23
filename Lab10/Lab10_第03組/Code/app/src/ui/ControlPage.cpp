// ControlPage 實作
#include "ui/ControlPage.h"

#include <QDateTime>
#include <QFormLayout>
#include <QGridLayout>
#include <QGroupBox>
#include <QHBoxLayout>
#include <QLabel>
#include <QListWidget>
#include <QProgressBar>
#include <QPushButton>
#include <QVBoxLayout>

#include "ui/CameraView.h"

namespace {

const char *kLedNames[6] = {"綠 系統正常", "黃 等待授權", "藍 驗證通過", "紅 異常警告", "情境燈 1", "情境燈 2"};
const char *kLedColors[6] = {"#2fbf71", "#f5a524", "#3b82f6", "#e5484d", "#fff3c4", "#fff3c4"};

// 圓形指示燈
void setLamp(QLabel *lamp, bool on, const QString &color)
{
    lamp->setStyleSheet(QString("border-radius: 9px; border: 1px solid #555; background: %1;")
                            .arg(on ? color : QString("#2a2f36")));
}

QLabel *makeLamp()
{
    auto *lamp = new QLabel;
    lamp->setFixedSize(18, 18);
    setLamp(lamp, false, QString());
    return lamp;
}

} // namespace

ControlPage::ControlPage(QWidget *parent) : QWidget(parent)
{
    // ---- 左欄：攝影機 + 事件紀錄 ----
    m_camera = new CameraView;
    m_events = new QListWidget;
    m_events->setMaximumHeight(160);

    auto *left = new QVBoxLayout;
    left->addWidget(m_camera, 1);
    left->addWidget(new QLabel(QStringLiteral("事件紀錄")));
    left->addWidget(m_events);

    // ---- 右欄：四個區塊 ----
    auto *right = new QVBoxLayout;
    right->addWidget(buildShortcuts());
    right->addWidget(buildVault());
    right->addWidget(buildOutputs());
    right->addWidget(buildSensors());
    right->addStretch();

    auto *root = new QHBoxLayout(this);
    root->addLayout(left, 3);
    root->addLayout(right, 2);
}

// ---------------------------------------------------------------
// 情境快捷鍵（四種以上）
// ---------------------------------------------------------------
QWidget *ControlPage::buildShortcuts()
{
    auto *box = new QGroupBox(QStringLiteral("情境快捷鍵"));
    auto *grid = new QGridLayout(box);

    const Mode modes[3] = {Mode::Home, Mode::Theater, Mode::Away};
    for (int i = 0; i < 3; i++) {
        m_modeButtons[i] = new QPushButton(modeText(modes[i]));
        m_modeButtons[i]->setCheckable(true);
        m_modeButtons[i]->setMinimumHeight(44);
        const Mode m = modes[i];
        connect(m_modeButtons[i], &QPushButton::clicked, this, [this, m]() { emit modeClicked(m); });
        grid->addWidget(m_modeButtons[i], 0, i);
    }

    auto *unlock = new QPushButton(QStringLiteral("保險室解鎖"));
    auto *audit = new QPushButton(QStringLiteral("安全稽核"));
    auto *silence = new QPushButton(QStringLiteral("解除警報"));
    auto *lock = new QPushButton(QStringLiteral("立即上鎖 / 取消"));
    for (QPushButton *b : {unlock, audit, silence, lock})
        b->setMinimumHeight(44);
    unlock->setStyleSheet("font-weight: bold;");

    connect(unlock, &QPushButton::clicked, this, &ControlPage::unlockClicked);
    connect(audit, &QPushButton::clicked, this, &ControlPage::auditClicked);
    connect(silence, &QPushButton::clicked, this, &ControlPage::silenceClicked);
    connect(lock, &QPushButton::clicked, this, &ControlPage::lockClicked);

    grid->addWidget(unlock, 1, 0);
    grid->addWidget(audit, 1, 1);
    grid->addWidget(silence, 1, 2);
    grid->addWidget(lock, 2, 0, 1, 3);
    return box;
}

// ---------------------------------------------------------------
// 保險室狀態
// ---------------------------------------------------------------
QWidget *ControlPage::buildVault()
{
    auto *box = new QGroupBox(QStringLiteral("保險室"));
    auto *v = new QVBoxLayout(box);
    m_vaultPhase = new QLabel;
    m_vaultPhase->setStyleSheet("font-size: 20px; font-weight: bold;");
    m_vaultMessage = new QLabel;
    m_vaultMessage->setWordWrap(true);
    v->addWidget(m_vaultPhase);
    v->addWidget(m_vaultMessage);
    return box;
}

// ---------------------------------------------------------------
// 數位訊號輸出：6 顆 LED、蜂鳴器、門鎖、LCD 鏡像
// ---------------------------------------------------------------
QWidget *ControlPage::buildOutputs()
{
    auto *box = new QGroupBox(QStringLiteral("數位訊號輸出"));
    auto *grid = new QGridLayout(box);

    for (int i = 0; i < 6; i++) {
        m_leds[i] = makeLamp();
        auto *row = new QHBoxLayout;
        row->addWidget(m_leds[i]);
        row->addWidget(new QLabel(QString::fromUtf8(kLedNames[i])));
        row->addStretch();
        grid->addLayout(row, i / 2, i % 2);
    }

    m_buzzer = new QLabel;
    m_lock = new QLabel;
    grid->addWidget(m_buzzer, 3, 0);
    grid->addWidget(m_lock, 3, 1);

    m_lcd = new QLabel;
    m_lcd->setStyleSheet("font-family: monospace; font-size: 16px; background: #1f3d1f;"
                         "color: #b8ff9e; padding: 6px; border-radius: 4px;");
    grid->addWidget(new QLabel(QStringLiteral("門口 LCD1602")), 4, 0, 1, 2);
    grid->addWidget(m_lcd, 5, 0, 1, 2);
    return box;
}

// ---------------------------------------------------------------
// 感測器讀數
// ---------------------------------------------------------------
QWidget *ControlPage::buildSensors()
{
    auto *box = new QGroupBox(QStringLiteral("感測器"));
    auto *form = new QFormLayout(box);
    m_light = new QProgressBar;
    m_light->setRange(0, 1023);
    m_light->setFormat("%v");
    m_night = new QLabel;
    m_distance = new QLabel;
    m_climate = new QLabel;
    m_joystick = new QLabel;
    m_links = new QLabel;
    form->addRow(QStringLiteral("暗度（光敏）"), m_light);
    form->addRow(QStringLiteral("夜間守護"), m_night);
    form->addRow(QStringLiteral("門前距離"), m_distance);
    form->addRow(QStringLiteral("保險室溫濕度"), m_climate);
    form->addRow(QStringLiteral("搖桿"), m_joystick);
    form->addRow(QStringLiteral("連線"), m_links);
    return box;
}

// ---------------------------------------------------------------
// 每 200ms 由 MainWindow 呼叫，用 HomeState 快照更新畫面
// ---------------------------------------------------------------
void ControlPage::refresh(const HomeData &h)
{
    const Mode modes[3] = {Mode::Home, Mode::Theater, Mode::Away};
    for (int i = 0; i < 3; i++)
        m_modeButtons[i]->setChecked(h.mode == modes[i]);

    static const char *phaseColor[] = {"#2fbf71", "#f5a524", "#f5a524", "#3b82f6", "#e5484d"};
    m_vaultPhase->setText(vaultText(h.vault));
    m_vaultPhase->setStyleSheet(QString("font-size: 20px; font-weight: bold; color: %1;")
                                    .arg(phaseColor[int(h.vault)]));
    m_vaultMessage->setText(h.vaultMessage);

    const SensorData &s = h.sensors;
    for (int i = 0; i < 6; i++)
        setLamp(m_leds[i], (s.leds >> i) & 1, kLedColors[i]);
    m_buzzer->setText(QStringLiteral("蜂鳴器：%1").arg(s.buzzer ? "響" : "靜音"));
    m_lock->setText(QStringLiteral("門鎖：%1").arg(s.locked ? "上鎖" : "開啟"));
    m_lcd->setText(h.lcd[0].leftJustified(16) + "\n" + h.lcd[1].leftJustified(16));

    m_light->setValue(s.darkness);
    m_night->setText(h.night ? QStringLiteral("啟動（情境燈 %1 顆）").arg(h.sceneLights)
                             : QStringLiteral("關閉"));
    m_distance->setText(s.distanceMm > 0 ? QString("%1 cm").arg(s.distanceMm / 10.0, 0, 'f', 1)
                                         : QStringLiteral("—"));
    if (s.dhtOk) {
        QString text = QStringLiteral("%1 ℃ ・ %2 %")
                           .arg(s.temperature, 0, 'f', 1)
                           .arg(s.humidity, 0, 'f', 0);
        if (h.humid)
            text += QStringLiteral("（濕度過高）");
        m_climate->setText(text);
        m_climate->setStyleSheet(h.humid ? "color: #e5484d; font-weight: bold;" : "");
    } else {
        m_climate->setText(QStringLiteral("—"));
        m_climate->setStyleSheet("");
    }
    m_joystick->setText(QString("X %1  Y %2  %3").arg(s.joyX).arg(s.joyY)
                            .arg(s.joyPressed ? QStringLiteral("按下") : QString()));
    m_links->setText(QStringLiteral("伺服器 %1 ・ 攝影機 %2 ・ ADC %3 ・ driver %4")
                         .arg(h.serverOnline ? "✔" : "✘")
                         .arg(h.cameraOk ? "✔" : (h.cameraActive ? "…" : "待機"))
                         .arg(s.adcOk ? "✔" : "✘")
                         .arg(s.alphaOk ? "✔" : "✘"));

    m_camera->setActive(h.cameraActive);
}

void ControlPage::addEvent(const QString &text)
{
    m_events->insertItem(0, QDateTime::currentDateTime().toString("HH:mm:ss  ") + text);
    while (m_events->count() > 200)
        delete m_events->takeItem(m_events->count() - 1);
}
