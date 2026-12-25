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
#include <QFileInfo>
#include <QRegularExpression>

#include "BaseInstance.h"

namespace {
QString crashTr(const char* text)
{
    return QCoreApplication::translate("CrashAnalyzer", text);
}

QString firstNonEmptyCapture(const QRegularExpressionMatch& match, std::initializer_list<int> indices)
{
    for (int idx : indices) {
        if (!match.captured(idx).isEmpty()) {
            return match.captured(idx).trimmed();
        }
    }
    return {};
}

QString extractSecondaryModTarget(const QString& textSlice, const QString& primaryId)
{
    static const QRegularExpression targetPattern(
        R"((?:targeting|for\s+target|into|merged\s+from)\s+['"\[]?([a-zA-Z0-9_./$\-]+)['"\]]?)",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = targetPattern.match(textSlice);
    if (!match.hasMatch()) {
        return {};
    }
    const QString target = match.captured(1).trimmed();
    return (!target.isEmpty() && target.compare(primaryId, Qt::CaseInsensitive) != 0) ? target : QString();
}

void applyJarDisableOrUploadFix(DiagnosisResult& diagnosis, const QString& jarPath)
{
    if (!jarPath.isEmpty()) {
        diagnosis.fixAction = RecommendedFix::DisableMod;
        diagnosis.offendingModPath = jarPath;
        diagnosis.offendingModName = QFileInfo(jarPath).fileName();
        diagnosis.actionButtonText = crashTr("Disable %1").arg(diagnosis.offendingModName);
    } else {
        diagnosis.fixAction = RecommendedFix::UploadLog;
        diagnosis.actionButtonText = crashTr("Upload Log to mclo.gs");
    }
}
}  // namespace

DiagnosisResult CrashAnalyzer::detectMissingDependency(const QString& fullText, BaseInstance* instance)
{
    DiagnosisResult diagnosis;

    static const QRegularExpression optionalDepPattern(
        R"(Unsupported\s+installed\s+optional\s+dependencies:\s*[\r\n\s]*Mod\s+ID:\s*'([^']+)',\s*Requested\s+by:\s*'([^']+)'(?:,\s*Expected\s+range:\s*'([^']+)',\s*Actual\s+version:\s*'([^']+)')?)",
        QRegularExpression::CaseInsensitiveOption);
    const auto optMatch = optionalDepPattern.match(fullText);

    static const QRegularExpression fmlIssuePattern(
        R"(Mod\s+([a-zA-Z0-9_\-]+)\s+only\s+supports\s+([a-zA-Z0-9_\-]+)\s+([^\n\r]+?)\s+or\s+above[\r\n\s]+Currently,\s+\2\s+is\s+([^\n\r]+))",
        QRegularExpression::CaseInsensitiveOption);
    const auto fmlIssueMatch = fmlIssuePattern.match(fullText);

    static const QRegularExpression depPattern(
        R"(requires\s+(?:version\s+[^\n\r]+of\s+)?mod\s+'([^']+)'|Mod\s+'([^']+)'[^\n\r]*requires\s+(?:version\s+[^\n\r]+of\s+)?'([^']+)'|ModLoadingException:\s*Mod\s+(\S+)\s+requires\s+(\S+)|Could\s+not\s+find\s+required\s+mod:\s*'([^']+)'|Missing\s+or\s+unsupported\s+mandatory\s+dependencies:\s*[\r\n\s]*Mod\s+ID:\s*'([^']+)',\s*Requested\s+by:\s*'([^']+)'(?:,\s*Expected\s+range:\s*'([^']+)',\s*Actual\s+version:\s*'([^']+)')?|Missing\s+or\s+unsupported\s+mandatory\s+dependencies:\s*([^\n\r]+)|Incompatible\s+mod\s+set\s+found![^\n\r]*[\r\n\s]*-\s*Mod\s+'([^']+)'[^\n\r]*requires\s+([^\n\r]+))",
        QRegularExpression::CaseInsensitiveOption);
    const auto match = depPattern.match(fullText);

    static const QRegularExpression neoIssueDepPattern(
        R"(Mod\s+File:\s*([^\r\n]+)[\r\n]+\s*(?:Mod\s+ID:\s*'?([a-zA-Z0-9_\-]+)'?[\r\n]+\s*)?Failure\s+message:\s*Mod\s+([a-zA-Z0-9_\-]+)\s+requires\s+([a-zA-Z0-9_\-]+)(?:\s+([^\r\n]+))?)",
        QRegularExpression::CaseInsensitiveOption);
    const auto neoDepMatch = neoIssueDepPattern.match(fullText);

    if (!optMatch.hasMatch() && !fmlIssueMatch.hasMatch() && !match.hasMatch() && !neoDepMatch.hasMatch() &&
        !fullText.contains(QStringLiteral("Missing mandatory dependencies"), Qt::CaseInsensitive) &&
        !fullText.contains(QStringLiteral("Unsupported installed optional dependencies"), Qt::CaseInsensitive) &&
        !fullText.contains(QStringLiteral("Incompatible mod set found!"), Qt::CaseInsensitive)) {
        return diagnosis;
    }

    QString dependentMod;
    QString requiredMod;
    QString expectedRange;
    QString actualVersion;
    QString modFileHint;
    QString rawTech;

    if (optMatch.hasMatch()) {
        requiredMod = optMatch.captured(1);
        dependentMod = optMatch.captured(2);
        expectedRange = optMatch.captured(3);
        actualVersion = optMatch.captured(4);
        rawTech = optMatch.captured(0);
    } else if (fmlIssueMatch.hasMatch()) {
        dependentMod = fmlIssueMatch.captured(1);
        requiredMod = fmlIssueMatch.captured(2);
        expectedRange = fmlIssueMatch.captured(3).trimmed() + QStringLiteral(" or above");
        actualVersion = fmlIssueMatch.captured(4).trimmed();
        rawTech = fmlIssueMatch.captured(0);
    } else if (neoDepMatch.hasMatch()) {
        modFileHint = QFileInfo(neoDepMatch.captured(1).trimmed()).fileName();
        dependentMod = neoDepMatch.captured(3).trimmed();
        requiredMod = neoDepMatch.captured(4).trimmed();
        expectedRange = neoDepMatch.captured(5).trimmed();
        rawTech = neoDepMatch.captured(0);
    } else if (match.hasMatch()) {
        rawTech = match.captured(0);
        struct DepPair { int depIdx; int reqIdx; };
        static constexpr DepPair kPairs[] = { { 2, 3 }, { 4, 5 }, { 8, 7 }, { 12, 13 } };
        for (const DepPair& pair : kPairs) {
            if (!match.captured(pair.depIdx).isEmpty() && !match.captured(pair.reqIdx).isEmpty()) {
                dependentMod = match.captured(pair.depIdx);
                requiredMod = match.captured(pair.reqIdx);
                break;
            }
        }
        if (!match.captured(9).isEmpty() && !match.captured(10).isEmpty()) {
            expectedRange = match.captured(9).trimmed();
            actualVersion = match.captured(10).trimmed();
        }
        if (requiredMod.isEmpty()) {
            requiredMod = firstNonEmptyCapture(match, { 1, 6, 11 });
        }
    } else {
        rawTech = QStringLiteral("Missing mandatory dependencies");
    }

    diagnosis.category = CrashCategory::MissingDependency;

    QString dependentJar = findModPathByName(instance, dependentMod);
    if (dependentJar.isEmpty() && !modFileHint.isEmpty()) {
        dependentJar = findModPathByName(instance, modFileHint);
    }
    const QString requiredJar = findModPathByName(instance, requiredMod);

    QString jarInfoText;
    if (!dependentJar.isEmpty() || !requiredJar.isEmpty()) {
        jarInfoText = QStringLiteral("\n\n") + crashTr("Detected Mod JARs:") + QLatin1Char('\n');
        if (!dependentJar.isEmpty()) {
            jarInfoText += QStringLiteral(" - %1 -> %2\n").arg(dependentMod, QFileInfo(dependentJar).fileName());
        }
        if (!requiredJar.isEmpty()) {
            jarInfoText += QStringLiteral(" - %1 -> %2\n").arg(requiredMod, QFileInfo(requiredJar).fileName());
        }
    }

    const QString reqLower = requiredMod.toLower();
    const bool isLoaderOrMcReq = (reqLower == QLatin1String("minecraft") || reqLower == QLatin1String("neoforge") ||
                                  reqLower == QLatin1String("forge") || reqLower == QLatin1String("fabric") ||
                                  reqLower == QLatin1String("fabricloader"));

    if (!expectedRange.isEmpty() && !actualVersion.isEmpty()) {
        const QString offendingJar = !dependentJar.isEmpty() ? dependentJar : requiredJar;
        const QString offendingName =
            !offendingJar.isEmpty() ? QFileInfo(offendingJar).fileName() : (!dependentMod.isEmpty() ? dependentMod : requiredMod);

        diagnosis.title = crashTr("Mod Dependency Incompatibility");
        diagnosis.sourceSummary =
            crashTr("Mod '%1' -> requires '%2' (%3), installed: %4").arg(dependentMod, requiredMod, expectedRange, actualVersion);
        diagnosis.whySummary =
            crashTr("The installed version of '%1' (%2) does not satisfy the version range (%3) required by '%4'.")
                .arg(requiredMod, actualVersion, expectedRange, dependentMod);
        diagnosis.description =
            crashTr("Mod '%1' is incompatible with the installed version of '%2'.").arg(dependentMod, requiredMod) + jarInfoText;
        diagnosis.solutionText = crashTr("Update '%1' to a compatible version, or disable/update '%2'.").arg(requiredMod, offendingName);
        applyJarDisableOrUploadFix(diagnosis, offendingJar);
    } else if (!dependentMod.isEmpty() && isLoaderOrMcReq) {
        diagnosis.title = crashTr("Wrong Mod Loader or Game Version");
        diagnosis.sourceSummary = !expectedRange.isEmpty()
                                      ? crashTr("Mod '%1' -> requires %2 %3").arg(dependentMod, requiredMod, expectedRange)
                                      : crashTr("Mod '%1' -> requires %2").arg(dependentMod, requiredMod);
        diagnosis.whySummary = crashTr("Mod '%1' was built for a different Minecraft version or mod loader (%2) than this instance uses.")
                                   .arg(dependentMod, requiredMod);
        diagnosis.description =
            crashTr("Mod '%1' is incompatible with this instance's Minecraft or loader version.").arg(dependentMod) + jarInfoText;
        const QString modLabel = !dependentJar.isEmpty() ? QFileInfo(dependentJar).fileName() : dependentMod;
        diagnosis.solutionText =
            crashTr("Replace '%1' with a build matching your Minecraft and loader version, or disable it in the Mods tab.").arg(modLabel);
        applyJarDisableOrUploadFix(diagnosis, dependentJar);
    } else {
        diagnosis.title = crashTr("Missing Required Mod (Dependency)");
        diagnosis.fixAction = RecommendedFix::UploadLog;
        diagnosis.actionButtonText = crashTr("Upload Log to mclo.gs");
        if (!dependentMod.isEmpty() && !requiredMod.isEmpty()) {
            diagnosis.sourceSummary = crashTr("Mod '%1' requires library/mod '%2'").arg(dependentMod, requiredMod);
            diagnosis.whySummary =
                crashTr("'%1' depends on '%2', which is missing or incompatible in the mods folder.").arg(dependentMod, requiredMod);
            diagnosis.description =
                crashTr("Required dependency '%1' for mod '%2' was not found.").arg(requiredMod, dependentMod) + jarInfoText;
            diagnosis.solutionText =
                crashTr("Install '%1' for your Minecraft version, or remove/disable '%2' if you do not need it.")
                    .arg(requiredMod, dependentMod);
        } else if (!requiredMod.isEmpty()) {
            diagnosis.sourceSummary = crashTr("Missing dependency: '%1'").arg(requiredMod);
            diagnosis.whySummary = crashTr("One of your installed mods requires '%1', but it is not present in the mods folder.").arg(requiredMod);
            diagnosis.description = crashTr("The required mod '%1' is missing or incompatible.").arg(requiredMod) + jarInfoText;
            diagnosis.solutionText = crashTr("Install '%1' into your mods folder or check recently added mods.").arg(requiredMod);
        } else {
            diagnosis.sourceSummary = crashTr("Mod loader dependency check");
            diagnosis.whySummary = crashTr("One or more mods are missing mandatory dependencies or have incompatible versions.");
            diagnosis.description = crashTr("Minecraft stopped during mod dependency verification.");
            diagnosis.solutionText =
                crashTr("Check Technical Details for the missing mod IDs and install the matching versions into your mods folder.");
        }
    }

    diagnosis.technicalDetails = rawTech;
    return diagnosis;
}

DiagnosisResult CrashAnalyzer::detectModConflict(const QString& fullText, const QString& crashReport, BaseInstance* instance)
{
    DiagnosisResult diagnosis;

    static const QRegularExpression suspectedPattern(
        R"(Suspected\s+Mods?:\s*(?:None|[\r\n]+\s*([^\r\n,]+)|([^\r\n,]+)))", QRegularExpression::CaseInsensitiveOption);
    const auto match = suspectedPattern.match(fullText);

    static const QRegularExpression fmlPattern(
        R"(ModLoadingException:\s*Mod\s+['"]?([a-zA-Z0-9_\-]+)['"]?\s+failed\s+to\s+load|Failed\s+to\s+load\s+mod:\s*['"]?([a-zA-Z0-9_\-]+)['"]?|ModIdList:\s*\[([a-zA-Z0-9_\-]+)\]|Error\s+during\s+pre-loading\s+phase:\s*([^\n\r]+))",
        QRegularExpression::CaseInsensitiveOption);
    const auto fmlMatch = fmlPattern.match(fullText);

