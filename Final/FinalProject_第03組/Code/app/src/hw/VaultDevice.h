// VaultDevice：/dev/vault 的封裝
//
// ioctl 解鎖、開鎖、上鎖、改密碼；read 讀黑盒子紀錄。
// 只有 VaultController 在「手機授權之後」才會呼叫 ioctl。
#pragma once

#include <QDateTime>
#include <QMutex>
#include <QString>
#include <QVector>

struct VaultLogEntry {
    QDateTime time;
    QString command;    // UNLOCK / OPEN / CLOSE / SET_PW
    QString password;   // "-" 表示不適用
    QString result;     // OK / FAIL / LOCKED / DENIED / INVALID
};

class VaultDevice {
public:
    enum class Result { Ok, WrongPassword, LockedOut, NotArmed, Invalid, IoError };

    explicit VaultDevice(const QString &path);
    ~VaultDevice();

    bool isOpen() const { return m_fd >= 0; }
    QString error() const { return m_error; }

    Result unlock(const QString &password);
    Result openLock();
    Result closeLock();
    Result setPassword(const QString &oldPassword, const QString &newPassword);

    // 每次重新開檔讀取，driver 在 open 後第一次 read 產生最新快照
    QVector<VaultLogEntry> readLog() const;

    static QString resultText(Result r);

private:
    Result callIoctl(unsigned long request, void *arg);

    QString m_path;
    QMutex m_mutex;
    int m_fd = -1;
    QString m_error;
};
