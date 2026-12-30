#include "googlemailsyncer.h"

#include <QDateTime>
#include <QDBusConnection>
#include <QDBusInterface>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimeZone>
#include <QUrlQuery>

#include <qmailaccount.h>
#include <qmailaccountconfiguration.h>
#include <qmailfolder.h>
#include <qmailmessage.h>
#include <qmailstore.h>
#include <qmailaddress.h>
#include <qmailtimestamp.h>

GoogleMailSyncer::GoogleMailSyncer(Accounts::Manager &manager,
                                   Accounts::Account *account,
                                   Accounts::AccountService *service,
                                   QObject *parent)
    : QObject(parent), m_manager(manager), m_account(account), m_service(service)
{
}

void GoogleMailSyncer::start(const QString &accessToken)
{
    m_token = accessToken;
    ensureQmfAccount();
    fetchMessageList();
}

void GoogleMailSyncer::abort()
{
    m_aborted = true;
}

QNetworkRequest GoogleMailSyncer::req(const QUrl &url) const
{
    QNetworkRequest r(url);
    r.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    return r;
}

void GoogleMailSyncer::ensureQmfAccount()
{
    const QString email = m_account->value(QStringLiteral("default_credentials_username")).toString();
    const QString name = m_account->displayName().isEmpty() ? email : m_account->displayName();

    QMailStore *store = QMailStore::instance();
    const QMailAccountIdList ids = store->queryAccounts();
    for (const QMailAccountId &id : ids) {
        QMailAccount acc(id);
        if (acc.name() == name || acc.fromAddress().address() == email) {
            m_qmfAccountId = id.toULongLong();
            qDebug() << "GoogleMailSyncer: using existing QMF account" << m_qmfAccountId;
            return;
        }
    }

    QMailAccount account;
    account.setName(name);
    account.setMessageType(QMailMessage::Email);
    account.setStatus(QMailAccount::Enabled, true);
    account.setStatus(QMailAccount::PreferredSender, true);
    account.setStatus(QMailAccount::MessageSource, true);
    account.setStatus(QMailAccount::CanRetrieve, false); // incoming mail synced by glacier-gsync
    account.setStatus(QMailAccount::CanTransmit, true);  // SMTP uses glacier-gsync credentials plugin
    account.setFromAddress(QMailAddress(email));
    account.setSignature(QString());
    account.setCustomField(QStringLiteral("googleAccountId"), QString::number(m_account->id()));

    QMailAccountConfiguration config;
    config.addServiceConfiguration(QStringLiteral("auth"));
    config.addServiceConfiguration(QStringLiteral("smtp"));
    config.addServiceConfiguration(QStringLiteral("storage"));
    config.serviceConfiguration(QStringLiteral("auth")).setValue(QStringLiteral("plugin"), QStringLiteral("googleoauth2"));
    config.serviceConfiguration(QStringLiteral("auth")).setValue(QStringLiteral("method"), QStringLiteral("oauth2"));
    config.serviceConfiguration(QStringLiteral("auth")).setValue(QStringLiteral("mechanism"), QStringLiteral("web_server"));
    config.serviceConfiguration(QStringLiteral("smtp")).setValue(QStringLiteral("server"), QStringLiteral("smtp.gmail.com"));
    config.serviceConfiguration(QStringLiteral("smtp")).setValue(QStringLiteral("port"), QStringLiteral("465"));
    config.serviceConfiguration(QStringLiteral("smtp")).setValue(QStringLiteral("encryption"), QStringLiteral("1"));
    config.serviceConfiguration(QStringLiteral("smtp")).setValue(QStringLiteral("authentication"), QStringLiteral("4"));
    config.serviceConfiguration(QStringLiteral("smtp")).setValue(QStringLiteral("smtpusername"), email);
    config.serviceConfiguration(QStringLiteral("smtp")).setValue(QStringLiteral("servicetype"), QStringLiteral("sink"));
    config.serviceConfiguration(QStringLiteral("smtp")).setValue(QStringLiteral("version"), QStringLiteral("100"));
    config.serviceConfiguration(QStringLiteral("storage")).setValue(QStringLiteral("version"), QStringLiteral("101"));
    config.serviceConfiguration(QStringLiteral("storage")).setValue(QStringLiteral("servicetype"), QStringLiteral("storage"));

    if (!store->addAccount(&account, &config)) {
        qWarning() << "GoogleMailSyncer: failed to add QMF account";
        return;
    }
    m_qmfAccountId = account.id().toULongLong();

    qDebug() << "GoogleMailSyncer: created QMF account" << m_qmfAccountId << "for" << email;
}

