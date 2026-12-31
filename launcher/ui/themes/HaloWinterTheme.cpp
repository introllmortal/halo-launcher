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
#include "HaloWinterTheme.h"

#include <QFile>
#include <QObject>

QString HaloWinterTheme::id()
{
    return QStringLiteral("halo_winter");
}

QString HaloWinterTheme::name()
{
    return QObject::tr("Halo Winter");
}

QString HaloWinterTheme::tooltip()
{
    return QObject::tr("Seasonal winter indigo theme with frost cyan and warm gold accents.");
}

QPalette HaloWinterTheme::colorScheme()
{
    QPalette p = HaloTheme::colorScheme();
    p.setColor(QPalette::Window, QColor(10, 15, 26));          // #0a0f1a
    p.setColor(QPalette::Base, QColor(13, 19, 34));            // #0d1322
    p.setColor(QPalette::AlternateBase, QColor(18, 27, 46));   // #121b2e
    p.setColor(QPalette::ToolTipBase, QColor(17, 26, 44));     // #111a2c
    p.setColor(QPalette::Button, QColor(28, 39, 62));          // #1c273e
    p.setColor(QPalette::Light, QColor(62, 84, 122));          // #3e547a
    p.setColor(QPalette::Link, QColor(125, 211, 252));         // #7dd3fc
    p.setColor(QPalette::LinkVisited, QColor(56, 189, 248));   // #38bdf8
    p.setColor(QPalette::Highlight, QColor(14, 165, 233));     // #0ea5e9
    return fadeInactive(p, fadeAmount(), fadeColor());
}

QColor HaloWinterTheme::fadeColor()
{
    return QColor(10, 15, 26);
}

QString HaloWinterTheme::appStyleSheet()
{
    QString sheet = HaloTheme::appStyleSheet();
    QFile file{ QStringLiteral(":/halo/halo_winter.qss") };
    if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        sheet.append(QLatin1Char('\n'));
        sheet.append(QString::fromUtf8(file.readAll()));
    }
    return sheet;
}
