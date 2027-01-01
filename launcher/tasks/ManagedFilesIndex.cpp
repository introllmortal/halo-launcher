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

#include "ManagedFilesIndex.h"

#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QFileInfo>
#include <QHash>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QRegularExpression>
#include <QSaveFile>
#include <algorithm>

#include "FileSystem.h"
#include "tasks/DeltaSyncTask.h"
#include "tasks/ZipRangeUtils.h"

namespace ManagedFilesIndex {

namespace {
constexpr const char* kIndexFileName = ".halo_managed_files.json";

QStringList parseLegacyModEntries(const QByteArray& rawBytes)
{
    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(rawBytes, &parseError);
    if (parseError.error != QJsonParseError::NoError) {
        return {};
    }

    QStringList modNames;
    auto appendFromArray = [&modNames](const QJsonArray& entriesArray) {
        for (const QJsonValue& entryValue : entriesArray) {
            if (entryValue.isObject()) {
                const QJsonObject entryObj = entryValue.toObject();
                const QString name = entryObj.contains(QStringLiteral("Name"))
                                         ? entryObj.value(QStringLiteral("Name")).toString()
                                         : entryObj.value(QStringLiteral("name")).toString();
                if (!name.isEmpty()) {
                    modNames.append(name);
                }
            } else if (entryValue.isString()) {
                const QString name = entryValue.toString();
                if (!name.isEmpty()) {
                    modNames.append(name);
                }
            }
        }
    };

    if (doc.isArray()) {
        appendFromArray(doc.array());
    } else if (doc.isObject()) {
        const QJsonObject rootObj = doc.object();
        const QJsonValue filesValue = rootObj.value(QStringLiteral("files"));
        if (filesValue.isArray()) {
            appendFromArray(filesValue.toArray());
        } else {
            for (auto it = rootObj.constBegin(); it != rootObj.constEnd(); ++it) {
                if (it.key().endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)) {
                    modNames.append(it.key());
                }
            }
        }
    }
    return modNames;
}

bool writeJsonAtomically(const QString& targetPath, const QByteArray& encodedJson)
{
    const QFileInfo targetInfo(targetPath);
    if (targetInfo.isSymLink()) {
        return false;
    }
    FS::ensureFilePathExists(targetPath);
    QSaveFile saveFile(targetPath);
    if (!saveFile.open(QIODevice::WriteOnly)) {
        return false;
    }
    if (saveFile.write(encodedJson) != encodedJson.size()) {
        saveFile.cancelWriting();
        return false;
    }
    return saveFile.commit();
}
}  // namespace

QString indexFilePath(const QString& instanceRoot)
{
    return FS::PathCombine(instanceRoot, QString::fromLatin1(kIndexFileName));
}

ManagedFilesManifest load(const QString& instanceRoot)
{
    ManagedFilesManifest manifest;
    if (instanceRoot.isEmpty()) {
        return manifest;
    }

    QFile indexFile(indexFilePath(instanceRoot));
    if (!indexFile.exists() || !indexFile.open(QIODevice::ReadOnly)) {
        return manifest;
    }

    QJsonParseError parseError{};
    const QJsonDocument doc = QJsonDocument::fromJson(indexFile.readAll(), &parseError);
    if (parseError.error != QJsonParseError::NoError || !doc.isObject()) {
        return manifest;
    }

    const QJsonObject rootObj = doc.object();
    manifest.version = rootObj.value(QStringLiteral("version")).toString();

    const QJsonArray fileArray = rootObj.value(QStringLiteral("files")).toArray();
    manifest.files.reserve(fileArray.size());
    for (const QJsonValue& itemVal : fileArray) {
        if (!itemVal.isObject()) {
            continue;
        }
        const QJsonObject fileObj = itemVal.toObject();
        const QString relPath = fileObj.value(QStringLiteral("path")).toString();
        if (relPath.isEmpty() || !DeltaSyncTask::isPathSafe(relPath)) {
            continue;
        }
        ManagedFileRecord record;
        record.path = relPath;
        record.size = fileObj.value(QStringLiteral("size")).toVariant().toLongLong();
        record.crc32 = static_cast<quint32>(fileObj.value(QStringLiteral("crc32")).toVariant().toULongLong());
        record.sha1 = fileObj.value(QStringLiteral("sha1")).toString();
        manifest.files.append(record);
    }

    return manifest;
}

