#pragma once

#include <QElapsedTimer>
#include <QFuture>
#include <QJsonObject>
#include <QObject>
#include <QTcpSocket>
#include <QTimer>

// Client for the Minecraft protocol
class McClient : public QObject {
    Q_OBJECT
    friend class McClientTest;

   public:
    explicit McClient(QObject* parent, QString domain, QString ip, uint16_t port);
    //! Read status data of the server, and calls the succeeded() signal with the parsed JSON data
    void getStatusData();
    int latencyMs() const { return m_latencyMs; }

   signals:
    void succeeded(QJsonObject payload);
    void failed(QString error);
    void finished();

   private:
    static uint8_t readByte(QByteArray& bytes);
    static int readVarInt(QByteArray& bytes);
    static void writeUInt16(QByteArray& targetBytes, uint16_t value);
    static void writeInt64(QByteArray& targetBytes, qint64 value);
    static void writeString(QByteArray& targetBytes, const QString& value);
    static void writeVarInt(QByteArray& targetBytes, int value);

   private:
    void sendRequest();
    void sendPingRequest();
    //! Accumulate bytes until we have a full response, then decode status/pong packets
    void readRawResponse();
    bool parseStatusPacket(QByteArray& packetBytes, QJsonObject& outStatus);
    bool parsePongPacket(QByteArray& packetBytes) const;
    void finishWithParsedStatus(int measuredLatencyMs);
    void writePacketToSocket(QByteArray& packetBytes);

    void emitFail(const QString& error);
    void emitSucceed(QJsonObject responseObj);

   private:
    enum class ResponseReadState : uint8_t {
        Waiting,
        GotLength,
        WaitingPongLength,
        GotPongLength,
        Finished
    };

    QString m_domain;
    QString m_ip;
    uint16_t m_port;
    QTcpSocket m_socket;

    ResponseReadState m_responseReadState = ResponseReadState::Waiting;
    int32_t m_wantedRespLength = 0;
    QByteArray m_resp;
    QJsonObject m_parsedStatus;
    QElapsedTimer m_pingTimer;
    QTimer m_pongTimeoutTimer;
    QTimer m_connectTimeoutTimer;
    qint64 m_pingPayload = 0;
    int m_latencyMs = -1;
};
