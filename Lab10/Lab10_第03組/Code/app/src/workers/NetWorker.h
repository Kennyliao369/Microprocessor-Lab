// NetWorker：網路狀態監聽執行緒（任務平行之一）
//
// 負責和 Rust 伺服器溝通：
//   createRequest  建立授權請求並上傳抓拍照片，之後自動輪詢狀態
//   stopPolling    停止輪詢（請求已處理完）
//   postAlert      推送警報（附照片）
//   每秒上傳一次家中狀態，順便判斷伺服器是否在線
// QNetworkAccessManager 必須在這個執行緒建立，所以放在 start()。
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>

#include "core/Config.h"

class HomeState;
class QNetworkAccessManager;
class QNetworkReply;
class QTimer;
struct WorkerStat;

class NetWorker : public QObject {
    Q_OBJECT
public:
    NetWorker(const AppConfig &cfg, HomeState *state);

public slots:
    void start();
    void createRequest(const QString &action, const QString &source, const QByteArray &jpeg);
    void stopPolling();
    void postAlert(const QString &kind, const QString &message, const QByteArray &jpeg);

signals:
    void requestCreated(qint64 id);
    void requestFailed(const QString &reason);
    void requestStatus(qint64 id, const QString &status);   // pending/authorized/denied/expired

private:
    QNetworkReply *sendJson(const QByteArray &verb, const QString &path, const QJsonObject &body);
    QNetworkReply *putJpeg(const QString &path, const QByteArray &jpeg);
    QNetworkReply *get(const QString &path);
    void armTimeout(QNetworkReply *reply, int ms = 3000);
    void poll();
    void pushHome();
    void setOnline(bool online);

    AppConfig m_cfg;
    HomeState *m_state;
    QNetworkAccessManager *m_net = nullptr;
    QTimer *m_pollTimer = nullptr;
    QTimer *m_homeTimer = nullptr;
    qint64 m_pollId = 0;
    bool m_pollInFlight = false;
    WorkerStat *m_stat;
};
