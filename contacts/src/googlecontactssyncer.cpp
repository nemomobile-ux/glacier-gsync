#include "googlecontactssyncer.h"

#include <QDateTime>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QUrlQuery>

#include <QContact>
#include <QContactCollection>
#include <QContactEmailAddress>
#include <QContactGuid>
#include <QContactManager>
#include <QContactName>
#include <QContactPhoneNumber>
#include <QContactSyncTarget>

using namespace QtContacts;

GoogleContactsSyncer::GoogleContactsSyncer(Accounts::Manager &manager,
                                           Accounts::Account *account,
                                           Accounts::AccountService *service,
                                           QObject *parent)
    : QObject(parent), m_manager(manager), m_account(account), m_service(service)
{
}

void GoogleContactsSyncer::start(const QString &accessToken)
{
    m_token = accessToken;
    fetchConnectionsPage();
}

void GoogleContactsSyncer::abort()
{
    m_aborted = true;
}

QNetworkRequest GoogleContactsSyncer::req(const QUrl &url) const
{
    QNetworkRequest r(url);
    r.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    return r;
}

void GoogleContactsSyncer::fetchConnectionsPage()
{
    if (m_aborted) { emit finished(false, QStringLiteral("aborted")); return; }
    QUrl url(QStringLiteral("https://people.googleapis.com/v1/people/me/connections"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("personFields"), QStringLiteral("names,emailAddresses,phoneNumbers,addresses,organizations,metadata"));
    q.addQueryItem(QStringLiteral("pageSize"), QStringLiteral("1000"));
    q.addQueryItem(QStringLiteral("sources"), QStringLiteral("READ_SOURCE_TYPE_CONTACT"));
    if (!m_pageToken.isEmpty()) q.addQueryItem(QStringLiteral("pageToken"), m_pageToken);
    url.setQuery(q);
    QNetworkReply *reply = m_nam.get(req(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "GoogleContactsSyncer: connections error" << reply->error() << doc.object();
            emit finished(false, QStringLiteral("connections request failed"));
            return;
        }
        const auto obj = doc.object();
        const auto conns = obj.value("connections").toArray();
        for (const auto &c : conns) m_people.push_back(c.toObject());
        m_pageToken = obj.value("nextPageToken").toString();
        qDebug() << "GoogleContactsSyncer: connections page, total" << m_people.size() << "next" << !m_pageToken.isEmpty();
        if (!m_pageToken.isEmpty()) { fetchConnectionsPage(); return; }
        saveContacts();
    });
}

void GoogleContactsSyncer::saveContacts()
{
    QContactManager mgr;
    if (mgr.error() != QContactManager::NoError) {
        qWarning() << "GoogleContactsSyncer: contact manager error" << mgr.error();
        emit finished(false, QStringLiteral("contact manager error"));
        return;
    }

    QContactCollectionId googleCollectionId;
    const auto cols = mgr.collections();
    for (const auto &col : cols) {
        if (col.metaData(QContactCollection::KeyName).toString() == QLatin1String("Google")) {
            googleCollectionId = col.id();
            break;
        }
    }
    if (googleCollectionId.isNull()) {
        QContactCollection col;
        col.setMetaData(QContactCollection::KeyName, QStringLiteral("Google"));
        if (mgr.saveCollection(&col))
            googleCollectionId = col.id();
    }

    int saved = 0;
    int failed = 0;
    for (const auto &p : std::as_const(m_people)) {
        if (m_aborted) { emit finished(false, QStringLiteral("aborted")); return; }

        const auto names = p.value("names").toArray();
        const auto emails = p.value("emailAddresses").toArray();
        const auto phones = p.value("phoneNumbers").toArray();
        QString displayName;
        QString given;
        QString family;
        if (!names.isEmpty()) {
            const auto n = names.first().toObject();
            displayName = n.value("displayName").toString();
            given = n.value("givenName").toString();
            family = n.value("familyName").toString();
        }
        if (displayName.isEmpty() && given.isEmpty() && family.isEmpty() && emails.isEmpty() && phones.isEmpty())
            continue;

        QContact contact;
        QContactName name;
        if (!given.isEmpty()) name.setFirstName(given);
        if (!family.isEmpty()) name.setLastName(family);
        if (!displayName.isEmpty() && given.isEmpty() && family.isEmpty())
            name.setFirstName(displayName);
        if (!name.isEmpty()) contact.saveDetail(&name);

        for (const auto &e : emails) {
            QContactEmailAddress ea;
            ea.setEmailAddress(e.toObject().value("value").toString());
            if (!ea.emailAddress().isEmpty()) contact.saveDetail(&ea);
        }
        for (const auto &ph : phones) {
            QContactPhoneNumber pn;
            pn.setNumber(ph.toObject().value("value").toString());
            if (!pn.number().isEmpty()) contact.saveDetail(&pn);
        }

        QContactSyncTarget st;
        st.setSyncTarget(QStringLiteral("google"));
        contact.saveDetail(&st);

        QContactGuid guid;
        guid.setGuid(QStringLiteral("google:%1").arg(p.value("resourceName").toString()));
        contact.saveDetail(&guid);

        if (!googleCollectionId.isNull())
            contact.setCollectionId(googleCollectionId);

        if (mgr.saveContact(&contact)) saved++;
        else { failed++; }
    }

    m_account->selectService(Accounts::Service());
    m_account->setValue(QStringLiteral("google_contacts_last_sync"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_account->setValue(QStringLiteral("google_contacts_count"), saved);
    m_account->syncAndBlock();
    if (m_service) m_account->selectService(m_service->service());

    qDebug() << "GoogleContactsSyncer: saved" << saved << "failed" << failed << "total" << m_people.size();
    emit finished(true, QStringLiteral("saved %1").arg(saved));
}
