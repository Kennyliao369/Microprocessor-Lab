// AuditPage 實作
#include "ui/AuditPage.h"

#include <QCheckBox>
#include <QHBoxLayout>
#include <QHeaderView>
#include <QLabel>
#include <QPushButton>
#include <QTableWidget>
#include <QVBoxLayout>

#include "hw/VaultDevice.h"

namespace {

QString commandText(const QString &cmd)
{
    if (cmd == "UNLOCK") return QStringLiteral("驗證密碼 (UNLOCK)");
    if (cmd == "OPEN")   return QStringLiteral("開鎖 (OPEN)");
    if (cmd == "CLOSE")  return QStringLiteral("上鎖 (CLOSE)");
    if (cmd == "SET_PW") return QStringLiteral("修改密碼 (SET_PW)");
    return cmd;
}

QColor resultColor(const QString &result)
{
    if (result == "OK")
        return QColor(47, 191, 113);
    if (result == "FAIL" || result == "LOCKED")
        return QColor(229, 72, 77);
    return QColor(245, 165, 36);
}

} // namespace

AuditPage::AuditPage(VaultDevice *vault, QWidget *parent) : QWidget(parent), m_vault(vault)
{
    m_table = new QTableWidget(0, 4);
    m_table->setHorizontalHeaderLabels({QStringLiteral("時間戳記"), QStringLiteral("操作"),
                                        QStringLiteral("輸入的密碼"), QStringLiteral("結果")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);
    m_table->setSelectionBehavior(QAbstractItemView::SelectRows);

    m_summary = new QLabel;
    m_showPassword = new QCheckBox(QStringLiteral("顯示密碼"));
    m_showPassword->setChecked(true);
    auto *reload = new QPushButton(QStringLiteral("重新讀取 /dev/vault"));
    connect(reload, &QPushButton::clicked, this, &AuditPage::refresh);
    connect(m_showPassword, &QCheckBox::toggled, this, &AuditPage::refresh);

    auto *bar = new QHBoxLayout;
    bar->addWidget(m_summary, 1);
    bar->addWidget(m_showPassword);
    bar->addWidget(reload);

    auto *root = new QVBoxLayout(this);
    root->addWidget(new QLabel(QStringLiteral(
        "操作歷史紀錄 (System Log)：Kernel Driver 黑盒子記錄每一次 ioctl，"
        "這裡透過 read() 讀出，由新到舊排列。")));
    root->addLayout(bar);
    root->addWidget(m_table);
}

// ---------------------------------------------------------------
// 讀黑盒子並填表（最新的在最上面）
// ---------------------------------------------------------------
void AuditPage::refresh()
{
    const QVector<VaultLogEntry> log = m_vault->readLog();
    m_table->setRowCount(log.size());

    int fails = 0;
    for (int i = 0; i < log.size(); i++) {
        const VaultLogEntry &e = log[log.size() - 1 - i];
        if (e.result == "FAIL" || e.result == "LOCKED")
            fails++;

        QString pw = e.password;
        if (!m_showPassword->isChecked() && pw != "-")
            pw = QString(pw.size(), QChar('*'));

        auto *result = new QTableWidgetItem(e.result);
        result->setForeground(resultColor(e.result));

        m_table->setItem(i, 0, new QTableWidgetItem(e.time.toString("yyyy-MM-dd HH:mm:ss.zzz")));
        m_table->setItem(i, 1, new QTableWidgetItem(commandText(e.command)));
        m_table->setItem(i, 2, new QTableWidgetItem(pw));
        m_table->setItem(i, 3, result);
    }

    m_summary->setText(m_vault->isOpen()
        ? QStringLiteral("共 %1 筆，失敗或鎖定 %2 筆").arg(log.size()).arg(fails)
        : QStringLiteral("無法開啟 /dev/vault（driver 尚未載入？）"));
}
