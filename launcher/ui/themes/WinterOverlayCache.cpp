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
#include "WinterOverlayCache.h"

#include <QColor>
#include <QPainter>
#include <QPaintDevice>
#include <QPen>
#include <QRadialGradient>
#include <cmath>

namespace WinterOverlayCache {

namespace {
QPixmap makeTransparentPixmap(int logicalW, int logicalH, int dprMilli)
{
    const qreal dpr = std::max<qreal>(1.0, static_cast<qreal>(dprMilli) / 1000.0);
    QPixmap pm(std::max(1, static_cast<int>(std::ceil(logicalW * dpr))),
               std::max(1, static_cast<int>(std::ceil(logicalH * dpr))));
    pm.setDevicePixelRatio(dpr);
    pm.fill(Qt::transparent);
    return pm;
}

struct AmbientEntry {
    int width = 0;
    int height = 0;
    int dprMilli = 0;
    QPixmap pixmap;
};

struct DriftEntry {
    int width = 0;
    int stripHeight = 0;
    int dprMilli = 0;
    int accumBucket = -999;
    QPixmap pixmap;
};

struct GarlandEntry {
    int width = 0;
    int stripHeight = 0;
    int dprMilli = 0;
    QPixmap pixmap;
};

struct SpriteEntry {
    int dprMilli = 0;
    QPixmap pixmap;
};
}  // namespace

int dprKey(const QPainter* painter)
{
    if (!painter || !painter->device()) {
        return 1000;
    }
    return qRound(std::max<qreal>(1.0, painter->device()->devicePixelRatioF()) * 1000.0);
}

const QPixmap& ambientGlow(int width, int height, int dprMilli, const std::function<void(QPainter*)>& render)
{
    static AmbientEntry cache;
    if (cache.width != width || cache.height != height || cache.dprMilli != dprMilli || cache.pixmap.isNull()) {
        cache.width = width;
        cache.height = height;
        cache.dprMilli = dprMilli;
        cache.pixmap = makeTransparentPixmap(width, height, dprMilli);
        QPainter p(&cache.pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        render(&p);
    }
    return cache.pixmap;
}

const QPixmap& snowDrift(int width, int stripHeight, int dprMilli, int accumBucket, const std::function<void(QPainter*)>& render)
{
    static DriftEntry cache;
    if (cache.width != width || cache.stripHeight != stripHeight || cache.dprMilli != dprMilli || cache.accumBucket != accumBucket ||
        cache.pixmap.isNull()) {
        cache.width = width;
        cache.stripHeight = stripHeight;
        cache.dprMilli = dprMilli;
        cache.accumBucket = accumBucket;
        cache.pixmap = makeTransparentPixmap(width, stripHeight, dprMilli);
        QPainter p(&cache.pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        render(&p);
    }
    return cache.pixmap;
}

const QPixmap& garlandBase(int width, int stripHeight, int dprMilli, const std::function<void(QPainter*)>& render)
{
    static GarlandEntry cache;
    if (cache.width != width || cache.stripHeight != stripHeight || cache.dprMilli != dprMilli || cache.pixmap.isNull()) {
        cache.width = width;
        cache.stripHeight = stripHeight;
        cache.dprMilli = dprMilli;
        cache.pixmap = makeTransparentPixmap(width, stripHeight, dprMilli);
        QPainter p(&cache.pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        render(&p);
    }
    return cache.pixmap;
}

const QPixmap& bokehSprite(int dprMilli)
{
    static SpriteEntry cache;
    if (cache.dprMilli != dprMilli || cache.pixmap.isNull()) {
        constexpr int kSize = 18;
        constexpr qreal kCenter = kSize * 0.5;
        cache.dprMilli = dprMilli;
        cache.pixmap = makeTransparentPixmap(kSize, kSize, dprMilli);
        QPainter p(&cache.pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        QRadialGradient g(QPointF(kCenter, kCenter), kCenter - 0.5);
        g.setColorAt(0.0, QColor(240, 249, 255, 255));
        g.setColorAt(1.0, QColor(224, 242, 254, 0));
        p.setPen(Qt::NoPen);
        p.setBrush(g);
        p.drawEllipse(QPointF(kCenter, kCenter), kCenter - 0.5, kCenter - 0.5);
    }
    return cache.pixmap;
}

const QPixmap& crystalSprite(int dprMilli)
{
    static SpriteEntry cache;
    if (cache.dprMilli != dprMilli || cache.pixmap.isNull()) {
        constexpr int kSize = 18;
        constexpr qreal kCenter = kSize * 0.5;
        constexpr qreal kRadius = 7.2;
        cache.dprMilli = dprMilli;
        cache.pixmap = makeTransparentPixmap(kSize, kSize, dprMilli);
        QPainter p(&cache.pixmap);
        p.setRenderHint(QPainter::Antialiasing, true);
        p.translate(kCenter, kCenter);
        p.setPen(QPen(QColor(240, 249, 255, 255), 1.35, Qt::SolidLine, Qt::RoundCap));
        p.setBrush(Qt::NoBrush);
        for (int i = 0; i < 6; ++i) {
            p.rotate(60.0);
            p.drawLine(QPointF(0, 0), QPointF(0, -kRadius));
            const qreal b1 = -kRadius * 0.62;
            const qreal bl = kRadius * 0.28;
            p.drawLine(QPointF(0, b1), QPointF(-bl, b1 - bl * 0.75));
            p.drawLine(QPointF(0, b1), QPointF(bl, b1 - bl * 0.75));
        }
    }
    return cache.pixmap;
}

}  // namespace WinterOverlayCache
