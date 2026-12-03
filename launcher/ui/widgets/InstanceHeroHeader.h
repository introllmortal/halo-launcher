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

#include <QColor>
#include <QIcon>
#include <QPixmap>
#include <QString>
#include <QWidget>

class BaseInstance;
class QContextMenuEvent;
class QLayout;
class QPaintEvent;
class QVBoxLayout;

class InstanceHeroHeader : public QWidget {
    Q_OBJECT
   public:
    explicit InstanceHeroHeader(QWidget* parent = nullptr);

    void setContentLayout(QLayout* headerLayout);
    void setInstance(BaseInstance* instance, const QIcon& fallbackIcon);
    void retranslateUi();

   signals:
    void bannerChanged();

   protected:
    void paintEvent(QPaintEvent* event) override;
    void contextMenuEvent(QContextMenuEvent* event) override;

   private:
    void reloadArtwork(const QIcon& fallbackIcon);
    void chooseCustomBanner();
    void resetCustomBanner();
    QString findExistingBannerPath() const;
    static QColor extractDominantAccent(const QIcon& icon);

    QVBoxLayout* m_rootLayout = nullptr;
    QString m_instanceRoot;
    QIcon m_fallbackIcon;
    QString m_cachedBannerKey;
    QPixmap m_bannerPixmap;
    QString m_cachedAccentKey;
    QColor m_accentColor = QColor(31, 58, 95);
};
