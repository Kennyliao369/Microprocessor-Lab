// AuditPage：安全稽核（項目六）
//
// 透過 driver 的 read 讀出黑盒子，列出每次 ioctl 的
// 時間戳記、輸入的密碼、結果（System Log）。
#pragma once

#include <QWidget>

class QCheckBox;
class QLabel;
class QTableWidget;
class VaultDevice;

class AuditPage : public QWidget {
    Q_OBJECT
public:
    AuditPage(VaultDevice *vault, QWidget *parent = nullptr);

public slots:
    void refresh();

private:
    VaultDevice *m_vault;
    QTableWidget *m_table;
    QLabel *m_summary;
    QCheckBox *m_showPassword;
};
