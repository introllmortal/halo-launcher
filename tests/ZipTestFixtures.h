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

// Shared test fixtures: an in-memory ZIP builder and a local HTTP server that answers Range requests.

#pragma once

#include <QFile>
#include <QRegularExpression>
#include <QTcpServer>
#include <QTcpSocket>
#include <QTest>
#include <QtEndian>
#include <utility>
#include <zlib.h>

#include "FileSystem.h"
#include "tasks/ZipRangeUtils.h"

namespace ZipTestFixtures {

struct ArchiveInputEntry {
    QString rawPath;
    QByteArray payload;
    bool compressDeflate = true;
};

inline QByteArray deflateRaw(const QByteArray& input)
{
    if (input.isEmpty()) {
        return {};
    }
    z_stream stream{};
    if (deflateInit2(&stream, Z_DEFAULT_COMPRESSION, Z_DEFLATED, -MAX_WBITS, 8, Z_DEFAULT_STRATEGY) != Z_OK) {
        return {};
    }
    stream.next_in = reinterpret_cast<Bytef*>(const_cast<char*>(input.constData()));
    stream.avail_in = static_cast<uInt>(input.size());
    QByteArray output(static_cast<qsizetype>(deflateBound(&stream, static_cast<uLong>(input.size()))), '\0');
    stream.next_out = reinterpret_cast<Bytef*>(output.data());
    stream.avail_out = static_cast<uInt>(output.size());
    const int rc = deflate(&stream, Z_FINISH);
    const qsizetype produced = static_cast<qsizetype>(stream.total_out);
    deflateEnd(&stream);
    if (rc != Z_STREAM_END) {
        return {};
    }
    output.truncate(produced);
    return output;
}

inline void appendU16(QByteArray& out, quint16 value)
{
    char buf[2];
    qToLittleEndian<quint16>(value, buf);
    out.append(buf, 2);
}

inline void appendU32(QByteArray& out, quint32 value)
{
    char buf[4];
    qToLittleEndian<quint32>(value, buf);
    out.append(buf, 4);
}

inline QByteArray buildTestZip(const QList<ArchiveInputEntry>& entries)
{
    QByteArray archiveBytes;
    QByteArray centralDir;

    for (const auto& entry : entries) {
        const QByteArray nameBytes = entry.rawPath.toUtf8();
        const quint32 crc = ZipRangeUtils::computeBytesCrc32(entry.payload);
        const quint16 method = (entry.compressDeflate && !entry.payload.isEmpty()) ? 8 : 0;
        const QByteArray compressed = (method == 8) ? deflateRaw(entry.payload) : entry.payload;
        const quint32 localOffset = static_cast<quint32>(archiveBytes.size());

        // Local file header (30 bytes)
        appendU32(archiveBytes, 0x04034B50u);
        appendU16(archiveBytes, 20);
        appendU16(archiveBytes, 0x0800);
        appendU16(archiveBytes, method);
        appendU16(archiveBytes, 0);
        appendU16(archiveBytes, 0);
        appendU32(archiveBytes, crc);
        appendU32(archiveBytes, static_cast<quint32>(compressed.size()));
        appendU32(archiveBytes, static_cast<quint32>(entry.payload.size()));
        appendU16(archiveBytes, static_cast<quint16>(nameBytes.size()));
        appendU16(archiveBytes, 0);
        archiveBytes.append(nameBytes);
        archiveBytes.append(compressed);

        // Central directory header (46 bytes)
        appendU32(centralDir, 0x02014B50u);
        appendU16(centralDir, 20);
        appendU16(centralDir, 20);
        appendU16(centralDir, 0x0800);
        appendU16(centralDir, method);
        appendU16(centralDir, 0);
        appendU16(centralDir, 0);
        appendU32(centralDir, crc);
        appendU32(centralDir, static_cast<quint32>(compressed.size()));
        appendU32(centralDir, static_cast<quint32>(entry.payload.size()));
        appendU16(centralDir, static_cast<quint16>(nameBytes.size()));
        appendU16(centralDir, 0);
        appendU16(centralDir, 0);
        appendU16(centralDir, 0);
        appendU16(centralDir, 0);
        appendU32(centralDir, 0);
        appendU32(centralDir, localOffset);
        centralDir.append(nameBytes);
    }

    const quint32 cdOffset = static_cast<quint32>(archiveBytes.size());
    archiveBytes.append(centralDir);

    // EOCD (22 bytes)
    appendU32(archiveBytes, 0x06054B50u);
    appendU16(archiveBytes, 0);
    appendU16(archiveBytes, 0);
    appendU16(archiveBytes, static_cast<quint16>(entries.size()));
    appendU16(archiveBytes, static_cast<quint16>(entries.size()));
    appendU32(archiveBytes, static_cast<quint32>(centralDir.size()));
    appendU32(archiveBytes, cdOffset);
    appendU16(archiveBytes, 0);
    return archiveBytes;
}

class LocalRangeServer : public QTcpServer {
   public:
    explicit LocalRangeServer(QByteArray archive, bool supportRange) : m_archive(std::move(archive)), m_supportRange(supportRange) {}

