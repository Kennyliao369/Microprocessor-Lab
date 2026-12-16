// 列舉值與文字的對照
#include "core/Types.h"

QString modeKey(Mode m)
{
    switch (m) {
    case Mode::Home:    return QStringLiteral("home");
    case Mode::Theater: return QStringLiteral("theater");
    case Mode::Away:    return QStringLiteral("away");
    }
    return QString();
}

QString modeText(Mode m)
{
    switch (m) {
    case Mode::Home:    return QStringLiteral("回家模式");
    case Mode::Theater: return QStringLiteral("劇院模式");
    case Mode::Away:    return QStringLiteral("離家警戒");
    }
    return QString();
}

QString modeShort(Mode m)
{
    switch (m) {
    case Mode::Home:    return QStringLiteral("Home");
    case Mode::Theater: return QStringLiteral("Theater");
    case Mode::Away:    return QStringLiteral("Away");
    }
    return QString();
}

QString vaultKey(VaultPhase p)
{
    switch (p) {
    case VaultPhase::Idle:       return QStringLiteral("idle");
    case VaultPhase::WaitRemote: return QStringLiteral("wait_remote");
    case VaultPhase::Verifying:  return QStringLiteral("verifying");
    case VaultPhase::Open:       return QStringLiteral("open");
    case VaultPhase::Lockout:    return QStringLiteral("lockout");
    }
    return QString();
}

QString vaultText(VaultPhase p)
{
    switch (p) {
    case VaultPhase::Idle:       return QStringLiteral("待機（已上鎖）");
    case VaultPhase::WaitRemote: return QStringLiteral("等待遠端授權");
    case VaultPhase::Verifying:  return QStringLiteral("AI 身分驗證中");
    case VaultPhase::Open:       return QStringLiteral("已開鎖");
    case VaultPhase::Lockout:    return QStringLiteral("密碼錯誤鎖定中");
    }
    return QString();
}
