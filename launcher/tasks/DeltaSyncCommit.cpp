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

#include "DeltaSyncTask.h"

#if defined(LAUNCHER_APPLICATION)
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonArray>
#include <QJsonDocument>
#include <QJsonObject>
#include <QJsonParseError>
#include <QSet>

#include "BaseInstance.h"
#include "FileSystem.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "tasks/ManagedFilesIndex.h"

namespace {

bool isValidMmcPackJson(const QByteArray& bytes)
{
    QJsonParseError err{};
    const QJsonDocument doc = QJsonDocument::fromJson(bytes, &err);
    if (err.error != QJsonParseError::NoError || !doc.isObject()) {
        return false;
    }
    const QJsonObject root = doc.object();
    const QJsonValue fmtVal = root.value(QStringLiteral("formatVersion"));
    if (!fmtVal.isDouble() || fmtVal.toDouble() != 1.0) {
        return false;
    }
    const QJsonValue compsVal = root.value(QStringLiteral("components"));
    if (!compsVal.isArray()) {
        return false;
    }
    const QJsonArray components = compsVal.toArray();
    if (components.isEmpty()) {
        return false;
    }
    bool hasMinecraft = false;
    for (const QJsonValue& val : components) {
        if (!val.isObject()) {
            return false;
        }
        const QJsonObject obj = val.toObject();
        const QString uid = obj.value(QStringLiteral("uid")).toString().trimmed();
        if (uid.isEmpty()) {
            return false;
        }
        if (uid == QStringLiteral("net.minecraft") && !obj.value(QStringLiteral("version")).toString().trimmed().isEmpty()) {
            hasMinecraft = true;
        }
    }
    return hasMinecraft;
}

}  // namespace

void DeltaSyncTask::rollbackJournal(const QStringList& movedFiles,
                                    const QStringList& createdFiles,
                                    bool mmcPackBackedUp,
                                    bool mmcPackCreated)
{
    setStatus(tr("Rolling back changes..."));
    const QString gameRoot = m_instance->gameRoot();
    bool allRestored = true;

    // Files that did not exist before this update must go, otherwise old and new mod versions coexist.
    for (const QString& relPath : createdFiles) {
        const QString createdPath = FS::PathCombine(gameRoot, relPath);
        if (QFile::exists(createdPath) && !QFile::remove(createdPath)) {
            qWarning() << "Delta sync rollback could not remove new file" << createdPath;
            allRestored = false;
        }
    }

    for (const QString& relPath : movedFiles) {
        const QString backupPath = FS::PathCombine(m_backupDir, relPath);
        const QString originalPath = FS::PathCombine(gameRoot, relPath);
        if (!QFile::exists(backupPath)) {
            continue;
        }
        FS::ensureFilePathExists(originalPath);
        if (QFile::exists(originalPath) && !QFile::remove(originalPath)) {
            qWarning() << "Delta sync rollback could not replace" << originalPath;
            allRestored = false;
            continue;
        }
        if (!FS::move(backupPath, originalPath)) {
            qWarning() << "Delta sync rollback could not restore" << originalPath;
            allRestored = false;
        }
    }

    const QString targetMmcPackPath = FS::PathCombine(m_instance->instanceRoot(), QStringLiteral("mmc-pack.json"));
    const QString backupMmcPackPath = FS::PathCombine(m_backupDir, QStringLiteral(".instance_meta/mmc-pack.json"));
    if (mmcPackCreated && QFile::exists(targetMmcPackPath) && !QFile::remove(targetMmcPackPath)) {
        qWarning() << "Delta sync rollback could not remove new mmc-pack.json" << targetMmcPackPath;
        allRestored = false;
    }
    if (mmcPackBackedUp && QFile::exists(backupMmcPackPath)) {
        if (QFile::exists(targetMmcPackPath) && !QFile::remove(targetMmcPackPath)) {
            qWarning() << "Delta sync rollback could not replace mmc-pack.json" << targetMmcPackPath;
            allRestored = false;
        } else if (!FS::move(backupMmcPackPath, targetMmcPackPath)) {
            qWarning() << "Delta sync rollback could not restore mmc-pack.json" << targetMmcPackPath;
            allRestored = false;
        }
    }

    if (allRestored) {
        cleanupTemporaryDirs();
        emitFailed(tr("File locked or access denied. Delta sync rolled back. Please use full archive import."));
        return;
    }

    // Keep the backup folder: it now holds the only copy of the files that could not be put back.
    m_keepBackupDir = true;
    cleanupStagingDir();
    emitFailed(tr("File locked or access denied. Some files could not be restored; their backups are kept in:\n%1")
                   .arg(QDir::toNativeSeparators(m_backupDir)));
}

