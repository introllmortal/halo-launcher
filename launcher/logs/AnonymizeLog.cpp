// SPDX-License-Identifier: GPL-3.0-only
/*
 *  Prism Launcher - Minecraft Launcher
 *  Copyright (c) 2025 Trial97 <alexandru.tripon97@gmail.com>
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
 *
 * This file incorporates work covered by the following copyright and
 * permission notice:
 *
 *      Copyright 2013-2021 MultiMC Contributors
 *
 *      Licensed under the Apache License, Version 2.0 (the "License");

 *      you may not use this file except in compliance with the License.
 *      You may obtain a copy of the License at
 *
 *          http://www.apache.org/licenses/LICENSE-2.0
 *
 *      Unless required by applicable law or agreed to in writing, software
 *      distributed under the License is distributed on an "AS IS" BASIS,
 *      WITHOUT WARRANTIES OR CONDITIONS OF ANY KIND, either express or implied.
 *      See the License for the specific language governing permissions and
 *      limitations under the License.
 */
#include "AnonymizeLog.h"

#if defined(HALO_HAS_RUST_CORE)
#include "halo_core.h"
#else
#include <QRegularExpression>
#endif

#if !defined(HALO_HAS_RUST_CORE)
struct RegReplace {
    RegReplace(QRegularExpression r, QString w) : reg(r), with(w) { reg.optimize(); }
    QRegularExpression reg;
    QString with;
};

static const QVector<RegReplace> anonymizeRules = {
    RegReplace(QRegularExpression(QStringLiteral("([A-Za-z]:\\\\Users\\\\)[^\\\\\\r\\n\\s\"']+"), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("\\1********")),  // windows on any drive (with or without trailing slash)
    RegReplace(QRegularExpression(QStringLiteral("([A-Za-z]:\\/Users\\/)[^\\/\\r\\n\\s\"']+"), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("\\1********")),  // windows forward slashes on any drive (with or without trailing slash)
    RegReplace(QRegularExpression(QStringLiteral("^(USERNAME|USERPROFILE|COMPUTERNAME)=[^\\r\\n]+"),
                                  QRegularExpression::CaseInsensitiveOption | QRegularExpression::MultilineOption),
               QStringLiteral("\\1=********")),  // hs_err env vars
    RegReplace(QRegularExpression(QStringLiteral("(?<!\\w)\\/home\\/[^\\/\\r\\n]+\\/"), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("/home/********/")),  // linux
    RegReplace(QRegularExpression(QStringLiteral("(?<!\\w)\\/Users\\/[^\\/\\r\\n]+\\/"), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("/Users/********/")),  // macos
    RegReplace(QRegularExpression(QStringLiteral("\\(Session ID is [^\\)]+\\)"), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("(Session ID is <SESSION_TOKEN>)")),  // SESSION_TOKEN
    RegReplace(QRegularExpression(QStringLiteral("new refresh token: \"[^\"]+\""), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("new refresh token: \"<TOKEN>\"")),  // refresh token
    RegReplace(QRegularExpression(QStringLiteral("\"device_code\"\\s*:\\s*\"[^\"]+\""), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("\"device_code\" :  \"<DEVICE_CODE>\"")),  // device code
    RegReplace(QRegularExpression(QStringLiteral("(--accessToken(?:=|\\s+))\\S+")),
               QStringLiteral("\\1<ACCESS_TOKEN>")),
    RegReplace(QRegularExpression(QStringLiteral("(--uuid(?:=|\\s+))\\S+")),
               QStringLiteral("\\1<UUID>")),
    RegReplace(QRegularExpression(QStringLiteral("(--clientId(?:=|\\s+))\\S+")),
               QStringLiteral("\\1<CLIENT_ID>")),
    RegReplace(QRegularExpression(QStringLiteral("(--xuid(?:=|\\s+))\\S+")),
               QStringLiteral("\\1<XUID>")),
    RegReplace(QRegularExpression(QStringLiteral("token:[^:\\s]+:[^:\\s]+")),
               QStringLiteral("token:<ACCESS_TOKEN>:<PROFILE_ID>")),
    RegReplace(QRegularExpression(QStringLiteral("(Authorization\\s*:\\s*Bearer\\s+)\\S+"), QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("\\1<BEARER_TOKEN>")),
    RegReplace(QRegularExpression(QStringLiteral("\\beyJ[A-Za-z0-9_-]{6,}\\.[A-Za-z0-9_-]{6,}\\.[A-Za-z0-9_-]{6,}\\b")),
               QStringLiteral("<JWT_TOKEN>")),
    RegReplace(QRegularExpression(
                   QStringLiteral("(\"(?:accessToken|access_token|refresh_token|clientToken|id_token)\"\\s*:\\s*)\"[^\"]+\""),
                   QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("\\1\"<REDACTED>\"")),
    RegReplace(QRegularExpression(QStringLiteral("((?:https?|socks5h?)://)([^/\\s:@]+):([^/\\s@]+)@"),
                                  QRegularExpression::CaseInsensitiveOption),
               QStringLiteral("\\1***:***@")),
};
#endif

void anonymizeLog(QString& log)
{
#if defined(HALO_HAS_RUST_CORE)
    if (log.isEmpty()) {
        return;
    }
    const QByteArray utf8 = log.toUtf8();
    const size_t inLen = static_cast<size_t>(utf8.size());
    QByteArray out(static_cast<qsizetype>(inLen + 256), Qt::Uninitialized);
    size_t needed = 0;
    int32_t rc = halo_anonymize_log(reinterpret_cast<const uint8_t*>(utf8.constData()), inLen,
                                    reinterpret_cast<uint8_t*>(out.data()), static_cast<size_t>(out.size()), &needed);
    if (rc == 2 && needed > 0) {
        out.resize(static_cast<qsizetype>(needed));
        rc = halo_anonymize_log(reinterpret_cast<const uint8_t*>(utf8.constData()), inLen,
                                reinterpret_cast<uint8_t*>(out.data()), static_cast<size_t>(out.size()), &needed);
    }
    if (rc == 1) {
        log = QString::fromUtf8(out.constData(), static_cast<qsizetype>(needed));
    }
#else
    for (const auto& rule : anonymizeRules) {
        log.replace(rule.reg, rule.with);
    }
#endif
}