    static const QRegularExpression neoIssuePattern(
        R"(Mod\s+File:\s*([^\r\n]+)[\r\n]+\s*(?:Mod\s+ID:\s*'?([a-zA-Z0-9_\-]+)'?[\r\n]+\s*)?Failure\s+message:\s*([^\r\n]+))",
        QRegularExpression::CaseInsensitiveOption);
    const auto neoIssueMatch = neoIssuePattern.match(fullText);

    static const QRegularExpression invalidDistPattern(
        R"(Attempted\s+to\s+load\s+class\s+([^\s]+)\s+for\s+invalid\s+dist\s+([A-Z_]+))", QRegularExpression::CaseInsensitiveOption);
    const auto distMatch = invalidDistPattern.match(fullText);

    static const QRegularExpression mixinPattern(
        R"(Critical\s+injection\s+failure:[^\r\n]*?\s+in\s+([^\s:]+)|MixinApplyError:\s*Mixin\s+\[([^\]]+)\]\s+from\s+phase\s+[^\s]+\s+in\s+config\s+\[([^\]]+)\]|merged\s+from\s+(\S+\.mixins?\.json)|MixinTransformerError:\s*An\s+unexpected\s+critical\s+error\s+was\s+encountered\s+in\s+(\S+)|Error\s+initialising\s+mixin\s+config\s+([^\s,]+)|ClassMetadataNotFoundException:\s*(\S+))",
        QRegularExpression::CaseInsensitiveOption);
    const auto mixinMatch = mixinPattern.match(fullText);

