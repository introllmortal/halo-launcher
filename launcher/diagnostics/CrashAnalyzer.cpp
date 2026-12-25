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
#include <QFile>
#include <QFileInfo>
#include <QRegularExpression>
#include <algorithm>

#include "BaseInstance.h"
#include "FileSystem.h"
#include "HardwareInfo.h"
#include "diagnostics/CrashEvidenceCollector.h"
#include "settings/SettingsObject.h"

namespace {
QString crashTr(const char* text)
{
    return QCoreApplication::translate("CrashAnalyzer", text);
}

QString joinEvidenceSections(const QStringList& parts)
{
    QStringList nonEmpty;
    for (const QString& part : parts) {
        if (!part.trimmed().isEmpty()) {
            nonEmpty.append(part);
        }
    }
    return nonEmpty.join(QStringLiteral("\n--- CRASH EVIDENCE ---\n"));
}
}  // namespace

DiagnosisResult CrashAnalyzer::analyze(BaseInstance* instance, const CrashEvidence& evidence, int exitCode)
{
    const QString crashZoneLog = CrashEvidenceCollector::extractCrashZone(evidence.consoleLog);
    const QString pass1Text = joinEvidenceSections({ evidence.crashReport, evidence.hsErrReport, crashZoneLog });
    const QString pass2Text = joinEvidenceSections({ evidence.consoleLog, evidence.crashReport, evidence.hsErrReport });

    DiagnosisResult diagnosis = runDetectors(pass1Text, evidence.crashReport, exitCode, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        diagnosis.confidence = DiagnosisConfidence::High;
    } else if (!pass2Text.isEmpty() && pass2Text != pass1Text) {
        diagnosis = runDetectors(pass2Text, evidence.crashReport, exitCode, instance);
        if (diagnosis.category != CrashCategory::Unknown) {
            diagnosis.confidence = DiagnosisConfidence::Medium;
        }
    }

    if (diagnosis.category == CrashCategory::Unknown) {
        const QString& fallbackText = !pass2Text.isEmpty() ? pass2Text : pass1Text;
        diagnosis = createFallbackDiagnosis(fallbackText, evidence.crashReport, exitCode);
        diagnosis.confidence = DiagnosisConfidence::Low;
    }

    if (diagnosis.category == CrashCategory::GraphicsDriver && !evidence.hsErrPath.isEmpty()) {
        diagnosis.evidenceFilePath = evidence.hsErrPath;
    } else if (!evidence.hsErrPath.isEmpty() &&
               (diagnosis.technicalDetails.contains(QStringLiteral("Problematic frame"), Qt::CaseInsensitive) ||
                evidence.crashReportPath.isEmpty())) {
        diagnosis.evidenceFilePath = evidence.hsErrPath;
    } else if (!evidence.crashReportPath.isEmpty()) {
        diagnosis.evidenceFilePath = evidence.crashReportPath;
    } else if (!evidence.hsErrPath.isEmpty()) {
        diagnosis.evidenceFilePath = evidence.hsErrPath;
    } else {
        diagnosis.evidenceFilePath = evidence.primaryLogPath;
    }

    diagnosis.environmentSummary = evidence.environmentSummary;

    const QString& excerptPrimary = !pass1Text.isEmpty() ? pass1Text : pass2Text;
    if (diagnosis.technicalDetails.isEmpty() || diagnosis.technicalDetails.count(QLatin1Char('\n')) < 4) {
        const QString excerpt = extractRelevantTechnicalExcerpt(excerptPrimary, pass2Text, 20);
        if (!excerpt.isEmpty()) {
            if (diagnosis.technicalDetails.isEmpty()) {
                diagnosis.technicalDetails = excerpt;
            } else if (!excerpt.contains(diagnosis.technicalDetails)) {
                diagnosis.technicalDetails += QStringLiteral("\n\n--- Context ---\n") + excerpt;
            }
        }
    }

    return diagnosis;
}

DiagnosisResult CrashAnalyzer::analyze(BaseInstance* instance,
                                       const QStringList& logLines,
                                       const QString& crashReportContent,
                                       int exitCode)
{
    CrashEvidence evidence;
    evidence.consoleLines = logLines;
    evidence.consoleLog = logLines.join(QLatin1Char('\n'));
    evidence.crashReport = crashReportContent;
    if (instance) {
        evidence.environmentSummary = CrashEvidenceCollector::buildEnvironmentSummary(instance);
    }
    return analyze(instance, evidence, exitCode);
}

