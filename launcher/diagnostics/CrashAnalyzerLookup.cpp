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
#include <algorithm>

#include "BaseInstance.h"
#include "FileSystem.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/mod/Mod.h"
#include "minecraft/mod/ModFolderModel.h"

namespace {
QString crashTr(const char* text)
{
    return QCoreApplication::translate("CrashAnalyzer", text);
}

QString extractCrashReportDescription(const QString& text)
{
    static const QRegularExpression descPattern(R"(^\s*Description:\s*([^\r\n]+))", QRegularExpression::MultilineOption);
    const auto match = descPattern.match(text);
    return match.hasMatch() ? match.captured(1).trimmed() : QString();
}

bool isIgnoredFrameworkClass(const QString& fullClass)
{
    static const char* kIgnoredPrefixes[] = {
        "java.",
        "javax.",
        "sun.",
        "jdk.",
        "net.minecraft.",
        "com.mojang.",
        "org.spongepowered.asm.",
        "cpw.mods.",
        "net.neoforged.",
        "net.minecraftforge.",
        "net.fabricmc.",
        "org.quiltmc.",
        "org.lwjgl.",
        "io.netty.",
        "org.apache.",
        "org.slf4j.",
        "com.google.",
        "it.unimi.dsi.",
        "org.joml.",
        "io.github.llamalad7.mixinextras.",
        "com.llamalad7.",
        "com.electronwill.nightconfig.",
        "kotlin.",
        "scala.",
    };
    for (const char* prefix : kIgnoredPrefixes) {
        if (fullClass.startsWith(QLatin1String(prefix))) {
            return true;
        }
    }
    return false;
}
}  // namespace

QString CrashAnalyzer::extractRelevantTechnicalExcerpt(const QString& primaryText, const QString& fallbackText, int maxLines)
{
    const QString& sourceText = !primaryText.trimmed().isEmpty() ? primaryText : fallbackText;
    if (sourceText.trimmed().isEmpty() || maxLines <= 0) {
        return {};
    }

    const QStringList lines = sourceText.split(QLatin1Char('\n'));
    const qsizetype total = lines.size();

    qsizetype anchor = -1;
    for (qsizetype i = 0; i < total; ++i) {
        if (lines.at(i).contains(QStringLiteral("# Problematic frame:"), Qt::CaseInsensitive)) {
            anchor = std::max<qsizetype>(0, i - 2);
            break;
        }
    }
    if (anchor == -1) {
        for (qsizetype i = 0; i < total; ++i) {
            if (lines.at(i).contains(QStringLiteral("-- Entity being ticked --"), Qt::CaseInsensitive) ||
                lines.at(i).contains(QStringLiteral("-- Block entity being ticked --"), Qt::CaseInsensitive)) {
                anchor = i;
                break;
            }
        }
    }
    if (anchor == -1) {
        for (qsizetype i = total - 1; i >= 0; --i) {
            if (lines.at(i).contains(QStringLiteral("Caused by:"), Qt::CaseInsensitive)) {
                anchor = std::max<qsizetype>(0, i - 1);
                break;
            }
        }
    }
    if (anchor == -1) {
        for (qsizetype i = 0; i < total; ++i) {
            if (lines.at(i).contains(QStringLiteral("Description:"), Qt::CaseInsensitive) ||
                lines.at(i).contains(QStringLiteral("Exception in thread "), Qt::CaseInsensitive)) {
                anchor = i;
                break;
            }
        }
    }

    QStringList slice;
    if (anchor != -1) {
        const qsizetype count = std::min<qsizetype>(maxLines, total - anchor);
        slice = lines.mid(anchor, count);
    } else {
        const qsizetype startIdx = std::max<qsizetype>(0, total - maxLines);
        slice = lines.mid(startIdx);
    }

    while (!slice.isEmpty() && slice.last().trimmed().isEmpty()) {
        slice.removeLast();
    }
    return slice.join(QLatin1Char('\n'));
}

