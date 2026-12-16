// VaultController 實作
#include "logic/VaultController.h"

#include <QTimer>

#include "core/FrameBuffer.h"
#include "core/HomeState.h"
#include "hw/VaultDevice.h"

namespace {
constexpr int kSnapshotDelayMs = 1200;   // 等攝影機開好再抓拍
constexpr int kRemoteTimeoutMs = 65000;  // 比伺服器的 60 秒多一點
} // namespace

VaultController::VaultController(const AppConfig &cfg, HomeState *state, FrameBuffer *frames,
                                 VaultDevice *vault, QObject *parent)
    : QObject(parent), m_cfg(cfg.vault), m_state(state), m_frames(frames), m_vault(vault)
{
    m_remoteTimer = new QTimer(this);
    m_remoteTimer->setSingleShot(true);
    connect(m_remoteTimer, &QTimer::timeout, this, [this]() {
        if (m_phase == VaultPhase::WaitRemote)
            finish(QStringLiteral("等不到遠端授權結果（伺服器沒有回應）"), "Auth timeout", "", true);
    });

    m_verifyTimer = new QTimer(this);
    m_verifyTimer->setSingleShot(true);
    connect(m_verifyTimer, &QTimer::timeout, this, [this]() {
        finish(QStringLiteral("AI 驗證逾時，請重新操作"), "Verify timeout", "Try again", true);
    });

    m_openTimer = new QTimer(this);
    m_openTimer->setSingleShot(true);
    connect(m_openTimer, &QTimer::timeout, this, &VaultController::lockNow);

    m_lockoutTimer = new QTimer(this);
    m_lockoutTimer->setSingleShot(true);
    connect(m_lockoutTimer, &QTimer::timeout, this, [this]() {
        m_failCount = 0;
        finish(QStringLiteral("鎖定解除，可以再次輸入密碼"), "Lockout ended", "", false);
    });
}

// ---------------------------------------------------------------
// 狀態與訊息
// ---------------------------------------------------------------
void VaultController::setPhase(VaultPhase phase)
{
    m_phase = phase;
    m_state->update([phase](HomeData &h) { h.vault = phase; });
    emit phaseChanged(phase);
}

void VaultController::say(const QString &text, const QString &lcd1, const QString &lcd2)
{
    m_state->update([&text](HomeData &h) { h.vaultMessage = text; });
    emit message(text);
    emit lcdHint(lcd1, lcd2);
}

// 結束一次流程回到 Idle
void VaultController::finish(const QString &text, const QString &lcd1, const QString &lcd2, bool warn)
{
    m_remoteTimer->stop();
    m_verifyTimer->stop();
    m_password.clear();
    m_newPassword.clear();
    m_requestId = 0;
    m_holding = false;
    emit stopPolling();
    if (warn) {
        emit warning(3000);
        emit beep(3, 100);
    }
    setPhase(VaultPhase::Idle);
    say(text, lcd1, lcd2);
}

// ---------------------------------------------------------------
// 第一步：輸入密碼 -> 建立遠端授權請求（附抓拍照片）
// ---------------------------------------------------------------
void VaultController::requestUnlock(const QString &password, const QString &source)
{
    if (m_phase != VaultPhase::Idle) {
        emit message(m_phase == VaultPhase::Lockout ? QStringLiteral("密碼錯誤次數過多，鎖定中")
                                                    : QStringLiteral("保險室流程進行中"));
        return;
    }
    m_password = password;
    startRequest(Action::Unlock, source);
}

void VaultController::requestPasswordChange(const QString &oldPassword, const QString &newPassword)
{
    if (m_phase != VaultPhase::Idle) {
        emit passwordChangeResult(false, QStringLiteral("保險室流程進行中，請稍後"));
        return;
    }
    m_password = oldPassword;
    m_newPassword = newPassword;
    startRequest(Action::ChangePassword, "panel");
}

void VaultController::startRequest(Action action, const QString &source)
{
    m_action = action;
    m_tailgateAlerted = false;
    setPhase(VaultPhase::WaitRemote);
    say(QStringLiteral("已送出授權請求，等待家人在手機按下 Authorize"), "Wait phone auth", "Yellow = waiting");

    m_remoteTimer->start(kRemoteTimeoutMs);
    const int serial = ++m_requestSerial;
    const QString actionKey = action == Action::Unlock ? "unlock" : "change_password";
    QTimer::singleShot(kSnapshotDelayMs, this, [this, serial, actionKey, source]() {
        if (serial != m_requestSerial || m_phase != VaultPhase::WaitRemote)
            return;
        emit createRequest(actionKey, source, m_frames->jpeg());
    });
}

