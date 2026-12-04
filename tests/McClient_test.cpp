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

#include <QElapsedTimer>
#include <QEventLoop>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSignalSpy>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QTimer>
#include <functional>
#include <limits>
#include <memory>

#include "ApplicationMessage.h"
#include "Exception.h"
#include "ui/pages/instance/McClient.h"
#include "ui/pages/instance/ServerPingTask.h"

namespace {

bool tryReadVarInt(const QByteArray& buffer, int& outValue, int& bytesConsumed)
{
    int parsedValue = 0;
    int byteCount = 0;
    while (byteCount < buffer.size()) {
        if (byteCount >= 5) {
            return false;
        }
        const uint8_t currentByte = static_cast<uint8_t>(buffer.at(byteCount));
        parsedValue |= static_cast<int>(currentByte & 0x7Fu) << (byteCount * 7);
        ++byteCount;
        if ((currentByte & 0x80u) == 0u) {
            outValue = parsedValue;
            bytesConsumed = byteCount;
            return true;
        }
    }
    return false;
}

void attachStatusRequestServer(QTcpServer& server,
                               QObject* parent,
                               int& receivedProtocol,
                               const std::function<void(QTcpSocket*)>& onRequestComplete)
{
    QObject::connect(&server, &QTcpServer::newConnection, parent, [&server, &receivedProtocol, onRequestComplete]() {
        QTcpSocket* clientSocket = server.nextPendingConnection();
        auto incomingBuffer = std::make_shared<QByteArray>();
        auto packetsRead = std::make_shared<int>(0);
        auto replied = std::make_shared<bool>(false);

        QObject::connect(clientSocket, &QTcpSocket::readyRead, clientSocket,
                         [clientSocket, incomingBuffer, packetsRead, replied, &receivedProtocol, onRequestComplete]() {
                             incomingBuffer->append(clientSocket->readAll());
                             while (!(*replied)) {
                                 int packetLen = 0;
                                 int lenBytes = 0;
                                 if (!tryReadVarInt(*incomingBuffer, packetLen, lenBytes)) {
                                     break;
                                 }
                                 if (packetLen <= 0 || incomingBuffer->size() < lenBytes + packetLen) {
                                     break;
                                 }
                                 QByteArray packetBody = incomingBuffer->mid(lenBytes, packetLen);
                                 incomingBuffer->remove(0, lenBytes + packetLen);
                                 if (*packetsRead == 0) {
                                     int packetId = 0;
                                     int idBytes = 0;
                                     if (tryReadVarInt(packetBody, packetId, idBytes) && packetId == 0) {
                                         int protoBytes = 0;
                                         tryReadVarInt(packetBody.mid(idBytes), receivedProtocol, protoBytes);
                                     }
                                 }
                                 ++(*packetsRead);
                                 if (*packetsRead >= 2) {
                                     *replied = true;
                                     onRequestComplete(clientSocket);
                                 }
                             }
                         });
        QObject::connect(clientSocket, &QTcpSocket::disconnected, clientSocket, &QObject::deleteLater);
    });
}

struct StatusQueryOutcome {
    bool completed = false;
    qint64 elapsedMs = 0;
    int latencyMs = -1;
    int succeededCount = 0;
    int failedCount = 0;
    int finishedCount = 0;
    QJsonObject lastPayload;
};

StatusQueryOutcome runStatusQuery(const QString& address, quint16 port)
{
    StatusQueryOutcome outcome;
    McClient client(nullptr, address, QStringLiteral("127.0.0.1"), port);
    QSignalSpy succeededSpy(&client, &McClient::succeeded);
    QSignalSpy failedSpy(&client, &McClient::failed);
    QSignalSpy finishedSpy(&client, &McClient::finished);

    QEventLoop loop;
    bool timedOut = false;
    QTimer timeoutTimer;
    timeoutTimer.setSingleShot(true);
    QObject::connect(&client, &McClient::finished, &loop, &QEventLoop::quit);
    QObject::connect(&timeoutTimer, &QTimer::timeout, &loop, [&]() {
        timedOut = true;
        loop.quit();
    });

    QElapsedTimer timer;
    timer.start();
    timeoutTimer.start(3000);
    client.getStatusData();
    loop.exec();

    outcome.elapsedMs = timer.elapsed();
    outcome.latencyMs = client.latencyMs();
    outcome.completed = !timedOut;
    outcome.succeededCount = succeededSpy.count();
    outcome.failedCount = failedSpy.count();
    outcome.finishedCount = finishedSpy.count();
    if (!succeededSpy.isEmpty()) {
        outcome.lastPayload = succeededSpy.last().at(0).toJsonObject();
    }
    return outcome;
}

}  // namespace

