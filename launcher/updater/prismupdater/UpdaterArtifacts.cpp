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
#include "UpdaterArtifacts.h"

#if defined(HALO_HAS_RUST_CORE)
#include "halo_core.h"
#endif

#include <QCryptographicHash>
#include <QDebug>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>

#include "StringUtils.h"

namespace HaloUpdater {

namespace {

bool isValidSha256Hex(const QString& candidate)
{
    if (candidate.size() != 64) {
        return false;
    }
    for (QChar ch : candidate) {
        const ushort code = ch.unicode();
        const bool isDigit = (code >= u'0' && code <= u'9');
        const bool isLowerHex = (code >= u'a' && code <= u'f');
        const bool isUpperHex = (code >= u'A' && code <= u'F');
        if (!isDigit && !isLowerHex && !isUpperHex) {
            return false;
        }
    }
    return true;
}

bool isChecksumOrSignatureFile(const QString& assetName)
{
    return assetName.endsWith(QStringLiteral(".zsync"), Qt::CaseInsensitive) ||
           assetName.endsWith(QStringLiteral(".sha256"), Qt::CaseInsensitive) ||
           assetName.endsWith(QStringLiteral(".sha512"), Qt::CaseInsensitive) ||
           assetName.endsWith(QStringLiteral(".sig"), Qt::CaseInsensitive) ||
           assetName.endsWith(QStringLiteral(".asc"), Qt::CaseInsensitive) ||
           assetName.compare(QStringLiteral("SHA256SUMS.txt"), Qt::CaseInsensitive) == 0 ||
           assetName.compare(QStringLiteral("SHA256SUMS"), Qt::CaseInsensitive) == 0;
}

}  // namespace

QList<GitHubReleaseAsset> validReleaseArtifacts(const GitHubRelease& release, const ArtifactTarget& target)
{
    QList<GitHubReleaseAsset> valid;

    const QString trimmedArtifact = target.buildArtifact.trimmed();
    qDebug() << "Selecting best asset from" << release.tag_name << "for platform" << trimmedArtifact
             << "portable:" << target.isPortable;
    if (trimmedArtifact.isEmpty()) {
        qWarning() << "Build platform is not set!";
        return valid;
    }

    const auto [platform, platform_qt_ver] = StringUtils::splitFirst(trimmedArtifact.toLower(), QStringLiteral("-qt"));
    const bool system_is_arm = target.cpuArchitecture.toLower().contains(QStringLiteral("arm64"));
    static const QRegularExpression s_qtPattern(QStringLiteral("-qt(\\d+)"));

    for (const auto& asset : release.assets) {
        if (isChecksumOrSignatureFile(asset.name)) {
            qDebug() << "Rejecting metadata/checksum file" << asset.name;
            continue;
        }
        const QString asset_name = asset.name.toLower();
        if (!target.isAppimage && asset_name.endsWith(QStringLiteral("appimage"))) {
            qDebug() << "Rejecting" << asset.name << "because it is an AppImage";
            continue;
        }
        if (target.isAppimage && !asset_name.endsWith(QStringLiteral("appimage"))) {
            qDebug() << "Rejecting" << asset.name << "because it is not an AppImage";
            continue;
        }

        const bool asset_is_arm = asset_name.contains(QStringLiteral("arm64"));
        const bool asset_is_archive = asset_name.endsWith(QStringLiteral(".zip")) || asset_name.endsWith(QStringLiteral(".tar.gz"));

        bool for_platform = !platform.isEmpty() && asset_name.contains(platform);
        if (!for_platform) {
            qDebug() << "Rejecting" << asset.name << "because platforms do not match";
        }
        const bool for_portable = asset_name.contains(QStringLiteral("portable"));
        if (for_platform && asset_name.contains(QStringLiteral("legacy")) && !platform.contains(QStringLiteral("legacy"))) {
            qDebug() << "Rejecting" << asset.name << "because platforms do not match";
            for_platform = false;
        }
        if (for_platform && (asset_is_arm != system_is_arm)) {
            qDebug() << "Rejecting" << asset.name << "because architecture does not match";
            for_platform = false;
        }
        if (for_platform && platform.contains(QStringLiteral("windows")) && !target.isPortable && asset_is_archive) {
            qDebug() << "Rejecting" << asset.name << "because it is not an installer";
            for_platform = false;
        }

        const auto qt_match = s_qtPattern.match(asset_name);
        if (for_platform && qt_match.hasMatch()) {
            if (platform_qt_ver.isEmpty() || platform_qt_ver.toInt() != qt_match.captured(1).toInt()) {
                qDebug() << "Rejecting" << asset.name << "because it is not for the correct qt version" << platform_qt_ver.toInt()
                         << "vs" << qt_match.captured(1).toInt();
                for_platform = false;
            }
        }

        if (((target.isPortable && for_portable) || (!target.isPortable && !for_portable)) && for_platform) {
            qDebug() << "Accepting" << asset.name;
            valid.append(asset);
        }
    }
    return valid;
}

GitHubReleaseAsset findChecksumAsset(const GitHubRelease& release, const GitHubReleaseAsset& targetAsset)
{
    const QString sidecarName = targetAsset.name + QStringLiteral(".sha256");
    for (const auto& candidate : release.assets) {
        if (candidate.name.compare(sidecarName, Qt::CaseInsensitive) == 0 && !candidate.browser_download_url.isEmpty()) {
            return candidate;
        }
    }
    for (const auto& candidate : release.assets) {
        if ((candidate.name.compare(QStringLiteral("SHA256SUMS.txt"), Qt::CaseInsensitive) == 0 ||
             candidate.name.compare(QStringLiteral("SHA256SUMS"), Qt::CaseInsensitive) == 0) &&
            !candidate.browser_download_url.isEmpty()) {
            return candidate;
        }
    }
    return {};
}

QString parseExpectedSha256(const QByteArray& checksumContent, const QString& assetName)
{
    const QString targetBaseName = QFileInfo(assetName).fileName();
    const QString text = QString::fromUtf8(checksumContent);
    const QStringList rawLines = text.split(QRegularExpression(QStringLiteral("\\r?\\n")), Qt::SkipEmptyParts);

    QStringList meaningfulLines;
    for (const QString& rawLine : rawLines) {
        const QString trimmed = rawLine.trimmed();
        if (!trimmed.isEmpty() && !trimmed.startsWith(QLatin1Char('#'))) {
            meaningfulLines.append(trimmed);
        }
    }

    static const QRegularExpression s_linePattern(QStringLiteral("^([0-9a-fA-F]{64})(?:\\s+\\*?(.+))?$"));
    for (const QString& line : meaningfulLines) {
        const auto match = s_linePattern.match(line);
        if (!match.hasMatch()) {
            continue;
        }
        const QString digest = match.captured(1).toLower();
        const QString listedPath = match.captured(2).trimmed();
        if (!listedPath.isEmpty()) {
            const QString listedBaseName = QFileInfo(listedPath).fileName();
            if (!targetBaseName.isEmpty() && listedBaseName.compare(targetBaseName, Qt::CaseInsensitive) == 0) {
                return digest;
            }
        } else if (meaningfulLines.size() == 1 && isValidSha256Hex(digest)) {
            return digest;
        }
    }

    return {};
}

bool verifyFileSha256(const QString& filePath, const QString& expectedHex, QString* outActualHex)
{
    const QString normalizedExpected = expectedHex.trimmed().toLower();
    if (!isValidSha256Hex(normalizedExpected)) {
        return false;
    }

#if defined(HALO_HAS_RUST_CORE)
    const QByteArray utf8Path = filePath.toUtf8();
    char hexBuf[65]{};
    if (halo_hash_file_sha256(utf8Path.constData(), hexBuf, sizeof(hexBuf)) != 0) {
        return false;
    }
    const QString actualHex = QString::fromLatin1(hexBuf);
    if (outActualHex) {
        *outActualHex = actualHex;
    }
    return actualHex == normalizedExpected;
#else
    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly)) {
        return false;
    }

    QCryptographicHash hasher(QCryptographicHash::Sha256);
    QByteArray chunk(65536, Qt::Uninitialized);
    while (!file.atEnd()) {
        const qint64 bytesRead = file.read(chunk.data(), chunk.size());
        if (bytesRead < 0) {
            return false;
        }
        if (bytesRead > 0) {
            hasher.addData(QByteArrayView(chunk.constData(), static_cast<qsizetype>(bytesRead)));
        }
    }

    const QString actualHex = QString::fromLatin1(hasher.result().toHex()).toLower();
    if (outActualHex) {
        *outActualHex = actualHex;
    }
    return actualHex == normalizedExpected;
#endif
}

}  // namespace HaloUpdater
