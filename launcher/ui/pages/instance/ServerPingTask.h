#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>

#include <tasks/Task.h>

class ServerPingTask : public Task {
    Q_OBJECT
   public:
    struct ServerPingInfo {
        bool online = false;
        int onlinePlayers = -1;
        int maxPlayers = -1;
        int latencyMs = -1;
        QString motd;
        QStringList samplePlayers;
        QByteArray faviconPng;
    };

    explicit ServerPingTask(QString domain, int port) : Task(), m_domain(std::move(domain)), m_port(port) {}
    ~ServerPingTask() override = default;

    static ServerPingInfo parseStatusJson(const QJsonObject& payload, int latencyMs = -1);

    int m_outputOnlinePlayers = -1;
    ServerPingInfo m_result;

   private:
    QString m_domain;
    int m_port;

   protected:
    virtual void executeTask() override;
};
