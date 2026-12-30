#ifndef GOOGLEMAILCREDENTIALSPLUGIN_H
#define GOOGLEMAILCREDENTIALSPLUGIN_H

#include <QObject>
#include <qmailcredentials.h>

class GoogleMailCredentialsPlugin : public QMailCredentialsPlugin
{
    Q_OBJECT
    Q_INTERFACES(QMailCredentialsPlugin)
    Q_PLUGIN_METADATA(IID "org.qt-project.Qt.QMailCredentialsPlugin" FILE "googlemailcredentials.json")

public:
    explicit GoogleMailCredentialsPlugin(QObject *parent = nullptr);

    QString key() const override;
    QMailCredentialsInterface *createCredentialsHandler(QObject *parent = nullptr) override;
};

#endif
