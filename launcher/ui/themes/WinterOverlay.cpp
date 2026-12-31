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
#include "WinterOverlayCache.h"

#include <QLinearGradient>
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
    int kind;  // 0 = crisp dot, 1 = soft bokeh puff, 2 = 6-point crystal snowflake
};

constexpr std::array<FlakeSeed, 44> kFlakes = {{
    { 0.03, 0.08, 0.036, 1.8, 7.0, 0.55, 210, 0 }, { 0.07, 0.44, 0.028, 1.3, 5.5, 0.48, 165, 0 },
    { 0.11, 0.78, 0.042, 2.2, 8.0, 0.62, 225, 0 }, { 0.15, 0.22, 0.026, 4.8, 9.0, 0.36, 115, 1 },
    { 0.19, 0.60, 0.033, 1.7, 6.5, 0.52, 195, 0 }, { 0.23, 0.14, 0.030, 5.2, 8.5, 0.42, 185, 2 },
    { 0.27, 0.85, 0.038, 2.0, 7.5, 0.64, 215, 0 }, { 0.31, 0.38, 0.025, 1.4, 5.0, 0.45, 170, 0 },
    { 0.35, 0.69, 0.032, 6.4, 9.5, 0.32, 98, 1 },  { 0.39, 0.05, 0.040, 2.1, 7.2, 0.58, 220, 0 },
    { 0.43, 0.51, 0.027, 4.6, 8.0, 0.40, 175, 2 }, { 0.47, 0.92, 0.024, 1.3, 4.5, 0.44, 158, 0 },
    { 0.51, 0.27, 0.035, 1.9, 6.8, 0.60, 212, 0 }, { 0.55, 0.63, 0.022, 7.0, 10.0, 0.30, 92, 1 },
    { 0.59, 0.18, 0.031, 1.6, 6.0, 0.53, 190, 0 }, { 0.63, 0.74, 0.029, 5.6, 8.5, 0.46, 195, 2 },
    { 0.67, 0.41, 0.037, 2.0, 7.2, 0.61, 218, 0 }, { 0.71, 0.09, 0.026, 1.3, 5.2, 0.49, 168, 0 },
    { 0.75, 0.88, 0.033, 5.8, 9.0, 0.34, 108, 1 }, { 0.79, 0.32, 0.041, 2.2, 7.6, 0.65, 230, 0 },
    { 0.83, 0.66, 0.028, 4.8, 7.5, 0.44, 180, 2 }, { 0.87, 0.21, 0.034, 1.8, 6.4, 0.57, 204, 0 },
    { 0.91, 0.54, 0.025, 1.4, 4.8, 0.50, 162, 0 }, { 0.95, 0.81, 0.038, 2.1, 7.0, 0.62, 222, 0 },
    { 0.05, 0.31, 0.021, 6.0, 8.8, 0.33, 95, 1 },  { 0.13, 0.53, 0.029, 4.4, 7.2, 0.47, 170, 2 },
    { 0.21, 0.03, 0.037, 1.9, 6.6, 0.59, 205, 0 }, { 0.29, 0.76, 0.023, 5.2, 8.4, 0.35, 102, 1 },
    { 0.37, 0.24, 0.035, 1.7, 6.1, 0.56, 198, 0 }, { 0.45, 0.82, 0.031, 5.0, 7.8, 0.43, 188, 2 },
    { 0.53, 0.12, 0.024, 6.8, 9.6, 0.29, 88, 1 },  { 0.61, 0.47, 0.039, 2.0, 7.4, 0.63, 220, 0 },
    { 0.69, 0.93, 0.027, 1.5, 5.4, 0.48, 174, 0 }, { 0.77, 0.16, 0.030, 5.4, 8.2, 0.41, 192, 2 },
    { 0.85, 0.49, 0.022, 6.2, 9.0, 0.31, 96, 1 },  { 0.93, 0.29, 0.036, 1.8, 6.3, 0.55, 208, 0 },
    { 0.09, 0.67, 0.032, 4.2, 7.0, 0.49, 176, 2 }, { 0.25, 0.46, 0.028, 1.5, 5.1, 0.46, 168, 0 },
    { 0.41, 0.19, 0.034, 1.7, 6.2, 0.58, 200, 0 }, { 0.57, 0.71, 0.029, 1.6, 5.6, 0.51, 186, 0 },
    { 0.73, 0.36, 0.033, 4.6, 7.6, 0.45, 182, 2 }, { 0.89, 0.79, 0.025, 5.4, 8.6, 0.34, 100, 1 },
    { 0.17, 0.91, 0.035, 1.9, 6.5, 0.60, 212, 0 }, { 0.65, 0.04, 0.031, 1.6, 5.8, 0.54, 192, 0 },
}};