class McClientTest : public QObject {
    Q_OBJECT

   private slots:
    void varIntRoundTrip()
    {
        QByteArray protocolCheck;
        McClient::writeVarInt(protocolCheck, 763);
        QCOMPARE(protocolCheck, QByteArrayLiteral("\xFB\x05"));

        QByteArray minIntBytes;
        McClient::writeVarInt(minIntBytes, std::numeric_limits<int>::min());
        QCOMPARE(minIntBytes, QByteArrayLiteral("\x80\x80\x80\x80\x08"));

        for (int sample : { 0, 127, 128, 763, 25565, std::numeric_limits<int>::max(), -1, std::numeric_limits<int>::min() }) {
            QByteArray buffer;
            McClient::writeVarInt(buffer, sample);
            QCOMPARE(McClient::readVarInt(buffer), sample);
            QVERIFY(buffer.isEmpty());
        }
    }

    void writeStringUsesUtf8ByteLength()
    {
        const QString unicodeHost = QStringLiteral("тест.mc.ru");
        const QByteArray expectedUtf8 = unicodeHost.toUtf8();

        QByteArray encoded;
        McClient::writeString(encoded, unicodeHost);

        const int declaredByteLength = McClient::readVarInt(encoded);
        QCOMPARE(declaredByteLength, expectedUtf8.size());
        QCOMPARE(encoded, expectedUtf8);
    }

    void readVarIntThrowsOnOversizedAndEmpty()
    {
        QByteArray oversized(5, '\x80');
        bool threwOversized = false;
        try {
            McClient::readVarInt(oversized);
        } catch (const Exception&) {
            threwOversized = true;
        }
        QVERIFY(threwOversized);

        QByteArray emptyBytes;
        bool threwEmpty = false;
        try {
            McClient::readVarInt(emptyBytes);
        } catch (const Exception&) {
            threwEmpty = true;
        }
        QVERIFY(threwEmpty);
    }

