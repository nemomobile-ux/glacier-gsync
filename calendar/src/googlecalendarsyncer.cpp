#include "googlecalendarsyncer.h"

#include <KCalendarCore/Event>
#include <extendedcalendar.h>
#include <extendedstorage.h>

#include <QByteArray>
#include <QDateTime>
#include <QDebug>
#include <QJsonArray>
#include <QJsonDocument>
#include <QNetworkReply>
#include <QNetworkRequest>
#include <QTimeZone>
#include <QUrlQuery>

GoogleCalendarSyncer::GoogleCalendarSyncer(Accounts::Manager &manager,
                                           Accounts::Account *account,
                                           Accounts::AccountService *service,
                                           QObject *parent)
    : QObject(parent), m_manager(manager), m_account(account), m_service(service)
{
}

void GoogleCalendarSyncer::start(const QString &accessToken)
{
    m_token = accessToken;
    fetchCalendarList();
}

void GoogleCalendarSyncer::abort()
{
    m_aborted = true;
}

QNetworkRequest GoogleCalendarSyncer::req(const QUrl &url) const
{
    QNetworkRequest r(url);
    r.setRawHeader("Authorization", "Bearer " + m_token.toUtf8());
    return r;
}

void GoogleCalendarSyncer::fetchCalendarList()
{
    QUrl url(QStringLiteral("https://www.googleapis.com/calendar/v3/users/me/calendarList"));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("maxResults"), QStringLiteral("100"));
    url.setQuery(q);
    QNetworkReply *reply = m_nam.get(req(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply]() {
        reply->deleteLater();
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError) {
            emit finished(false, QStringLiteral("calendarList: %1").arg(reply->errorString()));
            return;
        }
        const auto items = doc.object().value("items").toArray();
        for (const auto &it : items) {
            const auto o = it.toObject();
            CalInfo c;
            c.id = o.value("id").toString();
            c.summary = o.value("summary").toString();
            c.backgroundColor = o.value("backgroundColor").toString();
            c.primary = o.value("primary").toBool();
            if (!c.id.isEmpty()) m_cals.push_back(c);
        }
        qDebug() << "GoogleCalendarSyncer: calendars" << m_cals.size();
        fetchNextCalendar();
    });
}

void GoogleCalendarSyncer::fetchNextCalendar()
{
    if (m_aborted) { emit finished(false, QStringLiteral("aborted")); return; }
    if (m_calIndex >= m_cals.size()) { finishOk(); return; }
    m_events.clear();
    m_pageToken.clear();
    fetchEventsPage();
}

void GoogleCalendarSyncer::fetchEventsPage()
{
    const CalInfo &cal = m_cals[m_calIndex];
    QUrl url(QStringLiteral("https://www.googleapis.com/calendar/v3/calendars/%1/events")
                 .arg(QString::fromUtf8(QUrl::toPercentEncoding(cal.id))));
    QUrlQuery q;
    q.addQueryItem(QStringLiteral("singleEvents"), QStringLiteral("true"));
    q.addQueryItem(QStringLiteral("maxResults"), QStringLiteral("2500"));
    q.addQueryItem(QStringLiteral("timeMin"), QDateTime::currentDateTimeUtc().addMonths(-3).toString(Qt::ISODate));
    q.addQueryItem(QStringLiteral("timeMax"), QDateTime::currentDateTimeUtc().addMonths(12).toString(Qt::ISODate));
    if (!m_pageToken.isEmpty()) q.addQueryItem(QStringLiteral("pageToken"), m_pageToken);
    url.setQuery(q);
    QNetworkReply *reply = m_nam.get(req(url));
    connect(reply, &QNetworkReply::finished, this, [this, reply, cal]() {
        reply->deleteLater();
        const auto doc = QJsonDocument::fromJson(reply->readAll());
        if (reply->error() != QNetworkReply::NoError) {
            qWarning() << "GoogleCalendarSyncer: events fetch failed for" << cal.id << reply->errorString();
            m_calIndex++;
            fetchNextCalendar();
            return;
        }
        const auto obj = doc.object();
        const auto items = obj.value("items").toArray();
        for (const auto &it : items) m_events.push_back(it.toObject());
        m_pageToken = obj.value("nextPageToken").toString();
        if (!m_pageToken.isEmpty()) { fetchEventsPage(); return; }

        qDebug() << "GoogleCalendarSyncer: fetched events" << m_events.size() << "for" << cal.summary;
        storeCalendar(cal, m_events);
        m_calIndex++;
        fetchNextCalendar();
    });
}

static QDateTime parseDateTime(const QJsonObject &o)
{
    const QString dt = o.value("dateTime").toString();
    if (!dt.isEmpty()) {
        QDateTime t = QDateTime::fromString(dt, Qt::ISODate);
        if (!t.isValid()) t = QDateTime::fromString(dt, Qt::ISODateWithMs);
        return t;
    }
    const QString d = o.value("date").toString();
    if (!d.isEmpty()) {
        QDate date = QDate::fromString(d, Qt::ISODate);
        return QDateTime(date.startOfDay(QTimeZone::utc()));
    }
    return {};
}

