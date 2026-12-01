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
#include "HelpBadge.h"

#include <QAbstractButton>
#include <QBoxLayout>
#include <QCheckBox>
#include <QEasingCurve>
#include <QEvent>
#include <QFormLayout>
#include <QGridLayout>
#include <QHelpEvent>
#include <QLabel>
#include <QMouseEvent>
#include <QPainter>
#include <QPointer>
#include <QRadioButton>
#include <QToolTip>
#include <QVariantAnimation>

#include "ui/widgets/UiAnimations.h"

namespace {
constexpr auto kHelpBadgeProp = "_haloHelpBadgeWidget";

QString formatHelpHtml(const QString& plainText)
{
    if (plainText.isEmpty()) {
        return {};
    }
    QString escaped = plainText.toHtmlEscaped();
    escaped.replace(QLatin1Char('\n'), QStringLiteral("<br/>"));
    return QStringLiteral("<div style=\"max-width:320px;line-height:1.35;\">%1</div>").arg(escaped);
}

QColor lerpBadgeColor(const QColor& from, const QColor& to, qreal factor)
{
    const qreal clamped = qBound<qreal>(0.0, factor, 1.0);
    return QColor::fromRgbF(from.redF() + (to.redF() - from.redF()) * clamped,
                            from.greenF() + (to.greenF() - from.greenF()) * clamped,
                            from.blueF() + (to.blueF() - from.blueF()) * clamped,
                            from.alphaF() + (to.alphaF() - from.alphaF()) * clamped);
}

QLayout* findDirectOwnerLayout(QLayout* root, QWidget* target)
{
    if (!root || !target) {
        return nullptr;
    }
    for (int i = 0; i < root->count(); ++i) {
        QLayoutItem* item = root->itemAt(i);
        if (!item) {
            continue;
        }
        if (item->widget() == target) {
            return root;
        }
        if (QLayout* childLayout = item->layout()) {
            if (QLayout* found = findDirectOwnerLayout(childLayout, target)) {
                return found;
            }
        }
    }
    return nullptr;
}

bool wantsTrailingStretch(const QWidget* target)
{
    return qobject_cast<const QAbstractButton*>(target) != nullptr || qobject_cast<const QLabel*>(target) != nullptr;
}
}  // namespace

HelpBadge::HelpBadge(const QString& helpText, QWidget* parent) : QWidget(parent)
{
    setObjectName(QStringLiteral("haloHelpBadge"));
    setFixedSize(16, 16);
    setSizePolicy(QSizePolicy::Fixed, QSizePolicy::Fixed);
    setCursor(Qt::PointingHandCursor);
    setFocusPolicy(Qt::NoFocus);
    setAttribute(Qt::WA_Hover, true);

    m_hoverAnim = new QVariantAnimation(this);
    m_hoverAnim->setDuration(140);
    m_hoverAnim->setEasingCurve(QEasingCurve::OutCubic);
    connect(m_hoverAnim, &QVariantAnimation::valueChanged, this, [this](const QVariant& value) {
        m_hoverProgress = value.toReal();
        update();
    });

    setHelpText(helpText);
}

void HelpBadge::setHelpText(const QString& helpText)
{
    m_helpText = helpText;
    setToolTip(formatHelpHtml(helpText));
    setVisible(!helpText.isEmpty());
}

void HelpBadge::showRichTooltip()
{
    if (m_helpText.isEmpty()) {
        return;
    }
    const QPoint globalPos = mapToGlobal(QPoint(width() / 2, height()));
    QToolTip::showText(globalPos, formatHelpHtml(m_helpText), this);
}

void HelpBadge::enterEvent(QEnterEvent* event)
{
    animateHover(1.0);
    QWidget::enterEvent(event);
}

void HelpBadge::leaveEvent(QEvent* event)
{
    animateHover(0.0);
    QWidget::leaveEvent(event);
}

void HelpBadge::mousePressEvent(QMouseEvent* event)
{
    if (event->button() == Qt::LeftButton) {
        showRichTooltip();
        event->accept();
        return;
    }
    QWidget::mousePressEvent(event);
}

bool HelpBadge::event(QEvent* ev)
{
    if (ev->type() == QEvent::ToolTip) {
        showRichTooltip();
        return true;
    }
    return QWidget::event(ev);
}

void HelpBadge::animateHover(qreal target)
{
    if (!UiAnimations::animationsEnabled() || !isVisible()) {
        m_hoverAnim->stop();
        m_hoverProgress = target;
        update();
        return;
    }
    m_hoverAnim->stop();
    m_hoverAnim->setStartValue(m_hoverProgress);
    m_hoverAnim->setEndValue(target);
    m_hoverAnim->start();
}

