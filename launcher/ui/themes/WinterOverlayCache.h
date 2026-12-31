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

#include <QPixmap>
#include <QtGlobal>
#include <functional>

class QPainter;

namespace WinterOverlayCache {

/// Returns DPR rounded to thousandths for cache keys.
int dprKey(const QPainter* painter);

/// Returns a cached full-rect ambient glow pixmap (rebuilt only on size/DPR change).
const QPixmap& ambientGlow(int width, int height, int dprMilli, const std::function<void(QPainter*)>& render);

/// Returns a cached bottom snowdrift strip pixmap (rebuilt only on width/DPR/growth-step change).
const QPixmap& snowDrift(int width, int stripHeight, int dprMilli, int accumBucket, const std::function<void(QPainter*)>& render);

/// Returns a cached top garland wire + pine corners strip pixmap (rebuilt only on width/DPR change).
const QPixmap& garlandBase(int width, int stripHeight, int dprMilli, const std::function<void(QPainter*)>& render);

/// Returns a cached white bokeh puff sprite (scaled on blit).
const QPixmap& bokehSprite(int dprMilli);

/// Returns a cached white 6-arm crystal snowflake sprite (rotated & scaled on blit).
const QPixmap& crystalSprite(int dprMilli);

}  // namespace WinterOverlayCache