void VaultController::cancel()
{
    if (m_phase == VaultPhase::WaitRemote || m_phase == VaultPhase::Verifying) {
        m_requestSerial++;
        finish(QStringLiteral("已取消保險室操作"), "Canceled", "", false);
    }
}

// ---------------------------------------------------------------
// 第二步：輪詢結果
// ---------------------------------------------------------------
void VaultController::onRequestCreated(qint64 id)
{
    if (m_phase == VaultPhase::WaitRemote)
        m_requestId = id;
}

void VaultController::onRequestFailed(const QString &reason)
{
    if (m_phase == VaultPhase::WaitRemote)
        finish(QStringLiteral("伺服器連線失敗：%1").arg(reason), "Server offline", "", true);
}

void VaultController::onRequestStatus(qint64 id, const QString &status)
{
    if (m_phase != VaultPhase::WaitRemote || id != m_requestId)
        return;

    if (status == "authorized") {
        m_remoteTimer->stop();
        emit stopPolling();
        runAuthorizedAction();
    } else if (status == "denied") {
        finish(QStringLiteral("家人在手機上拒絕了這次請求"), "Remote denied", "", true);
    } else if (status == "expired") {
        finish(QStringLiteral("遠端授權逾時（60 秒）"), "Auth timeout", "", true);
    }
}

// ---------------------------------------------------------------
// 第三步：授權後才送 ioctl
// ---------------------------------------------------------------
void VaultController::runAuthorizedAction()
{
    if (m_action == Action::ChangePassword) {
        const VaultDevice::Result r = m_vault->setPassword(m_password, m_newPassword);
        emit logChanged();
        const bool ok = r == VaultDevice::Result::Ok;
        emit passwordChangeResult(ok, ok ? QStringLiteral("密碼已更新")
                                         : VaultDevice::resultText(r));
        finish(ok ? QStringLiteral("保險室密碼已更新") : QStringLiteral("修改密碼失敗：%1").arg(VaultDevice::resultText(r)),
               ok ? "Password changed" : "Change failed", "", !ok);
        return;
    }

    const VaultDevice::Result r = m_vault->unlock(m_password);
    m_password.clear();
    emit logChanged();
    handleUnlockResult(int(r));
}

void VaultController::handleUnlockResult(int result)
{
    switch (VaultDevice::Result(result)) {
    case VaultDevice::Result::Ok:
        m_failCount = 0;
        startVerify();
        break;
    case VaultDevice::Result::WrongPassword:
        m_failCount++;
        if (m_failCount >= m_cfg.failLimit) {
            enterLockout();
        } else {
            finish(QStringLiteral("密碼錯誤（第 %1/%2 次）").arg(m_failCount).arg(m_cfg.failLimit),
                   "Wrong password", QString("Try %1/%2").arg(m_failCount).arg(m_cfg.failLimit), true);
        }
        break;
    case VaultDevice::Result::LockedOut:
        enterLockout();
        break;
    default:
        finish(QStringLiteral("解鎖失敗：%1").arg(VaultDevice::resultText(VaultDevice::Result(result))),
               "Unlock error", "", true);
        break;
    }
}

void VaultController::enterLockout()
{
    m_remoteTimer->stop();
    m_verifyTimer->stop();
    m_password.clear();
    m_requestId = 0;
    emit stopPolling();
    emit beep(5, 100);
    setPhase(VaultPhase::Lockout);
    const QString text = QStringLiteral("保險室密碼連續錯誤 %1 次，鎖定 %2 秒")
                             .arg(m_cfg.failLimit).arg(m_cfg.lockoutS);
    say(text, "LOCKED OUT", QString("Wait %1s").arg(m_cfg.lockoutS));
    emit alert("lockout", text, m_frames->jpeg());
    m_lockoutTimer->start(m_cfg.lockoutS * 1000);
}

