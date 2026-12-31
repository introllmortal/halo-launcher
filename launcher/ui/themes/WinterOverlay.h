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

#include <QPainter>
#include <QRect>
#include <QRectF>

class QWidget;

namespace WinterOverlay {

/// Draws soft frost and warm amber ambient glow behind the instance view content.
void paintAmbientGlow(QPainter* painter, const QRect& rect);

/// Draws two-layer falling snowflakes with soft bokeh and subtle sparkles (static when animate == false).
void paintSnow(QPainter* painter, const QRect& rect, qreal phaseSeconds, bool animate);

/// Draws an accumulating scalloped snowdrift along the bottom edge of the instance view.
void paintSnowDrift(QPainter* painter, const QRect& rect, qreal phaseSeconds, bool animate);

/// Draws teardrop fairy lights with corner pine sprigs along the top edge of the main instance view.
void paintGarland(QPainter* painter, const QRect& rect, qreal phaseSeconds, bool animate);

/// Draws a snug snow cap that hugs the top rounded corners and edge of a card or button.
void paintSnowCap(QPainter* painter, const QRectF& rect, qreal heightPx = 6.0, qreal cornerRadius = 8.0);

/// Attaches a mouse-transparent snow-cap overlay child widget that hugs the target's top corners.
void installSnowCap(QWidget* target, qreal heightPx = 5.5, qreal cornerRadius = 7.0);

}  // namespace WinterOverlay
