// SettingsPage 實作
#include "ui/SettingsPage.h"

#include <QDoubleSpinBox>
#include <QFormLayout>
#include <QGroupBox>
#include <QLabel>
#include <QLineEdit>
#include <QListWidget>
#include <QPushButton>
#include <QSpinBox>
#include <QVBoxLayout>

SettingsPage::SettingsPage(const AppConfig &cfg, QWidget *parent) : QWidget(parent)
{
    m_devices = new QListWidget;
    auto *devBox = new QGroupBox(QStringLiteral("裝置狀態"));
    auto *devLayout = new QVBoxLayout(devBox);
    devLayout->addWidget(m_devices);

    auto *root = new QVBoxLayout(this);
    root->addWidget(buildPassword());
    root->addWidget(buildThresholds(cfg));
    root->addWidget(devBox, 1);
}

// ---------------------------------------------------------------
// 修改密碼：驗證兩次輸入一致才送出
// ---------------------------------------------------------------
QWidget *SettingsPage::buildPassword()
{
    auto *box = new QGroupBox(QStringLiteral("修改保險室密碼（需手機授權）"));
    auto *form = new QFormLayout(box);
    m_old = new QLineEdit;
    m_new = new QLineEdit;
    m_confirm = new QLineEdit;
    for (QLineEdit *e : {m_old, m_new, m_confirm}) {
        e->setEchoMode(QLineEdit::Password);
        e->setMaxLength(31);
    }
    m_pwResult = new QLabel;
    auto *submit = new QPushButton(QStringLiteral("送出"));

    form->addRow(QStringLiteral("舊密碼"), m_old);
    form->addRow(QStringLiteral("新密碼"), m_new);
    form->addRow(QStringLiteral("確認新密碼"), m_confirm);
    form->addRow(submit, m_pwResult);
    form->addRow(new QLabel(QStringLiteral("門口搖桿面板只能輸入數字，若要用面板解鎖請設定純數字密碼。")));

    connect(submit, &QPushButton::clicked, this, [this]() {
        if (m_new->text().isEmpty() || m_new->text() != m_confirm->text()) {
            m_pwResult->setText(QStringLiteral("兩次輸入的新密碼不一致"));
            return;
        }
        if (m_new->text().contains(' ')) {
            m_pwResult->setText(QStringLiteral("密碼不能包含空白"));
            return;
        }
        m_pwResult->setText(QStringLiteral("等待手機授權…"));
        emit changePassword(m_old->text(), m_new->text());
    });
    return box;
}

void SettingsPage::showPasswordResult(bool ok, const QString &text)
{
    m_pwResult->setText(text);
    if (ok) {
        m_old->clear();
        m_new->clear();
        m_confirm->clear();
    }
}

// ---------------------------------------------------------------
// 門檻即時調整
// ---------------------------------------------------------------
QWidget *SettingsPage::buildThresholds(const AppConfig &cfg)
{
    auto *box = new QGroupBox(QStringLiteral("門檻調整"));
    auto *form = new QFormLayout(box);

    auto makeSpin = [](int lo, int hi, int value) {
        auto *s = new QSpinBox;
        s->setRange(lo, hi);
        s->setValue(value);
        return s;
    };
    m_nightOn = makeSpin(0, 1023, cfg.light.nightOn);
    m_nightOff = makeSpin(0, 1023, cfg.light.nightOff);
    m_veryDark = makeSpin(0, 1023, cfg.light.veryDark);
    QSpinBox *approach = makeSpin(50, 3000, cfg.vault.approachMm);
    approach->setSuffix(" mm");

    auto makePct = [](double value) {
        auto *s = new QDoubleSpinBox;
        s->setRange(0, 100);
        s->setDecimals(0);
        s->setSuffix(" %");
        s->setValue(value);
        return s;
    };
    m_humHigh = makePct(cfg.humidity.highPct);
    m_humOk = makePct(cfg.humidity.okPct);

    // 暗度 0~1023，越大越暗
    form->addRow(QStringLiteral("進入夜間（暗度 ≥）"), m_nightOn);
    form->addRow(QStringLiteral("離開夜間（暗度 ≤）"), m_nightOff);
    form->addRow(QStringLiteral("情境燈全亮（暗度 ≥）"), m_veryDark);
    form->addRow(QStringLiteral("保險室驗證／靠近距離"), approach);
    form->addRow(QStringLiteral("濕度警告（≥）"), m_humHigh);
    form->addRow(QStringLiteral("濕度解除（≤）"), m_humOk);

    auto emitLight = [this]() {
        emit lightThresholdsChanged(m_nightOn->value(), m_nightOff->value(), m_veryDark->value());
    };
    for (QSpinBox *s : {m_nightOn, m_nightOff, m_veryDark})
        connect(s, QOverload<int>::of(&QSpinBox::valueChanged), this, emitLight);
    connect(approach, QOverload<int>::of(&QSpinBox::valueChanged), this, &SettingsPage::approachChanged);

    auto emitHumidity = [this]() {
        emit humidityThresholdsChanged(m_humHigh->value(), m_humOk->value());
    };
    for (QDoubleSpinBox *s : {m_humHigh, m_humOk})
        connect(s, QOverload<double>::of(&QDoubleSpinBox::valueChanged), this, emitHumidity);
    return box;
}

void SettingsPage::addDeviceError(const QString &text)
{
    m_devices->addItem("✘ " + text);
}