DiagnosisResult CrashAnalyzer::createFallbackDiagnosis(const QString& fullText, const QString& crashReport, int exitCode)
{
    DiagnosisResult diagnosis;
    diagnosis.category = CrashCategory::Unknown;
    diagnosis.confidence = DiagnosisConfidence::Low;
    diagnosis.fixAction = RecommendedFix::UploadLog;

    QString rootCause;
    int lastCausedByIdx = -1;
    int searchPos = 0;
    while ((searchPos = fullText.indexOf(QStringLiteral("Caused by:"), searchPos, Qt::CaseInsensitive)) != -1) {
        lastCausedByIdx = searchPos;
        searchPos += 10;
    }
    if (lastCausedByIdx != -1) {
        int endOfLine = fullText.indexOf(QLatin1Char('\n'), lastCausedByIdx);
        if (endOfLine == -1) {
            endOfLine = fullText.length();
        }
        rootCause = fullText.mid(lastCausedByIdx, endOfLine - lastCausedByIdx).trimmed();
    }

    const QString reportDesc = extractCrashReportDescription(!crashReport.isEmpty() ? crashReport : fullText);
    const QString stackMod = extractModIdentifierFromStackTrace(!crashReport.isEmpty() ? crashReport : fullText);

    const bool isBinaryCompat = fullText.contains(QStringLiteral("NoSuchMethodError"), Qt::CaseInsensitive) ||
                                fullText.contains(QStringLiteral("NoClassDefFoundError"), Qt::CaseInsensitive) ||
                                fullText.contains(QStringLiteral("AbstractMethodError"), Qt::CaseInsensitive) ||
                                fullText.contains(QStringLiteral("IncompatibleClassChangeError"), Qt::CaseInsensitive);
    const bool isTickingCrash = reportDesc.contains(QStringLiteral("Ticking entity"), Qt::CaseInsensitive) ||
                                reportDesc.contains(QStringLiteral("Ticking block entity"), Qt::CaseInsensitive) ||
                                reportDesc.contains(QStringLiteral("Ticking world"), Qt::CaseInsensitive);
    const bool isNativeStackOverrun = (exitCode == -1073740791);

    if (isNativeStackOverrun && !isBinaryCompat && !isTickingCrash && rootCause.isEmpty()) {
        diagnosis.title = crashTr("Native Crash (0xC0000409)");
        diagnosis.sourceSummary = crashTr("Graphics driver, overlay, or native library crash (exit code %1)").arg(exitCode);
        diagnosis.whySummary = crashTr(
            "Windows closed the game with STATUS_STACK_BUFFER_OVERRUN (0xC0000409). This is usually caused by a graphics driver issue, "
            "an overlay (Discord, MSI Afterburner, RivaTuner), or a native library, not out-of-memory.");
        diagnosis.solutionText = crashTr(
            "Update or reinstall your GPU driver, disable overlays (Discord, MSI Afterburner, GeForce Experience), and inspect Technical "
            "Details or share the log via mclo.gs.");
    } else {
        diagnosis.title = crashTr("Unexpected Game Crash");
        if (!stackMod.isEmpty()) {
            diagnosis.sourceSummary = crashTr("Suspected component from stack trace: %1 (exit code %2)").arg(stackMod).arg(exitCode);
        } else if (!reportDesc.isEmpty()) {
            diagnosis.sourceSummary = crashTr("Crash stage: %1 (exit code %2)").arg(reportDesc).arg(exitCode);
        } else {
            diagnosis.sourceSummary = crashTr("Exact source could not be isolated automatically (exit code %1)").arg(exitCode);
        }

        if (isBinaryCompat) {
            diagnosis.whySummary =
                crashTr("A mod called a method or class that does not exist in the installed version of Minecraft, loader, or a library mod.");
            diagnosis.solutionText = crashTr(
                "Check that recently added or updated mods match your exact Minecraft and mod loader version, and inspect Technical "
                "Details for the missing class/method.");
        } else if (isTickingCrash) {
            diagnosis.whySummary = crashTr("An entity or block in the loaded world caused an error during a game tick (%1).").arg(reportDesc);
            diagnosis.solutionText = crashTr(
                "Check Technical Details for the coordinates or entity name, try loading a world backup, or check recently updated "
                "world/mob mods.");
        } else if (!rootCause.isEmpty()) {
            diagnosis.whySummary = crashTr("The deepest error reported in the log was: %1").arg(rootCause);
            diagnosis.solutionText = crashTr(
                "Inspect Technical Details, check recently changed mods or configs, or share the full log via mclo.gs to ask for help.");
        } else {
            diagnosis.whySummary = crashTr("The game process stopped unexpectedly without a recognized error signature in the log.");
            diagnosis.solutionText =
                crashTr("Check the full log in the instance folder (logs/latest.log or crash-reports/) or share it via mclo.gs.");
        }
    }

    diagnosis.description = !rootCause.isEmpty()
                                ? crashTr("Minecraft closed unexpectedly (exit code %1).").arg(exitCode)
                                : crashTr("Minecraft terminated unexpectedly with exit code %1.").arg(exitCode);
    diagnosis.actionButtonText = crashTr("Upload Log to mclo.gs");

    QStringList details;
    if (!reportDesc.isEmpty()) {
        details.append(QStringLiteral("Description: ") + reportDesc);
    }
    if (!rootCause.isEmpty()) {
        details.append(rootCause);
    }
    const QString excerpt = extractRelevantTechnicalExcerpt(!crashReport.isEmpty() ? crashReport : fullText, fullText, 18);
    if (!excerpt.isEmpty()) {
        details.append(excerpt);
    } else if (details.isEmpty()) {
        details.append(QStringLiteral("Process exited with code %1").arg(exitCode));
    }
    diagnosis.technicalDetails = details.join(QLatin1Char('\n'));
    return diagnosis;
}