    QString modIdentifier;
    QString secondaryTarget;
    QString rawTech;
    enum class ClueKind { None, Suspected, ModLoading, InvalidDist, Mixin, StackTrace };
    ClueKind clueKind = ClueKind::None;

    if (match.hasMatch()) {
        const QString cand = firstNonEmptyCapture(match, { 1, 2 });
        if (cand.compare(QLatin1String("None"), Qt::CaseInsensitive) != 0 && !cand.isEmpty()) {
            modIdentifier = cand;
            rawTech = match.captured(0);
            clueKind = ClueKind::Suspected;
        }
    }
    if (modIdentifier.isEmpty() && fmlMatch.hasMatch()) {
        modIdentifier = firstNonEmptyCapture(fmlMatch, { 1, 2, 3, 4 });
        rawTech = fmlMatch.captured(0);
        clueKind = ClueKind::ModLoading;
    }
    if (modIdentifier.isEmpty() && neoIssueMatch.hasMatch()) {
        const QString neoModId = neoIssueMatch.captured(2).trimmed();
        modIdentifier = !neoModId.isEmpty() ? neoModId : QFileInfo(neoIssueMatch.captured(1).trimmed()).fileName();
        rawTech = neoIssueMatch.captured(0);
        clueKind = ClueKind::ModLoading;
    }
    if (modIdentifier.isEmpty() && mixinMatch.hasMatch()) {
        for (int i = mixinMatch.lastCapturedIndex(); i >= 1; --i) {
            if (!mixinMatch.captured(i).isEmpty()) {
                modIdentifier = mixinMatch.captured(i);
                clueKind = ClueKind::Mixin;
                break;
            }
        }
        rawTech = mixinMatch.captured(0);
        secondaryTarget = extractSecondaryModTarget(fullText.mid(mixinMatch.capturedStart(), 400), modIdentifier);
        if (!secondaryTarget.isEmpty()) {
            diagnosis.relatedModNames.append(secondaryTarget);
        }
    }
    if (modIdentifier.isEmpty() && distMatch.hasMatch()) {
        modIdentifier = extractModIdentifierFromStackTrace(!crashReport.isEmpty() ? crashReport : fullText);
        if (modIdentifier.isEmpty()) {
            modIdentifier = distMatch.captured(1);
        }
        rawTech = distMatch.captured(0);
        clueKind = ClueKind::InvalidDist;
    }
    if (modIdentifier.isEmpty()) {
        modIdentifier = !crashReport.isEmpty() ? extractModIdentifierFromStackTrace(crashReport) : QString();
        if (modIdentifier.isEmpty()) {
            modIdentifier = extractModIdentifierFromStackTrace(fullText);
        }
        if (!modIdentifier.isEmpty()) {
            rawTech = modIdentifier;
            clueKind = ClueKind::StackTrace;
        }
    }
    if (modIdentifier.isEmpty()) {
        return diagnosis;
    }

