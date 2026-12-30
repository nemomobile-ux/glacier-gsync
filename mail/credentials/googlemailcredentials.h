#ifndef GOOGLEMAILCREDENTIALS_H
#define GOOGLEMAILCREDENTIALS_H

#include <QObject>
#include <QString>
#include <qmailcredentials.h>

class GoogleMailCredentials : public QMailCredentialsInterface
{
    Q_OBJECT

public:
    explicit GoogleMailCredentials(QObject *parent = nullptr);

    bool init(const QMailServiceConfiguration &svcCfg) override;
    void authFailureNotice(const QString &source = QString()) override;
    bool shouldRetryAuth() const override;

    Status status() const override;
    QString lastError() const override;
    QString username() const override;
    QString accessToken() const override;

private:
    bool fetchToken(bool forceRefresh);

    Status m_status = Invalid;
    QString m_error;
    QString m_username;
    QString m_accessToken;
};

#endif
