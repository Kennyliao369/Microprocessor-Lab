// HomeState：全系統共用狀態
//
// 感測器、視覺、網路、UI 等多個執行緒都會讀寫 HomeData，
// 所以一律透過這個類別存取，內部用 QMutex 保護：
//   snapshot()  取一份複本（讀）
//   update(f)   在鎖內呼叫 f(HomeData&)（寫）
// 鎖只在複製或修改的瞬間持有，不在鎖內做 I/O。
#pragma once

#include <QMutex>
#include <QMutexLocker>
#include <atomic>

#include "core/Types.h"

class HomeState {
public:
    HomeData snapshot() const
    {
        QMutexLocker lock(&m_mutex);
        m_reads++;
        return m_data;
    }

    template <typename F>
    void update(F &&fn)
    {
        QMutexLocker lock(&m_mutex);
        m_writes++;
        fn(m_data);
    }

    quint64 reads() const { return m_reads; }
    quint64 writes() const { return m_writes; }

private:
    mutable QMutex m_mutex;
    HomeData m_data;
    mutable std::atomic<quint64> m_reads{0};
    std::atomic<quint64> m_writes{0};
};
