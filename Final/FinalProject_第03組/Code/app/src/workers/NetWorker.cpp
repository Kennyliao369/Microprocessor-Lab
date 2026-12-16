// NetWorker 實作
#include "workers/NetWorker.h"

#include <QJsonDocument>
#include <QNetworkAccessManager>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QPointer>
#include <QTimer>
#include <QUrl>

#include "core/HomeState.h"
#include "core/ThreadStats.h"

NetWorker::NetWorker(const AppConfig &cfg, HomeState *state) : m_cfg(cfg), m_state(state)
{
    m_stat = ThreadStats::instance().add("NetWorker", "伺服器輪詢、警報推送、狀態上傳");
}

void NetWorker::start()
{
    m_net = new QNetworkAccessManager(this);

    m_pollTimer = new QTimer(this);
    connect(m_pollTimer, &QTimer::timeout, this, &NetWorker::poll);

    m_homeTimer = new QTimer(this);
    connect(m_homeTimer, &QTimer::timeout, this, &NetWorker::pushHome);
    m_homeTimer->start(1000);
}

// ---------------------------------------------------------------
// HTTP 小工具（Qt 5.9 沒有 transfer timeout，自己用計時器 abort）
// ---------------------------------------------------------------
void NetWorker::armTimeout(QNetworkReply *reply, int ms)
{
    QPointer<QNetworkReply> guard(reply);
    QTimer::singleShot(ms, this, [guard]() {
        if (guard && guard->isRunning())
            guard->abort();
    });
}

QNetworkReply *NetWorker::sendJson(const QByteArray &verb, const QString &path, const QJsonObject &body)
{
    QNetworkRequest req(QUrl(m_cfg.server.url + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "application/json");
    QNetworkReply *reply = m_net->sendCustomRequest(req, verb, QJsonDocument(body).toJson());
    armTimeout(reply);
    return reply;
}

QNetworkReply *NetWorker::putJpeg(const QString &path, const QByteArray &jpeg)
{
    QNetworkRequest req(QUrl(m_cfg.server.url + path));
    req.setHeader(QNetworkRequest::ContentTypeHeader, "image/jpeg");
    QNetworkReply *reply = m_net->put(req, jpeg);
    armTimeout(reply, 5000);
    connect(reply, &QNetworkReply::finished, reply, &QNetworkReply::deleteLater);
    return reply;
}

QNetworkReply *NetWorker::get(const QString &path)
{
    QNetworkReply *reply = m_net->get(QNetworkRequest(QUrl(m_cfg.server.url + path)));
    armTimeout(reply);
    return reply;
}

void NetWorker::setOnline(bool online)
{
    m_state->update([online](HomeData &h) { h.serverOnline = online; });
}

// ---------------------------------------------------------------
// 授權請求：POST 建立 -> PUT 照片 -> 開始輪詢
// ---------------------------------------------------------------
void NetWorker::createRequest(const QString &action, const QString &source, const QByteArray &jpeg)
{
    QJsonObject body;
    body["action"] = action;
    body["source"] = source;
    QNetworkReply *reply = sendJson("POST", "/api/requests", body);

    connect(reply, &QNetworkReply::finished, this, [this, reply, jpeg]() {
        LoopTimer loop(m_stat);
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            setOnline(false);
            emit requestFailed(reply->errorString());
            return;
        }
        setOnline(true);
        const qint64 id = qint64(QJsonDocument::fromJson(reply->readAll()).object()["id"].toDouble());
        if (!jpeg.isEmpty())
            putJpeg(QString("/api/requests/%1/snapshot").arg(id), jpeg);

        m_pollId = id;
        m_pollInFlight = false;
        m_pollTimer->start(m_cfg.server.pollMs);
        emit requestCreated(id);
    });
}

void NetWorker::stopPolling()
{
    m_pollTimer->stop();
    m_pollId = 0;
}

// ---------------------------------------------------------------
// 輪詢（Poll）：上一筆還沒回來就跳過，避免堆積
// ---------------------------------------------------------------
void NetWorker::poll()
{
    if (m_pollId == 0 || m_pollInFlight)
        return;
    m_pollInFlight = true;
    const qint64 id = m_pollId;
    QNetworkReply *reply = get(QString("/api/requests/%1").arg(id));

    connect(reply, &QNetworkReply::finished, this, [this, reply, id]() {
        LoopTimer loop(m_stat);
        reply->deleteLater();
        m_pollInFlight = false;
        if (reply->error() != QNetworkReply::NoError) {
            setOnline(false);
            return;
        }
        setOnline(true);
        const QString status = QJsonDocument::fromJson(reply->readAll()).object()["status"].toString();
        if (id == m_pollId)
            emit requestStatus(id, status);
    });
}

// ---------------------------------------------------------------
// 警報：POST 建立 -> PUT 照片
// ---------------------------------------------------------------
void NetWorker::postAlert(const QString &kind, const QString &message, const QByteArray &jpeg)
{
    QJsonObject body;
    body["kind"] = kind;
    body["message"] = message;
    QNetworkReply *reply = sendJson("POST", "/api/alerts", body);

    connect(reply, &QNetworkReply::finished, this, [this, reply, jpeg]() {
        LoopTimer loop(m_stat);
        reply->deleteLater();
        if (reply->error() != QNetworkReply::NoError) {
            setOnline(false);
            return;
        }
        setOnline(true);
        const qint64 id = qint64(QJsonDocument::fromJson(reply->readAll()).object()["id"].toDouble());
        if (!jpeg.isEmpty())
            putJpeg(QString("/api/alerts/%1/snapshot").arg(id), jpeg);
    });
}

// ---------------------------------------------------------------
// 家中狀態：每秒上傳一次給手機頁面
// ---------------------------------------------------------------
void NetWorker::pushHome()
{
    LoopTimer loop(m_stat);
    const HomeData h = m_state->snapshot();
    QJsonObject body;
    body["mode"] = modeKey(h.mode);
    body["night"] = h.night;
    body["light"] = h.sensors.darkness;
    body["vault"] = vaultKey(h.vault);
    body["locked"] = h.sensors.locked;
    body["distance_mm"] = h.sensors.distanceMm;
    body["dht"] = h.sensors.dhtOk;
    body["temperature"] = h.sensors.temperature;
    body["humidity"] = h.sensors.humidity;
    body["humid"] = h.humid;
    body["alarm"] = h.alarm;

    QNetworkReply *reply = sendJson("PUT", "/api/home", body);
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        setOnline(reply->error() == QNetworkReply::NoError);
    });
}
