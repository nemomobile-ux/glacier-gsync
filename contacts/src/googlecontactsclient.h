#ifndef GOOGLECONTACTSCLIENT_H
#define GOOGLECONTACTSCLIENT_H

#include <ClientPlugin.h>
#include <SyncPluginLoader.h>
#include <SyncProfile.h>
#include <SyncResults.h>

#include <Accounts/Manager>
#include <Accounts/Account>
#include <Accounts/AccountService>

#include <QNetworkAccessManager>
#include <QScopedPointer>

class GoogleContactsSyncer;

class GoogleContactsClient : public Buteo::ClientPlugin
{
    Q_OBJECT
public:
    GoogleContactsClient(const QString &pluginName,
                         const Buteo::SyncProfile &profile,
                         Buteo::PluginCbInterface *cbInterface);
    ~GoogleContactsClient() override;

    bool init() override;
    bool uninit() override;
    bool startSync() override;
    void abortSync(Sync::SyncStatus status = Sync::SYNC_ABORTED) override;
    Buteo::SyncResults getSyncResults() const override;
    bool cleanUp() override;

public slots:
    void connectivityStateChanged(Sync::ConnectivityType type, bool state) override;

private slots:
    void onSyncFinished(bool ok, const QString &message);

private:
    bool initConfig();
    void refreshAccessToken();

    Accounts::Manager m_manager;
    Accounts::Account *m_account = nullptr;
    QScopedPointer<Accounts::AccountService> m_service;
    QNetworkAccessManager m_nam;
    GoogleContactsSyncer *m_syncer = nullptr;
    Buteo::SyncResults m_results;
    QString m_accessToken;
    QString m_refreshToken;
    QString m_clientId;
    QString m_clientSecret;
};

class GoogleContactsClientLoader : public Buteo::SyncPluginLoader
{
    Q_OBJECT
    Q_PLUGIN_METADATA(IID "org.nemomobile.plugins.sync.GoogleContactsClientLoader")
    Q_INTERFACES(Buteo::SyncPluginLoader)
public:
    Buteo::ClientPlugin *createClientPlugin(const QString &pluginName,
                                            const Buteo::SyncProfile &profile,
                                            Buteo::PluginCbInterface *cbInterface) override
    {
        return new GoogleContactsClient(pluginName, profile, cbInterface);
    }
};

#endif
