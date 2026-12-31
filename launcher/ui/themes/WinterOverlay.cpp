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
#include "WinterOverlay.h"

#include <QPainterPath>
#include <QRadialGradient>
#include <algorithm>
#include <array>
#include <cmath>

namespace WinterOverlay {

namespace {
struct FlakeSeed {
    qreal xFrac;
    qreal yOffset;
    qreal speed;
    qreal radius;
    qreal driftAmp;
    qreal driftFreq;
    int alpha;
};

constexpr std::array<FlakeSeed, 24> kFlakes = {{
    { 0.04, 0.12, 0.032, 1.3, 6.0, 0.55, 85 },  { 0.09, 0.64, 0.024, 1.0, 4.5, 0.48, 65 },
    { 0.14, 0.35, 0.038, 1.7, 7.0, 0.62, 95 },  { 0.19, 0.81, 0.022, 1.1, 5.0, 0.44, 60 },
    { 0.24, 0.20, 0.030, 1.4, 6.5, 0.52, 80 },  { 0.29, 0.52, 0.026, 1.0, 4.0, 0.50, 62 },
    { 0.34, 0.74, 0.040, 1.8, 7.5, 0.65, 92 },  { 0.39, 0.08, 0.027, 1.2, 5.5, 0.47, 72 },
    { 0.44, 0.43, 0.033, 1.5, 6.2, 0.58, 84 },  { 0.49, 0.89, 0.023, 1.0, 4.2, 0.42, 58 },
    { 0.54, 0.28, 0.036, 1.6, 6.8, 0.60, 88 },  { 0.59, 0.61, 0.025, 1.1, 5.0, 0.46, 66 },
    { 0.64, 0.15, 0.031, 1.4, 6.0, 0.53, 82 },  { 0.69, 0.48, 0.028, 1.2, 5.2, 0.49, 74 },
    { 0.74, 0.83, 0.039, 1.7, 7.2, 0.63, 94 },  { 0.78, 0.33, 0.024, 1.0, 4.4, 0.45, 64 },
    { 0.83, 0.69, 0.034, 1.5, 6.4, 0.57, 86 },  { 0.88, 0.11, 0.026, 1.1, 4.8, 0.50, 68 },
    { 0.92, 0.55, 0.037, 1.6, 6.6, 0.61, 90 },  { 0.96, 0.24, 0.022, 1.0, 4.0, 0.43, 60 },
    { 0.07, 0.92, 0.029, 1.3, 5.4, 0.54, 76 },  { 0.46, 0.18, 0.035, 1.5, 6.1, 0.59, 82 },
    { 0.62, 0.77, 0.027, 1.2, 5.1, 0.48, 70 },  { 0.85, 0.40, 0.032, 1.4, 5.8, 0.55, 80 },
}};

constexpr std::array<QRgb, 4> kBulbColors = {
    0xfffbbf24,  // warm gold
    0xff7dd3fc,  // frost cyan
    0xfffde68a,  // soft candle yellow
    0xff38bdf8,  // sky cyan
};

}  // namespace

void paintSnow(QPainter* painter, const QRect& rect, qreal phaseSeconds, bool animate)
{
    if (!painter || rect.isEmpty()) {
        return;
    }
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal t = animate ? phaseSeconds : 0.0;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);

    for (const FlakeSeed& f : kFlakes) {
        const qreal yFrac = std::fmod(f.yOffset + t * f.speed, 1.0);
        const qreal x = rect.left() + f.xFrac * w + (animate ? std::sin(t * f.driftFreq + f.yOffset * 10.0) * f.driftAmp : 0.0);
        const qreal y = rect.top() + yFrac * h;
        const int alpha = animate ? f.alpha : (f.alpha / 2);
        painter->setBrush(QColor(224, 242, 254, alpha));
        painter->drawEllipse(QPointF(x, y), f.radius, f.radius);
    }

    painter->restore();
}

void paintGarland(QPainter* painter, const QRect& rect, qreal phaseSeconds, bool animate)
{
    if (!painter || rect.width() < 120) {
        return;
    }
    const qreal left = rect.left();
    const qreal width = rect.width();
    const qreal top = rect.top();
    const qreal span = 180.0;
    const int segments = std::max(1, static_cast<int>(std::ceil(width / span)));
    const qreal segW = width / segments;

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);

    // Subtle wire along the very top edge
    QPainterPath wire;
    wire.moveTo(left, top + 1.5);
    for (int i = 0; i < segments; ++i) {
        const qreal x0 = left + i * segW;
        const qreal xMid = x0 + segW * 0.5;
        const qreal x1 = x0 + segW;
        wire.quadTo(xMid, top + 11.5, x1, top + 1.5);
    }
    painter->setPen(QPen(QColor(148, 163, 184, 78), 1.1));
    painter->setBrush(Qt::NoBrush);
    painter->drawPath(wire);

    // Small glowing bulbs evenly spaced along the wire
    const int bulbCount = std::clamp(static_cast<int>(width / 68.0), 6, 18);
    for (int i = 0; i < bulbCount; ++i) {
        const qreal globalFrac = (static_cast<qreal>(i) + 0.5) / bulbCount;
        const qreal x = left + globalFrac * width;
        const qreal localPos = std::fmod(x - left, segW) / segW;
        // Quadratic Bezier y(u) with y0 = y1 = 1.5, yCtrl = 11.5
        const qreal yWire = top + 1.5 + 2.0 * localPos * (1.0 - localPos) * 10.0;
        const qreal yBulb = yWire + 3.0;

        const QColor c(kBulbColors[static_cast<size_t>(i) % kBulbColors.size()]);
        const qreal pulse = animate ? (0.76 + 0.24 * std::sin(phaseSeconds * 2.1 + i * 0.9)) : 0.90;

        QRadialGradient glow(QPointF(x, yBulb), 8.5);
        QColor gInner = c;
        gInner.setAlpha(static_cast<int>(78 * pulse));
        QColor gOuter = c;
        gOuter.setAlpha(0);
        glow.setColorAt(0.0, gInner);
        glow.setColorAt(1.0, gOuter);
        painter->setPen(Qt::NoPen);
        painter->setBrush(glow);
        painter->drawEllipse(QPointF(x, yBulb), 8.5, 8.5);

        QColor core = c;
        core.setAlpha(static_cast<int>(245 * pulse));
        painter->setBrush(core);
        painter->drawEllipse(QPointF(x, yBulb), 2.3, 2.3);
    }

    painter->restore();
}

}  // namespace WinterOverlay