    void malformedVarIntOverTcpFailsCleanly()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));

        int receivedProtocol = 0;
        attachStatusRequestServer(server, this, receivedProtocol, [](QTcpSocket* clientSocket) {
            clientSocket->write(QByteArray(5, '\x80'));
            clientSocket->flush();
        });

        const StatusQueryOutcome outcome = runStatusQuery(QStringLiteral("localhost"), server.serverPort());
        QVERIFY(outcome.completed);
        QCOMPARE(outcome.succeededCount, 0);
        QCOMPARE(outcome.failedCount, 1);
        QCOMPARE(outcome.finishedCount, 1);
    }

    void shortPacketUnderFiveBytesFailsWithoutHang()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));

        int receivedProtocol = 0;
        // Total wire size is 3 bytes (< 5 bytes): must fail immediately on invalid JSON without waiting for 5 bytes.
        attachStatusRequestServer(server, this, receivedProtocol, [](QTcpSocket* clientSocket) {
            clientSocket->write(QByteArrayLiteral("\x02\x00\x00"));
            clientSocket->flush();
        });

        const StatusQueryOutcome outcome = runStatusQuery(QStringLiteral("localhost"), server.serverPort());
        QVERIFY(outcome.completed);
        QVERIFY(outcome.elapsedMs < 1500);
        QCOMPARE(outcome.succeededCount, 0);
        QCOMPARE(outcome.failedCount, 1);
        QCOMPARE(outcome.finishedCount, 1);
    }

    void fragmentedMultiByteVarIntHeaderAndPayloadDecodesCleanly()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));

        const QString padding(140, QLatin1Char('x'));
        const QByteArray statusJson =
            QStringLiteral("{\"players\":{\"online\":7},\"description\":\"%1\"}").arg(padding).toUtf8();

        QByteArray body;
        McClient::writeVarInt(body, 0x00);
        McClient::writeVarInt(body, statusJson.size());
        body.append(statusJson);

        QByteArray fullPacket;
        McClient::writeVarInt(fullPacket, body.size());
        QVERIFY(fullPacket.size() >= 2);
        fullPacket.append(body);

        int receivedProtocol = 0;
        attachStatusRequestServer(server, this, receivedProtocol, [fullPacket](QTcpSocket* clientSocket) {
            auto offset = std::make_shared<qsizetype>(0);
            auto* chunkTimer = new QTimer(clientSocket);
            chunkTimer->setInterval(1);
            QObject::connect(chunkTimer, &QTimer::timeout, clientSocket, [clientSocket, fullPacket, offset, chunkTimer]() {
                if (*offset >= fullPacket.size()) {
                    chunkTimer->stop();
                    clientSocket->disconnectFromHost();
                    return;
                }
                // Stream 1 byte at a time so both the 2-byte VarInt length header and payload arrive fragmented.
                clientSocket->write(fullPacket.constData() + *offset, 1);
                clientSocket->flush();
                ++(*offset);
            });
            chunkTimer->start();
        });

        const StatusQueryOutcome outcome = runStatusQuery(QStringLiteral("play.example.org"), server.serverPort());
        QVERIFY(outcome.completed);
        QCOMPARE(receivedProtocol, 763);
        QCOMPARE(outcome.failedCount, 0);
        QCOMPARE(outcome.succeededCount, 1);
        QCOMPARE(outcome.finishedCount, 1);
        QCOMPARE(outcome.latencyMs, -1);
        QCOMPARE(outcome.lastPayload.value(QStringLiteral("players")).toObject().value(QStringLiteral("online")).toInt(), 7);
    }

    void invalidPacketLengthBoundsOverTcpFailsCleanly()
    {
        QByteArray oversizedLengthPrefix;
        McClient::writeVarInt(oversizedLengthPrefix, 17 * 1024 * 1024);

        for (const QByteArray& badLengthPacket : { QByteArrayLiteral("\x00"), oversizedLengthPrefix }) {
            QTcpServer server;
            QVERIFY(server.listen(QHostAddress::LocalHost));

            int receivedProtocol = 0;
            attachStatusRequestServer(server, this, receivedProtocol, [badLengthPacket](QTcpSocket* clientSocket) {
                clientSocket->write(badLengthPacket);
                clientSocket->flush();
            });

            const StatusQueryOutcome outcome = runStatusQuery(QStringLiteral("localhost"), server.serverPort());
            QVERIFY(outcome.completed);
            QCOMPARE(outcome.succeededCount, 0);
            QCOMPARE(outcome.failedCount, 1);
            QCOMPARE(outcome.finishedCount, 1);
        }
    }

    void invalidApplicationMessageThrowsException()
    {
        ApplicationMessage msg;
        for (const QByteArray& badInput :
             { QByteArray(), QByteArrayLiteral("a"), QByteArrayLiteral("{not-json"), QByteArrayLiteral("[]") }) {
            bool threw = false;
            try {
                msg.parse(badInput);
            } catch (const Exception&) {
                threw = true;
            }
            QVERIFY(threw);
        }
    }

    void parsesRichServerPingStatusJson()
    {
        const QByteArray sampleIconBytes("PNG_DUMMY_ICON_BYTES");
        QJsonObject payload;
        QJsonObject playersObject;
        playersObject.insert(QStringLiteral("online"), 12);
        playersObject.insert(QStringLiteral("max"), 40);
        playersObject.insert(QStringLiteral("sample"), QJsonArray{
            QJsonObject{ { QStringLiteral("name"), QStringLiteral("Alex") }, { QStringLiteral("id"), QStringLiteral("1") } },
            QJsonObject{ { QStringLiteral("name"), QStringLiteral("  ") } },
            QJsonObject{ { QStringLiteral("name"), QStringLiteral("Steve") }, { QStringLiteral("id"), QStringLiteral("2") } },
        });
        payload.insert(QStringLiteral("players"), playersObject);

        QJsonObject descriptionObject;
        descriptionObject.insert(QStringLiteral("text"), QStringLiteral("\u00A76Create:\u00A7r "));
        descriptionObject.insert(QStringLiteral("extra"), QJsonArray{
            QStringLiteral("\u00A7bClockwork\n"),
            QJsonObject{ { QStringLiteral("text"), QStringLiteral("  Empire   1.20.1") } },
        });
        payload.insert(QStringLiteral("description"), descriptionObject);
        payload.insert(QStringLiteral("favicon"),
                       QStringLiteral("data:image/png;base64,") + QString::fromLatin1(sampleIconBytes.toBase64()));

        const auto parsed = ServerPingTask::parseStatusJson(payload, 24);
        QVERIFY(parsed.online);
        QCOMPARE(parsed.onlinePlayers, 12);
        QCOMPARE(parsed.maxPlayers, 40);
        QCOMPARE(parsed.latencyMs, 24);
        QCOMPARE(parsed.motd, QStringLiteral("Create: Clockwork Empire 1.20.1"));
        QCOMPARE(parsed.samplePlayers, QStringList({ QStringLiteral("Alex"), QStringLiteral("Steve") }));
        QCOMPARE(parsed.faviconPng, sampleIconBytes);

        const auto minimal = ServerPingTask::parseStatusJson(QJsonObject{}, 15);
        QVERIFY(minimal.online);
        QCOMPARE(minimal.onlinePlayers, -1);
        QCOMPARE(minimal.maxPlayers, -1);
        QCOMPARE(minimal.latencyMs, 15);
        QVERIFY(minimal.motd.isEmpty());
        QVERIFY(minimal.samplePlayers.isEmpty());
        QVERIFY(minimal.faviconPng.isEmpty());
    }

    void measuresRealPingPongLatencyNotStatusDelay()
    {
        QTcpServer server;
        QVERIFY(server.listen(QHostAddress::LocalHost));

        const QByteArray statusJson = QByteArrayLiteral("{\"players\":{\"online\":3,\"max\":30},\"description\":\"PingTest\"}");
        QByteArray statusBody;
        McClient::writeVarInt(statusBody, 0x00);
        McClient::writeVarInt(statusBody, static_cast<int>(statusJson.size()));
        statusBody.append(statusJson);

        QByteArray fullStatusPacket;
        McClient::writeVarInt(fullStatusPacket, static_cast<int>(statusBody.size()));
        fullStatusPacket.append(statusBody);

        int pingPacketId = -1;
        qsizetype pingPayloadSize = -1;

        QObject::connect(&server, &QTcpServer::newConnection, this, [&server, fullStatusPacket, &pingPacketId, &pingPayloadSize]() {
            QTcpSocket* clientSocket = server.nextPendingConnection();
            auto incomingBuffer = std::make_shared<QByteArray>();
            auto packetsRead = std::make_shared<int>(0);
            auto statusSent = std::make_shared<bool>(false);

            QObject::connect(clientSocket, &QTcpSocket::readyRead, clientSocket,
                             [clientSocket, incomingBuffer, packetsRead, statusSent, fullStatusPacket, &pingPacketId, &pingPayloadSize]() {
                                 incomingBuffer->append(clientSocket->readAll());
                                 while (true) {
                                     int packetLen = 0;
                                     int lenBytes = 0;
                                     if (!tryReadVarInt(*incomingBuffer, packetLen, lenBytes)) {
                                         break;
                                     }
                                     if (packetLen <= 0 || incomingBuffer->size() < lenBytes + packetLen) {
                                         break;
                                     }
                                     QByteArray packetBody = incomingBuffer->mid(lenBytes, packetLen);
                                     incomingBuffer->remove(0, lenBytes + packetLen);
                                     ++(*packetsRead);

                                     if (*packetsRead == 2 && !(*statusSent)) {
                                         *statusSent = true;
                                         // Simulate a 180 ms server-side Status JSON assembly delay before responding.
                                         QTimer::singleShot(180, clientSocket, [clientSocket, fullStatusPacket]() {
                                             clientSocket->write(fullStatusPacket);
                                             clientSocket->flush();
                                         });
                                     } else if (*packetsRead == 3) {
                                         int idBytes = 0;
                                         if (tryReadVarInt(packetBody, pingPacketId, idBytes)) {
                                             pingPayloadSize = packetBody.size() - idBytes;
                                         }
                                         QByteArray pongPacket;
                                         McClient::writeVarInt(pongPacket, static_cast<int>(packetBody.size()));
                                         pongPacket.append(packetBody);
                                         clientSocket->write(pongPacket);
                                         clientSocket->flush();
                                     }
                                 }
                             });
            QObject::connect(clientSocket, &QTcpSocket::disconnected, clientSocket, &QObject::deleteLater);
        });

        const StatusQueryOutcome outcome = runStatusQuery(QStringLiteral("localhost"), server.serverPort());
        QVERIFY(outcome.completed);
        QCOMPARE(outcome.failedCount, 0);
        QCOMPARE(outcome.succeededCount, 1);
        QCOMPARE(outcome.finishedCount, 1);
        QCOMPARE(pingPacketId, 0x01);
        QCOMPARE(pingPayloadSize, qsizetype(8));
        QVERIFY2(outcome.latencyMs >= 0 && outcome.latencyMs < 120,
                 qPrintable(QStringLiteral("Expected real ping RTT < 120 ms (excluding 180 ms status delay), got %1 ms")
                                .arg(outcome.latencyMs)));
    }
};

QTEST_GUILESS_MAIN(McClientTest)
#include "McClient_test.moc"
