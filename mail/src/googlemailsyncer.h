#ifndef GOOGLEMAILSYNCER_H
#define GOOGLEMAILSYNCER_H

#include <Accounts/Manager>
#include <Accounts/Account>
#include <Accounts/AccountService>

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>

class GoogleMailSyncer : public QObject
{
    Q_OBJECT
public:
    GoogleMailSyncer(Accounts::Manager &manager,
                     Accounts::Account *account,
                     Accounts::AccountService *service,
                     QObject *parent = nullptr);

    void start(const QString &accessToken);
    void abort();

signals:
    void finished(bool ok, const QString &message);

private:
    QNetworkRequest req(const QUrl &url) const;
    void ensureQmfAccount();
    void fetchMessageList();
    void fetchNextMessage();
    void saveMessages();

    Accounts::Manager &m_manager;
    Accounts::Account *m_account = nullptr;
    Accounts::AccountService *m_service = nullptr;
    QNetworkAccessManager m_nam;
    QString m_token;
    QString m_nextPageToken;
    QStringList m_messageIds;
    QList<QJsonObject> m_messages;
    bool m_aborted = false;
    quint64 m_qmfAccountId = 0;
};

#endif
