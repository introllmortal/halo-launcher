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

#include <QCoreApplication>
#include <QJsonDocument>
#include <QJsonObject>
#include <QLocalServer>
#include <QLocalSocket>
#include <QSignalSpy>
#include <QTest>
#include <QUuid>
#include <QtEndian>

#include "integrations/DiscordRpcClient.h"

class DiscordRpcTest : public QObject {
    Q_OBJECT

   private slots:
    void encodesAndDecodesFramesWithPartialAndOversizedGuards()
    {
        const QByteArray firstPayload = R"({"cmd":"SET_ACTIVITY"})";
        const QByteArray secondPayload = R"({"evt":"READY"})";
        const QByteArray combinedStream =
            DiscordRpcClient::encodeFrame(static_cast<uint32_t>(DiscordRpcClient::Opcode::Frame), firstPayload) +
            DiscordRpcClient::encodeFrame(static_cast<uint32_t>(DiscordRpcClient::Opcode::Ping), secondPayload);

        // Partial frame must wait without consuming buffer
        QByteArray partialBuffer = combinedStream.left(6);
        uint32_t opcode = 99;
        QByteArray parsedPayload;
        QVERIFY(!DiscordRpcClient::decodeFrame(partialBuffer, opcode, parsedPayload));
        QCOMPARE(partialBuffer.size(), 6);

        // Appending rest decodes both frames sequentially
        partialBuffer.append(combinedStream.mid(6));
        QVERIFY(DiscordRpcClient::decodeFrame(partialBuffer, opcode, parsedPayload));
        QCOMPARE(opcode, static_cast<uint32_t>(DiscordRpcClient::Opcode::Frame));
        QCOMPARE(parsedPayload, firstPayload);

        QVERIFY(DiscordRpcClient::decodeFrame(partialBuffer, opcode, parsedPayload));
        QCOMPARE(opcode, static_cast<uint32_t>(DiscordRpcClient::Opcode::Ping));
        QCOMPARE(parsedPayload, secondPayload);
        QVERIFY(partialBuffer.isEmpty());

        // Oversized length header (> 1 MiB) is rejected and clears buffer
        QByteArray oversizedHeader(8, Qt::Uninitialized);
        qToLittleEndian<uint32_t>(1u, oversizedHeader.data());
        qToLittleEndian<uint32_t>(2u * 1024u * 1024u, oversizedHeader.data() + 4);
        QVERIFY(!DiscordRpcClient::decodeFrame(oversizedHeader, opcode, parsedPayload));
        QVERIFY(oversizedHeader.isEmpty());
    }

