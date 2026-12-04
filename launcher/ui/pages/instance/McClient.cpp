#include "McClient.h"

#include <QAbstractSocket>
#include <QDataStream>
#include <QDateTime>
#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>
#include <utility>

#include "Exception.h"
#include "Json.h"

McClient::McClient(QObject* parent, QString domain, QString ip, const uint16_t port)
    : QObject(parent), m_domain(std::move(domain)), m_ip(std::move(ip)), m_port(port)
{
    m_connectTimeoutTimer.setSingleShot(true);
    m_connectTimeoutTimer.setInterval(5000);
    connect(&m_connectTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_responseReadState == ResponseReadState::Waiting || m_responseReadState == ResponseReadState::GotLength) {
            m_socket.abort();
            emitFail(QStringLiteral("Connection timed out"));
        }
    });

    m_pongTimeoutTimer.setSingleShot(true);
    m_pongTimeoutTimer.setInterval(1500);
    connect(&m_pongTimeoutTimer, &QTimer::timeout, this, [this]() {
        if (m_responseReadState == ResponseReadState::WaitingPongLength || m_responseReadState == ResponseReadState::GotPongLength) {
            finishWithParsedStatus(-1);
        }
    });
}

void McClient::getStatusData()
{
    qDebug() << "Connecting to socket..";

    connect(&m_socket, &QTcpSocket::readyRead, this, &McClient::readRawResponse);
    connect(&m_socket, &QTcpSocket::connected, this, [this]() {
        qDebug() << "Connected to socket successfully";
        m_socket.setSocketOption(QAbstractSocket::LowDelayOption, 1);
        sendRequest();
    });
    connect(&m_socket, &QTcpSocket::disconnected, this, [this]() {
        if (m_responseReadState == ResponseReadState::WaitingPongLength || m_responseReadState == ResponseReadState::GotPongLength) {
            finishWithParsedStatus(-1);
        }
    });
    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this]() {
        if (m_responseReadState == ResponseReadState::WaitingPongLength || m_responseReadState == ResponseReadState::GotPongLength) {
            finishWithParsedStatus(-1);
            return;
        }
        emitFail("Socket disconnected: " + m_socket.errorString());
    });

    m_connectTimeoutTimer.start();
    m_socket.connectToHost(m_ip, m_port);
}

void McClient::sendRequest()
{
    QByteArray handshakeBytes;
    writeVarInt(handshakeBytes, 0x00);      // packet ID
    writeVarInt(handshakeBytes, 763);       // hardcoded protocol version (763 = 1.20.1)
    writeString(handshakeBytes, m_domain);  // server address
    writeUInt16(handshakeBytes, m_port);    // server port
    writeVarInt(handshakeBytes, 0x01);      // next state
    writePacketToSocket(handshakeBytes);    // send handshake packet

    QByteArray statusBytes;
    writeVarInt(statusBytes, 0x00);    // packet ID
    writePacketToSocket(statusBytes);  // send status packet
}

void McClient::sendPingRequest()
{
    m_pingPayload = QDateTime::currentMSecsSinceEpoch();
    QByteArray pingBytes;
    writeVarInt(pingBytes, 0x01);
    writeInt64(pingBytes, m_pingPayload);

    m_responseReadState = ResponseReadState::WaitingPongLength;
    m_wantedRespLength = 0;
    m_pongTimeoutTimer.start();
    m_pingTimer.start();
    writePacketToSocket(pingBytes);
}

