// MonitorPage 實作
#include "ui/MonitorPage.h"

#include <QHeaderView>
#include <QLabel>
#include <QTableWidget>
#include <QThread>
#include <QTimer>
#include <QVBoxLayout>

#include "core/HomeState.h"
#include "core/ThreadStats.h"

MonitorPage::MonitorPage(const AppConfig &cfg, HomeState *state, QWidget *parent)
    : QWidget(parent), m_state(state), m_parallelWorkers(cfg.vision.workers)
{
    m_table = new QTableWidget(0, 5);
    m_table->setHorizontalHeaderLabels({QStringLiteral("執行緒"), QStringLiteral("負責工作"),
                                        QStringLiteral("頻率 (Hz)"), QStringLiteral("單圈耗時 (ms)"),
                                        QStringLiteral("Thread ID")});
    m_table->horizontalHeader()->setSectionResizeMode(QHeaderView::Stretch);
    m_table->setEditTriggers(QAbstractItemView::NoEditTriggers);

    m_mutexInfo = new QLabel;
    m_mutexInfo->setWordWrap(true);

    auto *root = new QVBoxLayout(this);
    root->addWidget(new QLabel(QStringLiteral(
        "任務平行：下列執行緒各自負責不同工作；資料平行：VisionWorker 把影像切條交給多個執行緒同時計算。")));
    root->addWidget(m_table);
    root->addWidget(m_mutexInfo);

    auto *timer = new QTimer(this);
    connect(timer, &QTimer::timeout, this, &MonitorPage::refresh);
    timer->start(1000);
}

// ---------------------------------------------------------------
// 每秒：圈數差值 = 頻率
// ---------------------------------------------------------------
void MonitorPage::refresh()
{
    const QVector<WorkerStatRow> rows = ThreadStats::instance().rows();
    m_table->setRowCount(rows.size() + 1);

    m_table->setItem(0, 0, new QTableWidgetItem("UI (main)"));
    m_table->setItem(0, 1, new QTableWidgetItem(QStringLiteral("畫面更新、情境與保險室邏輯")));
    m_table->setItem(0, 2, new QTableWidgetItem("5"));
    m_table->setItem(0, 3, new QTableWidgetItem("-"));
    m_table->setItem(0, 4, new QTableWidgetItem(
        QString("0x%1").arg(reinterpret_cast<quintptr>(QThread::currentThreadId()), 0, 16)));

    for (int i = 0; i < rows.size(); i++) {
        const WorkerStatRow &r = rows[i];
        const quint64 hz = r.loops - m_lastLoops.value(r.name, r.loops);
        m_lastLoops[r.name] = r.loops;

        m_table->setItem(i + 1, 0, new QTableWidgetItem(r.name));
        m_table->setItem(i + 1, 1, new QTableWidgetItem(r.role));
        m_table->setItem(i + 1, 2, new QTableWidgetItem(QString::number(hz)));
        m_table->setItem(i + 1, 3, new QTableWidgetItem(QString::number(r.lastUs / 1000.0, 'f', 2)));
        m_table->setItem(i + 1, 4, new QTableWidgetItem(
            r.threadId ? QString("0x%1").arg(r.threadId, 0, 16) : QStringLiteral("尚未執行")));
    }

    const quint64 reads = m_state->reads();
    const quint64 writes = m_state->writes();
    m_mutexInfo->setText(QStringLiteral(
        "HomeState（QMutex 保護）每秒讀 %1 次、寫 %2 次；"
        "AlphaDevice、VaultDevice、FrameBuffer 也各自用 mutex 保護；"
        "資料平行執行緒數：%3")
        .arg(reads - m_lastReads).arg(writes - m_lastWrites).arg(m_parallelWorkers));
    m_lastReads = reads;
    m_lastWrites = writes;
}
