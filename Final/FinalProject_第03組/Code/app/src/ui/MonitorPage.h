// MonitorPage：系統監看（項目三的展示用）
//
// 列出每個執行緒的頻率、單圈耗時、thread id，
// 以及共用狀態的 mutex 存取次數、資料平行的執行緒數。
#pragma once

#include <QHash>
#include <QWidget>

#include "core/Config.h"

class HomeState;
class QLabel;
class QTableWidget;

class MonitorPage : public QWidget {
    Q_OBJECT
public:
    MonitorPage(const AppConfig &cfg, HomeState *state, QWidget *parent = nullptr);

private:
    void refresh();

    HomeState *m_state;
    int m_parallelWorkers;
    QTableWidget *m_table;
    QLabel *m_mutexInfo;
    QHash<QString, quint64> m_lastLoops;
    quint64 m_lastReads = 0;
    quint64 m_lastWrites = 0;
};
