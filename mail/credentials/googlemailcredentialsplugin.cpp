#include "googlemailcredentialsplugin.h"
#include "googlemailcredentials.h"

GoogleMailCredentialsPlugin::GoogleMailCredentialsPlugin(QObject *parent)
    : QMailCredentialsPlugin(parent)
{
}

QString GoogleMailCredentialsPlugin::key() const
{
    return QStringLiteral("googleoauth2");
}

QMailCredentialsInterface *GoogleMailCredentialsPlugin::createCredentialsHandler(QObject *parent)
{
    return new GoogleMailCredentials(parent);
}
