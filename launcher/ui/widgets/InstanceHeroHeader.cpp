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
#include "InstanceHeroHeader.h"

#include <QContextMenuEvent>
#include <QFile>
#include <QFileDialog>
#include <QFileInfo>
#include <QImage>
#include <QImageReader>
#include <QLayout>
#include <QLinearGradient>
#include <QMenu>
#include <QPaintEvent>
#include <QPainter>
#include <QPainterPath>
#include <QVBoxLayout>

#include "BaseInstance.h"
#include "FileSystem.h"

namespace {
const QStringList& candidateBannerNames()
{
    static const QStringList names = {
        QStringLiteral("halo_banner.png"),
        QStringLiteral("halo_banner.jpg"),
        QStringLiteral("halo_banner.jpeg"),
        QStringLiteral("halo_banner.webp"),
        QStringLiteral("banner.png"),
        QStringLiteral("banner.jpg"),
    };
    return names;
}

const QStringList& managedBannerNames()
{
    static const QStringList names = {
        QStringLiteral("halo_banner.png"),
        QStringLiteral("halo_banner.jpg"),
        QStringLiteral("halo_banner.jpeg"),
        QStringLiteral("halo_banner.webp"),
    };
    return names;
}
}  // namespace

InstanceHeroHeader::InstanceHeroHeader(QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("instanceHeroHeader"));
    setAttribute(Qt::WA_StyledBackground, false);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    setMinimumHeight(118);

    m_rootLayout = new QVBoxLayout(this);
    m_rootLayout->setContentsMargins(10, 42, 10, 10);
    m_rootLayout->setSpacing(0);
    m_rootLayout->addStretch(1);

    retranslateUi();
}

void InstanceHeroHeader::setContentLayout(QLayout* headerLayout)
{
    if (!headerLayout) {
        return;
    }
    m_rootLayout->addLayout(headerLayout);
}

void InstanceHeroHeader::setInstance(BaseInstance* instance, const QIcon& fallbackIcon)
{
    m_instanceRoot = instance ? instance->instanceRoot() : QString();
    m_fallbackIcon = fallbackIcon;
    reloadArtwork(m_fallbackIcon);
    update();
}

void InstanceHeroHeader::retranslateUi()
{
    setToolTip(tr("Right-click to choose or reset instance banner"));
}

QString InstanceHeroHeader::findExistingBannerPath() const
{
    if (m_instanceRoot.isEmpty()) {
        return {};
    }
    for (const QString& fileName : candidateBannerNames()) {
        const QString fullPath = FS::PathCombine(m_instanceRoot, fileName);
        if (QFileInfo::exists(fullPath)) {
            return fullPath;
        }
    }
    return {};
}

QColor InstanceHeroHeader::extractDominantAccent(const QIcon& icon)
{
    const QColor fallbackColor(31, 66, 98);
    if (icon.isNull()) {
        return fallbackColor;
    }
    const QImage sampledImage = icon.pixmap(24, 24).toImage().convertToFormat(QImage::Format_ARGB32);
    if (sampledImage.isNull()) {
        return fallbackColor;
    }

    qint64 redSum = 0;
    qint64 greenSum = 0;
    qint64 blueSum = 0;
    qint64 pixelCount = 0;

    for (int yPos = 0; yPos < sampledImage.height(); ++yPos) {
        const auto* scanLine = reinterpret_cast<const QRgb*>(sampledImage.constScanLine(yPos));
        for (int xPos = 0; xPos < sampledImage.width(); ++xPos) {
            const QColor pixelColor = QColor::fromRgba(scanLine[xPos]);
            if (pixelColor.alpha() < 80) {
                continue;
            }
            const int luminance = (pixelColor.red() * 299 + pixelColor.green() * 587 + pixelColor.blue() * 114) / 1000;
            if (luminance < 22 || luminance > 240) {
                continue;
            }
            redSum += pixelColor.red();
            greenSum += pixelColor.green();
            blueSum += pixelColor.blue();
            ++pixelCount;
        }
    }

    if (pixelCount == 0) {
        return fallbackColor;
    }
    QColor averaged(static_cast<int>(redSum / pixelCount), static_cast<int>(greenSum / pixelCount),
                    static_cast<int>(blueSum / pixelCount));
    if (averaged.saturation() < 35) {
        return fallbackColor;
    }
    return averaged;
}

void InstanceHeroHeader::reloadArtwork(const QIcon& fallbackIcon)
{
    const QString bannerPath = findExistingBannerPath();
    if (!bannerPath.isEmpty()) {
        const QFileInfo bannerInfo(bannerPath);
        const QString nextKey = QStringLiteral("%1|%2").arg(bannerPath).arg(bannerInfo.lastModified().toMSecsSinceEpoch());
        if (m_cachedBannerKey != nextKey) {
            m_bannerPixmap = QPixmap(bannerPath);
            m_cachedBannerKey = nextKey;
        }
        return;
    }

    m_cachedBannerKey.clear();
    m_bannerPixmap = QPixmap();

    const QString accentKey = QString::number(fallbackIcon.cacheKey());
    if (m_cachedAccentKey != accentKey) {
        m_accentColor = extractDominantAccent(fallbackIcon);
        m_cachedAccentKey = accentKey;
    }
}