void McClient::readRawResponse()
{
    if (m_responseReadState == ResponseReadState::Finished) {
        return;
    }

    m_resp.append(m_socket.readAll());

    if (m_responseReadState == ResponseReadState::Waiting || m_responseReadState == ResponseReadState::GotLength) {
        if (m_responseReadState == ResponseReadState::Waiting) {
            bool hasVarIntTerminator = false;
            const qsizetype scanLimit = qMin<qsizetype>(m_resp.size(), 5);
            for (qsizetype idx = 0; idx < scanLimit; ++idx) {
                if ((static_cast<uint8_t>(m_resp.at(idx)) & 0x80u) == 0u) {
                    hasVarIntTerminator = true;
                    break;
                }
            }
            if (hasVarIntTerminator || m_resp.size() >= 5) {
                try {
                    m_wantedRespLength = readVarInt(m_resp);
                } catch (const Exception& err) {
                    emitFail(err.cause());
                    m_socket.abort();
                    return;
                }
                if (m_wantedRespLength <= 0 || m_wantedRespLength > 16 * 1024 * 1024) {
                    emitFail(QStringLiteral("Invalid Minecraft status packet length: %1").arg(m_wantedRespLength));
                    m_socket.abort();
                    return;
                }
                m_responseReadState = ResponseReadState::GotLength;
            }
        }

        if (m_responseReadState == ResponseReadState::GotLength && m_resp.size() >= m_wantedRespLength) {
            m_connectTimeoutTimer.stop();
            QByteArray statusPacket = m_resp.left(m_wantedRespLength);
            m_resp.remove(0, m_wantedRespLength);
            m_resp.clear();

            try {
                if (!parseStatusPacket(statusPacket, m_parsedStatus)) {
                    m_socket.abort();
                    return;
                }
            } catch (const Exception& err) {
                emitFail(err.cause());
                m_socket.abort();
                return;
            }
            sendPingRequest();
        }
        return;
    }

    if (m_responseReadState == ResponseReadState::WaitingPongLength) {
        bool hasPongVarIntTerminator = false;
        const qsizetype scanLimit = qMin<qsizetype>(m_resp.size(), 5);
        for (qsizetype idx = 0; idx < scanLimit; ++idx) {
            if ((static_cast<uint8_t>(m_resp.at(idx)) & 0x80u) == 0u) {
                hasPongVarIntTerminator = true;
                break;
            }
        }
        if (hasPongVarIntTerminator || m_resp.size() >= 5) {
            try {
                m_wantedRespLength = readVarInt(m_resp);
            } catch (const Exception&) {
                finishWithParsedStatus(-1);
                return;
            }
            if (m_wantedRespLength <= 0 || m_wantedRespLength > 64) {
                finishWithParsedStatus(-1);
                return;
            }
            m_responseReadState = ResponseReadState::GotPongLength;
        }
    }

    if (m_responseReadState == ResponseReadState::GotPongLength && m_resp.size() >= m_wantedRespLength) {
        const int measuredMs = m_pingTimer.isValid() ? static_cast<int>(m_pingTimer.elapsed()) : -1;
        QByteArray pongPacket = m_resp.left(m_wantedRespLength);
        m_resp.remove(0, m_wantedRespLength);
        if (parsePongPacket(pongPacket)) {
            finishWithParsedStatus(measuredMs);
        } else {
            finishWithParsedStatus(-1);
        }
    }
}

bool McClient::parseStatusPacket(QByteArray& packetBytes, QJsonObject& outStatus)
{
    qDebug() << "Received response successfully";

    const int packetID = readVarInt(packetBytes);
    if (packetID != 0x00) {
        throw Exception(QString("Packet ID doesn't match expected value (0x00 vs 0x%1)").arg(packetID, 0, 16));
    }

    Q_UNUSED(readVarInt(packetBytes));  // json length

    QJsonParseError parseError;
    const QJsonDocument doc = Json::parseUntilGarbage(packetBytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        qDebug() << "Failed to parse JSON:" << parseError.errorString();
        emitFail(parseError.errorString());
        return false;
    }
    outStatus = doc.object();
    return true;
}

bool McClient::parsePongPacket(QByteArray& packetBytes) const
{
    try {
        const int packetID = readVarInt(packetBytes);
        return packetID == 0x01 && packetBytes.size() == 8;
    } catch (const Exception&) {
        return false;
    }
}