// ---------------------------------------------------------------
// 第四步：AI 身分驗證
//   超音波距離 <= approach_mm、YOLO 正好 1 人、有藍色識別證
//   以上條件持續 hold_ms 才開鎖；2 人以上視為尾隨並推送警報
// ---------------------------------------------------------------
void VaultController::startVerify()
{
    m_holding = false;
    m_lastHint.clear();
    setPhase(VaultPhase::Verifying);
    say(QStringLiteral("密碼正確，請站到保險室門口並出示藍色識別證"), "Password OK", "Show your badge");
    m_verifyTimer->start(m_cfg.verifyTimeoutS * 1000);
}

void VaultController::onSensors(const SensorData &)
{
    if (m_phase == VaultPhase::Verifying)
        evaluate();
}

void VaultController::onVision(const VisionResult &)
{
    if (m_phase == VaultPhase::Verifying)
        evaluate();
}

void VaultController::evaluate()
{
    const HomeData h = m_state->snapshot();
    const int mm = h.sensors.distanceMm;
    const VisionResult &v = h.vision;
    const bool near = mm > 0 && mm <= m_cfg.approachMm;
    const bool countKnown = v.detectorReady && v.personCount >= 0;
    const bool personOk = !m_cfg.requirePerson || !countKnown || v.personCount == 1;

    QString hint, l1, l2;
    if (!h.cameraOk) {
        hint = QStringLiteral("攝影機啟動中…");
        l1 = "Camera starting";
    } else if (!near) {
        hint = mm > 0 ? QStringLiteral("請靠近保險室門口（目前 %1 cm，需 %2 cm 內）")
                            .arg(mm / 10).arg(m_cfg.approachMm / 10)
                      : QStringLiteral("請靠近保險室門口（超音波沒有讀數）");
        l1 = "Come closer";
        l2 = mm > 0 ? QString("Dist %1cm").arg(mm / 10) : QString("Dist --");
    } else if (countKnown && v.personCount == 0) {
        hint = QStringLiteral("畫面中沒有偵測到人");
        l1 = "No person";
    } else if (countKnown && v.personCount >= 2) {
        hint = QStringLiteral("偵測到 %1 人，疑似尾隨，請其他人離開").arg(v.personCount);
        l1 = QString("%1 people found").arg(v.personCount);
        l2 = "Tailgating!";
        if (!m_tailgateAlerted) {
            m_tailgateAlerted = true;
            emit alert("tailgating", hint, m_frames->jpeg());
        }
    } else if (!v.badge) {
        hint = QStringLiteral("未偵測到藍色識別證");
        l1 = "Show blue badge";
    }

    const bool ok = hint.isEmpty() && personOk;
    if (!ok) {
        m_holding = false;
    } else {
        if (!m_holding) {
            m_holding = true;
            m_holdClock.start();
        }
        hint = QStringLiteral("身分確認中，請保持不動…");
        l1 = "Verifying...";
        l2 = "Hold still";
        if (m_holdClock.elapsed() >= m_cfg.holdMs) {
            grantOpen();
            return;
        }
    }

    if (hint != m_lastHint) {
        m_lastHint = hint;
        say(hint, l1, l2);
    }
}

// ---------------------------------------------------------------
// 第五步：開鎖，open_secs 後自動上鎖
// ---------------------------------------------------------------
void VaultController::grantOpen()
{
    m_verifyTimer->stop();
    m_holding = false;
    const VaultDevice::Result r = m_vault->openLock();
    emit logChanged();
    if (r != VaultDevice::Result::Ok) {
        finish(QStringLiteral("開鎖失敗：%1").arg(VaultDevice::resultText(r)), "Open failed", "", true);
        return;
    }
    emit beep(1, 400);
    setPhase(VaultPhase::Open);
    say(QStringLiteral("驗證通過，保險室已開鎖（%1 秒後自動上鎖）").arg(m_cfg.openSecs),
        "Vault OPEN", QString("Auto lock %1s").arg(m_cfg.openSecs));
    m_openTimer->start(m_cfg.openSecs * 1000);
}

void VaultController::lockNow()
{
    if (m_phase == VaultPhase::WaitRemote || m_phase == VaultPhase::Verifying) {
        cancel();
        return;
    }
    m_openTimer->stop();
    m_vault->closeLock();
    emit logChanged();
    if (m_phase == VaultPhase::Open)
        setPhase(VaultPhase::Idle);
    say(QStringLiteral("保險室已上鎖"), "Vault locked", "");
}