    void buildsExpectedHandshakeAndActivityPayloads()
    {
        const QJsonObject handshake = DiscordRpcClient::buildHandshakePayload(QStringLiteral("1234567890"));
        QCOMPARE(handshake.value(QStringLiteral("v")).toInt(), 1);
        QCOMPARE(handshake.value(QStringLiteral("client_id")).toString(), QStringLiteral("1234567890"));

        const QJsonObject withServer = DiscordRpcClient::buildSetActivityPayload(
            4242, QStringLiteral("Create: Clockwork Empire"), QStringLiteral("Server: play.clockwork.ru"), 1733220000,
            QStringLiteral("nonce-1"));
        QCOMPARE(withServer.value(QStringLiteral("cmd")).toString(), QStringLiteral("SET_ACTIVITY"));
        QCOMPARE(withServer.value(QStringLiteral("nonce")).toString(), QStringLiteral("nonce-1"));
        const QJsonObject argsObj = withServer.value(QStringLiteral("args")).toObject();
        QCOMPARE(argsObj.value(QStringLiteral("pid")).toInteger(), qint64(4242));
        const QJsonObject activityObj = argsObj.value(QStringLiteral("activity")).toObject();
        QCOMPARE(activityObj.value(QStringLiteral("details")).toString(), QStringLiteral("Create: Clockwork Empire"));
        QCOMPARE(activityObj.value(QStringLiteral("state")).toString(), QStringLiteral("Server: play.clockwork.ru"));
        QCOMPARE(activityObj.value(QStringLiteral("timestamps")).toObject().value(QStringLiteral("start")).toInteger(),
                 qint64(1733220000));

        const QJsonObject cleared = DiscordRpcClient::buildClearActivityPayload(4242, QStringLiteral("nonce-2"));
        QCOMPARE(cleared.value(QStringLiteral("cmd")).toString(), QStringLiteral("SET_ACTIVITY"));
        QVERIFY(cleared.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).isNull());
    }

    void emptyClientIdIsSilentNoOp()
    {
        DiscordRpcClient client(QStringLiteral("   "));
        client.setEnabled(true);
        client.setIdleStatus();
        client.setPlayingStatus(QStringLiteral("Clockwork Empire"), QStringLiteral("mc.example.org"));
        client.clearActivity();
        QVERIFY(client.clientId().isEmpty());
    }

    void loopbackIpcPerformsHandshakeSetActivityPingPongAndClear()
    {
        const QString pipeName = QStringLiteral("halo_discord_test_%1").arg(QUuid::createUuid().toString(QUuid::Id128));
        QLocalServer server;
        QVERIFY2(server.listen(pipeName), qPrintable(server.errorString()));

        QByteArray serverReadBuffer;
        QList<QPair<uint32_t, QJsonObject>> receivedFrames;
        QLocalSocket* serverPeer = nullptr;

        connect(&server, &QLocalServer::newConnection, &server, [&]() {
            serverPeer = server.nextPendingConnection();
            connect(serverPeer, &QLocalSocket::readyRead, serverPeer, [&]() {
                serverReadBuffer.append(serverPeer->readAll());
                uint32_t op = 0;
                QByteArray body;
                while (DiscordRpcClient::decodeFrame(serverReadBuffer, op, body)) {
                    const QJsonObject parsedJson = QJsonDocument::fromJson(body).object();
                    receivedFrames.append({ op, parsedJson });
                    if (op == static_cast<uint32_t>(DiscordRpcClient::Opcode::Handshake)) {
                        const QByteArray readyBody = R"({"cmd":"DISPATCH","evt":"READY","data":{"v":1}})";
                        serverPeer->write(
                            DiscordRpcClient::encodeFrame(static_cast<uint32_t>(DiscordRpcClient::Opcode::Frame), readyBody));
                        serverPeer->flush();
                    }
                }
            });
        });

        DiscordRpcClient client(QStringLiteral("9988776655"));
        QSignalSpy readySpy(&client, &DiscordRpcClient::ready);
        client.setEnabled(true);
        client.setPlayingStatus(QStringLiteral("Create: Clockwork Empire"), QStringLiteral("play.clockwork.ru"));
        client.connectToPipe(server.fullServerName());

        QTRY_VERIFY_WITH_TIMEOUT(readySpy.count() == 1, 2000);
        QTRY_VERIFY_WITH_TIMEOUT(receivedFrames.size() >= 2, 2000);

        QCOMPARE(receivedFrames.at(0).first, static_cast<uint32_t>(DiscordRpcClient::Opcode::Handshake));
        QCOMPARE(receivedFrames.at(0).second.value(QStringLiteral("client_id")).toString(), QStringLiteral("9988776655"));

        QCOMPARE(receivedFrames.at(1).first, static_cast<uint32_t>(DiscordRpcClient::Opcode::Frame));
        const QJsonObject firstActivity =
            receivedFrames.at(1).second.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).toObject();
        QCOMPARE(firstActivity.value(QStringLiteral("details")).toString(), QStringLiteral("Create: Clockwork Empire"));
        QCOMPARE(firstActivity.value(QStringLiteral("state")).toString(), QStringLiteral("Server: play.clockwork.ru"));

        // Verify PING triggers PONG response
        QVERIFY(serverPeer != nullptr);
        const QByteArray pingJson = R"({"ping":1})";
        serverPeer->write(DiscordRpcClient::encodeFrame(static_cast<uint32_t>(DiscordRpcClient::Opcode::Ping), pingJson));
        serverPeer->flush();
        QTRY_VERIFY_WITH_TIMEOUT(receivedFrames.size() >= 3, 2000);
        QCOMPARE(receivedFrames.at(2).first, static_cast<uint32_t>(DiscordRpcClient::Opcode::Pong));

        // Disabling client sends SET_ACTIVITY(activity: null) before closing
        client.setEnabled(false);
        QTRY_VERIFY_WITH_TIMEOUT(receivedFrames.size() >= 4, 2000);
        QVERIFY(receivedFrames.at(3).second.value(QStringLiteral("args")).toObject().value(QStringLiteral("activity")).isNull());
    }
};

QTEST_GUILESS_MAIN(DiscordRpcTest)
#include "DiscordRpc_test.moc"
