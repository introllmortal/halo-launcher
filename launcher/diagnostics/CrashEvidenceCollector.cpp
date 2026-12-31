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
#include "CrashEvidenceCollector.h"

#if defined(HALO_HAS_RUST_CORE)
#include "halo_core.h"
#endif

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

#include "BaseInstance.h"
#include "FileSystem.h"
#include "diagnostics/GpuSanityChecker.h"
#include "logs/AnonymizeLog.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "settings/SettingsObject.h"

namespace {
constexpr qint64 kMaxEvidenceReadBytes = 256 * 1024;
constexpr qint64 kMaxSafeLogFileBytes = 4 * 1024 * 1024;

QString readBoundedTextFile(const QString& filePath, qint64 maxBytes)
{
    const QFileInfo info(filePath);
    if (!info.exists() || !info.isFile() || info.isSymLink() || info.size() <= 0 || info.size() > kMaxSafeLogFileBytes) {
        return {};
    }

    QFile file(filePath);
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return {};
    }

    if (info.size() <= maxBytes) {
        return QString::fromUtf8(file.readAll());
    }
    return QString::fromUtf8(file.read(maxBytes));
}

bool isWithinLaunchWindow(const QFileInfo& info, qint64 launchStartMs, qint64 nowMs)
{
    const qint64 fileTime = info.lastModified().toMSecsSinceEpoch();
    if (launchStartMs > 0 && fileTime >= launchStartMs - 10000) {
        return true;
    }
    return fileTime >= nowMs - 120000;
}

QString findRecentMatchingFile(const QStringList& folders, const QStringList& filters, qint64 launchStartMs, qint64 nowMs)
{
    QFileInfo bestInfo;
    for (const QString& folder : folders) {
        if (folder.isEmpty()) {
            continue;
        }
        const QDir dir(folder);
        if (!dir.exists()) {
            continue;
        }
        const QFileInfoList entries = dir.entryInfoList(filters, QDir::Files, QDir::Time);
        if (entries.isEmpty()) {
            continue;
        }
        const QFileInfo& candidate = entries.first();
        if (candidate.isSymLink() || !isWithinLaunchWindow(candidate, launchStartMs, nowMs)) {
            continue;
        }
        if (!bestInfo.exists() || candidate.lastModified() > bestInfo.lastModified()) {
            bestInfo = candidate;
        }
    }
    return bestInfo.exists() ? bestInfo.absoluteFilePath() : QString();
}

QString findHsErrFromConsole(const QString& consoleLog)
{
    if (consoleLog.isEmpty()) {
        return {};
    }
    static const QRegularExpression savedAsPattern(
        R"((?:saved\s+as:|#\s*)\s*([^\r\n*?"<>|]*hs_err_pid\d+\.log))",
        QRegularExpression::CaseInsensitiveOption);
    auto iter = savedAsPattern.globalMatch(consoleLog);
    QString candidatePath;
    while (iter.hasNext()) {
        const auto match = iter.next();
        const QString captured = match.captured(1).trimmed();
        if (!captured.isEmpty()) {
            candidatePath = captured;
        }
    }
    if (candidatePath.isEmpty()) {
        return {};
    }
    const QFileInfo info(candidatePath);
    if (info.exists() && info.isFile() && !info.isSymLink()) {
        return info.absoluteFilePath();
    }
    return {};
}
}  // namespace