void McClient::finishWithParsedStatus(int measuredLatencyMs)
{
    m_connectTimeoutTimer.stop();
    m_pongTimeoutTimer.stop();
    m_latencyMs = measuredLatencyMs;
    emitSucceed(std::move(m_parsedStatus));
    m_socket.disconnectFromHost();
}

// NOLINTBEGIN(*-signed-bitwise)

// From https://wiki.vg/Protocol#VarInt_and_VarLong
constexpr uint8_t g_varIntValueMask = 0x7F;
constexpr uint8_t g_varIntContinue = 0x80;

void McClient::writeVarInt(QByteArray& outputBytes, int value)
{
    uint32_t unsignedValue = static_cast<uint32_t>(value);
    while ((unsignedValue & ~static_cast<uint32_t>(g_varIntValueMask)) != 0u) {  // check if the value is too big to fit in 7 bits
        // Write low 7 bits with continuation flag; logical right shift handles negative VarInts per protocol spec.
        outputBytes.append(static_cast<char>((unsignedValue & g_varIntValueMask) | g_varIntContinue));
        unsignedValue >>= 7;
    }
    outputBytes.append(static_cast<char>(unsignedValue));
}

// From https://wiki.vg/Protocol#VarInt_and_VarLong
int McClient::readVarInt(QByteArray& data)
{
    int value = 0;
    int position = 0;

    while (position < 32) {
        const uint8_t currentByte = readByte(data);
        value |= (currentByte & g_varIntValueMask) << position;

        if ((currentByte & g_varIntContinue) == 0) {
            break;
        }

        position += 7;
    }

    if (position >= 32) {
        throw Exception("VarInt is too big");
    }

    return value;
}

// NOLINTEND(*-signed-bitwise)

uint8_t McClient::readByte(QByteArray& data)
{
    if (data.isEmpty()) {
        throw Exception("No more bytes to read");
    }

    const uint8_t byte = data.at(0);
    data.remove(0, 1);
    return byte;
}

void McClient::writeUInt16(QByteArray& targetBytes, const uint16_t value)
{
    QDataStream stream(&targetBytes, QIODeviceBase::Append);
    stream.setByteOrder(QDataStream::BigEndian);
    stream << value;
}

void McClient::writeInt64(QByteArray& targetBytes, const qint64 value)
{
    QDataStream stream(&targetBytes, QIODeviceBase::Append);
    stream.setByteOrder(QDataStream::BigEndian);
    stream << value;
}

void McClient::writeString(QByteArray& outputBytes, const QString& value)
{
    const QByteArray utf8 = value.toUtf8();
    writeVarInt(outputBytes, static_cast<int32_t>(utf8.size()));
    outputBytes.append(utf8);
}

void McClient::writePacketToSocket(QByteArray& packetBytes)
{
    // we prefix the packet with its length
    QByteArray packetWithSize;
    writeVarInt(packetWithSize, static_cast<int32_t>(packetBytes.size()));
    packetWithSize.append(packetBytes);

    // write it to the socket
    m_socket.write(packetWithSize);
    m_socket.flush();

    packetBytes.clear();
}

void McClient::emitFail(const QString& error)
{
    m_connectTimeoutTimer.stop();
    m_pongTimeoutTimer.stop();
    if (m_responseReadState == ResponseReadState::Finished) {
        return;
    }
    m_responseReadState = ResponseReadState::Finished;
    qDebug() << "Minecraft server ping for status error:" << error;
    emit failed(error);
    emit finished();
}

void McClient::emitSucceed(QJsonObject responseObj)
{
    m_connectTimeoutTimer.stop();
    m_pongTimeoutTimer.stop();
    if (m_responseReadState == ResponseReadState::Finished) {
        return;
    }
    m_responseReadState = ResponseReadState::Finished;
    emit succeeded(std::move(responseObj));
    emit finished();
}