    QString modPath = findModPathByName(instance, modIdentifier);
    if (modPath.isEmpty() && neoIssueMatch.hasMatch()) {
        modPath = findModPathByName(instance, QFileInfo(neoIssueMatch.captured(1).trimmed()).fileName());
    }

    diagnosis.category = CrashCategory::ModConflict;
    diagnosis.fixAction = !modPath.isEmpty() ? RecommendedFix::DisableMod : RecommendedFix::None;
    diagnosis.offendingModPath = modPath;
    diagnosis.offendingModName = !modPath.isEmpty() ? QFileInfo(modPath).fileName() : modIdentifier;

    diagnosis.title = crashTr("Mod Crash / Conflict Detected");
    if (clueKind == ClueKind::Mixin) {
        diagnosis.sourceSummary = secondaryTarget.isEmpty()
                                      ? crashTr("Mixin patch from mod: %1").arg(diagnosis.offendingModName)
                                      : crashTr("Mixin patch from mod: %1 (target: %2)").arg(diagnosis.offendingModName, secondaryTarget);
        diagnosis.whySummary = crashTr(
            "A Mixin injection failed while patching Minecraft or another mod. This usually happens when two mods patch the same code or "
            "a mod targets a different game/loader version.");
    } else if (clueKind == ClueKind::InvalidDist) {
        const QString distSide = distMatch.hasMatch() ? distMatch.captured(2) : QStringLiteral("DEDICATED_SERVER");
        diagnosis.sourceSummary = crashTr("Client-only mod loaded on %1: %2").arg(distSide, diagnosis.offendingModName);
        diagnosis.whySummary = crashTr(
            "A mod tried to load client rendering/UI classes in an unsupported environment (%1). This usually happens when a client-only mod "
            "is installed on a dedicated server.").arg(distSide);
    } else if (clueKind == ClueKind::ModLoading) {
        diagnosis.sourceSummary = crashTr("Mod initialization phase: %1").arg(diagnosis.offendingModName);
        diagnosis.whySummary = crashTr(
            "The mod threw an error during startup loading (ModLoadingException), often due to an incompatible version, missing library, or "
            "broken config.");
    } else if (clueKind == ClueKind::Suspected) {
        diagnosis.sourceSummary = crashTr("Reported by crash report (Suspected Mods): %1").arg(diagnosis.offendingModName);
        diagnosis.whySummary = crashTr("The crash report identified this mod on the failing call stack.");
    } else {
        diagnosis.sourceSummary = crashTr("Mod code on crash stack trace: %1").arg(diagnosis.offendingModName);
        diagnosis.whySummary = crashTr("An unhandled exception occurred while executing code belonging to this mod.");
    }

    diagnosis.description = crashTr("The game crashed in mod '%1'.").arg(diagnosis.offendingModName);
    diagnosis.solutionText = crashTr(
        "Check whether '%1' matches your Minecraft/loader version, test disabling it temporarily in the Mods tab, or check for conflicts "
        "with recently added mods.")
                                 .arg(diagnosis.offendingModName);
    if (!modPath.isEmpty()) {
        diagnosis.actionButtonText = crashTr("Disable %1").arg(diagnosis.offendingModName);
    }

    diagnosis.technicalDetails = rawTech;
    return diagnosis;
}