constexpr std::array<QRgb, 4> kBulbColors = {
    0xfffbbf24,  // warm gold
    0xff7dd3fc,  // frost cyan
    0xfffde68a,  // soft candle yellow
    0xff38bdf8,  // sky cyan
};

void drawSparkle(QPainter* painter, const QPointF& center, qreal size, const QColor& color)
{
    QPainterPath star;
    const qreal inner = size * 0.24;
    star.moveTo(center.x(), center.y() - size);
    star.lineTo(center.x() + inner, center.y() - inner);
    star.lineTo(center.x() + size, center.y());
    star.lineTo(center.x() + inner, center.y() + inner);
    star.lineTo(center.x(), center.y() + size);
    star.lineTo(center.x() - inner, center.y() + inner);
    star.lineTo(center.x() - size, center.y());
    star.lineTo(center.x() - inner, center.y() - inner);
    star.closeSubpath();

    painter->setPen(Qt::NoPen);
    painter->setBrush(color);
    painter->drawPath(star);
}

void drawPineCorner(QPainter* painter, qreal anchorX, qreal topY, qreal dirSign)
{
    painter->save();
    painter->translate(anchorX, topY);
    painter->scale(dirSign, 1.0);

    QPainterPath sprig;
    sprig.moveTo(-4, -2);
    sprig.quadTo(34, 8, 72, 2);
    sprig.quadTo(44, 16, 18, 22);
    sprig.quadTo(4, 24, -4, 22);
    sprig.closeSubpath();
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(17, 74, 56, 205));
    painter->drawPath(sprig);

    // Light snow dusting on the pine branch
    QPainterPath pineSnow;
    pineSnow.moveTo(-2, 0);
    pineSnow.quadTo(20, 6, 48, 2);
    pineSnow.quadTo(30, 10, -2, 8);
    pineSnow.closeSubpath();
    painter->setBrush(QColor(240, 249, 255, 195));
    painter->drawPath(pineSnow);

    // Tiny glossy ornaments
    const auto drawOrnament = [painter](qreal x, qreal y, qreal r, const QColor& body) {
        QRadialGradient grad(QPointF(x - r * 0.3, y - r * 0.3), r * 1.4);
        grad.setColorAt(0.0, body.lighter(130));
        grad.setColorAt(1.0, body.darker(115));
        painter->setPen(Qt::NoPen);
        painter->setBrush(grad);
        painter->drawEllipse(QPointF(x, y), r, r);
        painter->setBrush(QColor(255, 255, 255, 200));
        painter->drawEllipse(QPointF(x - r * 0.32, y - r * 0.32), r * 0.28, r * 0.28);
    };

    drawOrnament(28.0, 15.0, 3.8, QColor(251, 191, 36));
    drawOrnament(50.0, 11.0, 3.0, dirSign > 0.0 ? QColor(125, 211, 252) : QColor(244, 63, 94));

    painter->restore();
}

}  // namespace

void paintAmbientGlow(QPainter* painter, const QRect& rect)
{
    if (!painter || rect.isEmpty()) {
        return;
    }
    const int w = rect.width();
    const int h = rect.height();
    const int dpr = WinterOverlayCache::dprKey(painter);

    const QPixmap& cached = WinterOverlayCache::ambientGlow(w, h, dpr, [w, h](QPainter* p) {
        p->setPen(Qt::NoPen);
        QRadialGradient frostTop(QPointF(w * 0.25, h * 0.02), w * 0.55);
        frostTop.setColorAt(0.0, QColor(56, 189, 248, 38));
        frostTop.setColorAt(1.0, QColor(10, 15, 26, 0));
        p->setBrush(frostTop);
        p->drawRect(0, 0, w, h);

        QRadialGradient warmHalo(QPointF(w * 0.78, h * 0.36), std::min(w, h) * 0.44);
        warmHalo.setColorAt(0.0, QColor(251, 191, 36, 30));
        warmHalo.setColorAt(1.0, QColor(10, 15, 26, 0));
        p->setBrush(warmHalo);
        p->drawRect(0, 0, w, h);
    });

    painter->drawPixmap(rect.topLeft(), cached);
}

