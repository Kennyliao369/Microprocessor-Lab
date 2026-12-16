// ThreadStats 實作
#include "core/ThreadStats.h"

#include <QMutexLocker>

ThreadStats &ThreadStats::instance()
{
    static ThreadStats stats;
    return stats;
}

WorkerStat *ThreadStats::add(const QString &name, const QString &role)
{
    QMutexLocker lock(&m_mutex);
    std::unique_ptr<WorkerStat> stat(new WorkerStat);
    stat->name = name;
    stat->role = role;
    m_stats.push_back(std::move(stat));
    return m_stats.back().get();
}

QVector<WorkerStatRow> ThreadStats::rows() const
{
    QMutexLocker lock(&m_mutex);
    QVector<WorkerStatRow> out;
    for (const auto &s : m_stats)
        out.push_back({s->name, s->role, s->loops.load(), s->lastUs.load(), s->threadId.load()});
    return out;
}
