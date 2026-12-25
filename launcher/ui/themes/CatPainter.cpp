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
 */

#include "ui/themes/CatPainter.h"
#include <QPixmap>
#include "Application.h"
#include "settings/SettingsObject.h"

CatPainter::CatPainter(const QString& path, QObject* parent) : QObject(parent)
{
    // Attempt to load as a movie
    m_movie = new QMovie(path, QByteArray(), this);
    if (m_movie->isValid()) {
        // Start the animation if it's a valid movie file
        connect(m_movie, &QMovie::frameChanged, this, &CatPainter::updateFrame);
        m_movie->start();
    } else {
        // Otherwise, load it as a static image
        delete m_movie;
        m_movie = nullptr;

        m_image = QPixmap(path);
    }
}

void CatPainter::paint(QPainter* painter, const QRect& viewport)
{
    const bool isMovie = (m_movie && m_movie->isValid());
    const QPixmap& frame = isMovie ? m_movie->currentPixmap() : m_image;
    if (frame.isNull()) {
        return;
    }

    const QString fit = APPLICATION->settings()->get("CatFit").toString();
    const qreal dpr = (painter->device() && painter->device()->devicePixelRatioF() > 0.0) ? painter->device()->devicePixelRatioF() : 1.0;

    auto computeScaled = [&]() -> QPixmap {
        int widWidth = qRound(viewport.width() * dpr);
        int widHeight = qRound(viewport.height() * dpr);
        auto aspectMode = Qt::IgnoreAspectRatio;
        if (fit == QLatin1String("fill")) {
            aspectMode = Qt::KeepAspectRatio;
        } else if (fit == QLatin1String("fit")) {
            aspectMode = Qt::KeepAspectRatio;
            if (frame.width() < widWidth)
                widWidth = frame.width();
            if (frame.height() < widHeight)
                widHeight = frame.height();
        }
        QPixmap scaled = frame.scaled(widWidth, widHeight, aspectMode, Qt::SmoothTransformation);
        scaled.setDevicePixelRatio(dpr);
        return scaled;
    };

    QPixmap pixmap;
    if (isMovie) {
        pixmap = computeScaled();
    } else {
        if (m_scaledCache.isNull() || m_cachedViewportSize != viewport.size() || m_cachedFit != fit || !qFuzzyCompare(m_cachedDpr, dpr)) {
            m_scaledCache = computeScaled();
            m_cachedViewportSize = viewport.size();
            m_cachedFit = fit;
            m_cachedDpr = dpr;
        }
        pixmap = m_scaledCache;
    }

    painter->setOpacity(APPLICATION->settings()->get("CatOpacity").toFloat() / 100.0f);
    const QSize logicalSize = pixmap.deviceIndependentSize().toSize();
    QRect rectOfPixmap(QPoint(0, 0), logicalSize);
    rectOfPixmap.moveBottomRight(viewport.bottomRight());
    painter->drawPixmap(rectOfPixmap.topLeft(), pixmap);
    painter->setOpacity(1.0);
}
