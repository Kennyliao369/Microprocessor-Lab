// ThreadStats：各執行緒的運作統計（給「系統監看」頁面）
//
// 每個 worker 註冊一個 WorkerStat，每跑完一圈用 LoopTimer 記錄：
//   loops   總圈數（GUI 每秒取差值得到頻率）
//   lastUs  最近一圈花費的微秒數
// 計數器用 std::atomic，註冊表用 QMutex 保護。
#pragma once

#include <QElapsedTimer>
#include <QMutex>
#include <QString>
#include <QThread>
#include <QVector>
#include <atomic>
#include <memory>
#include <vector>

struct WorkerStat {
    QString name;
    QString role;
    std::atomic<quint64> loops{0};
    std::atomic<qint64> lastUs{0};
    std::atomic<quintptr> threadId{0};
};

struct WorkerStatRow {
    QString name;
    QString role;
    quint64 loops;
    qint64 lastUs;
    quintptr threadId;
};

class ThreadStats {
public:
    static ThreadStats &instance();

    WorkerStat *add(const QString &name, const QString &role);
    QVector<WorkerStatRow> rows() const;

private:
    mutable QMutex m_mutex;
    std::vector<std::unique_ptr<WorkerStat>> m_stats;
};

// 一圈的計時器：建構時開始，解構時寫回統計
class LoopTimer {
public:
    explicit LoopTimer(WorkerStat *stat) : m_stat(stat) { m_timer.start(); }
    ~LoopTimer()
    {
        m_stat->loops++;
        m_stat->lastUs = m_timer.nsecsElapsed() / 1000;
        m_stat->threadId = reinterpret_cast<quintptr>(QThread::currentThreadId());
    }

private:
    WorkerStat *m_stat;
    QElapsedTimer m_timer;
};