namespace CrashEvidenceCollector {

CrashEvidence collectForLaunchFailure(BaseInstance* instance, const QString& launcherLogText, qint64 launchStartMs)
{
    CrashEvidence evidence;
    evidence.consoleLog = launcherLogText;
    if (!launcherLogText.isEmpty()) {
        evidence.consoleLines = launcherLogText.split(QLatin1Char('\n'));
    }

    const qint64 nowMs = QDateTime::currentMSecsSinceEpoch();
    if (instance) {
        const QString gameRoot = instance->gameRoot();
        const QString instRoot = instance->instanceRoot();
        const QString latestLogPath = FS::PathCombine(gameRoot, QStringLiteral("logs"), QStringLiteral("latest.log"));
        if (QFileInfo::exists(latestLogPath)) {
            evidence.primaryLogPath = latestLogPath;
        }

        if (evidence.consoleLines.size() < 3 && !evidence.primaryLogPath.isEmpty()) {
            evidence.consoleLog = readBoundedTextFile(evidence.primaryLogPath, kMaxEvidenceReadBytes);
            if (!evidence.consoleLog.isEmpty()) {
                evidence.consoleLines = evidence.consoleLog.split(QLatin1Char('\n'));
            }
        }

        const QString crashDir = FS::PathCombine(gameRoot, QStringLiteral("crash-reports"));
        const QString crashPath = findRecentMatchingFile({ crashDir }, { QStringLiteral("crash-*.txt") }, launchStartMs, nowMs);
        if (!crashPath.isEmpty()) {
            evidence.crashReportPath = crashPath;
            evidence.crashReport = readBoundedTextFile(crashPath, kMaxEvidenceReadBytes);
        }

        QString hsPath = findHsErrFromConsole(evidence.consoleLog);
        if (hsPath.isEmpty()) {
            hsPath = findRecentMatchingFile({ gameRoot, instRoot }, { QStringLiteral("hs_err_pid*.log") }, launchStartMs, nowMs);
        }
        if (!hsPath.isEmpty()) {
            evidence.hsErrPath = hsPath;
            evidence.hsErrReport = readBoundedTextFile(hsPath, kMaxEvidenceReadBytes);
        }
    }

    evidence.environmentSummary = buildEnvironmentSummary(instance);
    return evidence;
}

CrashEvidence collectFromLogFile(BaseInstance* instance, const QString& absoluteFilePath, const QString& displayedText)
{
    CrashEvidence evidence;
    QString content = displayedText;
    if (content.trimmed().isEmpty() && !absoluteFilePath.isEmpty()) {
        content = readBoundedTextFile(absoluteFilePath, kMaxSafeLogFileBytes);
    }

    const QString fileName = QFileInfo(absoluteFilePath).fileName();
    if (fileName.startsWith(QStringLiteral("hs_err_pid"), Qt::CaseInsensitive)) {
        evidence.hsErrPath = absoluteFilePath;
        evidence.hsErrReport = content;
    } else if (fileName.startsWith(QStringLiteral("crash-"), Qt::CaseInsensitive) ||
               content.trimmed().startsWith(QStringLiteral("---- Minecraft Crash Report ----"))) {
        evidence.crashReportPath = absoluteFilePath;
        evidence.crashReport = content;
    } else {
        evidence.primaryLogPath = absoluteFilePath;
        evidence.consoleLog = content;
        evidence.consoleLines = content.isEmpty() ? QStringList{} : content.split(QLatin1Char('\n'));
    }

    evidence.environmentSummary = buildEnvironmentSummary(instance);
    return evidence;
}

QString buildEnvironmentSummary(BaseInstance* instance)
{
    if (!instance) {
        return {};
    }

    QStringList parts;
    if (auto* mcInst = dynamic_cast<MinecraftInstance*>(instance)) {
        if (auto* profile = mcInst->getPackProfile()) {
            const QString mcVersion = profile->getComponentVersion(QStringLiteral("net.minecraft"));
            if (!mcVersion.isEmpty()) {
                parts.append(QStringLiteral("Minecraft: %1").arg(mcVersion));
            }
            struct LoaderEntry {
                const char* uid;
                const char* label;
            };
            static constexpr LoaderEntry kLoaders[] = {
                { "net.neoforged", "NeoForge" },
                { "net.neoforge", "NeoForge" },
                { "net.minecraftforge", "Forge" },
                { "net.fabricmc.fabric-loader", "Fabric" },
                { "org.quiltmc.quilt-loader", "Quilt" },
            };
            for (const LoaderEntry& loader : kLoaders) {
                const QString loaderVer = profile->getComponentVersion(QString::fromLatin1(loader.uid));
                if (!loaderVer.isEmpty()) {
                    parts.append(QStringLiteral("Loader: %1 %2").arg(QString::fromLatin1(loader.label), loaderVer));
                    break;
                }
            }
        }
    }

    if (auto settings = instance->settings()) {
        const bool overrideJava = settings->get(QStringLiteral("OverrideJavaLocation")).toBool();
        const QString javaPath = overrideJava ? settings->get(QStringLiteral("JavaPath")).toString() : QString();
        const QString javaLabel = javaPath.isEmpty() ? QStringLiteral("Auto") : QFileInfo(javaPath).fileName();
        parts.append(QStringLiteral("Java: %1").arg(javaLabel));

        const int maxMemMb = settings->get(QStringLiteral("MaxMemAlloc")).toInt();
        if (maxMemMb > 0) {
            parts.append(QStringLiteral("RAM: %1 MB").arg(maxMemMb));
        }
    }

    const QStringList discreteGpus = GpuSanityChecker::discreteGpuNames();
    const QStringList integratedGpus = GpuSanityChecker::integratedGpuNames();
    if (!discreteGpus.isEmpty()) {
        parts.append(QStringLiteral("GPU: %1").arg(discreteGpus.join(QStringLiteral(", "))));
    } else if (!integratedGpus.isEmpty()) {
        parts.append(QStringLiteral("GPU: %1").arg(integratedGpus.join(QStringLiteral(", "))));
    }

    const QString packName = instance->getManagedPackName();
    QString packVersion = instance->getManagedPackVersionName();
    if (packVersion.isEmpty()) {
        packVersion = instance->getManagedPackVersionID();
    }
    if (!packName.isEmpty() || !packVersion.isEmpty()) {
        QString packLabel = !packName.isEmpty() ? packName : instance->name();
        if (!packVersion.isEmpty()) {
            packLabel += QStringLiteral(" (%1)").arg(packVersion);
        }
        parts.append(QStringLiteral("Pack: %1").arg(packLabel));
    }

    QString summary = parts.join(QStringLiteral(" | "));
    anonymizeLog(summary);
    return summary;
}

QString extractCrashZone(const QString& consoleLog)
{
    if (consoleLog.isEmpty()) {
        return {};
    }

#if defined(HALO_HAS_RUST_CORE)
    const QByteArray utf8 = consoleLog.toUtf8();
    const size_t offset = halo_find_crash_zone_offset(reinterpret_cast<const uint8_t*>(utf8.constData()), static_cast<size_t>(utf8.size()));
    if (offset == 0) {
        return consoleLog;
    }
    if (offset >= static_cast<size_t>(utf8.size())) {
        return {};
    }
    return QString::fromUtf8(utf8.constData() + offset, static_cast<qsizetype>(utf8.size() - offset));
#else
    const QStringList lines = consoleLog.split(QLatin1Char('\n'));
    const qsizetype totalLines = lines.size();
    if (totalLines <= 400) {
        return consoleLog;
    }

    const qsizetype searchFloor = std::max<qsizetype>(0, totalLines - 800);
    qsizetype markerIndex = -1;
    for (qsizetype idx = totalLines - 1; idx >= searchFloor; --idx) {
        const QString& line = lines.at(idx);
        if (line.contains(QStringLiteral("---- Minecraft Crash Report ----")) ||
            line.contains(QStringLiteral("# A fatal error has been detected")) ||
            line.contains(QStringLiteral("Exception in thread ")) ||
            line.contains(QStringLiteral("Fatal error"), Qt::CaseInsensitive)) {
            markerIndex = idx;
            break;
        }
    }

    qsizetype startIndex = totalLines - 400;
    if (markerIndex != -1) {
        startIndex = std::max<qsizetype>(searchFloor, markerIndex - 20);
        if (totalLines - startIndex > 500) {
            startIndex = totalLines - 500;
        }
    }

    return lines.mid(startIndex).join(QLatin1Char('\n'));
#endif
}

}  // namespace CrashEvidenceCollector
