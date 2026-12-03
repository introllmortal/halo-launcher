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
#include "DiscordRpcClient.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QJsonDocument>
#include <QLocalSocket>
#include <QUuid>
#include <QtEndian>
#include <cstring>

namespace {
constexpr uint32_t kMaxFrameBytes = 1024u * 1024u;
constexpr int kMaxPipeSlots = 10;

QString nextNonce()
{
    return QUuid::createUuid().toString(QUuid::WithoutBraces);
}
}  // namespace

DiscordRpcClient::DiscordRpcClient(QString clientId, QObject* parent)
    : QObject(parent), m_clientId(clientId.trimmed())
{}

DiscordRpcClient::~DiscordRpcClient()
{
    if (m_socket && m_socket->state() == QLocalSocket::ConnectedState && m_handshakeDone) {
        sendJsonFrame(Opcode::Frame, buildClearActivityPayload(QCoreApplication::applicationPid(), nextNonce()));
        m_socket->flush();
    }
    resetSocket();
}

void DiscordRpcClient::setClientId(QString clientId)
{
    const QString normalized = clientId.trimmed();
    if (m_clientId == normalized) {
        return;
    }
    m_clientId = normalized;
    resetSocket();
}

void DiscordRpcClient::setEnabled(bool enabled)
{
    if (m_enabled == enabled) {
        return;
    }
    m_enabled = enabled;
    if (!m_enabled) {
        clearActivity();
        if (m_socket) {
            m_socket->flush();
        }
        resetSocket();
        return;
    }
    setIdleStatus();
}

void DiscordRpcClient::setIdleStatus()
{
    PendingActivity pending;
    pending.clearOnly = false;
    pending.details = tr("In Halo Launcher");
    pending.state = tr("Choosing a modpack");
    pending.startEpochSec = QDateTime::currentSecsSinceEpoch();
    m_pendingActivity = pending;

    if (!m_enabled || m_clientId.isEmpty()) {
        return;
    }
    if (m_handshakeDone) {
        flushPendingActivity();
    } else {
        ensureConnection();
    }
}

void DiscordRpcClient::setPlayingStatus(const QString& instanceName, const QString& serverName)
{
    const QString cleanPack = instanceName.trimmed();
    const QString cleanServer = serverName.trimmed();

    PendingActivity pending;
    pending.clearOnly = false;
    pending.details = cleanPack.isEmpty() ? tr("Playing Minecraft") : cleanPack;
    pending.state = cleanServer.isEmpty() ? tr("In Singleplayer / Lobby") : tr("Server: %1").arg(cleanServer);
    pending.startEpochSec = QDateTime::currentSecsSinceEpoch();
    m_pendingActivity = pending;

    if (!m_enabled || m_clientId.isEmpty()) {
        return;
    }
    if (m_handshakeDone) {
        flushPendingActivity();
    } else {
        ensureConnection();
    }
}

void DiscordRpcClient::clearActivity()
{
    PendingActivity pending;
    pending.clearOnly = true;
    m_pendingActivity = pending;

    if (m_socket && m_socket->state() == QLocalSocket::ConnectedState && m_handshakeDone) {
        flushPendingActivity();
    }
}

void DiscordRpcClient::connectToPipe(const QString& pipePath)
{
    resetSocket();
    if (pipePath.trimmed().isEmpty() || !m_enabled || m_clientId.isEmpty()) {
        return;
    }
    m_explicitPipeMode = true;
    m_activePipePath = pipePath.trimmed();
    m_socket = new QLocalSocket(this);
    connect(m_socket, &QLocalSocket::connected, this, &DiscordRpcClient::onSocketConnected);
    connect(m_socket, &QLocalSocket::readyRead, this, &DiscordRpcClient::onSocketReadyRead);
    connect(m_socket, &QLocalSocket::errorOccurred, this, &DiscordRpcClient::onSocketError);
    m_socket->connectToServer(m_activePipePath, QIODevice::ReadWrite);
}

