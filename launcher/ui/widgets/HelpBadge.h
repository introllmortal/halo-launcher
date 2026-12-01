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

#include <QString>
#include <QWidget>

class QVariantAnimation;
class QLabel;

/**
 * Compact circular '?' badge placed beside non-obvious controls to show plain-language explanations on hover/click.
 */
class HelpBadge final : public QWidget {
    Q_OBJECT

   public:
    explicit HelpBadge(const QString& helpText = QString(), QWidget* parent = nullptr);

    void setHelpText(const QString& helpText);
    QString helpText() const { return m_helpText; }

    /**
     * Attaches (or updates) a HelpBadge right after target inside its parent layout without duplicating badges.
     */
    static HelpBadge* attachTo(QWidget* target, const QString& helpText);

    /**
     * Builds a horizontal row widget holding a label + HelpBadge for C++ QFormLayout rows.
     */
    static QWidget* makeLabeledBadgeRow(const QString& labelText, const QString& helpText, QWidget* buddyWidget = nullptr,
                                        QWidget* parent = nullptr, QLabel** outLabel = nullptr);

    QSize sizeHint() const override { return QSize(16, 16); }
    QSize minimumSizeHint() const override { return QSize(16, 16); }

   protected:
    void enterEvent(QEnterEvent* event) override;
    void leaveEvent(QEvent* event) override;
    void mousePressEvent(QMouseEvent* event) override;
    bool event(QEvent* event) override;
    void paintEvent(QPaintEvent* event) override;

   private:
    void animateHover(qreal target);
    void showRichTooltip();

    QString m_helpText;
    QVariantAnimation* m_hoverAnim = nullptr;
    qreal m_hoverProgress = 0.0;
};
