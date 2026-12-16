// SettingsPage：設定
//
//   修改保險室密碼（同樣需要手機授權，再送 ioctl SET_PW）
//   即時調整日夜門檻、門前距離門檻、濕度警告門檻
//   裝置狀態（哪些硬體開啟失敗）
#pragma once

#include <QWidget>

#include "core/Config.h"

class QLabel;
class QLineEdit;
class QDoubleSpinBox;
class QListWidget;
class QSpinBox;

class SettingsPage : public QWidget {
    Q_OBJECT
public:
    SettingsPage(const AppConfig &cfg, QWidget *parent = nullptr);

public slots:
    void showPasswordResult(bool ok, const QString &text);
    void addDeviceError(const QString &text);

signals:
    void changePassword(const QString &oldPassword, const QString &newPassword);
    void lightThresholdsChanged(int nightOn, int nightOff, int veryDark);
    void humidityThresholdsChanged(double highPct, double okPct);
    void approachChanged(int mm);

private:
    QWidget *buildPassword();
    QWidget *buildThresholds(const AppConfig &cfg);

    QLineEdit *m_old;
    QLineEdit *m_new;
    QLineEdit *m_confirm;
    QLabel *m_pwResult;
    QSpinBox *m_nightOn;
    QSpinBox *m_nightOff;
    QSpinBox *m_veryDark;
    QDoubleSpinBox *m_humHigh;
    QDoubleSpinBox *m_humOk;
    QListWidget *m_devices;
};