DiagnosisResult CrashAnalyzer::runDetectors(const QString& primaryText,
                                            const QString& crashReport,
                                            int exitCode,
                                            BaseInstance* instance)
{
    if (primaryText.trimmed().isEmpty()) {
        return {};
    }

    auto diagnosis = detectOutOfMemory(primaryText, exitCode, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectJavaVersionMismatch(primaryText, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectFileSystemError(primaryText, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectCorruptedArchive(primaryText, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectDuplicateMods(primaryText, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectMissingDependency(primaryText, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectCorruptedConfig(primaryText, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectGraphicsDriverCrash(primaryText, exitCode, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectWorldTickError(primaryText, crashReport, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    diagnosis = detectModConflict(primaryText, crashReport, instance);
    if (diagnosis.category != CrashCategory::Unknown) {
        return diagnosis;
    }

    return {};
}

DiagnosisResult CrashAnalyzer::detectOutOfMemory(const QString& fullText, int exitCode, BaseInstance* instance)
{
    DiagnosisResult diagnosis;
    bool isOom = false;
    bool isNativeOom = false;
    QString oomType = QStringLiteral("Java Heap Space");

    if (fullText.contains(QStringLiteral("java.lang.OutOfMemoryError: Java heap space"), Qt::CaseInsensitive)) {
        isOom = true;
        oomType = QStringLiteral("Java heap space");
    } else if (fullText.contains(QStringLiteral("java.lang.OutOfMemoryError: Metaspace"), Qt::CaseInsensitive)) {
        isOom = true;
        oomType = QStringLiteral("Metaspace");
    } else if (fullText.contains(QStringLiteral("java.lang.OutOfMemoryError"), Qt::CaseInsensitive)) {
        isOom = true;
        oomType = QStringLiteral("Direct Buffer / Memory");
    } else if (fullText.contains(QStringLiteral("GC overhead limit exceeded"), Qt::CaseInsensitive)) {
        isOom = true;
        oomType = QStringLiteral("GC overhead limit");
    } else if (fullText.contains(QStringLiteral("insufficient memory for the Java Runtime Environment"), Qt::CaseInsensitive) ||
               fullText.contains(QStringLiteral("Native memory allocation (mmap) failed"), Qt::CaseInsensitive) ||
               fullText.contains(QStringLiteral("Native memory allocation (malloc) failed"), Qt::CaseInsensitive)) {
        isOom = true;
        isNativeOom = true;
        oomType = QStringLiteral("Native Memory (RAM)");
    } else if (exitCode == 137) {
        isOom = true;
        isNativeOom = true;
        oomType = QStringLiteral("System OOM Killer");
    }

    if (!isOom) {
        return diagnosis;
    }

    diagnosis.category = CrashCategory::OutOfMemory;

    int currentAlloc = 4096;
    if (instance && instance->settings()) {
        currentAlloc = instance->settings()->get(QStringLiteral("MaxMemAlloc")).toInt();
        if (currentAlloc <= 0) {
            currentAlloc = 4096;
        }
    }

    diagnosis.title = crashTr("Insufficient Memory (Out of Memory)");
    if (isNativeOom) {
        diagnosis.fixAction = RecommendedFix::None;
        diagnosis.suggestedRamMb = 0;
        diagnosis.sourceSummary = crashTr("Operating system RAM / JVM native memory (%1)").arg(oomType);
        diagnosis.whySummary = crashTr("The operating system could not provide enough free RAM for the game process.");
        diagnosis.description = crashTr("Minecraft ran out of available memory and closed (%1).").arg(oomType);
        diagnosis.solutionText = crashTr(
            "Close memory-heavy background apps, or lower the instance RAM limit if it is set close to total system RAM.");
        diagnosis.technicalDetails = QStringLiteral("Exit Code: %1\nMemory Error: %2\nCurrent MaxMemAlloc: %3 MB")
                                         .arg(exitCode)
                                         .arg(oomType)
                                         .arg(currentAlloc);
        return diagnosis;
    }

    int suggested = currentAlloc < 6144 ? 8192 : currentAlloc + 2048;
    if (instance) {
        const uint64_t totalRam = HardwareInfo::totalRamMiB();
        if (totalRam > 0) {
            const int safeCap = std::max(currentAlloc, static_cast<int>((totalRam * 80) / 100));
            suggested = std::min(suggested, safeCap);
        }
    }

    diagnosis.fixAction = RecommendedFix::IncreaseRam;
    diagnosis.suggestedRamMb = suggested;
    diagnosis.sourceSummary = crashTr("Java memory limit (JVM %1, currently %2 MB)").arg(oomType).arg(currentAlloc);
    diagnosis.whySummary = crashTr("The game and installed mods required more memory than the current %1 MB limit.").arg(currentAlloc);
    diagnosis.description = crashTr("Minecraft ran out of available memory and closed (%1).").arg(oomType);
    diagnosis.solutionText = crashTr(
        "Increase the allocated memory limit in Instance Settings -> Java (for example, to %1 MB), or reduce heavy resource packs and "
        "render distance.")
                                 .arg(suggested);
    diagnosis.actionButtonText = crashTr("Allocate %1 MB RAM").arg(suggested);
    diagnosis.technicalDetails = QStringLiteral("Exit Code: %1\nMemory Error: %2\nCurrent MaxMemAlloc: %3 MB\nSuggested: %4 MB")
                                     .arg(exitCode)
                                     .arg(oomType)
                                     .arg(currentAlloc)
                                     .arg(suggested);
    return diagnosis;
}

DiagnosisResult CrashAnalyzer::detectJavaVersionMismatch(const QString& fullText, [[maybe_unused]] BaseInstance* instance)
{
    DiagnosisResult diagnosis;
    static const QRegularExpression javaPattern(
        R"((?:compiled by a more recent version of the Java Runtime \(class file version (\d+)\.\d+\)|class file version (\d+)\.\d+.*compiled by a more recent version of the Java Runtime))",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = javaPattern.match(fullText);

    if (!match.hasMatch() && !fullText.contains(QStringLiteral("UnsupportedClassVersionError"), Qt::CaseInsensitive)) {
        return diagnosis;
    }

    static const QRegularExpression classPattern(
        R"(UnsupportedClassVersionError:\s*([a-zA-Z0-9_/$]+)\s+has been compiled)", QRegularExpression::CaseInsensitiveOption);
    const auto classMatch = classPattern.match(fullText);
    const QString compiledClass = classMatch.hasMatch() ? classMatch.captured(1).replace(QLatin1Char('/'), QLatin1Char('.')) : QString();

    const QString cap = !match.captured(1).isEmpty() ? match.captured(1) : match.captured(2);
    const int classVer = (match.hasMatch() && !cap.isEmpty()) ? cap.toInt() : 65;
    QString requiredJava = QStringLiteral("21");
    if (classVer >= 66) {
        requiredJava = QString::number(classVer - 44);
    } else if (classVer >= 65) {
        requiredJava = QStringLiteral("21");
    } else if (classVer >= 61) {
        requiredJava = QStringLiteral("17");
    } else if (classVer >= 60) {
        requiredJava = QStringLiteral("16");
    } else if (classVer >= 52) {
        requiredJava = QStringLiteral("8");
    }

    diagnosis.category = CrashCategory::JavaVersion;
    diagnosis.fixAction = RecommendedFix::SwitchJava;
    diagnosis.requiredJavaVersion = requiredJava;

    diagnosis.title = crashTr("Incompatible Java Version");
    diagnosis.sourceSummary = compiledClass.isEmpty()
                                  ? crashTr("Java runtime environment (class file version %1 -> requires Java %2)").arg(classVer).arg(requiredJava)
                                  : crashTr("Java runtime / class %1 (requires Java %2)").arg(compiledClass, requiredJava);
    diagnosis.whySummary =
        crashTr("A mod or Minecraft component was compiled for Java %1 (class version %2), while the instance launched with an older Java version.")
            .arg(requiredJava)
            .arg(classVer);
    diagnosis.description = crashTr("Minecraft could not load a class because the selected Java version is too old.");
    diagnosis.solutionText = crashTr("Select Java %1 in Instance Settings -> Java (or enable automatic Java selection in launcher settings).").arg(requiredJava);
    diagnosis.actionButtonText = crashTr("Switch to Java %1").arg(requiredJava);
    diagnosis.technicalDetails = match.hasMatch() ? match.captured(0) : QStringLiteral("UnsupportedClassVersionError");
    return diagnosis;
}

DiagnosisResult CrashAnalyzer::detectDuplicateMods(const QString& fullText, BaseInstance* instance)
{
    DiagnosisResult diagnosis;
    static const QRegularExpression dupPattern(
        R"(Duplicate\s+mods?\s+found[^\n\r:]*?:\s*([^\n\r]+)|Duplicate\s+mod\s+id\s+'([^']+)'|Duplicate\s+versions\s+for\s+mod\s+ID\s+'([^']+)')",
        QRegularExpression::CaseInsensitiveOption);

    QStringList duplicates;
    QStringList matchedLines;
    auto iter = dupPattern.globalMatch(fullText);
    while (iter.hasNext()) {
        const auto match = iter.next();
        matchedLines.append(match.captured(0).trimmed());
        QString rawModInfo;
        if (!match.captured(1).isEmpty()) {
            rawModInfo = match.captured(1);
        } else if (!match.captured(2).isEmpty()) {
            rawModInfo = match.captured(2);
        } else {
            rawModInfo = match.captured(3);
        }
        rawModInfo = rawModInfo.trimmed();
        if (!rawModInfo.isEmpty() && !duplicates.contains(rawModInfo, Qt::CaseInsensitive)) {
            duplicates.append(rawModInfo);
        }
    }

    if (matchedLines.isEmpty() && !fullText.contains(QStringLiteral("DuplicateModsFoundException"), Qt::CaseInsensitive)) {
        return diagnosis;
    }

    QString modPath;
    for (const QString& dupItem : duplicates) {
        modPath = findModPathByName(instance, dupItem);
        if (!modPath.isEmpty()) {
            break;
        }
    }

    diagnosis.category = CrashCategory::DuplicateMods;
    diagnosis.fixAction = !modPath.isEmpty() ? RecommendedFix::DisableMod : RecommendedFix::None;
    diagnosis.offendingModPath = modPath;
    diagnosis.offendingModName = !modPath.isEmpty() ? QFileInfo(modPath).fileName() : (!duplicates.isEmpty() ? duplicates.first() : QString());
    diagnosis.relatedModNames = duplicates;

    const QString modLabel = duplicates.size() > 1
                                 ? duplicates.join(QStringLiteral(", "))
                                 : (diagnosis.offendingModName.isEmpty() ? crashTr("Multiple duplicate mod files") : diagnosis.offendingModName);
    diagnosis.title = crashTr("Duplicate Mod Detected");
    diagnosis.sourceSummary = crashTr("Mods folder: %1").arg(modLabel);
    diagnosis.whySummary = crashTr("Two or more files in the mods folder register the same mod ID, so the mod loader refuses to start.");
    diagnosis.description = crashTr("Minecraft found duplicate copies or conflicting versions of the same mod: %1.").arg(modLabel);
    diagnosis.solutionText = crashTr("Open the mods folder and remove or disable the older duplicate copy so only one version remains.");
    if (!modPath.isEmpty()) {
        diagnosis.actionButtonText = crashTr("Disable %1").arg(diagnosis.offendingModName);
    }
    diagnosis.technicalDetails = !matchedLines.isEmpty() ? matchedLines.join(QLatin1Char('\n')) : QStringLiteral("DuplicateModsFoundException");
    return diagnosis;
}

DiagnosisResult CrashAnalyzer::detectCorruptedConfig(const QString& fullText, BaseInstance* instance)
{
    DiagnosisResult diagnosis;
    static const QRegularExpression cfgPattern(
        R"(ParsingException:[^\n\r]*\bin\s+['"]?((?:[A-Za-z]:[\\/])?[^\r\n'"]+?\.(?:toml|json5?))|Failed\s+to\s+parse\s+config\s+file:\s*([^\n\r]+)|Exception\s+reading\s+['"]?((?:[A-Za-z]:[\\/])?[^\r\n'"]+?\.(?:toml|json5?)))",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = cfgPattern.match(fullText);

    if (!match.hasMatch()) {
        return diagnosis;
    }

    QString cfgName;
    if (!match.captured(1).isEmpty()) {
        cfgName = match.captured(1);
    } else if (!match.captured(2).isEmpty()) {
        cfgName = match.captured(2);
    } else {
        cfgName = match.captured(3);
    }
    cfgName = QFileInfo(cfgName.trimmed()).fileName();

    QString cfgPath;
    if (instance) {
        cfgPath = FS::PathCombine(instance->gameRoot(), QStringLiteral("config/") + cfgName);
        if (!QFile::exists(cfgPath)) {
            cfgPath = FS::PathCombine(instance->instanceRoot(), QStringLiteral(".minecraft/config/") + cfgName);
        }
    }

    diagnosis.category = CrashCategory::CorruptedConfig;
    diagnosis.fixAction = QFile::exists(cfgPath) ? RecommendedFix::DeleteConfig : RecommendedFix::None;
    diagnosis.offendingConfigPath = cfgPath;

    diagnosis.title = crashTr("Corrupted Configuration File");
    diagnosis.sourceSummary = crashTr("Configuration file: config/%1").arg(cfgName);
    diagnosis.whySummary = crashTr(
        "The file contains broken syntax or was truncated (for example after an abrupt shutdown or manual edit), so the mod could not read it.");
    diagnosis.description = crashTr("Failed to read configuration file '%1'.").arg(cfgName);
    diagnosis.solutionText = crashTr(
        "Open the config folder and either fix the syntax in '%1' or delete/rename it so the mod regenerates a clean default file on next launch.")
                                 .arg(cfgName);
    if (QFile::exists(cfgPath)) {
        diagnosis.actionButtonText = crashTr("Reset Config File");
    }
    diagnosis.technicalDetails = match.captured(0);
    return diagnosis;
}