QByteArray DiscordRpcClient::encodeFrame(uint32_t opcode, const QByteArray& payload)
{
    const uint32_t length = static_cast<uint32_t>(payload.size());
    QByteArray frame(8 + payload.size(), Qt::Uninitialized);
    qToLittleEndian<uint32_t>(opcode, frame.data());
    qToLittleEndian<uint32_t>(length, frame.data() + 4);
    if (!payload.isEmpty()) {
        std::memcpy(frame.data() + 8, payload.constData(), static_cast<size_t>(payload.size()));
    }
    return frame;
}

bool DiscordRpcClient::decodeFrame(QByteArray& buffer, uint32_t& outOpcode, QByteArray& outPayload)
{
    if (buffer.size() < 8) {
        return false;
    }
    const uint32_t opcode = qFromLittleEndian<uint32_t>(buffer.constData());
    const uint32_t payloadLength = qFromLittleEndian<uint32_t>(buffer.constData() + 4);
    if (payloadLength > kMaxFrameBytes) {
        buffer.clear();
        return false;
    }
    const qsizetype totalSize = 8 + static_cast<qsizetype>(payloadLength);
    if (buffer.size() < totalSize) {
        return false;
    }
    outOpcode = opcode;
    outPayload = buffer.mid(8, static_cast<qsizetype>(payloadLength));
    buffer.remove(0, totalSize);
    return true;
}

QJsonObject DiscordRpcClient::buildHandshakePayload(const QString& clientId)
{
    QJsonObject payload;
    payload.insert(QStringLiteral("v"), 1);
    payload.insert(QStringLiteral("client_id"), clientId);
    return payload;
}