void GoogleMailSyncer::fetchMessageList()
{
    if (m_aborted) { emit finished(false, QStringLiteral("aborted")); return; }

    QUrl url(QStringLiteral("https://gmail.googleapis.com/gmail/v1/users/me/messages"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("maxResults"), QStringLiteral("20"));
    q.addQueryItem(QStringLiteral("labelIds"), QStringLiteral("INBOX"));
    if (!m_nextPageToken.isEmpty()) q.addQueryItem(QStringLiteral("pageToken"), m_nextPageToken);
    url.setQuery(q);

    QNetworkReply *reply = m_nam.get(req(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "GoogleMailSyncer: list error" << reply->error() << doc.object();
            emit finished(false, QStringLiteral("gmail list failed"));
            return;
        }
        const auto obj = doc.object();
        const auto msgs = obj.value(QStringLiteral("messages")).toArray();
        for (const auto &m : msgs) {
            const QString id = m.toObject().value(QStringLiteral("id")).toString();
            if (!id.isEmpty()) m_messageIds.append(id);
        }
        m_nextPageToken = obj.value(QStringLiteral("nextPageToken")).toString();
        qDebug() << "GoogleMailSyncer: listed messages so far" << m_messageIds.size();
        // MVP: only first page
        fetchNextMessage();
    });
}

void GoogleMailSyncer::fetchNextMessage()
{
    if (m_aborted) { emit finished(false, QStringLiteral("aborted")); return; }
    if (m_messageIds.isEmpty()) { saveMessages(); return; }

    const QString id = m_messageIds.takeFirst();
    QUrl url(QStringLiteral("https://gmail.googleapis.com/gmail/v1/users/me/messages/") + id);
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("format"), QStringLiteral("raw"));
    url.setQuery(q);

    QNetworkReply *reply = m_nam.get(req(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "GoogleMailSyncer: message fetch error" << reply->error();
        } else {
            m_messages.append(doc.object());
        }
        fetchNextMessage();
    });
}

static QByteArray decodeBase64Url(const QString &in)
{
    QByteArray b = in.toLatin1();
    b.replace('-', '+');
    b.replace('_', '/');
    while (b.size() % 4 != 0) b.append('=');
    return QByteArray::fromBase64(b);
}

