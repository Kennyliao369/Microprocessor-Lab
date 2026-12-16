// VaultController：保險室雙人協同流程（主執行緒）
//
// 狀態機：
//   Idle ──輸入密碼──▶ WaitRemote ──手機 Authorize──▶ ioctl UNLOCK
//                         │                              │
//                    拒絕/逾時 → Idle          密碼錯 → Idle（連錯 → Lockout）
//                                                        │ 正確
//                                                        ▼
//                                   Verifying：超音波距離 + YOLO 1 人 + 藍色識別證
//                                                        │ 持續 hold_ms
//                                                        ▼
//                                   ioctl OPEN → Open ──open_secs──▶ ioctl CLOSE → Idle
//
// 所有 /dev/vault 的 ioctl 都在手機授權之後才呼叫（項目二）。
// 修改密碼也走同一套授權流程。
#pragma once

#include <QElapsedTimer>
#include <QObject>

#include "core/Config.h"
#include "core/Types.h"

class FrameBuffer;
class HomeState;
class QTimer;
class VaultDevice;

class VaultController : public QObject {
    Q_OBJECT
public:
    VaultController(const AppConfig &cfg, HomeState *state, FrameBuffer *frames,
                    VaultDevice *vault, QObject *parent = nullptr);

    VaultPhase phase() const { return m_phase; }
    int approachMm() const { return m_cfg.approachMm; }

public slots:
    void requestUnlock(const QString &password, const QString &source);
    void requestPasswordChange(const QString &oldPassword, const QString &newPassword);
    void cancel();
    void lockNow();
    void setApproachMm(int mm) { m_cfg.approachMm = mm; }

    // 來自 NetWorker
    void onRequestCreated(qint64 id);
    void onRequestFailed(const QString &reason);
    void onRequestStatus(qint64 id, const QString &status);

    // 驗證階段的輸入
    void onSensors(const SensorData &d);
    void onVision(const VisionResult &r);

signals:
    void createRequest(const QString &action, const QString &source, const QByteArray &jpeg);
    void stopPolling();
    void alert(const QString &kind, const QString &message, const QByteArray &jpeg);
    void beep(int times, int ms);
    void warning(int ms);
    void phaseChanged(VaultPhase phase);
    void message(const QString &text);                        // GUI 用（中文）
    void lcdHint(const QString &line1, const QString &line2); // LCD 用（ASCII）
    void logChanged();
    void passwordChangeResult(bool ok, const QString &text);

private:
    enum class Action { Unlock, ChangePassword };

    void startRequest(Action action, const QString &source);
    void runAuthorizedAction();
    void handleUnlockResult(int result);
    void startVerify();
    void evaluate();
    void grantOpen();
    void enterLockout();
    void finish(const QString &text, const QString &lcd1, const QString &lcd2, bool warn);
    void setPhase(VaultPhase phase);
    void say(const QString &text, const QString &lcd1, const QString &lcd2);

    VaultConfig m_cfg;
    HomeState *m_state;
    FrameBuffer *m_frames;
    VaultDevice *m_vault;

    VaultPhase m_phase = VaultPhase::Idle;
    Action m_action = Action::Unlock;
    QString m_password;
    QString m_newPassword;
    qint64 m_requestId = 0;
    int m_requestSerial = 0;      // 取消後讓延遲中的請求失效
    int m_failCount = 0;

    bool m_holding = false;
    QElapsedTimer m_holdClock;
    bool m_tailgateAlerted = false;
    QString m_lastHint;

    QTimer *m_remoteTimer;   // 伺服器斷線時的保險逾時
    QTimer *m_verifyTimer;
    QTimer *m_openTimer;
    QTimer *m_lockoutTimer;
};