ManagedFilesManifest loadLegacyModManifest(const QString& instanceRoot, const QString& gameRoot)
{
    ManagedFilesManifest manifest;
    QStringList candidates;
    if (!instanceRoot.isEmpty()) {
        candidates.append(FS::PathCombine(instanceRoot, QStringLiteral("manifest_mods.json")));
    }
    if (!gameRoot.isEmpty()) {
        candidates.append(FS::PathCombine(gameRoot, QStringLiteral("manifest_mods.json")));
    }
    if (!instanceRoot.isEmpty()) {
        candidates.append(FS::PathCombine(instanceRoot, QStringLiteral("pack_manifest.json")));
    }
    if (!gameRoot.isEmpty()) {
        candidates.append(FS::PathCombine(gameRoot, QStringLiteral("pack_manifest.json")));
    }

    QStringList parsedModNames;
    for (const QString& candidatePath : candidates) {
        QFile candidateFile(candidatePath);
        if (!candidateFile.exists() || !candidateFile.open(QIODevice::ReadOnly)) {
            continue;
        }
        parsedModNames = parseLegacyModEntries(candidateFile.readAll());
        if (!parsedModNames.isEmpty()) {
            break;
        }
    }
    if (parsedModNames.isEmpty()) {
        return manifest;
    }

    QSet<QString> seenPaths;
    for (const QString& rawName : parsedModNames) {
        const QString fileName = rawName.trimmed();
        if (fileName.isEmpty() || fileName.contains(QLatin1Char('/')) || fileName.contains(QLatin1Char('\\')) ||
            !fileName.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString relPath = QStringLiteral("mods/") + fileName;
        if (DeltaSyncTask::isPathSafe(relPath) && !seenPaths.contains(relPath)) {
            seenPaths.insert(relPath);
            ManagedFileRecord record;
            record.path = relPath;
            manifest.files.append(record);
        }
        if (!gameRoot.isEmpty()) {
            const QString disabledRel = relPath + QStringLiteral(".disabled");
            if (DeltaSyncTask::isPathSafe(disabledRel) && !seenPaths.contains(disabledRel) &&
                !hasSymlinkInRelativeChain(gameRoot, disabledRel) &&
                QFileInfo::exists(FS::PathCombine(gameRoot, disabledRel))) {
                seenPaths.insert(disabledRel);
                ManagedFileRecord disabledRecord;
                disabledRecord.path = disabledRel;
                manifest.files.append(disabledRecord);
            }
        }
    }

    return manifest;
}

bool save(const QString& instanceRoot, const ManagedFilesManifest& manifest)
{
    if (instanceRoot.isEmpty()) {
        return false;
    }

    const QString targetPath = indexFilePath(instanceRoot);

    QJsonArray fileArray;
    for (const ManagedFileRecord& record : manifest.files) {
        if (record.path.isEmpty() || !DeltaSyncTask::isPathSafe(record.path)) {
            continue;
        }
        QJsonObject fileObj;
        fileObj.insert(QStringLiteral("path"), record.path);
        fileObj.insert(QStringLiteral("size"), record.size);
        if (record.crc32 != 0) {
            fileObj.insert(QStringLiteral("crc32"), static_cast<qint64>(record.crc32));
        }
        if (!record.sha1.isEmpty()) {
            fileObj.insert(QStringLiteral("sha1"), record.sha1);
        }
        fileArray.append(fileObj);
    }

    QJsonObject rootObj;
    rootObj.insert(QStringLiteral("schema"), 1);
    rootObj.insert(QStringLiteral("version"), manifest.version);
    rootObj.insert(QStringLiteral("files"), fileArray);

    const QByteArray encoded = QJsonDocument(rootObj).toJson(QJsonDocument::Indented);
    return writeJsonAtomically(targetPath, encoded);
}

bool saveLegacyModManifest(const QString& instanceRoot, const QString& gameRoot, const ManagedFilesManifest& manifest)
{
    QList<ManagedFileRecord> modRecords;
    for (const ManagedFileRecord& record : manifest.files) {
        if (!record.path.startsWith(QStringLiteral("mods/"))) {
            continue;
        }
        const QString modFileName = record.path.mid(5);
        if (modFileName.isEmpty() || modFileName.contains(QLatin1Char('/')) ||
            !modFileName.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)) {
            continue;
        }
        modRecords.append(record);
    }

    std::sort(modRecords.begin(), modRecords.end(), [](const ManagedFileRecord& left, const ManagedFileRecord& right) {
        return left.path < right.path;
    });

    QJsonArray array;
    for (const ManagedFileRecord& record : modRecords) {
        QJsonObject entryObj;
        entryObj.insert(QStringLiteral("Name"), record.path.mid(5));
        entryObj.insert(QStringLiteral("Length"), record.size);
        array.append(entryObj);
    }

    const QByteArray encoded = QJsonDocument(array).toJson(QJsonDocument::Indented);
    bool wroteAny = true;
    if (!instanceRoot.isEmpty()) {
        wroteAny = writeJsonAtomically(FS::PathCombine(instanceRoot, QStringLiteral("manifest_mods.json")), encoded);
    }
    if (!gameRoot.isEmpty()) {
        const QString gameManifestPath = FS::PathCombine(gameRoot, QStringLiteral("manifest_mods.json"));
        if (QFileInfo::exists(gameManifestPath)) {
            wroteAny = writeJsonAtomically(gameManifestPath, encoded) && wroteAny;
        }
    }
    return wroteAny;
}