void InstanceHeroHeader::paintEvent(QPaintEvent* event)
{
    Q_UNUSED(event)
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF bounds = QRectF(rect()).adjusted(0.5, 0.5, -0.5, -0.5);
    QPainterPath clipPath;
    clipPath.addRoundedRect(bounds, 10.0, 10.0);
    painter.setClipPath(clipPath);

    if (!m_bannerPixmap.isNull()) {
        const QSize targetSize = size();
        const QPixmap scaledBanner =
            m_bannerPixmap.scaled(targetSize, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        const int cropX = qMax(0, (scaledBanner.width() - targetSize.width()) / 2);
        const int cropY = qMax(0, (scaledBanner.height() - targetSize.height()) / 3);
        painter.drawPixmap(rect(), scaledBanner, QRect(cropX, cropY, targetSize.width(), targetSize.height()));
    } else {
        QLinearGradient ambientGradient(bounds.topLeft(), bounds.bottomRight());
        QColor warmGlow = m_accentColor.darker(155);
        QColor coolShadow = m_accentColor.darker(260);
        ambientGradient.setColorAt(0.0, warmGlow);
        ambientGradient.setColorAt(0.52, coolShadow);
        ambientGradient.setColorAt(1.0, QColor(19, 24, 38));
        painter.fillRect(bounds, ambientGradient);
    }

    // Bottom Onyx vignette keeps icon, title, and status pills legible over any artwork.
    QLinearGradient vignetteGradient(QPointF(0.0, 0.0), QPointF(0.0, bounds.height()));
    vignetteGradient.setColorAt(0.0, QColor(19, 24, 38, m_bannerPixmap.isNull() ? 20 : 28));
    vignetteGradient.setColorAt(0.45, QColor(19, 24, 38, 165));
    vignetteGradient.setColorAt(1.0, QColor(19, 24, 38, 245));
    painter.fillRect(bounds, vignetteGradient);

    painter.setClipping(false);
    painter.setPen(QPen(QColor(46, 58, 84, 180), 1.0));
    painter.drawRoundedRect(bounds, 10.0, 10.0);
}

void InstanceHeroHeader::contextMenuEvent(QContextMenuEvent* event)
{
    if (m_instanceRoot.isEmpty()) {
        return;
    }
    QMenu menu(this);
    QAction* chooseAction = menu.addAction(tr("Choose Banner..."));
    QAction* resetAction = menu.addAction(tr("Reset Banner"));
    bool hasManagedBanner = false;
    for (const QString& fileName : managedBannerNames()) {
        if (QFileInfo::exists(FS::PathCombine(m_instanceRoot, fileName))) {
            hasManagedBanner = true;
            break;
        }
    }
    resetAction->setEnabled(hasManagedBanner);

    QAction* picked = menu.exec(event->globalPos());
    if (picked == chooseAction) {
        chooseCustomBanner();
    } else if (picked == resetAction) {
        resetCustomBanner();
    }
}

void InstanceHeroHeader::chooseCustomBanner()
{
    if (m_instanceRoot.isEmpty()) {
        return;
    }
    const QString filePath =
        QFileDialog::getOpenFileName(this, tr("Choose Instance Banner"), m_instanceRoot,
                                     tr("Images (*.png *.jpg *.jpeg *.webp)"));
    if (filePath.isEmpty()) {
        return;
    }

    QImageReader reader(filePath);
    reader.setAutoTransform(true);
    QImage loadedImage = reader.read();
    if (loadedImage.isNull()) {
        return;
    }
    if (loadedImage.width() > 1280) {
        loadedImage = loadedImage.scaledToWidth(1280, Qt::SmoothTransformation);
    }

    for (const QString& oldName : managedBannerNames()) {
        const QString oldPath = FS::PathCombine(m_instanceRoot, oldName);
        if (QFileInfo::exists(oldPath)) {
            QFile::remove(oldPath);
        }
    }

    const QString targetPath = FS::PathCombine(m_instanceRoot, QStringLiteral("halo_banner.png"));
    if (loadedImage.save(targetPath, "PNG")) {
        m_cachedBannerKey.clear();
        reloadArtwork(m_fallbackIcon);
        update();
        emit bannerChanged();
    }
}

void InstanceHeroHeader::resetCustomBanner()
{
    if (m_instanceRoot.isEmpty()) {
        return;
    }
    for (const QString& oldName : managedBannerNames()) {
        const QString oldPath = FS::PathCombine(m_instanceRoot, oldName);
        if (QFileInfo::exists(oldPath)) {
            QFile::remove(oldPath);
        }
    }
    m_cachedBannerKey.clear();
    m_bannerPixmap = QPixmap();
    reloadArtwork(m_fallbackIcon);
    update();
    emit bannerChanged();
}
