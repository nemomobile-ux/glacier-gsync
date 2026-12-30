#include "googlemailcredentials.h"

#include <QDebug>
#include <QEventLoop>
#include <QFile>
#include <QJsonDocument>
#include <QJsonObject>
#include <QTimer>
#include <QVariantMap>

#include <Accounts/Account>
#include <Accounts/AccountService>
#include <Accounts/Manager>
#include <SignOn/AuthSession>
#include <SignOn/Error>
#include <SignOn/Identity>
#include <SignOn/SessionData>

#include <qmailaccount.h>
#include <qmailstore.h>

GoogleMailCredentials::GoogleMailCredentials(QObject *parent)
    : QMailCredentialsInterface(parent)
{
}

// OAuth client credentials live outside the packaged service XMLs in
// /etc/glacier-accounts/google-oauth.json (client_id, client_secret).
static void applyOAuthClientConfig(QVariantMap &params)
{
    QFile f(QStringLiteral("/etc/glacier-accounts/google-oauth.json"));
    if (!f.open(QIODevice::ReadOnly))
        return;
    const QJsonObject obj = QJsonDocument::fromJson(f.readAll()).object();
    const QString clientId = obj.value(QStringLiteral("client_id")).toString();
    const QString clientSecret = obj.value(QStringLiteral("client_secret")).toString();
    if (!clientId.isEmpty())
        params.insert(QStringLiteral("ClientId"), clientId);
    if (!clientSecret.isEmpty())
        params.insert(QStringLiteral("ClientSecret"), clientSecret);
}

bool GoogleMailCredentials::init(const QMailServiceConfiguration &svcCfg)
{
    QMailCredentialsInterface::init(svcCfg);
    const bool ok = fetchToken(false);
    emit statusChanged();
    return ok;
}

void GoogleMailCredentials::authFailureNotice(const QString &source)
{
    Q_UNUSED(source);
    m_accessToken.clear();
    fetchToken(true);
    emit statusChanged();
}

bool GoogleMailCredentials::shouldRetryAuth() const
{
    return m_status == Ready && !m_accessToken.isEmpty();
}

QMailCredentialsInterface::Status GoogleMailCredentials::status() const
{
    return m_status;
}

QString GoogleMailCredentials::lastError() const
{
    return m_error;
}

QString GoogleMailCredentials::username() const
{
    return m_username;
}

QString GoogleMailCredentials::accessToken() const
{
    return m_accessToken;
}

bool GoogleMailCredentials::fetchToken(bool forceRefresh)
{
    m_status = Fetching;
    m_error.clear();
    m_accessToken.clear();

    Accounts::Manager manager;
    QScopedPointer<Accounts::Account> account(manager.account(id().toULongLong()));
    if (!account) {
        m_status = Failed;
        m_error = QStringLiteral("accounts-glib account not found");
        qWarning() << "GoogleMailCredentials:" << m_error << id().toULongLong();
        return false;
    }

    const quint32 credentialsId = account->credentialsId();
    if (credentialsId == 0) {
        m_status = Failed;
        m_error = QStringLiteral("no signon credentialsId");
        qWarning() << "GoogleMailCredentials:" << m_error << id().toULongLong();
        return false;
    }

    m_username = account->value(QStringLiteral("default_credentials_username")).toString();
    if (m_username.isEmpty())
        m_username = account->value(QStringLiteral("emailaddress")).toString();
    if (m_username.isEmpty()) {
        QMailAccount qmfAccount(id());
        m_username = qmfAccount.fromAddress().address();
    }

    Accounts::Service srv = manager.service(QStringLiteral("google-gmail"));
    QVariantMap params;
    QString method = QStringLiteral("oauth2");
    QString mechanism = QStringLiteral("web_server");
    if (srv.isValid()) {
        Accounts::AccountService accountService(account.data(), srv);
        const Accounts::AuthData auth = accountService.authData();
        params = auth.parameters();
        if (!auth.method().isEmpty()) method = auth.method();
        if (!auth.mechanism().isEmpty()) mechanism = auth.mechanism();
    }
    applyOAuthClientConfig(params);
    params.insert(QStringLiteral("UiPolicy"), static_cast<int>(SignOn::NoUserInteractionPolicy));
    if (forceRefresh)
        params.insert(QStringLiteral("ForceTokenRefresh"), true);

    for (int attempt = 0; attempt < 2; ++attempt) {
        SignOn::Identity *identity = SignOn::Identity::existingIdentity(credentialsId);
        if (!identity) {
            m_status = Failed;
            m_error = QStringLiteral("signon identity not found");
            qWarning() << "GoogleMailCredentials:" << m_error << credentialsId;
            return false;
        }

        SignOn::AuthSessionP session = identity->createSession(method);
        if (!session) {
            m_status = Failed;
            m_error = QStringLiteral("cannot create signon session");
            return false;
        }

        QEventLoop loop;
        QTimer timeout;
        timeout.setSingleShot(true);
        bool done = false;
        connect(&timeout, &QTimer::timeout, &loop, &QEventLoop::quit);
        connect(session, &SignOn::AuthSession::response, &loop, [&](const SignOn::SessionData &resp) {
            m_accessToken = resp.toMap().value(QStringLiteral("AccessToken")).toString();
            done = true;
            loop.quit();
        });
        connect(session, &SignOn::AuthSession::error, &loop, [&](const SignOn::Error &err) {
            m_error = err.message();
            done = true;
            loop.quit();
        });

        timeout.start(15000);
        session->process(SignOn::SessionData(params), mechanism);
        if (!done)
            loop.exec();
        timeout.stop();

        if (!m_accessToken.isEmpty()) {
            m_status = Ready;
            return true;
        }

        const bool busy = m_error.contains(QStringLiteral("busy"), Qt::CaseInsensitive)
            || m_error.contains(QStringLiteral("Failed to I/O session data"), Qt::CaseInsensitive);
        if (attempt == 0 && busy) {
            qWarning() << "GoogleMailCredentials: signon busy, retrying once:" << m_error;
            m_error.clear();
            QEventLoop wait;
            QTimer::singleShot(1500, &wait, &QEventLoop::quit);
            wait.exec();
            continue;
        }
        break;
    }

    m_status = Failed;
    if (m_error.isEmpty()) m_error = QStringLiteral("timed out waiting for signon");
    qWarning() << "GoogleMailCredentials: token failed:" << m_error;
    return false;
}