QString CrashAnalyzer::extractModIdentifierFromStackTrace(const QString& fullText)
{
    int startPos = fullText.indexOf(QStringLiteral("---- Minecraft Crash Report ----"));
    if (startPos == -1) {
        startPos = fullText.lastIndexOf(QStringLiteral("Caused by:"));
    }
    if (startPos == -1) {
        startPos = fullText.indexOf(QStringLiteral("Exception in thread "));
    }
    if (startPos == -1) {
        startPos = 0;
    }

    const QString textSlice = fullText.mid(startPos, 6000);
    static const QRegularExpression stackFramePattern(
        R"(\tat\s+(?:(?:[a-zA-Z0-9_\-]+/)?([a-zA-Z0-9_\-]+)@[^/]+/|(?:[a-zA-Z0-9_\-]+/)+)?([a-zA-Z0-9_.]+)\.([a-zA-Z0-9_<>$]+)\([^\)]*\)(?:\s*~\[([^%!#\]\s]+\.jar))?)",
        QRegularExpression::CaseInsensitiveOption);
    auto iter = stackFramePattern.globalMatch(textSlice);

    while (iter.hasNext()) {
        const auto match = iter.next();
        const QString modId = match.captured(1);
        const QString fullClass = match.captured(2);
        const QString jarName = match.captured(4);

        if (isIgnoredFrameworkClass(fullClass)) {
            continue;
        }

        if (!jarName.isEmpty() && !jarName.startsWith(QLatin1String("client-")) && !jarName.startsWith(QLatin1String("server-")) &&
            !jarName.startsWith(QLatin1String("neoforge-")) && !jarName.startsWith(QLatin1String("forge-"))) {
            return jarName;
        }
        if (!modId.isEmpty() && modId != QLatin1String("minecraft") && modId != QLatin1String("neoforge") &&
            modId != QLatin1String("forge")) {
            return modId;
        }

        const QStringList parts = fullClass.split(QLatin1Char('.'));
        if (parts.size() >= 3) {
            if (parts.size() >= 4 && parts[0] == QLatin1String("dev") && parts[2] == QLatin1String("mods")) {
                return parts[3];
            }
            if (parts[0] == QLatin1String("com") || parts[0] == QLatin1String("org") || parts[0] == QLatin1String("net") ||
                parts[0] == QLatin1String("io")) {
                return parts[2];
            }
            return parts.value(parts.size() - 2);
        }
    }

    return {};
}

