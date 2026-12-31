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

#include <QEvent>
#include <QLinearGradient>
#include <QPainterPath>
#include <QWidget>
#include <algorithm>
#include <cmath>

#include "ui/themes/SeasonalTheme.h"

namespace WinterOverlay {

namespace {

class SnowCapOverlayWidget final : public QWidget {
   public:
    SnowCapOverlayWidget(QWidget* target, qreal heightPx, qreal cornerRadius)
        : QWidget(target), m_target(target), m_heightPx(heightPx), m_cornerRadius(cornerRadius)
    {
        setAttribute(Qt::WA_TransparentForMouseEvents, true);
        setAttribute(Qt::WA_NoSystemBackground, true);
        setAttribute(Qt::WA_TranslucentBackground, true);
        setFocusPolicy(Qt::NoFocus);
        syncGeometry();
        if (m_target) {
            m_target->installEventFilter(this);
        }
        raise();
    }

   protected:
    bool eventFilter(QObject* watched, QEvent* event) override
    {
        if (watched == m_target && (event->type() == QEvent::Resize || event->type() == QEvent::Show || event->type() == QEvent::Move)) {
            syncGeometry();
            raise();
        }
        return QWidget::eventFilter(watched, event);
    }

    void paintEvent(QPaintEvent*) override
    {
        if (!SeasonalTheme::isWinterThemeActive() || !m_target) {
            return;
        }
        QPainter painter(this);
        painter.setRenderHint(QPainter::Antialiasing, true);
        paintSnowCap(&painter, QRectF(0.0, 0.0, m_target->width(), m_target->height()), m_heightPx, m_cornerRadius);
    }

   private:
    void syncGeometry()
    {
        if (!m_target) {
            return;
        }
        const int h = std::max(12, static_cast<int>(std::ceil(m_heightPx + m_cornerRadius)) + 4);
        setGeometry(0, 0, m_target->width(), std::min(h, m_target->height()));
    }

    QWidget* m_target = nullptr;
    qreal m_heightPx = 5.5;
    qreal m_cornerRadius = 7.0;
};

}  // namespace

void paintSnowCap(QPainter* painter, const QRectF& rect, qreal heightPx, qreal cornerRadius)
{
    if (!painter || rect.width() < 24.0 || heightPx <= 0.5) {
        return;
    }

    const qreal left = rect.left();
    const qreal right = rect.right();
    const qreal top = rect.top();
    const qreal w = right - left;
    const qreal r = std::clamp(cornerRadius, 0.0, std::min(w * 0.35, rect.height() * 0.45));
    const qreal baseThick = std::max(2.6, heightPx * 0.72);
    const qreal edgeDrop = std::min(baseThick + r * 0.25, rect.height() * 0.40);

    // Gentle matte powdery snow blanket hugging the full top width (no liquid wave drips)
    QPainterPath snow;
    snow.moveTo(left - 1.0, top - 1.0);
    snow.lineTo(right + 1.0, top - 1.0);
    snow.lineTo(right + 1.0, top + edgeDrop);
    snow.cubicTo(right - w * 0.12, top + baseThick * 1.18, right - w * 0.24, top + baseThick * 0.82, right - w * 0.36, top + baseThick * 1.04);
    snow.cubicTo(right - w * 0.50, top + baseThick * 1.24, right - w * 0.64, top + baseThick * 0.78, right - w * 0.78, top + baseThick * 1.06);
    snow.cubicTo(left + w * 0.12, top + baseThick * 1.20, left + w * 0.04, top + edgeDrop * 0.96, left - 1.0, top + edgeDrop);
    snow.closeSubpath();

    QPainterPath clipPath;
    clipPath.addRoundedRect(rect.adjusted(0.5, 0.5, -0.5, -0.5), r, r);

    painter->save();
    painter->setRenderHint(QPainter::Antialiasing, true);
    painter->setClipPath(clipPath);

    // Soft feathered two-pass contact shadow grounding the snow onto the surface beneath
    painter->save();
    painter->translate(0.0, 1.8);
    painter->setPen(Qt::NoPen);
    painter->setBrush(QColor(15, 23, 42, 32));
    painter->drawPath(snow);
    painter->translate(0.0, -0.9);
    painter->setBrush(QColor(15, 23, 42, 48));
    painter->drawPath(snow);
    painter->restore();

    // Matte neutral snow fill (powdery white -> soft overcast grey-white, zero cyan/water tint)
    QLinearGradient fill(0.0, top, 0.0, top + std::max(edgeDrop, baseThick * 1.3));
    fill.setColorAt(0.0, QColor(249, 251, 253, 255));
    fill.setColorAt(0.62, QColor(235, 240, 246, 255));
    fill.setColorAt(1.0, QColor(208, 218, 230, 255));
    painter->setPen(Qt::NoPen);
    painter->setBrush(fill);
    painter->drawPath(snow);

    // Subtle crisp top highlight hugging the rounded rim
    painter->setPen(QPen(QColor(255, 255, 255, 195), 0.8));
    painter->drawLine(QPointF(left + r * 0.6, top + 0.8), QPointF(right - r * 0.6, top + 0.8));

    // Tiny subtle snow grain specks along the blanket
    const int speckCount = std::clamp(static_cast<int>(w / 12.0), 8, 24);
    for (int i = 0; i < speckCount; ++i) {
        const qreal sx = left + (static_cast<qreal>(i) + 0.5) * (w / speckCount);
        const qreal sy = top + 1.1 + std::fmod(i * 1.37, std::max(1.0, baseThick * 0.68));
        painter->setBrush((i % 2 == 0) ? QColor(255, 255, 255, 200) : QColor(186, 198, 214, 138));
        painter->drawEllipse(QPointF(sx, sy), 0.9, 0.72);
    }

    painter->restore();
}

void installSnowCap(QWidget* target, qreal heightPx, qreal cornerRadius)
{
    if (!target) {
        return;
    }
    auto* overlay = new SnowCapOverlayWidget(target, heightPx, cornerRadius);
    overlay->show();
}

}  // namespace WinterOverlay
