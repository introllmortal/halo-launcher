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
#include <QSet>

#include "BaseInstance.h"
#include "FileSystem.h"
#include "tasks/ManagedFilesIndex.h"

void DeltaSyncTask::rollbackJournal(const QStringList& movedFiles, const QStringList& createdFiles)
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

    const QSet<QString> backedUpPaths(movedFiles.cbegin(), movedFiles.cend());
    const QString cleanGameRoot = QDir::cleanPath(QDir(gameRoot).absolutePath());
    setStatus(tr("Committing updates..."));
    for (const auto& item : m_items) {
        if (item.action == DeltaFileItem::Action::Update) {
            const QString stagedPath = FS::PathCombine(m_stagingDir, item.path);
            const QString targetPath = FS::PathCombine(gameRoot, item.path);
            if (!QFile::exists(stagedPath)) {
                rollbackJournal(movedFiles, createdFiles);
                return false;
            }
            FS::ensureFilePathExists(targetPath);
            if (QFile::exists(targetPath)) {
                QFile::remove(targetPath);
            }
            if (!FS::move(stagedPath, targetPath)) {
                rollbackJournal(movedFiles, createdFiles);
                return false;
            }
            if (!backedUpPaths.contains(item.path)) {
                createdFiles.append(item.path);
            }
        } else if (item.action == DeltaFileItem::Action::Remove) {
            const QString targetPath = FS::PathCombine(gameRoot, item.path);
            if (QFile::exists(targetPath) && !QFile::remove(targetPath)) {
                rollbackJournal(movedFiles, createdFiles);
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