    int rangeRequestCount() const { return m_rangeRequests; }

   protected:
    void incomingConnection(qintptr socketDescriptor) override
    {
        auto* socket = new QTcpSocket(this);
        if (!socket->setSocketDescriptor(socketDescriptor)) {
            socket->deleteLater();
            return;
        }
        connect(socket, &QTcpSocket::readyRead, this, [this, socket]() {
            const QByteArray requestBytes = socket->readAll();
            if (!requestBytes.contains("\r\n\r\n")) {
                return;
            }
            const QString reqText = QString::fromLatin1(requestBytes);
            static const QRegularExpression rangeRe(QStringLiteral(R"(Range:\s*bytes=(\d+)-(\d+))"),
                                                    QRegularExpression::CaseInsensitiveOption);
            const auto match = rangeRe.match(reqText);

            if (!m_supportRange || !match.hasMatch()) {
                QByteArray headers;
                headers += "HTTP/1.1 200 OK\r\n";
                headers += "Content-Type: application/zip\r\n";
                headers += "Content-Length: " + QByteArray::number(m_archive.size()) + "\r\n";
                headers += "Connection: close\r\n\r\n";
                socket->write(headers);
                socket->write(m_archive);
                socket->disconnectFromHost();
                return;
            }

            ++m_rangeRequests;
            const qint64 start = match.captured(1).toLongLong();
            const qint64 requestedEnd = match.captured(2).toLongLong();
            const qint64 total = m_archive.size();
            const qint64 end = qMin(requestedEnd, total - 1);
            const QByteArray slice = (start >= 0 && start <= end) ? m_archive.mid(start, end - start + 1) : QByteArray();

            QByteArray headers;
            headers += "HTTP/1.1 206 Partial Content\r\n";
            headers += "Content-Type: application/zip\r\n";
            headers += "Accept-Ranges: bytes\r\n";
            headers += "Content-Range: bytes " + QByteArray::number(start) + "-" + QByteArray::number(end) + "/" +
                       QByteArray::number(total) + "\r\n";
            headers += "Content-Length: " + QByteArray::number(slice.size()) + "\r\n";
            headers += "Connection: close\r\n\r\n";
            socket->write(headers);
            socket->write(slice);
            socket->disconnectFromHost();
        });
        connect(socket, &QTcpSocket::disconnected, socket, &QObject::deleteLater);
    }

   private:
    QByteArray m_archive;
    bool m_supportRange = true;
    int m_rangeRequests = 0;
};

inline void writeLocalFile(const QString& root, const QString& relPath, const QByteArray& bytes)
{
    const QString fullPath = FS::PathCombine(root, relPath);
    FS::ensureFilePathExists(fullPath);
    QFile file(fullPath);
    QVERIFY(file.open(QIODevice::WriteOnly));
    QCOMPARE(file.write(bytes), bytes.size());
    file.close();
}

inline QByteArray readLocalFile(const QString& root, const QString& relPath)
{
    QFile file(FS::PathCombine(root, relPath));
    if (!file.open(QIODevice::ReadOnly)) {
        return {};
    }
    return file.readAll();
}

}  // namespace ZipTestFixtures