bool DeltaSyncTask::executeRollbackJournalAndCommit()
{
    const QString gameRoot = m_instance->gameRoot();

    setStatus(tr("Preparing rollback journal..."));
    const QDir existingBackup(m_backupDir);
    if (existingBackup.exists()) {
        if (!existingBackup.entryList(QDir::AllEntries | QDir::Hidden | QDir::System | QDir::NoDotAndDotDot).isEmpty()) {
            m_keepBackupDir = true;
            cleanupStagingDir();
            emitFailed(tr("A backup from an interrupted delta update already exists in:\n%1\n\nReview or move it manually before updating again.")
                           .arg(QDir::toNativeSeparators(m_backupDir)));
            return false;
        }
        FS::deletePath(m_backupDir);
    }
    if (!QDir().mkpath(m_backupDir)) {
        cleanupTemporaryDirs();
        emitFailed(tr("File locked or access denied. Delta sync rolled back. Please use full archive import."));
        return false;
    }

    QStringList movedFiles;
    for (const auto& item : m_items) {
        if (item.action == DeltaFileItem::Action::Update) {
            const QString stagedPath = FS::PathCombine(m_stagingDir, item.path);
            if (!QFile::exists(stagedPath)) {
                setStatus(tr("Missing staged file: %1").arg(item.path));
                return false;
            }
        }
    }

    const bool updateMmcPack = m_useZipPlan && m_zipPlan.hasMmcPackToUpdate;
    const QString stagedMmcPackPath = FS::PathCombine(m_stagingDir, QStringLiteral(".instance_meta/mmc-pack.json"));
    const QString backupMmcPackPath = FS::PathCombine(m_backupDir, QStringLiteral(".instance_meta/mmc-pack.json"));
    const QString targetMmcPackPath = FS::PathCombine(m_instance->instanceRoot(), QStringLiteral("mmc-pack.json"));

    if (updateMmcPack) {
        QByteArray stagedMmcBytes;
        bool opened = false;
        {
            QFile stagedMmc(stagedMmcPackPath);
            opened = stagedMmc.open(QIODevice::ReadOnly);
            if (opened) {
                stagedMmcBytes = stagedMmc.readAll();
            }
        }
        if (!opened || !isValidMmcPackJson(stagedMmcBytes)) {
            cleanupTemporaryDirs();
            emitFailed(tr("Validation failed: Archive mmc-pack.json is invalid or missing Minecraft component."));
            return false;
        }
        if (ManagedFilesIndex::hasSymlinkInRelativeChain(m_instance->instanceRoot(), QStringLiteral("mmc-pack.json"))) {
            cleanupTemporaryDirs();
            emitFailed(tr("Refusing to update mmc-pack.json through symlink path."));
            return false;
        }
    }

    QStringList createdFiles;
    for (const auto& item : m_items) {
        if (ManagedFilesIndex::hasSymlinkInRelativeChain(gameRoot, item.path)) {
            rollbackJournal(movedFiles, createdFiles);
            return false;
        }
        const QString targetPath = FS::PathCombine(gameRoot, item.path);
        if (QFile::exists(targetPath)) {
            const QString backupPath = FS::PathCombine(m_backupDir, item.path);
            FS::ensureFilePathExists(backupPath);
            if (QFile::exists(backupPath)) {
                QFile::remove(backupPath);
            }
            if (!FS::move(targetPath, backupPath)) {
                rollbackJournal(movedFiles, createdFiles);
                return false;
            }
            movedFiles.append(item.path);
        }
    }

    bool mmcPackBackedUp = false;
    if (updateMmcPack && QFile::exists(targetMmcPackPath)) {
        FS::ensureFilePathExists(backupMmcPackPath);
        if (QFile::exists(backupMmcPackPath)) {
            QFile::remove(backupMmcPackPath);
        }
        if (!FS::move(targetMmcPackPath, backupMmcPackPath)) {
            rollbackJournal(movedFiles, createdFiles);
            return false;
        }
        mmcPackBackedUp = true;
    }

    const QSet<QString> backedUpPaths(movedFiles.cbegin(), movedFiles.cend());
    const QString cleanGameRoot = QDir::cleanPath(QDir(gameRoot).absolutePath());
    setStatus(tr("Committing updates..."));
    for (const auto& item : m_items) {
        if (item.action == DeltaFileItem::Action::Update) {
            const QString stagedPath = FS::PathCombine(m_stagingDir, item.path);
            const QString targetPath = FS::PathCombine(gameRoot, item.path);
            if (!QFile::exists(stagedPath)) {
                rollbackJournal(movedFiles, createdFiles, mmcPackBackedUp, false);
                return false;
            }
            FS::ensureFilePathExists(targetPath);
            if (QFile::exists(targetPath)) {
                QFile::remove(targetPath);
            }
            if (!FS::move(stagedPath, targetPath)) {
                rollbackJournal(movedFiles, createdFiles, mmcPackBackedUp, false);
                return false;
            }
            if (!backedUpPaths.contains(item.path)) {
                createdFiles.append(item.path);
            }
        } else if (item.action == DeltaFileItem::Action::Remove) {
            const QString targetPath = FS::PathCombine(gameRoot, item.path);
            if (QFile::exists(targetPath) && !QFile::remove(targetPath)) {
                rollbackJournal(movedFiles, createdFiles, mmcPackBackedUp, false);
                return false;
            }
            QDir parentDir = QFileInfo(targetPath).dir();
            while (QDir::cleanPath(parentDir.absolutePath()) != cleanGameRoot && parentDir.exists() && parentDir.isEmpty()) {
                const QString dirName = parentDir.dirName();
                if (!parentDir.cdUp() || !parentDir.rmdir(dirName)) {
                    break;
                }
            }
        }
    }

    bool mmcPackCommitted = false;
    if (updateMmcPack) {
        if (!QFile::exists(stagedMmcPackPath) || !FS::move(stagedMmcPackPath, targetMmcPackPath)) {
            const bool maybeCreated = !mmcPackBackedUp && QFile::exists(targetMmcPackPath);
            rollbackJournal(movedFiles, createdFiles, mmcPackBackedUp, maybeCreated);
            return false;
        }
        mmcPackCommitted = true;
    }

    if (mmcPackCommitted) {
        if (auto* mcInst = dynamic_cast<MinecraftInstance*>(m_instance)) {
            if (auto* profile = mcInst->getPackProfile()) {
                // Reload before m_instance->saveNow(), which would otherwise flush stale PackProfile state over disk.
                if (!profile->reloadFromDisk(Net::Mode::Offline)) {
                    qWarning() << "Delta sync could not reload pack profile after updating mmc-pack.json";
                }
            }
        }
    }
    m_instance->setManagedPackVersionID(m_targetVersion);
    m_instance->setManagedPackVersionName(m_targetVersion);
    m_instance->saveNow();
    persistManagedIndex();

    cleanupTemporaryDirs();
    emitSucceeded();
    return true;
}

