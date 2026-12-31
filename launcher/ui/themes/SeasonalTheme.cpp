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
#include "SeasonalTheme.h"

#include "Application.h"
#include "settings/SettingsObject.h"

namespace SeasonalTheme {

bool isWinterSeason(const QDate& date)
{
    if (!date.isValid()) {
        return false;
    }
    // Matches CatPack.cpp Russian New Year & Orthodox Christmas season: Dec 20 - Jan 14.
    return (date.month() == 12 && date.day() >= 20) || (date.month() == 1 && date.day() <= 14);
}

bool isSeasonalEnabled()
{
    if (!APPLICATION_DYN || !APPLICATION_DYN->settings()) {
        return true;
    }
    return APPLICATION_DYN->settings()->get(QStringLiteral("SeasonalThemeEnabled")).toBool();
}

QString effectiveApplicationThemeId(const QString& configuredThemeId, const QDate& date)
{
    if (isSeasonalEnabled() && isWinterSeason(date)) {
        // Auto-apply Halo Winter only over Halo Dark (never override user's custom/light theme).
        if (configuredThemeId.isEmpty() || configuredThemeId == QLatin1String("halo") || configuredThemeId == QLatin1String("halo_winter")) {
            return QStringLiteral("halo_winter");
        }
    }
    return configuredThemeId;
}

bool isWinterThemeActive(const QDate& date)
{
    if (!APPLICATION_DYN || !APPLICATION_DYN->settings()) {
        return false;
    }
    const QString configured = APPLICATION_DYN->settings()->get(QStringLiteral("ApplicationTheme")).toString();
    return effectiveApplicationThemeId(configured, date) == QLatin1String("halo_winter");
}

}  // namespace SeasonalTheme
