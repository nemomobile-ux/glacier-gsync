#ifndef GOOGLECONTACTSSYNCER_H
#define GOOGLECONTACTSSYNCER_H

#include <Accounts/Manager>
#include <Accounts/Account>
#include <Accounts/AccountService>

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>

class GoogleContactsSyncer : public QObject
{
    Q_OBJECT
public:
    GoogleContactsSyncer(Accounts::Manager &manager,
                         Accounts::Account *account,
                         Accounts::AccountService *service,
                         QObject *parent = nullptr);

    void start(const QString &accessToken);
    void abort();

signals:
    void finished(bool ok, const QString &message);

private:
    QNetworkRequest req(const QUrl &url) const;
    void fetchConnectionsPage();
    void fetchOtherContactsPage();
    void saveContacts();

    Accounts::Manager &m_manager;
    Accounts::Account *m_account = nullptr;
    Accounts::AccountService *m_service = nullptr;
    QNetworkAccessManager m_nam;
    QString m_token;
    QString m_pageToken;
    QList<QJsonObject> m_people;
    bool m_aborted = false;
};

#endif
