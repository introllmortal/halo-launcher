#include "ServerPingTask.h"

#include <QElapsedTimer>
#include <QFutureWatcher>
#include <QJsonArray>
#include <QJsonValue>
#include <QRegularExpression>

#include "McClient.h"
#include "McResolver.h"

namespace {
void appendDescriptionText(const QJsonValue& value, QString& outText)
{
    if (value.isString()) {
        outText.append(value.toString());
        return;
    }
    if (value.isArray()) {
        for (const QJsonValue& element : value.toArray()) {
            appendDescriptionText(element, outText);
        }
        return;
    }
    if (value.isObject()) {
        const QJsonObject segment = value.toObject();
        const QJsonValue textValue = segment.value(QStringLiteral("text"));
        if (textValue.isString()) {
            outText.append(textValue.toString());
        }
        const QJsonValue extraValue = segment.value(QStringLiteral("extra"));
        if (!extraValue.isUndefined() && !extraValue.isNull()) {
            appendDescriptionText(extraValue, outText);
        }
    }
}

QString cleanMotdText(const QString& rawMotd)
{
    static const QRegularExpression formattingPattern(QStringLiteral("\u00A7[0-9a-fA-Fk-oK-OrRxX]"));
    static const QRegularExpression whitespacePattern(QStringLiteral("\\s+"));
    QString stripped = rawMotd;
    stripped.remove(formattingPattern);
    stripped.replace(whitespacePattern, QStringLiteral(" "));
    return stripped.trimmed();
}
}  // namespace

ServerPingTask::ServerPingInfo ServerPingTask::parseStatusJson(const QJsonObject& payload, int latencyMs)
{
    ServerPingInfo info;
    info.online = true;
    info.latencyMs = latencyMs;

    const QJsonValue playersValue = payload.value(QStringLiteral("players"));
    if (playersValue.isObject()) {
        const QJsonObject playersObject = playersValue.toObject();
        if (playersObject.contains(QStringLiteral("online"))) {
            info.onlinePlayers = playersObject.value(QStringLiteral("online")).toInt(-1);
        }
        if (playersObject.contains(QStringLiteral("max"))) {
            info.maxPlayers = playersObject.value(QStringLiteral("max")).toInt(-1);
        }
        const QJsonArray sampleArray = playersObject.value(QStringLiteral("sample")).toArray();
        for (const QJsonValue& sampleEntry : sampleArray) {
            if (!sampleEntry.isObject()) {
                continue;
            }
            const QString playerName = sampleEntry.toObject().value(QStringLiteral("name")).toString().trimmed();
            if (!playerName.isEmpty()) {
                info.samplePlayers.append(playerName);
                if (info.samplePlayers.size() >= 6) {
                    break;
                }
            }
        }
    }

    QString rawMotd;
    appendDescriptionText(payload.value(QStringLiteral("description")), rawMotd);
    info.motd = cleanMotdText(rawMotd);

    const QString faviconText = payload.value(QStringLiteral("favicon")).toString().trimmed();
    static constexpr QLatin1StringView pngPrefix("data:image/png;base64,");
    if (faviconText.startsWith(pngPrefix)) {
        info.faviconPng = QByteArray::fromBase64(faviconText.mid(pngPrefix.size()).toLatin1());
    }

    return info;
}

void ServerPingTask::executeTask()
{
    qDebug() << "Querying status of" << QString("%1:%2").arg(m_domain).arg(m_port);

    // Resolve the actual IP and port for the server
    McResolver* resolver = new McResolver(this, m_domain, m_port);
    connect(resolver, &McResolver::succeeded, this, [this](QString ip, int port) {
        qDebug().nospace().noquote() << "Resolved address for " << m_domain << ": " << ip << ":" << port;

        // Now that we have the IP and port, query the server
        McClient* client = new McClient(this, m_domain, ip, port);
        auto pingTimer = std::make_shared<QElapsedTimer>();

        connect(client, &McClient::succeeded, this, [this, pingTimer](QJsonObject payload) {
            const int measuredMs = pingTimer->isValid() ? static_cast<int>(pingTimer->elapsed()) : -1;
            m_result = parseStatusJson(payload, measuredMs);
            m_outputOnlinePlayers = m_result.onlinePlayers;
            qDebug() << "Online players:" << m_outputOnlinePlayers << "latencyMs:" << m_result.latencyMs;
            emitSucceeded();
        });
        connect(client, &McClient::failed, this, [this](QString error) { emitFailed(error); });

        // Delete McClient object when done
        connect(client, &McClient::finished, this, [client]() { client->deleteLater(); });
        pingTimer->start();
        client->getStatusData();
    });
    connect(resolver, &McResolver::failed, this, [this](QString error) { emitFailed(error); });

    // Delete McResolver object when done
    connect(resolver, &McResolver::finished, [resolver]() { resolver->deleteLater(); });
    resolver->ping();
}
