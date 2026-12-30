#ifndef GOOGLECALENDARSYNCER_H
#define GOOGLECALENDARSYNCER_H

#include <Accounts/Manager>
#include <Accounts/Account>
#include <Accounts/AccountService>

#include <QJsonObject>
#include <QNetworkAccessManager>
#include <QObject>
#include <QStringList>

class GoogleCalendarSyncer : public QObject
{
    Q_OBJECT
public:
    GoogleCalendarSyncer(Accounts::Manager &manager,
                         Accounts::Account *account,
                         Accounts::AccountService *service,
                         QObject *parent = nullptr);

    void start(const QString &accessToken);
    void abort();

signals:
    void finished(bool success, const QString &message);

private:
    struct CalInfo { QString id; QString summary; QString backgroundColor; bool primary = false; };

    QNetworkRequest req(const QUrl &url) const;
    void fetchCalendarList();
    void fetchNextCalendar();
    void fetchEventsPage();
    void storeCalendar(const CalInfo &cal, const QList<QJsonObject> &events);
    void finishOk();

    Accounts::Manager &m_manager;
    Accounts::Account *m_account = nullptr;
    Accounts::AccountService *m_service = nullptr;
    QNetworkAccessManager m_nam;
    QString m_token;
    QList<CalInfo> m_cals;
    QList<QJsonObject> m_events;
    QString m_pageToken;
    int m_calIndex = 0;
    bool m_aborted = false;
};

#endif
