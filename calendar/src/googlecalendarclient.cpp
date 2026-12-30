#include "googlecalendarclient.h"
#include "googlecalendarsyncer.h"

#include <LogMacros.h>
#include <ProfileEngineDefs.h>
#include <SyncCommonDefs.h>

#include <QDebug>
#include <QJsonDocument>
#include <QJsonObject>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>

GoogleCalendarClient::GoogleCalendarClient(const QString &pluginName,
                                           const Buteo::SyncProfile &profile,
                                           Buteo::PluginCbInterface *cbInterface)
    : ClientPlugin(pluginName, profile, cbInterface)
{
}

GoogleCalendarClient::~GoogleCalendarClient()
{
    uninit();
}

bool GoogleCalendarClient::init()
{
    return initConfig();
}

bool GoogleCalendarClient::uninit()
{
    if (m_syncer) {
        m_syncer->disconnect(this);
        m_syncer->deleteLater();
        m_syncer = nullptr;
    }
    m_service.reset();
    m_account = nullptr;
    return true;
}

bool GoogleCalendarClient::cleanUp()
{
    return true;
}

bool GoogleCalendarClient::initConfig()
{
    const QString accountIdString = iProfile.key(Buteo::KEY_ACCOUNT_ID);
    bool ok = false;
    const int accountId = accountIdString.toInt(&ok);
    if (!ok || accountId <= 0) {
        qWarning() << "GoogleCalendarClient: no accountid in profile";
        return false;
    }

    m_account = m_manager.account(accountId);
    if (!m_account || !m_account->isEnabled()) {
        qWarning() << "GoogleCalendarClient: account not found or disabled" << accountId;
        return false;
    }

    Accounts::Service srv = m_manager.service(QStringLiteral("google-calendars"));
    if (!srv.isValid()) {
        qWarning() << "GoogleCalendarClient: google-calendars service not found";
        return false;
    }
    if (!m_account->enabledServices().contains(srv)) {
        qWarning() << "GoogleCalendarClient: google-calendars service not enabled for account" << accountId;
        return false;
    }

    m_account->selectService(srv);
    m_service.reset(new Accounts::AccountService(m_account, srv));

    Accounts::AccountService global(m_account, Accounts::Service());
    m_accessToken = m_account->value(QStringLiteral("access_token"), global.value(QStringLiteral("access_token"))).toString();
    m_refreshToken = m_account->value(QStringLiteral("refresh_token"), global.value(QStringLiteral("refresh_token"))).toString();

    m_clientId = global.value(QStringLiteral("client_id")).toString();
    m_clientSecret = global.value(QStringLiteral("client_secret")).toString();
    if (m_clientId.isEmpty() || m_clientSecret.isEmpty()) {
        const Accounts::AuthData auth = m_service->authData();
        if (m_clientId.isEmpty()) m_clientId = auth.parameters().value(QStringLiteral("ClientId")).toString();
        if (m_clientSecret.isEmpty()) m_clientSecret = auth.parameters().value(QStringLiteral("ClientSecret")).toString();
    }

    if (m_accessToken.isEmpty() && m_refreshToken.isEmpty()) {
        qWarning() << "GoogleCalendarClient: no tokens available for account" << accountId;
        return false;
    }
    if (m_clientId.isEmpty()) {
        qWarning() << "GoogleCalendarClient: no client_id for account" << accountId;
        return false;
    }

    return true;
}

bool GoogleCalendarClient::startSync()
{
    if (m_syncer) return false;

    m_syncer = new GoogleCalendarSyncer(m_manager, m_account, m_service.data(), this);
    connect(m_syncer, &GoogleCalendarSyncer::finished, this, &GoogleCalendarClient::onSyncFinished);

    if (!m_refreshToken.isEmpty()) {
        refreshAccessToken();
        return true;
    }

    m_syncer->start(m_accessToken);
    return true;
}

void GoogleCalendarClient::refreshAccessToken()
{
    QNetworkRequest request(QUrl(QStringLiteral("https://oauth2.googleapis.com/token")));
    request.setHeader(QNetworkRequest::ContentTypeHeader, QStringLiteral("application/x-www-form-urlencoded"));

    QUrlQuery q;
    q.addQueryItem(QStringLiteral("client_id"), m_clientId);
    q.addQueryItem(QStringLiteral("client_secret"), m_clientSecret);
    q.addQueryItem(QStringLiteral("grant_type"), QStringLiteral("refresh_token"));
    q.addQueryItem(QStringLiteral("refresh_token"), m_refreshToken);

    QNetworkReply *reply = m_nam.post(request, q.toString(QUrl::FullyEncoded).toUtf8());
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const QByteArray body = reply->readAll();
        const QJsonObject obj = QJsonDocument::fromJson(body).object();
        if (reply->error() != QNetworkReply::NoError || !obj.contains("access_token")) {
            qWarning() << "GoogleCalendarClient: token refresh failed" << reply->error() << QString::fromUtf8(body);
            if (!m_accessToken.isEmpty() && m_syncer) {
                m_syncer->start(m_accessToken);
                return;
            }
            onSyncFinished(false, QStringLiteral("token refresh failed"));
            return;
        }

        m_accessToken = obj.value(QStringLiteral("access_token")).toString();
        m_account->selectService(Accounts::Service());
        m_account->setValue(QStringLiteral("access_token"), m_accessToken);
        m_account->syncAndBlock();
        m_account->selectService(m_service->service());
        qDebug() << "GoogleCalendarClient: access token refreshed";

        if (m_syncer)
            m_syncer->start(m_accessToken);
    });
}

void GoogleCalendarClient::onSyncFinished(bool ok, const QString &message)
{
    if (ok) {
        m_results.setMajorCode(Buteo::SyncResults::SYNC_RESULT_SUCCESS);
        m_results.setMinorCode(Buteo::SyncResults::NO_ERROR);
        emit success(getProfileName(), message);
    } else {
        m_results.setMajorCode(Buteo::SyncResults::SYNC_RESULT_FAILED);
        m_results.setMinorCode(Buteo::SyncResults::INTERNAL_ERROR);
        emit error(getProfileName(), message, Buteo::SyncResults::INTERNAL_ERROR);
    }
}

void GoogleCalendarClient::abortSync(Sync::SyncStatus status)
{
    Q_UNUSED(status)
    if (m_syncer) m_syncer->abort();
    m_results.setMajorCode(Buteo::SyncResults::SYNC_RESULT_CANCELLED);
    m_results.setMinorCode(Buteo::SyncResults::ABORTED);
}

Buteo::SyncResults GoogleCalendarClient::getSyncResults() const
{
    return m_results;
}

void GoogleCalendarClient::connectivityStateChanged(Sync::ConnectivityType type, bool state)
{
    if (type == Sync::CONNECTIVITY_INTERNET && !state) {
        abortSync(Sync::SYNC_CONNECTION_ERROR);
    }
}