QString extractModStem(const QString& fileName)
{
    QString baseName = fileName.trimmed();
    if (baseName.endsWith(QStringLiteral(".disabled"), Qt::CaseInsensitive)) {
        baseName.chop(9);
    }
    if (baseName.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)) {
        baseName.chop(4);
    }
    while (baseName.startsWith(QLatin1Char('['))) {
        const int closeIdx = baseName.indexOf(QLatin1Char(']'));
        if (closeIdx < 0) {
            break;
        }
        baseName = baseName.mid(closeIdx + 1).trimmed();
    }

    static const QRegularExpression versionPattern(
        QStringLiteral("(?:[-_](?:(?:mc|neoforge|forge|fabric|quilt)[-_]?)?v?\\d+[\\.\\d]*|(?<=[a-z])1\\.\\d+(?:\\.\\d+)?)"),
        QRegularExpression::CaseInsensitiveOption);
    const QRegularExpressionMatch match = versionPattern.match(baseName);
    if (match.hasMatch() && match.capturedStart() > 0) {
        baseName = baseName.left(match.capturedStart());
    }

    baseName = baseName.toLower();
    while (!baseName.isEmpty() && (baseName.endsWith(QLatin1Char(' ')) || baseName.endsWith(QLatin1Char('-')) ||
                                   baseName.endsWith(QLatin1Char('_')))) {
        baseName.chop(1);
    }
    return baseName.trimmed();
}

QStringList computeStaleModStemRemovals(const QString& gameRoot, const QSet<QString>& nextPaths)
{
    if (gameRoot.isEmpty()) {
        return {};
    }

    QHash<QString, QString> incomingByStem;
    QHash<QString, int> stemCounts;
    for (const QString& relPath : nextPaths) {
        if (!relPath.startsWith(QStringLiteral("mods/"))) {
            continue;
        }
        const QString modFileName = relPath.mid(5);
        if (modFileName.isEmpty() || modFileName.contains(QLatin1Char('/')) ||
            !modFileName.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)) {
            continue;
        }
        const QString stem = extractModStem(modFileName);
        if (stem.isEmpty()) {
            continue;
        }
        stemCounts[stem] += 1;
        incomingByStem.insert(stem, modFileName);
    }
    if (incomingByStem.isEmpty()) {
        return {};
    }

    QHash<QString, QString> uniqueIncomingByStem;
    for (auto it = stemCounts.constBegin(); it != stemCounts.constEnd(); ++it) {
        if (it.value() == 1) {
            uniqueIncomingByStem.insert(it.key(), incomingByStem.value(it.key()));
        }
    }
    if (uniqueIncomingByStem.isEmpty()) {
        return {};
    }

    const QString modsDirPath = FS::PathCombine(gameRoot, QStringLiteral("mods"));
    const QDir modsDir(modsDirPath);
    if (!modsDir.exists()) {
        return {};
    }

    QStringList removals;
    const QStringList existingMods = modsDir.entryList({ QStringLiteral("*.jar"), QStringLiteral("*.jar.disabled") }, QDir::Files);
    for (const QString& localFileName : existingMods) {
        const QString relPath = QStringLiteral("mods/") + localFileName;
        if (nextPaths.contains(relPath) || !DeltaSyncTask::isPathSafe(relPath) ||
            hasSymlinkInRelativeChain(gameRoot, relPath)) {
            continue;
        }
        const QString stem = extractModStem(localFileName);
        if (stem.isEmpty()) {
            continue;
        }
        const auto matchIt = uniqueIncomingByStem.constFind(stem);
        if (matchIt == uniqueIncomingByStem.constEnd()) {
            continue;
        }
        QString pureLocalName = localFileName;
        if (pureLocalName.endsWith(QStringLiteral(".disabled"), Qt::CaseInsensitive)) {
            pureLocalName.chop(9);
        }
        if (pureLocalName.compare(matchIt.value(), Qt::CaseInsensitive) != 0) {
            removals.append(relPath);
        }
    }
    return removals;
}

