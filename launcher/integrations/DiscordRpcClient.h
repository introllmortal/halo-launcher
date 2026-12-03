// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Halo Launcher - Minecraft Launcher
 *  Copyright (C) 2026 introllmortal <introllmortal@users.noreply.github.com>
 *
 *  This program is free software: you can redistribute it and/or modify
 *  it under the terms of the GNU General Public License as published by
 *  the Free Software Foundation, version 3.
 *
 *  This program is distributed in the hope that it will be useful,
 *  but WITHOUT ANY WARRANTY; without even the implied warranty of
 *  MERCHANTABILITY or FITNESS FOR A PARTICULAR PURPOSE.  See the
 *  GNU General Public License for more details.
 *
 *  You should have received a copy of the GNU General Public License
 *  along with this program.  If not, see <https://www.gnu.org/licenses/>.
 */
#pragma once

#include <QByteArray>
#include <QJsonObject>
#include <QObject>
#include <QString>
#include <QStringList>
#include <cstdint>
#include <optional>

class QLocalSocket;

class DiscordRpcClient : public QObject {
    Q_OBJECT
   public:
    enum class Opcode : uint32_t {
        Handshake = 0,
        Frame = 1,
        Close = 2,
        Ping = 3,
        Pong = 4,
    };

    explicit DiscordRpcClient(QString clientId, QObject* parent = nullptr);
    ~DiscordRpcClient() override;

    void setClientId(QString clientId);
    QString clientId() const { return m_clientId; }

    void setEnabled(bool enabled);
    bool isEnabled() const { return m_enabled; }

    void setIdleStatus();
    void setPlayingStatus(const QString& instanceName, const QString& serverName = {});
    void clearActivity();

    // Explicit pipe target helper for unit tests or custom IPC endpoints.
    void connectToPipe(const QString& pipePath);

    static QByteArray encodeFrame(uint32_t opcode, const QByteArray& payload);
    static bool decodeFrame(QByteArray& buffer, uint32_t& outOpcode, QByteArray& outPayload);
    static QJsonObject buildHandshakePayload(const QString& clientId);
    static QJsonObject buildSetActivityPayload(qint64 pid,
                                               const QString& details,
                                               const QString& state,
                                               qint64 startEpochSec,
                                               const QString& nonce);
    static QJsonObject buildClearActivityPayload(qint64 pid, const QString& nonce);
    static QStringList candidatePipePaths();

   signals:
    void ready();

   private:
    struct PendingActivity {
        bool clearOnly = false;
        QString details;
        QString state;
        qint64 startEpochSec = 0;
    };

    void ensureConnection();
    void tryNextCandidatePipe();
    void resetSocket();
    void flushPendingActivity();
    void sendJsonFrame(Opcode opcode, const QJsonObject& payload);
    void onSocketConnected();
    void onSocketReadyRead();
    void onSocketError();

    QString m_clientId;
    bool m_enabled = false;
    bool m_handshakeDone = false;
    bool m_explicitPipeMode = false;
    int m_nextPipeIndex = 0;
    QStringList m_candidates;
    QString m_activePipePath;
    QLocalSocket* m_socket = nullptr;
    QByteArray m_readBuffer;
    std::optional<PendingActivity> m_pendingActivity;
};