void GoogleCalendarSyncer::storeCalendar(const CalInfo &cal, const QList<QJsonObject> &events)
{
    mKCal::ExtendedCalendar::Ptr calendar(new mKCal::ExtendedCalendar(QTimeZone::utc()));
    mKCal::ExtendedStorage::Ptr storage = mKCal::ExtendedCalendar::defaultStorage(calendar);
    if (!storage->open()) {
        qWarning() << "GoogleCalendarSyncer: mkcal storage open failed";
        return;
    }
    storage->load();

    const QString mappingKey = QStringLiteral("google_calendar_notebook_%1")
        .arg(QString::fromUtf8(cal.id.toUtf8().toBase64(QByteArray::Base64UrlEncoding | QByteArray::OmitTrailingEquals)));
    QString notebookUid = m_account->value(mappingKey).toString();
    mKCal::Notebook::Ptr nb;
    if (!notebookUid.isEmpty())
        nb = storage->notebook(notebookUid);

    if (!nb) {
        const mKCal::Notebook::List notebooks = storage->notebooks();
        for (const auto &n : notebooks) {
            if (n && n->pluginName() == QLatin1String("google-calendar")
                && n->account() == QString::number(m_account->id())) {
                // heuristic: match by name or by stored mapping miss (single primary case)
                if (n->name() == cal.summary || (cal.primary && n->name().contains(QLatin1Char('@')))) {
                    nb = n;
                    notebookUid = n->uid();
                    break;
                }
            }
        }
    }

    if (!nb) {
        nb = mKCal::Notebook::Ptr(new mKCal::Notebook(cal.summary.isEmpty() ? cal.id : cal.summary,
                                                        QStringLiteral("Google Calendar"),
                                                        cal.backgroundColor.isEmpty() ? QStringLiteral("#4285f4") : cal.backgroundColor));
        nb->setAccount(QString::number(m_account->id()));
        nb->setPluginName(QStringLiteral("google-calendar"));
        nb->setIsReadOnly(false);
        nb->setIsVisible(true);
        if (!storage->addNotebook(nb)) {
            qWarning() << "GoogleCalendarSyncer: addNotebook failed for" << cal.id;
            storage->close();
            calendar->close();
            return;
        }
        notebookUid = nb->uid();
    } else {
        notebookUid = nb->uid();
        nb->setName(cal.summary.isEmpty() ? cal.id : cal.summary);
        if (!cal.backgroundColor.isEmpty()) nb->setColor(cal.backgroundColor);
        storage->updateNotebook(nb);
    }

    calendar->addNotebook(notebookUid, true);
    storage->loadNotebookIncidences(notebookUid);

    // Replace existing incidences for this notebook (full resync)
    const KCalendarCore::Incidence::List existing = calendar->incidences();
    int deleted = 0;
    for (const auto &inc : existing) {
        if (inc && calendar->notebook(inc) == notebookUid) {
            if (calendar->deleteIncidence(inc)) deleted++;
        }
    }

    m_account->selectService(Accounts::Service());
    m_account->setValue(mappingKey, notebookUid);
    m_account->syncAndBlock();
    if (m_service) m_account->selectService(m_service->service());

    int added = 0;
    int failed = 0;
    for (const auto &o : events) {
        const QString status = o.value("status").toString();
        if (status == QLatin1String("cancelled")) continue;
        KCalendarCore::Event::Ptr ev(new KCalendarCore::Event());
        const QString uid = o.value("id").toString(o.value("iCalUID").toString());
        ev->setUid(uid);
        ev->setSummary(o.value("summary").toString());
        ev->setDescription(o.value("description").toString());
        ev->setLocation(o.value("location").toString());
        const QJsonObject startObj = o.value("start").toObject();
        const QJsonObject endObj = o.value("end").toObject();
        const bool allDay = !startObj.value("date").toString().isEmpty();
        QDateTime dtStart = parseDateTime(startObj);
        QDateTime dtEnd = parseDateTime(endObj);
        if (!dtStart.isValid()) continue;
        if (!dtEnd.isValid()) dtEnd = dtStart;
        ev->setDtStart(dtStart);
        ev->setDtEnd(dtEnd);
        ev->setAllDay(allDay);
        const QString updated = o.value("updated").toString();
        if (!updated.isEmpty()) ev->setLastModified(QDateTime::fromString(updated, Qt::ISODate));
        if (!calendar->addIncidence(ev, notebookUid)) {
            failed++;
            continue;
        }
        added++;
    }

    calendar->save();
    storage->save();
    storage->close();
    calendar->close();
    qDebug() << "GoogleCalendarSyncer: stored" << added << "events (" << failed << "failed ) for" << cal.summary;
}

void GoogleCalendarSyncer::finishOk()
{
    m_account->selectService(Accounts::Service());
    m_account->setValue(QStringLiteral("google_calendar_last_sync"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    m_account->syncAndBlock();
    if (m_service) m_account->selectService(m_service->service());
    emit finished(true, QStringLiteral("ok"));
}