QStringList computeRemovedPaths(const ManagedFilesManifest& previousManifest, const QSet<QString>& nextPaths)
{
    QStringList removals;
    for (const ManagedFileRecord& prevRecord : previousManifest.files) {
        if (prevRecord.path.isEmpty() || !DeltaSyncTask::isPathSafe(prevRecord.path)) {
            continue;
        }
        if (!nextPaths.contains(prevRecord.path)) {
            removals.append(prevRecord.path);
        }
    }
    return removals;
}

ManagedFilesManifest scanGameRoot(const QString& gameRoot, const QString& version)
{
    ManagedFilesManifest manifest;
    manifest.version = version;
    if (gameRoot.isEmpty()) {
        return manifest;
    }

    static const QStringList managedDirs = {
        QStringLiteral("mods"),
        QStringLiteral("kubejs"),
        QStringLiteral("config"),
        QStringLiteral("defaultconfigs"),
        QStringLiteral("resourcepacks"),
        QStringLiteral("shaderpacks"),
        QStringLiteral("datapacks"),
    };

    const QDir rootDir(gameRoot);
    for (const QString& subDirName : managedDirs) {
        const QString subDirPath = FS::PathCombine(gameRoot, subDirName);
        if (!QDir(subDirPath).exists()) {
            continue;
        }
        QDirIterator dirIt(subDirPath, QDir::Files | QDir::NoDotAndDotDot, QDirIterator::Subdirectories);
        while (dirIt.hasNext()) {
            const QString absPath = dirIt.next();
            const QString relPath = QDir::cleanPath(rootDir.relativeFilePath(absPath)).replace(QLatin1Char('\\'), QLatin1Char('/'));
            if (!DeltaSyncTask::isPathSafe(relPath)) {
                continue;
            }
            quint32 crcValue = 0;
            qint64 fileSize = 0;
            if (!ZipRangeUtils::computeFileCrc32(absPath, crcValue, fileSize)) {
                continue;
            }
            ManagedFileRecord record;
            record.path = relPath;
            record.size = fileSize;
            record.crc32 = crcValue;
            manifest.files.append(record);
        }
    }

    const QString dioramaCfgRel = QStringLiteral("diorama/config.json");
    const QString dioramaCfgAbs = FS::PathCombine(gameRoot, dioramaCfgRel);
    if (QFileInfo::exists(dioramaCfgAbs) && DeltaSyncTask::isPathSafe(dioramaCfgRel)) {
        quint32 crcValue = 0;
        qint64 fileSize = 0;
        if (ZipRangeUtils::computeFileCrc32(dioramaCfgAbs, crcValue, fileSize)) {
            ManagedFileRecord record;
            record.path = dioramaCfgRel;
            record.size = fileSize;
            record.crc32 = crcValue;
            manifest.files.append(record);
        }
    }
    return manifest;
}

bool hasSymlinkInRelativeChain(const QString& rootDir, const QString& relativePath)
{
    QString current = QDir(rootDir).absolutePath();
    if (QFileInfo(current).isSymLink()) {
        return true;
    }
    const QStringList parts = relativePath.split(QLatin1Char('/'), Qt::SkipEmptyParts);
    for (const QString& part : parts) {
        current = FS::PathCombine(current, part);
        if (QFileInfo(current).isSymLink()) {
            return true;
        }
    }
    return false;
}

}  // namespace ManagedFilesIndex