void GoogleMailSyncer::saveMessages()
{
    QMailStore *store = QMailStore::instance();
    if (m_qmfAccountId == 0) {
        emit finished(false, QStringLiteral("no qmf account"));
        return;
    }

    const QMailAccountId accountId(m_qmfAccountId);

    QMailFolderId inboxId;
    const QMailFolderIdList folders = store->queryFolders(QMailFolderKey::parentAccountId(accountId));
    for (const QMailFolderId &fid : folders) {
        QMailFolder f(fid);
        if (f.displayName().compare(QStringLiteral("INBOX"), Qt::CaseInsensitive) == 0
            || f.displayName().compare(QStringLiteral("Inbox"), Qt::CaseInsensitive) == 0) {
            inboxId = fid;
            break;
        }
    }
    if (!inboxId.isValid()) {
        QMailFolder inbox(QStringLiteral("INBOX"), QMailFolderId(), accountId);
        inbox.setStatus(QMailFolder::SynchronizationEnabled, true);
        inbox.setStatus(QMailFolder::Incoming, true);
        inbox.setDisplayName(QStringLiteral("Inbox"));
        store->addFolder(&inbox);
        inboxId = inbox.id();
    }

    const bool hadPreviousSync = !m_account->value(QStringLiteral("google_mail_last_sync")).toString().isEmpty();

    int saved = 0;
    for (const auto &m : std::as_const(m_messages)) {
        const QString msgId = m.value(QStringLiteral("id")).toString();
        if (msgId.isEmpty())
            continue;

        // Skip if already stored
        const QMailMessageKey key = QMailMessageKey::serverUid(msgId)
                & QMailMessageKey::parentAccountId(accountId);
        if (!store->queryMessages(key).isEmpty())
            continue;

        const QByteArray raw = decodeBase64Url(m.value(QStringLiteral("raw")).toString());
        QMailMessage msg;
        if (!raw.isEmpty()) {
            msg = QMailMessage::fromRfc2822(raw);
        }

        const bool unread = m.value(QStringLiteral("labelIds")).toArray().contains(QStringLiteral("UNREAD"));

        msg.setMessageType(QMailMessage::Email);
        msg.setParentAccountId(accountId);
        msg.setParentFolderId(inboxId);
        msg.setStatus(QMailMessage::Incoming, true);
        msg.setStatus(QMailMessage::New, hadPreviousSync && unread);
        msg.setStatus(QMailMessage::Read, !unread);
        msg.setStatus(QMailMessage::ContentAvailable, true);

        const qint64 internalMs = m.value(QStringLiteral("internalDate")).toString().toLongLong();
        if (internalMs > 0)
            msg.setDate(QMailTimeStamp(QDateTime::fromMSecsSinceEpoch(internalMs, QTimeZone::UTC)));

        msg.setServerUid(msgId);
        msg.setSize(m.value(QStringLiteral("sizeEstimate")).toInt());

        // If raw parsing didn't produce a body, fall back to snippet
        if (raw.isEmpty()) {
            QMailMessageContentType type("text/plain; charset=UTF-8");
            msg.setBody(QMailMessageBody::fromData(m.value(QStringLiteral("snippet")).toString(), type, QMailMessageBody::Base64));
        }

        if (store->addMessage(&msg)) {
            saved++;

            // QMF client-side addMessage() may not propagate messagesAdded to
            // other processes (e.g. emailnotificationd), so publish directly.
            // Skip the initial bulk import to avoid a notification storm.
            if (hadPreviousSync && unread) {
                const QString sender = msg.from().toString().isEmpty()
                    ? QStringLiteral("Gmail")
                    : msg.from().toString();
                const QString subject = msg.subject().isEmpty()
                    ? QStringLiteral("(no subject)")
                    : msg.subject();
                QDBusInterface notif(QStringLiteral("org.freedesktop.Notifications"),
                                     QStringLiteral("/org/freedesktop/Notifications"),
                                     QStringLiteral("org.freedesktop.Notifications"));
                if (notif.isValid()) {
                    QVariantMap hints;
                    hints.insert(QStringLiteral("category"), QStringLiteral("email.arrived"));
                    hints.insert(QStringLiteral("x-nemo-preview-summary"), sender);
                    hints.insert(QStringLiteral("x-nemo-preview-body"), subject);
                    notif.call(QStringLiteral("Notify"),
                               QStringLiteral("glacier-mail"),
                               static_cast<uint>(0),
                               QStringLiteral("icon-lock-email"),
                               sender,
                               subject,
                               QStringList(),
                               hints,
                               -1);
                }
            }
        } else {
            qWarning() << "GoogleMailSyncer: failed to store message" << msg.subject();
        }
    }

    m_account->selectService(Accounts::Service());
    m_account->setValue(QStringLiteral("google_mail_last_sync"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_account->setValue(QStringLiteral("google_mail_count"), saved);
    m_account->syncAndBlock();
    if (m_service) m_account->selectService(m_service->service());

    qDebug() << "GoogleMailSyncer: saved" << saved << "of" << m_messages.size();
    emit finished(true, QStringLiteral("saved %1").arg(saved));
}