void DeltaSyncTask::persistManagedIndex()
{
    if (!m_instance) {
        return;
    }

    if (m_useZipPlan && m_zipPlan.valid) {
        ManagedFilesManifest indexManifest;
        indexManifest.version = m_targetVersion;
        indexManifest.files.reserve(m_zipPlan.allManagedEntries.size());
        for (const ZipRemoteEntry& entry : m_zipPlan.allManagedEntries) {
            ManagedFileRecord record;
            record.path = entry.normalizedPath;
            record.size = static_cast<qint64>(entry.uncompressedSize);
            record.crc32 = entry.crc32;
            indexManifest.files.append(record);
        }
        ManagedFilesIndex::save(m_instance->instanceRoot(), indexManifest);
        ManagedFilesIndex::saveLegacyModManifest(m_instance->instanceRoot(), m_instance->gameRoot(), indexManifest);
        return;
    }

    const ManagedFilesManifest scannedManifest = ManagedFilesIndex::scanGameRoot(m_instance->gameRoot(), m_targetVersion);
    ManagedFilesIndex::save(m_instance->instanceRoot(), scannedManifest);
    ManagedFilesIndex::saveLegacyModManifest(m_instance->instanceRoot(), m_instance->gameRoot(), scannedManifest);
}

void DeltaSyncTask::cleanupStagingDir()
{
    if (!m_stagingDir.isEmpty() && QDir(m_stagingDir).exists()) {
        FS::deletePath(m_stagingDir);
    }
}

void DeltaSyncTask::cleanupTemporaryDirs()
{
    cleanupStagingDir();
    if (!m_keepBackupDir && !m_backupDir.isEmpty() && QDir(m_backupDir).exists()) {
        FS::deletePath(m_backupDir);
    }
}
#endif
