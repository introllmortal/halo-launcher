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
#pragma once

#include <QString>
#include <QStringList>
#include <QtGlobal>

class BaseInstance;

struct CrashEvidence {
    QString consoleLog;
    QStringList consoleLines;
    QString primaryLogPath;
    QString crashReport;
    QString crashReportPath;
    QString hsErrReport;
    QString hsErrPath;
    QString environmentSummary;
};

namespace CrashEvidenceCollector {

CrashEvidence collectForLaunchFailure(BaseInstance* instance, const QString& launcherLogText, qint64 launchStartMs);

CrashEvidence collectFromLogFile(BaseInstance* instance, const QString& absoluteFilePath, const QString& displayedText);

QString buildEnvironmentSummary(BaseInstance* instance);

QString extractCrashZone(const QString& consoleLog);

}  // namespace CrashEvidenceCollector