QJsonObject DiscordRpcClient::buildSetActivityPayload(qint64 pid,
                                                      const QString& details,
                                                      const QString& state,
                                                      qint64 startEpochSec,
                                                      const QString& nonce)
{
    QJsonObject activity;
    if (!details.isEmpty()) {
        activity.insert(QStringLiteral("details"), details);
    }
    if (!state.isEmpty()) {
        activity.insert(QStringLiteral("state"), state);
    }
    if (startEpochSec > 0) {
        QJsonObject timestamps;
        timestamps.insert(QStringLiteral("start"), startEpochSec);
        activity.insert(QStringLiteral("timestamps"), timestamps);
    }

    QJsonObject assets;
    assets.insert(QStringLiteral("large_image"), QStringLiteral("halo_logo"));
    assets.insert(QStringLiteral("large_text"), QStringLiteral("Halo Launcher"));
    activity.insert(QStringLiteral("assets"), assets);

    QJsonObject args;
    args.insert(QStringLiteral("pid"), pid);
    args.insert(QStringLiteral("activity"), activity);

    QJsonObject packet;
    packet.insert(QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY"));
    packet.insert(QStringLiteral("args"), args);
    packet.insert(QStringLiteral("nonce"), nonce);
    return packet;
}

QJsonObject DiscordRpcClient::buildClearActivityPayload(qint64 pid, const QString& nonce)
{
    QJsonObject args;
    args.insert(QStringLiteral("pid"), pid);
    args.insert(QStringLiteral("activity"), QJsonValue::Null);

    QJsonObject packet;
    packet.insert(QStringLiteral("cmd"), QStringLiteral("SET_ACTIVITY"));
    packet.insert(QStringLiteral("args"), args);
    packet.insert(QStringLiteral("nonce"), nonce);
    return packet;
}

QStringList DiscordRpcClient::candidatePipePaths()
{
    QStringList pipes;
#ifdef Q_OS_WIN
    for (int slot = 0; slot < kMaxPipeSlots; ++slot) {
        pipes.append(QStringLiteral(R"(\\.\pipe\discord-ipc-%1)").arg(slot));
    }
#else
    QString baseDir = qEnvironmentVariable("XDG_RUNTIME_DIR");
    if (baseDir.isEmpty()) {
        baseDir = qEnvironmentVariable("TMPDIR");
    }
    if (baseDir.isEmpty()) {
        baseDir = QDir::tempPath();
    }
    if (baseDir.isEmpty()) {
        baseDir = QStringLiteral("/tmp");
    }
    for (int slot = 0; slot < kMaxPipeSlots; ++slot) {
        pipes.append(QDir(baseDir).filePath(QStringLiteral("discord-ipc-%1").arg(slot)));
    }
#endif
    return pipes;
}

void DiscordRpcClient::ensureConnection()
{
    if (!m_enabled || m_clientId.isEmpty() || m_socket != nullptr) {
        return;
    }
    m_explicitPipeMode = false;
    m_candidates = candidatePipePaths();
    m_nextPipeIndex = 0;
    tryNextCandidatePipe();
}

void DiscordRpcClient::tryNextCandidatePipe()
{
    resetSocket();
    if (!m_enabled || m_clientId.isEmpty() || m_nextPipeIndex >= m_candidates.size()) {
        return;
    }
    m_activePipePath = m_candidates.at(m_nextPipeIndex);
    ++m_nextPipeIndex;

    m_socket = new QLocalSocket(this);
    connect(m_socket, &QLocalSocket::connected, this, &DiscordRpcClient::onSocketConnected);
    connect(m_socket, &QLocalSocket::readyRead, this, &DiscordRpcClient::onSocketReadyRead);
    connect(m_socket, &QLocalSocket::errorOccurred, this, &DiscordRpcClient::onSocketError);
    m_socket->connectToServer(m_activePipePath, QIODevice::ReadWrite);
}

void DiscordRpcClient::resetSocket()
{
    m_handshakeDone = false;
    m_readBuffer.clear();
    if (m_socket) {
        m_socket->disconnect(this);
        m_socket->abort();
        m_socket->deleteLater();
        m_socket = nullptr;
    }
}

void DiscordRpcClient::sendJsonFrame(Opcode opcode, const QJsonObject& payload)
{
    if (!m_socket || m_socket->state() != QLocalSocket::ConnectedState) {
        return;
    }
    const QByteArray encoded = encodeFrame(static_cast<uint32_t>(opcode), QJsonDocument(payload).toJson(QJsonDocument::Compact));
    m_socket->write(encoded);
}

void DiscordRpcClient::flushPendingActivity()
{
    if (!m_pendingActivity.has_value() || !m_handshakeDone) {
        return;
    }
    const qint64 pid = QCoreApplication::applicationPid();
    if (m_pendingActivity->clearOnly) {
        sendJsonFrame(Opcode::Frame, buildClearActivityPayload(pid, nextNonce()));
    } else {
        sendJsonFrame(Opcode::Frame,
                      buildSetActivityPayload(pid, m_pendingActivity->details, m_pendingActivity->state,
                                              m_pendingActivity->startEpochSec, nextNonce()));
    }
}

void DiscordRpcClient::onSocketConnected()
{
    if (!m_socket || m_clientId.isEmpty()) {
        return;
    }
    sendJsonFrame(Opcode::Handshake, buildHandshakePayload(m_clientId));
}

void DiscordRpcClient::onSocketReadyRead()
{
    if (!m_socket) {
        return;
    }
    m_readBuffer.append(m_socket->readAll());

    uint32_t opcode = 0;
    QByteArray payload;
    while (decodeFrame(m_readBuffer, opcode, payload)) {
        if (opcode == static_cast<uint32_t>(Opcode::Close)) {
            resetSocket();
            return;
        }
        if (opcode == static_cast<uint32_t>(Opcode::Ping)) {
            if (m_socket && m_socket->state() == QLocalSocket::ConnectedState) {
                m_socket->write(encodeFrame(static_cast<uint32_t>(Opcode::Pong), payload));
            }
            continue;
        }
        if (opcode == static_cast<uint32_t>(Opcode::Frame) && !m_handshakeDone) {
            const QJsonDocument doc = QJsonDocument::fromJson(payload);
            if (doc.isObject() && doc.object().value(QStringLiteral("evt")).toString() == QStringLiteral("READY")) {
                m_handshakeDone = true;
                emit ready();
                flushPendingActivity();
            }
        }
    }
}

void DiscordRpcClient::onSocketError()
{
    if (m_explicitPipeMode) {
        resetSocket();
        return;
    }
    if (!m_handshakeDone && m_nextPipeIndex < m_candidates.size()) {
        tryNextCandidatePipe();
        return;
    }
    resetSocket();
}