void HelpBadge::paintEvent(QPaintEvent*)
{
    QPainter painter(this);
    painter.setRenderHint(QPainter::Antialiasing, true);

    const bool dark = palette().color(QPalette::Window).lightness() < 128;
    const QColor baseFill = dark ? QColor(33, 41, 62, 200) : QColor(226, 232, 240, 220);
    const QColor hoverFill = dark ? QColor(14, 116, 144, 150) : QColor(186, 230, 253, 240);
    const QColor baseBorder = dark ? QColor(74, 92, 130, 220) : QColor(148, 163, 184, 220);
    const QColor hoverBorder(56, 189, 248, 235);
    const QColor baseText = dark ? QColor(148, 163, 184) : QColor(71, 85, 105);
    const QColor hoverText = dark ? QColor(224, 242, 254) : QColor(3, 105, 161);

    const QRectF bounds = QRectF(rect()).adjusted(1.5, 1.5, -1.5, -1.5);
    painter.setPen(QPen(lerpBadgeColor(baseBorder, hoverBorder, m_hoverProgress), 1.1));
    painter.setBrush(lerpBadgeColor(baseFill, hoverFill, m_hoverProgress));
    painter.drawEllipse(bounds);

    QFont markFont = font();
    markFont.setPointSizeF(8.5);
    markFont.setWeight(QFont::Bold);
    painter.setFont(markFont);
    painter.setPen(lerpBadgeColor(baseText, hoverText, m_hoverProgress));
    painter.drawText(rect(), Qt::AlignCenter, QStringLiteral("?"));
}

HelpBadge* HelpBadge::attachTo(QWidget* target, const QString& helpText)
{
    if (!target) {
        return nullptr;
    }

    if (auto existing = target->property(kHelpBadgeProp).value<QPointer<HelpBadge>>()) {
        existing->setHelpText(helpText);
        return existing.data();
    }

    QWidget* ownerWidget = target->parentWidget();
    if (!ownerWidget || !ownerWidget->layout()) {
        return nullptr;
    }

    QLayout* ownerLayout = findDirectOwnerLayout(ownerWidget->layout(), target);
    if (!ownerLayout) {
        return nullptr;
    }

    auto* badge = new HelpBadge(helpText, ownerWidget);
    target->setProperty(kHelpBadgeProp, QVariant::fromValue(QPointer<HelpBadge>(badge)));

    if (auto* hbox = qobject_cast<QHBoxLayout*>(ownerLayout)) {
        const int idx = hbox->indexOf(target);
        if (idx >= 0) {
            hbox->insertWidget(idx + 1, badge, 0, Qt::AlignVCenter);
            return badge;
        }
    }

    auto makeWrapper = [&]() {
        auto* wrapper = new QHBoxLayout();
        wrapper->setContentsMargins(0, 0, 0, 0);
        wrapper->setSpacing(6);
        wrapper->addWidget(target, wantsTrailingStretch(target) ? 0 : 1);
        wrapper->addWidget(badge, 0, Qt::AlignVCenter);
        if (wantsTrailingStretch(target)) {
            wrapper->addStretch(1);
        }
        return wrapper;
    };

    if (auto* vbox = qobject_cast<QVBoxLayout*>(ownerLayout)) {
        const int idx = vbox->indexOf(target);
        if (idx >= 0) {
            vbox->removeWidget(target);
            vbox->insertLayout(idx, makeWrapper());
            return badge;
        }
    }

    if (auto* grid = qobject_cast<QGridLayout*>(ownerLayout)) {
        const int idx = grid->indexOf(target);
        if (idx >= 0) {
            int row = 0;
            int col = 0;
            int rowSpan = 1;
            int colSpan = 1;
            grid->getItemPosition(idx, &row, &col, &rowSpan, &colSpan);
            grid->removeWidget(target);
            grid->addLayout(makeWrapper(), row, col, rowSpan, colSpan);
            return badge;
        }
    }

    if (auto* form = qobject_cast<QFormLayout*>(ownerLayout)) {
        int row = 0;
        QFormLayout::ItemRole role = QFormLayout::FieldRole;
        form->getItemPosition(form->indexOf(target), &row, &role);
        form->removeWidget(target);
        form->setLayout(row, role, makeWrapper());
        return badge;
    }

    delete badge;
    target->setProperty(kHelpBadgeProp, QVariant());
    return nullptr;
}

QWidget* HelpBadge::makeLabeledBadgeRow(const QString& labelText, const QString& helpText, QWidget* buddyWidget,
                                        QWidget* parent, QLabel** outLabel)
{
    auto* container = new QWidget(parent);
    auto* row = new QHBoxLayout(container);
    row->setContentsMargins(0, 0, 0, 0);
    row->setSpacing(6);

    auto* textLabel = new QLabel(labelText, container);
    if (buddyWidget) {
        textLabel->setBuddy(buddyWidget);
    }
    auto* badge = new HelpBadge(helpText, container);
    textLabel->setProperty(kHelpBadgeProp, QVariant::fromValue(QPointer<HelpBadge>(badge)));

    row->addWidget(textLabel);
    row->addWidget(badge, 0, Qt::AlignVCenter);
    row->addStretch(1);

    if (outLabel) {
        *outLabel = textLabel;
    }
    return container;
}
