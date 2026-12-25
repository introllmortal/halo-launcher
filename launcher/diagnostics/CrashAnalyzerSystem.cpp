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
#include "CrashAnalyzer.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QRegularExpression>

#include "BaseInstance.h"
#include "FileSystem.h"

namespace {
QString crashSysTr(const char* text)
{
    return QCoreApplication::translate("CrashAnalyzer", text);
}

QString extractArchiveFilename(const QString& snippet)
{
    static const QRegularExpression archivePattern(
        R"((?:[\\/\s'"(\[]|^)([^\r\n\\/:*?"<>|\s'"(\[]+\.(?:jar|zip))(?=$|[\s'"\)\],:;]))",
        QRegularExpression::CaseInsensitiveOption);
    auto iter = archivePattern.globalMatch(snippet);
    QString archiveName;
    while (iter.hasNext()) {
        const auto match = iter.next();
        const QString candidate = match.captured(1).trimmed();
        if (candidate.compare(QLatin1String("java.util.zip"), Qt::CaseInsensitive) != 0) {
            archiveName = candidate;
        }
    }
    if (archiveName.isEmpty()) {
        static const QRegularExpression quotedArchivePattern(
            R"(['"]([^\r\n\\/:*?"<>|]+\.(?:jar|zip))['"])",
            QRegularExpression::CaseInsensitiveOption);
        const auto quotedMatch = quotedArchivePattern.match(snippet);
        if (quotedMatch.hasMatch()) {
            archiveName = QFileInfo(quotedMatch.captured(1).trimmed()).fileName();
        }
    }
    return archiveName;
}

QString resolvePackAssetPath(BaseInstance* instance, const QString& fileName)
{
    if (!instance || fileName.isEmpty()) {
        return {};
    }
    const QString gameRoot = instance->gameRoot();
    const QString instRoot = instance->instanceRoot();
    const QStringList candidates = {
        FS::PathCombine(gameRoot, QStringLiteral("mods"), fileName),
        FS::PathCombine(instRoot, QStringLiteral(".minecraft/mods"), fileName),
        FS::PathCombine(gameRoot, QStringLiteral("resourcepacks"), fileName),
        FS::PathCombine(gameRoot, QStringLiteral("shaderpacks"), fileName),
    };
    for (const QString& candidate : candidates) {
        if (QFileInfo::exists(candidate)) {
            return candidate;
        }
    }
    return {};
}
}  // namespace

DiagnosisResult CrashAnalyzer::detectCorruptedArchive(const QString& fullText, BaseInstance* instance)
{
    DiagnosisResult diagnosis;
    static const QRegularExpression zipErrorPattern(
        R"([^\r\n]*(?:java\.util\.zip\.ZipException|ZipError|Invalid\s+CEN\s+header|error\s+in\s+opening\s+zip\s+file|zip\s+END\s+header\s+not\s+found|Unexpected\s+end\s+of\s+ZLIB\s+input\s+stream|EOFException[^\r\n]*(?:zip|jar))[^\r\n]*(?:[\r\n]+[^\r\n]*)?)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = zipErrorPattern.match(fullText);
    if (!match.hasMatch()) {
        return diagnosis;
    }

    const QString matchedBlock = match.captured(0);
    const QString archiveName = extractArchiveFilename(matchedBlock);
    QString archivePath = resolvePackAssetPath(instance, archiveName);
    if (archivePath.isEmpty() && !archiveName.isEmpty()) {
        archivePath = findModPathByName(instance, archiveName);
    }

    diagnosis.category = CrashCategory::CorruptedArchive;
    diagnosis.offendingModPath = archivePath;
    diagnosis.offendingModName = !archivePath.isEmpty() ? QFileInfo(archivePath).fileName() : archiveName;
    diagnosis.fixAction = !archivePath.isEmpty() ? RecommendedFix::DisableMod : RecommendedFix::None;

    const QString label = diagnosis.offendingModName.isEmpty()
                              ? crashSysTr("Corrupted .jar or .zip archive")
                              : diagnosis.offendingModName;
    diagnosis.title = crashSysTr("Corrupted Mod or Archive File");
    diagnosis.sourceSummary = crashSysTr("Archive file: %1").arg(label);
    diagnosis.whySummary = crashSysTr(
        "The .jar or .zip archive is incomplete or damaged (for example from an interrupted download or disk issue), so Java could not read it.");
    diagnosis.description = crashSysTr("Failed to read archive '%1' due to ZIP corruption.").arg(label);
    diagnosis.solutionText = crashSysTr(
        "Re-download '%1' or run a modpack update/repair so the damaged archive is replaced with a complete copy.")
                                 .arg(label);
    diagnosis.technicalDetails = matchedBlock.trimmed();
    return diagnosis;
}

DiagnosisResult CrashAnalyzer::detectFileSystemError(const QString& fullText, BaseInstance* instance)
{
    DiagnosisResult diagnosis;
    static const QRegularExpression fsPattern(
        R"([^\r\n]*(?:(No\s+space\s+left\s+on\s+device|There\s+is\s+not\s+enough\s+space\s+on\s+the\s+disk)|(java\.nio\.file\.AccessDeniedException|AccessDeniedException|FileSystemException|The\s+process\s+cannot\s+access\s+the\s+file\s+because\s+it\s+is\s+being\s+used\s+by\s+another\s+process))[^\r\n]*)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = fsPattern.match(fullText);
    if (!match.hasMatch()) {
        return diagnosis;
    }

    const QString matchedLine = match.captured(0).trimmed();
    const bool isOutOfSpace = !match.captured(1).isEmpty();

    static const QRegularExpression pathPattern(
        R"((?:AccessDeniedException:\s*|FileSystemException:\s*|file\s+['"]?)([A-Za-z]:[\\/][^\r\n'"]+|/[^\r\n'"]+))",
        QRegularExpression::CaseInsensitiveOption);
    const auto pathMatch = pathPattern.match(matchedLine);
    QString rawPath = pathMatch.hasMatch() ? pathMatch.captured(1).trimmed() : QString();
    const int arrowIdx = rawPath.indexOf(QStringLiteral("->"));
    if (arrowIdx > 0) {
        rawPath = rawPath.left(arrowIdx).trimmed();
    }
    const int tailColonIdx = rawPath.indexOf(QStringLiteral(": "), 3);
    if (tailColonIdx > 0) {
        rawPath = rawPath.left(tailColonIdx).trimmed();
    }

    if (!rawPath.isEmpty()) {
        const QFileInfo pathInfo(rawPath);
        if (pathInfo.exists() && pathInfo.isFile()) {
            if (rawPath.endsWith(QStringLiteral(".jar"), Qt::CaseInsensitive)) {
                diagnosis.offendingModPath = pathInfo.absoluteFilePath();
                diagnosis.offendingModName = pathInfo.fileName();
            } else {
                diagnosis.offendingConfigPath = pathInfo.absoluteFilePath();
            }
        }
    }
    if (diagnosis.offendingModPath.isEmpty() && diagnosis.offendingConfigPath.isEmpty() && instance && !rawPath.isEmpty()) {
        const QString fileOnly = QFileInfo(rawPath).fileName();
        const QString resolved = findModPathByName(instance, fileOnly);
        if (!resolved.isEmpty()) {
            diagnosis.offendingModPath = resolved;
            diagnosis.offendingModName = QFileInfo(resolved).fileName();
        }
    }

    diagnosis.category = CrashCategory::FileSystemError;
    diagnosis.fixAction = RecommendedFix::None;
    if (isOutOfSpace) {
        diagnosis.title = crashSysTr("Insufficient Disk Space");
        diagnosis.sourceSummary = rawPath.isEmpty()
                                      ? crashSysTr("Storage drive (disk full)")
                                      : crashSysTr("Storage drive (%1)").arg(QFileInfo(rawPath).fileName());
        diagnosis.whySummary = crashSysTr("There is not enough free space on the drive for Minecraft or mods to write world, log, or cache files.");
        diagnosis.description = crashSysTr("Minecraft stopped because the disk ran out of free space.");
        diagnosis.solutionText = crashSysTr("Free up disk space on the drive where the instance is stored, then launch the game again.");
    } else {
        diagnosis.title = crashSysTr("File Access Denied or Locked");
        diagnosis.sourceSummary = rawPath.isEmpty()
                                      ? crashSysTr("File system / antivirus or process lock")
                                      : crashSysTr("Locked or protected path: %1").arg(rawPath);
        diagnosis.whySummary = crashSysTr(
            "Windows or another program (antivirus, OneDrive sync, or a leftover Java process) blocked Minecraft from reading or writing a file.");
        diagnosis.description = crashSysTr("Minecraft could not access a required file or folder.");
        diagnosis.solutionText = crashSysTr(
            "Close any stuck Java processes, pause cloud sync (OneDrive) or add the launcher/instance folder to antivirus exclusions, and try again.");
    }
    diagnosis.technicalDetails = matchedLine;
    return diagnosis;
}

DiagnosisResult CrashAnalyzer::detectWorldTickError(const QString& fullText, const QString& crashReport, BaseInstance* instance)
{
    DiagnosisResult diagnosis;
    const QString& sourceText = !crashReport.isEmpty() ? crashReport : fullText;

    static const QRegularExpression descPattern(
        R"(^\s*Description:\s*((?:Ticking\s+(?:entity|block\s+entity|world|player)|Exception\s+ticking\s+world)[^\r\n]*))",
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    auto descMatch = descPattern.match(sourceText);
    if (!descMatch.hasMatch() && !crashReport.isEmpty()) {
        descMatch = descPattern.match(fullText);
    }
    if (!descMatch.hasMatch()) {
        return diagnosis;
    }

    const QString stageDesc = descMatch.captured(1).trimmed();

    static const QRegularExpression sectionPattern(
        R"(--\s*(?:Entity|Block\s+entity)\s+being\s+ticked\s*--([\s\S]{0,1600}?)(?:\r?\n\s*--|\r?\nStacktrace:|$))",
        QRegularExpression::CaseInsensitiveOption);
    QRegularExpressionMatch sectionMatch = sectionPattern.match(sourceText);
    if (!sectionMatch.hasMatch() && !crashReport.isEmpty()) {
        sectionMatch = sectionPattern.match(fullText);
    }
    const QString sectionBody = sectionMatch.hasMatch() ? sectionMatch.captured(1) : QString();

    static const QRegularExpression namePattern(
        R"(^\s*(?:Entity\s+Type|Name):\s*([^\r\n]+))",
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression locPattern(
        R"(^\s*(?:Exact\s+location|Block\s+location):\s*([^\r\n]+))",
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);
    static const QRegularExpression dimPattern(
        R"(^\s*(?:Dimension|World|Level\s+name):\s*([^\r\n]+))",
        QRegularExpression::MultilineOption | QRegularExpression::CaseInsensitiveOption);

    const auto nameMatch = namePattern.match(sectionBody);
    const auto locMatch = locPattern.match(sectionBody);
    const auto dimMatch = dimPattern.match(sectionBody);

    const QString entityOrBlock = nameMatch.hasMatch() ? nameMatch.captured(1).trimmed() : QString();
    const QString location = locMatch.hasMatch() ? locMatch.captured(1).trimmed() : QString();
    const QString dimension = dimMatch.hasMatch() ? dimMatch.captured(1).trimmed() : QString();

    if (!entityOrBlock.isEmpty()) {
        const int colonPos = entityOrBlock.indexOf(QLatin1Char(':'));
        if (colonPos > 0) {
            const QString modNs = entityOrBlock.left(colonPos).trimmed();
            if (modNs.compare(QLatin1String("minecraft"), Qt::CaseInsensitive) != 0) {
                const QString modPath = findModPathByName(instance, modNs);
                if (!modPath.isEmpty()) {
                    diagnosis.offendingModPath = modPath;
                    diagnosis.offendingModName = QFileInfo(modPath).fileName();
                } else {
                    diagnosis.offendingModName = modNs;
                }
            }
        }
    }
    if (diagnosis.offendingModName.isEmpty()) {
        const QString stackMod = extractModIdentifierFromStackTrace(sourceText);
        if (!stackMod.isEmpty()) {
            const QString modPath = findModPathByName(instance, stackMod);
            diagnosis.offendingModPath = modPath;
            diagnosis.offendingModName = !modPath.isEmpty() ? QFileInfo(modPath).fileName() : stackMod;
        }
    }

    diagnosis.category = CrashCategory::WorldTickError;
    diagnosis.fixAction = RecommendedFix::UploadLog;
    diagnosis.title = crashSysTr("World Simulation Crash (Ticking Error)");

    if (!entityOrBlock.isEmpty() && !location.isEmpty()) {
        diagnosis.sourceSummary = crashSysTr("World simulation (%1: %2 at %3)").arg(stageDesc, entityOrBlock, location);
    } else if (!entityOrBlock.isEmpty()) {
        diagnosis.sourceSummary = crashSysTr("World simulation (%1: %2)").arg(stageDesc, entityOrBlock);
    } else {
        diagnosis.sourceSummary = crashSysTr("World simulation stage: %1").arg(stageDesc);
    }

    diagnosis.whySummary = crashSysTr("An entity or block in the loaded world caused an error during a game tick (%1).").arg(stageDesc);
    diagnosis.description = crashSysTr("The game crashed while updating an entity or block in the world.");
    diagnosis.solutionText = crashSysTr(
        "Check Technical Details for the entity/block name and coordinates, restore a recent world backup if the crash repeats on load, "
        "or check the mod responsible for that entity/block.");
    diagnosis.actionButtonText = crashSysTr("Upload Log to mclo.gs");

    QStringList techLines;
    techLines.append(QStringLiteral("Description: %1").arg(stageDesc));
    if (!entityOrBlock.isEmpty()) {
        techLines.append(QStringLiteral("Entity / Block: %1").arg(entityOrBlock));
    }
    if (!location.isEmpty()) {
        techLines.append(QStringLiteral("Location: %1").arg(location));
    }
    if (!dimension.isEmpty()) {
        techLines.append(QStringLiteral("Dimension: %1").arg(dimension));
    }
    diagnosis.technicalDetails = techLines.join(QLatin1Char('\n'));
    return diagnosis;
}
