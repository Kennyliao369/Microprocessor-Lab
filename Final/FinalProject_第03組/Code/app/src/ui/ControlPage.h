// ControlPage：中控台主頁（項目一）
//
// 左：攝影機畫面（項目五）＋事件紀錄
// 右：情境快捷鍵、保險室狀態、數位訊號輸出面板、感測器讀數
// 只負責顯示與發出使用者操作的 signal，邏輯在 controller。
#pragma once

#include <QWidget>

#include "core/Types.h"

class CameraView;
class QLabel;
class QListWidget;
class QProgressBar;
class QPushButton;

class ControlPage : public QWidget {
    Q_OBJECT
public:
    explicit ControlPage(QWidget *parent = nullptr);

    CameraView *camera() const { return m_camera; }

public slots:
    void refresh(const HomeData &h);
    void addEvent(const QString &text);

signals:
    void modeClicked(Mode mode);
    void unlockClicked();
    void auditClicked();
    void silenceClicked();
    void lockClicked();

private:
    QWidget *buildShortcuts();
    QWidget *buildVault();
    QWidget *buildOutputs();
    QWidget *buildSensors();

    CameraView *m_camera;
    QListWidget *m_events;

    QPushButton *m_modeButtons[3];
    QLabel *m_vaultPhase;
    QLabel *m_vaultMessage;

    QLabel *m_leds[6];
    QLabel *m_buzzer;
    QLabel *m_lock;
    QLabel *m_lcd;

    QProgressBar *m_light;
    QLabel *m_night;
    QLabel *m_distance;
    QLabel *m_climate;
    QLabel *m_joystick;
    QLabel *m_links;
};
