#include "McClient.h"

#include <QJsonDocument>
#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>
#include <utility>

#include "Exception.h"
#include "Json.h"

McClient::McClient(QObject* parent, QString domain, QString ip, const uint16_t port)
    : QObject(parent), m_domain(std::move(domain)), m_ip(std::move(ip)), m_port(port)
{}

void McClient::getStatusData()
{
    qDebug() << "Connecting to socket..";

    connect(&m_socket, &QTcpSocket::connected, this, [this]() {
        qDebug() << "Connected to socket successfully";
        sendRequest();

        connect(&m_socket, &QTcpSocket::readyRead, this, &McClient::readRawResponse);
    });

    connect(&m_socket, &QTcpSocket::errorOccurred, this, [this]() { emitFail("Socket disconnected: " + m_socket.errorString()); });

    m_socket.connectToHost(m_ip, m_port);
}

void McClient::sendRequest()
{
    QByteArray data;
    writeVarInt(data, 0x00);      // packet ID
    writeVarInt(data, 763);       // hardcoded protocol version (763 = 1.20.1)
    writeString(data, m_domain);  // server address
    writeUInt16(data, m_port);    // server port
    writeVarInt(data, 0x01);      // next state
    writePacketToSocket(data);    // send handshake packet

    writeVarInt(data, 0x00);    // packet ID
    writePacketToSocket(data);  // send status packet
}

void McClient::readRawResponse()
{
    if (m_responseReadState == ResponseReadState::Finished) {
        return;
    }

    m_resp.append(m_socket.readAll());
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
        if (m_resp.size() > m_wantedRespLength) {
            qDebug().nospace() << "Warning: Packet length doesn't match actual packet size (" << m_wantedRespLength << " expected vs "
                               << m_resp.size() << " received)";
        }
        try {
            parseResponse();
        } catch (const Exception& e) {
            emitFail(e.cause());
        }
        m_responseReadState = ResponseReadState::Finished;
    }
}

void McClient::parseResponse()
{
    qDebug() << "Received response successfully";

    const int packetID = readVarInt(m_resp);
    if (packetID != 0x00) {
        throw Exception(QString("Packet ID doesn't match expected value (0x00 vs 0x%1)").arg(packetID, 0, 16));
    }

    Q_UNUSED(readVarInt(m_resp));  // json length

    // 'resp' should now be the JSON string
    QJsonParseError parseError;
    const QJsonDocument doc = Json::parseUntilGarbage(m_resp, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        qDebug() << "Failed to parse JSON:" << parseError.errorString();
        emitFail(parseError.errorString());
        return;
    }
    emitSucceed(doc.object());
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

void McClient::writeUInt16(QByteArray& data, const uint16_t value)
{
    QDataStream stream(&data, QIODeviceBase::Append);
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
    if (m_responseReadState == ResponseReadState::Finished) {
        return;
    }
    m_responseReadState = ResponseReadState::Finished;
    emit succeeded(std::move(responseObj));
    emit finished();
}