void paintSnow(QPainter* painter, const QRect& rect, qreal phaseSeconds, bool animate)
{
    if (!painter || rect.isEmpty()) {
        return;
    }
    const qreal w = rect.width();
    const qreal h = rect.height();
    const qreal t = animate ? phaseSeconds : 0.0;
    const int dpr = WinterOverlayCache::dprKey(painter);
    const QPixmap& bokeh = WinterOverlayCache::bokehSprite(dpr);
    const QPixmap& crystal = WinterOverlayCache::crystalSprite(dpr);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setRenderHint(QPainter::SmoothPixmapTransform, true);

    for (const FlakeSeed& f : kFlakes) {
        const qreal yFrac = std::fmod(f.yOffset + t * f.speed, 1.0);
        const qreal x = rect.left() + f.xFrac * w + (animate ? std::sin(t * f.driftFreq + f.yOffset * 10.0) * f.driftAmp : 0.0);
        const qreal y = rect.top() + yFrac * h;
        const int alpha = animate ? f.alpha : static_cast<int>(f.alpha * 0.75);

        if (f.kind == 1) {
            painter->setOpacity(static_cast<qreal>(alpha) / 255.0);
            painter->drawPixmap(QRectF(x - f.radius, y - f.radius, f.radius * 2.0, f.radius * 2.0), bokeh, QRectF(bokeh.rect()));
            painter->setOpacity(1.0);
        } else if (f.kind == 2) {
            const qreal rotDeg = (animate ? (t * 0.45 * (f.yOffset > 0.5 ? 1.0 : -1.0) + f.yOffset * 6.0) : f.yOffset * 6.0) * 57.2957795;
            const qreal sz = f.radius * 2.35;
            painter->save();
            painter->translate(x, y);
            painter->rotate(rotDeg);
            painter->setOpacity(static_cast<qreal>(alpha) / 255.0);
            painter->drawPixmap(QRectF(-sz * 0.5, -sz * 0.5, sz, sz), crystal, QRectF(crystal.rect()));
            painter->restore();
        } else {
            painter->setPen(Qt::NoPen);
            painter->setBrush(QColor(248, 250, 252, alpha));
            painter->drawEllipse(QPointF(x, y), f.radius, f.radius);
        }
    }

    const qreal p1 = animate ? (0.45 + 0.55 * (0.5 + 0.5 * std::sin(t * 1.9))) : 0.78;
    const qreal p2 = animate ? (0.40 + 0.60 * (0.5 + 0.5 * std::sin(t * 2.3 + 1.8))) : 0.70;
    const qreal p3 = animate ? (0.38 + 0.62 * (0.5 + 0.5 * std::sin(t * 1.7 + 3.4))) : 0.62;
    drawSparkle(painter, QPointF(rect.left() + w * 0.86, rect.top() + h * 0.25), 5.8 * (0.85 + 0.20 * p1), QColor(253, 230, 138, static_cast<int>(215 * p1)));
    drawSparkle(painter, QPointF(rect.left() + w * 0.67, rect.top() + h * 0.20), 4.6 * (0.85 + 0.20 * p2), QColor(186, 230, 253, static_cast<int>(205 * p2)));
    drawSparkle(painter, QPointF(rect.left() + w * 0.90, rect.top() + h * 0.52), 4.4 * (0.85 + 0.20 * p3), QColor(251, 191, 36, static_cast<int>(195 * p3)));

    painter->restore();
}