QString CrashAnalyzer::findModPathByName(BaseInstance* instance, const QString& nameOrModId)
{
    if (!instance || nameOrModId.isEmpty()) {
        return {};
    }

    QString cleanQuery = nameOrModId;
    if (cleanQuery.startsWith(QLatin1String("mixins."), Qt::CaseInsensitive)) {
        cleanQuery = cleanQuery.mid(7);
    } else if (cleanQuery.startsWith(QLatin1String("mixin."), Qt::CaseInsensitive)) {
        cleanQuery = cleanQuery.mid(6);
    }
    const int mixinIdx = cleanQuery.indexOf(QLatin1String(".mixin"), 0, Qt::CaseInsensitive);
    if (mixinIdx > 0) {
        cleanQuery = cleanQuery.left(mixinIdx).trimmed();
    }
    if (cleanQuery.endsWith(QLatin1String(".json"), Qt::CaseInsensitive)) {
        cleanQuery.chop(5);
    }
    const int colonIdx = cleanQuery.indexOf(QLatin1Char(':'));
    if (colonIdx > 0) {
        cleanQuery = cleanQuery.left(colonIdx).trimmed();
    }
    const int parenIdx = cleanQuery.indexOf(QLatin1Char('('));
    if (parenIdx > 0) {
        cleanQuery = cleanQuery.left(parenIdx).trimmed();
    }
    cleanQuery.remove(QLatin1Char(':')).remove(QLatin1Char('\'')).remove(QLatin1Char('"')).remove(QLatin1Char('`'));
    cleanQuery = cleanQuery.trimmed();
    if (cleanQuery.isEmpty()) {
        return {};
    }

    if (auto* mcInst = dynamic_cast<MinecraftInstance*>(instance)) {
        if (auto* modList = mcInst->loaderModList()) {
            for (auto* mod : modList->allMods()) {
                if (!mod) {
                    continue;
                }
                if (mod->mod_id().compare(cleanQuery, Qt::CaseInsensitive) == 0 ||
                    mod->name().compare(cleanQuery, Qt::CaseInsensitive) == 0 ||
                    mod->fileinfo().fileName().compare(cleanQuery, Qt::CaseInsensitive) == 0) {
                    return mod->fileinfo().absoluteFilePath();
                }
            }
        }
    }

    const QStringList searchFolders = {
        FS::PathCombine(instance->gameRoot(), QStringLiteral("mods")),
        FS::PathCombine(instance->instanceRoot(), QStringLiteral(".minecraft/mods")),
        FS::PathCombine(instance->instanceRoot(), QStringLiteral("mods")),
    };

    for (const auto& folder : searchFolders) {
        QDir dir(folder);
        if (!dir.exists()) {
            continue;
        }
        const QStringList files = dir.entryList({ QStringLiteral("*.jar"), QStringLiteral("*.jar.disabled") }, QDir::Files);

        for (const auto& file : files) {
            if (file.compare(cleanQuery, Qt::CaseInsensitive) == 0) {
                return dir.absoluteFilePath(file);
            }
            QString base = file;
            if (base.endsWith(QLatin1String(".disabled"))) {
                base.chop(9);
            }
            if (base.endsWith(QLatin1String(".jar"))) {
                base.chop(4);
            }
            if (base.compare(cleanQuery, Qt::CaseInsensitive) == 0) {
                return dir.absoluteFilePath(file);
            }
        }
        for (const auto& file : files) {
            if (file.startsWith(cleanQuery + QLatin1Char('-'), Qt::CaseInsensitive) ||
                file.startsWith(cleanQuery + QLatin1Char('_'), Qt::CaseInsensitive)) {
                return dir.absoluteFilePath(file);
            }
        }
        if (cleanQuery.length() >= 3) {
            for (const auto& file : files) {
                if (file.contains(cleanQuery, Qt::CaseInsensitive)) {
                    return dir.absoluteFilePath(file);
                }
            }
        }
        QString cleanQ = cleanQuery;
        cleanQ.remove(QLatin1Char('-')).remove(QLatin1Char('_')).remove(QLatin1Char('.')).remove(QLatin1Char(' '));
        if (cleanQ.length() >= 3) {
            for (const auto& file : files) {
                QString cleanF = file;
                cleanF.remove(QLatin1Char('-')).remove(QLatin1Char('_')).remove(QLatin1Char('.')).remove(QLatin1Char(' '));
                if (cleanF.contains(cleanQ, Qt::CaseInsensitive)) {
                    return dir.absoluteFilePath(file);
                }
            }
        }
    }

    return {};
}
