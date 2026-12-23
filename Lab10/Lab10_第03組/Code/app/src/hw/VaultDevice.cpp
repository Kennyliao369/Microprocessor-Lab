// VaultDevice 實作
#include "hw/VaultDevice.h"

#include <QFile>
#include <QMutexLocker>
#include <QStringList>
#include <cerrno>
#include <cstring>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>

#include "alpha_home_ioctl.h"

namespace {

// QString 複製進固定長度的 char 陣列（保證結尾 '\0'）
void copyPassword(char *dst, const QString &src)
{
    QByteArray bytes = src.toUtf8().left(VAULT_PW_MAX - 1);
    std::memset(dst, 0, VAULT_PW_MAX);
    std::memcpy(dst, bytes.constData(), size_t(bytes.size()));
}

} // namespace

VaultDevice::VaultDevice(const QString &path) : m_path(path)
{
    m_fd = ::open(path.toLocal8Bit().constData(), O_RDWR);
    if (m_fd < 0)
        m_error = QString("%1: %2").arg(path, QString::fromLocal8Bit(strerror(errno)));
}

VaultDevice::~VaultDevice()
{
    if (m_fd >= 0)
        ::close(m_fd);
}

// ---------------------------------------------------------------
// ioctl 包裝：errno 轉成 Result
// ---------------------------------------------------------------
VaultDevice::Result VaultDevice::callIoctl(unsigned long request, void *arg)
{
    QMutexLocker lock(&m_mutex);
    if (m_fd < 0)
        return Result::IoError;
    if (::ioctl(m_fd, request, arg) == 0)
        return Result::Ok;

    switch (errno) {
    case EACCES: return Result::WrongPassword;
    case EAGAIN: return Result::LockedOut;
    case EPERM:  return Result::NotArmed;
    case EINVAL: return Result::Invalid;
    default:     return Result::IoError;
    }
}

VaultDevice::Result VaultDevice::unlock(const QString &password)
{
    vault_pw_req req;
    copyPassword(req.password, password);
    return callIoctl(VAULT_IOC_UNLOCK, &req);
}

VaultDevice::Result VaultDevice::openLock()
{
    return callIoctl(VAULT_IOC_OPEN, nullptr);
}

VaultDevice::Result VaultDevice::closeLock()
{
    return callIoctl(VAULT_IOC_CLOSE, nullptr);
}

VaultDevice::Result VaultDevice::setPassword(const QString &oldPassword, const QString &newPassword)
{
    vault_pw_change req;
    copyPassword(req.old_password, oldPassword);
    copyPassword(req.new_password, newPassword);
    return callIoctl(VAULT_IOC_SET_PW, &req);
}

// ---------------------------------------------------------------
// 黑盒子：每行 "<秒>.<微秒> <指令> <密碼> <結果>"
// ---------------------------------------------------------------
QVector<VaultLogEntry> VaultDevice::readLog() const
{
    QVector<VaultLogEntry> out;
    QFile f(m_path);
    if (!f.open(QIODevice::ReadOnly | QIODevice::Unbuffered))
        return out;

    const QList<QByteArray> lines = f.readAll().split('\n');
    for (const QByteArray &line : lines) {
        const QStringList parts = QString::fromUtf8(line).split(' ', QString::SkipEmptyParts);
        if (parts.size() != 4)
            continue;
        VaultLogEntry e;
        e.time = QDateTime::fromMSecsSinceEpoch(qint64(parts[0].toDouble() * 1000.0));
        e.command = parts[1];
        e.password = parts[2];
        e.result = parts[3];
        out.push_back(e);
    }
    return out;
}

QString VaultDevice::resultText(Result r)
{
    switch (r) {
    case Result::Ok:            return QStringLiteral("成功");
    case Result::WrongPassword: return QStringLiteral("密碼錯誤");
    case Result::LockedOut:     return QStringLiteral("連續錯誤，鎖定中");
    case Result::NotArmed:      return QStringLiteral("沒有開鎖資格");
    case Result::Invalid:       return QStringLiteral("密碼格式不合法");
    case Result::IoError:       return QStringLiteral("驅動程式無法存取");
    }
    return QString();
}