void paintSnowDrift(QPainter* painter, const QRect& rect, qreal phaseSeconds, bool animate)
{
    if (!painter || rect.width() < 120 || rect.height() < 120) {
        return;
    }

    // Matte powdery snowbanks accumulating gently over ~18s, quantized so static cache hits after growth.
    const int accumBucket = animate ? static_cast<int>(std::clamp(phaseSeconds / 18.0, 0.0, 1.0) * 60.0) : -1;
    const qreal accum = (accumBucket < 0) ? 0.94 : (0.66 + 0.34 * (static_cast<qreal>(accumBucket) / 60.0));
    const qreal left = rect.left();
    const qreal right = rect.right() + 1.0;
    const qreal bottom = rect.bottom() + 1.0;
    const qreal w = right - left;
    const qreal frontH = 29.0 * accum;
    constexpr int kStripH = 58;
    const int dpr = WinterOverlayCache::dprKey(painter);

    const QPixmap& cached = WinterOverlayCache::snowDrift(rect.width(), kStripH, dpr, accumBucket, [w, accum](QPainter* p) {
        const qreal b = kStripH;
        const qreal backH = 44.0 * accum;
        const qreal fH = 29.0 * accum;

        QPainterPath backPath;
        backPath.moveTo(0.0, b);
        backPath.lineTo(0.0, b - backH * 1.08);
        backPath.cubicTo(w * 0.14, b - backH * 1.16, w * 0.28, b - backH * 0.46, w * 0.46, b - backH * 0.58);
        backPath.cubicTo(w * 0.66, b - backH * 0.72, w * 0.84, b - backH * 0.52, w, b - backH * 1.02);
        backPath.lineTo(w, b);
        backPath.closeSubpath();

        QLinearGradient backGrad(0.0, b - backH * 1.18, 0.0, b);
        backGrad.setColorAt(0.0, QColor(226, 234, 242, 255));
        backGrad.setColorAt(1.0, QColor(192, 204, 218, 255));
        p->setPen(Qt::NoPen);
        p->setBrush(backGrad);
        p->drawPath(backPath);

        QPainterPath frontPath;
        frontPath.moveTo(0.0, b);
        frontPath.lineTo(0.0, b - fH * 1.02);
        frontPath.cubicTo(w * 0.13, b - fH * 1.18, w * 0.27, b - fH * 0.62, w * 0.45, b - fH * 0.80);
        frontPath.cubicTo(w * 0.64, b - fH * 0.98, w * 0.80, b - fH * 0.60, w, b - fH * 0.96);
        frontPath.lineTo(w, b);
        frontPath.closeSubpath();

        QLinearGradient frontGrad(0.0, b - fH * 1.2, 0.0, b);
        frontGrad.setColorAt(0.0, QColor(248, 250, 253, 255));
        frontGrad.setColorAt(0.55, QColor(234, 240, 246, 255));
        frontGrad.setColorAt(1.0, QColor(206, 216, 228, 255));
        p->setBrush(frontGrad);
        p->drawPath(frontPath);

        QPainterPath frontCrest;
        frontCrest.moveTo(0.0, b - fH * 1.02);
        frontCrest.cubicTo(w * 0.13, b - fH * 1.18, w * 0.27, b - fH * 0.62, w * 0.45, b - fH * 0.80);
        frontCrest.cubicTo(w * 0.64, b - fH * 0.98, w * 0.80, b - fH * 0.60, w, b - fH * 0.96);
        p->setPen(QPen(QColor(255, 255, 255, 200), 1.0));
        p->setBrush(Qt::NoBrush);
        p->drawPath(frontCrest);

        p->save();
        p->setClipPath(frontPath);
        p->setPen(Qt::NoPen);
        for (int i = 0; i < 84; ++i) {
            const qreal fx = std::fmod(i * 31.7, w);
            const qreal fy = b - fH * (0.10 + std::fmod(i * 0.173, 0.84));
            p->setBrush((i % 2 == 0) ? QColor(255, 255, 255, 195) : QColor(186, 198, 214, 145));
            const qreal r = (i % 4 == 0) ? 1.4 : 0.9;
            p->drawEllipse(QPointF(fx, fy), r, r);
        }
        p->restore();

        p->setPen(QPen(QColor(172, 186, 204, 175), 1.0));
        p->drawLine(QPointF(0.0, b - 0.5), QPointF(w, b - 0.5));
    });

    painter->drawPixmap(QPointF(left, bottom - kStripH), cached);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    const qreal twinkleA = animate ? (0.5 + 0.5 * std::sin(phaseSeconds * 2.2)) : 0.75;
    const qreal twinkleB = animate ? (0.5 + 0.5 * std::sin(phaseSeconds * 1.8 + 2.1)) : 0.65;
    drawSparkle(painter, QPointF(left + w * 0.16, bottom - frontH * 0.64), 2.8, QColor(255, 255, 255, static_cast<int>(150 + 85 * twinkleA)));
    drawSparkle(painter, QPointF(left + w * 0.44, bottom - frontH * 0.52), 2.4, QColor(255, 255, 255, static_cast<int>(140 + 80 * twinkleB)));
    drawSparkle(painter, QPointF(left + w * 0.83, bottom - frontH * 0.58), 2.7, QColor(255, 255, 255, static_cast<int>(145 + 85 * twinkleA)));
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
    const int bulbCount = std::clamp(static_cast<int>(width / 66.0), 6, 18);
    constexpr int kStripH = 34;
    const int dpr = WinterOverlayCache::dprKey(painter);

    const QPixmap& base = WinterOverlayCache::garlandBase(rect.width(), kStripH, dpr, [width, segments, segW, bulbCount](QPainter* p) {
        QPainterPath wire;
        wire.moveTo(0.0, 1.5);
        for (int i = 0; i < segments; ++i) {
            const qreal x0 = i * segW;
            wire.quadTo(x0 + segW * 0.5, 12.0, x0 + segW, 1.5);
        }
        p->setPen(QPen(QColor(148, 163, 184, 96), 1.2));
        p->setBrush(Qt::NoBrush);
        p->drawPath(wire);

        p->setPen(Qt::NoPen);
        p->setBrush(QColor(100, 116, 139, 230));
        for (int i = 0; i < bulbCount; ++i) {
            const qreal x = ((static_cast<qreal>(i) + 0.5) / bulbCount) * width;
            const qreal localPos = std::fmod(x, segW) / segW;
            const qreal yWire = 1.5 + 2.0 * localPos * (1.0 - localPos) * 10.5;
            p->drawRoundedRect(QRectF(x - 1.5, yWire - 0.5, 3.0, 2.8), 0.7, 0.7);
        }

        drawPineCorner(p, 0.0, 0.0, 1.0);
        drawPineCorner(p, width, 0.0, -1.0);
    });

    painter->drawPixmap(QPointF(left, top), base);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setPen(Qt::NoPen);
    for (int i = 0; i < bulbCount; ++i) {
        const qreal x = left + ((static_cast<qreal>(i) + 0.5) / bulbCount) * width;
        const qreal localPos = std::fmod(x - left, segW) / segW;
        const qreal yWire = top + 1.5 + 2.0 * localPos * (1.0 - localPos) * 10.5;

        const QColor c(kBulbColors[static_cast<size_t>(i) % kBulbColors.size()]);
        const qreal pulse = animate ? (0.76 + 0.24 * std::sin(phaseSeconds * 2.1 + i * 0.9)) : 0.92;
        const qreal yBulb = yWire + 5.6;

        QRadialGradient glow(QPointF(x, yBulb), 10.5);
        QColor gInner = c;
        gInner.setAlpha(static_cast<int>(88 * pulse));
        QColor gOuter = c;
        gOuter.setAlpha(0);
        glow.setColorAt(0.0, gInner);
        glow.setColorAt(1.0, gOuter);
        painter->setBrush(glow);
        painter->drawEllipse(QPointF(x, yBulb), 10.5, 10.5);

        QPainterPath bulb;
        bulb.moveTo(x, yWire + 1.8);
        bulb.cubicTo(x + 3.6, yWire + 4.0, x + 3.0, yWire + 8.6, x, yWire + 9.4);
        bulb.cubicTo(x - 3.0, yWire + 8.6, x - 3.6, yWire + 4.0, x, yWire + 1.8);
        QColor core = c;
        core.setAlpha(static_cast<int>(248 * pulse));
        painter->setBrush(core);
        painter->drawPath(bulb);

        painter->setBrush(QColor(255, 255, 255, static_cast<int>(185 * pulse)));
        painter->drawEllipse(QPointF(x - 0.9, yWire + 4.5), 0.85, 0.85);
    }
    painter->restore();
}

}  // namespace WinterOverlay
