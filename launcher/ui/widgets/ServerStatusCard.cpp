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
#include "ServerStatusCard.h"

#include <QClipboard>
#include <QGuiApplication>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QPainter>
#include <QPainterPath>
#include <QPixmap>
#include <QProgressBar>
#include <QPushButton>
#include <QResizeEvent>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "ui/widgets/UiAnimations.h"

namespace {
QPixmap roundSquarePixmap(const QPixmap& source, int sizePx, int radiusPx)
{
    QPixmap output(sizePx, sizePx);
    output.fill(Qt::transparent);

    QPainter painter(&output);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    QPainterPath clipPath;
    clipPath.addRoundedRect(QRectF(0, 0, sizePx, sizePx), radiusPx, radiusPx);
    painter.setClipPath(clipPath);
    painter.fillRect(0, 0, sizePx, sizePx, QColor(30, 41, 59));

    if (!source.isNull()) {
        const QPixmap scaled = source.scaled(sizePx, sizePx, Qt::KeepAspectRatioByExpanding, Qt::SmoothTransformation);
        painter.drawPixmap(0, 0, scaled);
    }
    return output;
}

QPixmap renderFallbackServerIcon(int sizePx, int radiusPx)
{
    QPixmap output(sizePx, sizePx);
    output.fill(Qt::transparent);

    QPainter painter(&output);
    painter.setRenderHint(QPainter::Antialiasing, true);
    painter.setRenderHint(QPainter::SmoothPixmapTransform, true);

    const QRectF badgeRect = QRectF(0.5, 0.5, sizePx - 1.0, sizePx - 1.0);
    QPainterPath clipPath;
    clipPath.addRoundedRect(badgeRect, radiusPx, radiusPx);
    painter.setClipPath(clipPath);
    painter.fillRect(badgeRect, QColor(30, 41, 59));

    const QPixmap themePixmap = QIcon::fromTheme(QStringLiteral("server")).pixmap(20, 20);
    if (!themePixmap.isNull()) {
        const int drawX = (sizePx - themePixmap.width()) / 2;
        const int drawY = (sizePx - themePixmap.height()) / 2;
        painter.drawPixmap(drawX, drawY, themePixmap);
    } else {
        painter.setPen(Qt::NoPen);
        painter.setBrush(QColor(51, 65, 85));
        painter.drawRoundedRect(QRectF(8.0, 10.0, 20.0, 6.0), 2.0, 2.0);
        painter.drawRoundedRect(QRectF(8.0, 20.0, 20.0, 6.0), 2.0, 2.0);
        painter.setBrush(QColor(56, 189, 248));
        painter.drawEllipse(QRectF(10.5, 11.75, 2.5, 2.5));
        painter.drawEllipse(QRectF(10.5, 21.75, 2.5, 2.5));
    }

    painter.setClipping(false);
    painter.setPen(QPen(QColor(51, 65, 85), 1.0));
    painter.drawRoundedRect(badgeRect, radiusPx, radiusPx);
    return output;
}

QString truncateNick(const QString& nick)
{
    if (nick.size() <= 11) {
        return nick;
    }
    return nick.left(10) + QChar(0x2026);
}
}  // namespace

ServerStatusCard::ServerStatusCard(QWidget* parent) : QFrame(parent)
{
    setObjectName(QStringLiteral("serverStatusCard"));
    setAttribute(Qt::WA_StyledBackground, true);
    setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    setStyleSheet(QStringLiteral(
        "#serverStatusCard {"
        "  background-color: #161B2A;"
        "  border: 1px solid #2A344B;"
        "  border-radius: 10px;"
        "}"
        "#serverCardTitle { color: #F1F5F9; font-weight: 600; font-size: 12px; }"
        "#serverCardMotd { color: #94A3B8; font-size: 11px; }"
        "#serverCardPingBadge { color: #E2E8F0; background-color: #1E293B; border-radius: 6px; padding: 2px 4px; font-size: 10px; font-weight: 600; }"
        "#serverCardPlayersLabel { color: #CBD5E1; font-size: 11px; font-weight: 600; }"
        "#serverCardIpButton { color: #7DD3FC; background: transparent; border: none; padding: 0px; font-size: 11px; text-align: right; }"
        "#serverCardIpButton:hover { color: #BAE6FD; text-decoration: underline; }"
        "#serverCardSwitchBtn, #serverCardRefreshBtn { background-color: #1E293B; color: #CBD5E1; border: 1px solid #2D3B55; border-radius: 6px; font-size: 11px; }"
        "#serverCardSwitchBtn:hover, #serverCardRefreshBtn:hover { background-color: #27354D; color: #F8FAFC; }"
        "#serverCardCapacityBar { background-color: #1E293B; border: none; border-radius: 2px; }"
        "#serverCardCapacityBar::chunk { border-radius: 2px; background-color: qlineargradient(x1:0, y1:0, x2:1, y2:0, stop:0 #38BDF8, stop:1 #34D399); }"
        "#serverCardPlayerChip { color: #CBD5E1; background-color: #1E293B; border: 1px solid #2D3B55; border-radius: 5px; padding: 1px 5px; font-size: 10px; }"
        "#serverCardJoinButton { background-color: #0284C7; color: #F8FAFC; border: none; border-radius: 7px; padding: 6px 10px; font-size: 12px; font-weight: 600; }"
        "#serverCardJoinButton:hover { background-color: #0EA5E9; }"
        "#serverCardJoinButton:disabled { background-color: #253047; color: #64748B; }"));

    auto* root = new QVBoxLayout(this);
    root->setContentsMargins(10, 10, 10, 10);
    root->setSpacing(7);

    auto* headerRow = new QHBoxLayout();
    headerRow->setSpacing(8);

    m_iconLabel = new QLabel(this);
    m_iconLabel->setFixedSize(36, 36);
    headerRow->addWidget(m_iconLabel, 0, Qt::AlignTop);

    auto* infoCol = new QVBoxLayout();
    infoCol->setSpacing(2);

    auto* titleRow = new QHBoxLayout();
    titleRow->setSpacing(4);

    m_statusDot = new QLabel(this);
    m_statusDot->setFixedSize(8, 8);
    titleRow->addWidget(m_statusDot, 0, Qt::AlignVCenter);

    m_titleLabel = new QLabel(this);
    m_titleLabel->setObjectName(QStringLiteral("serverCardTitle"));
    m_titleLabel->setMinimumWidth(0);
    m_titleLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_titleLabel->setFixedHeight(18);
    titleRow->addWidget(m_titleLabel, 1);

    m_pingBadge = new QLabel(this);
    m_pingBadge->setObjectName(QStringLiteral("serverCardPingBadge"));
    m_pingBadge->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_pingBadge->setFixedHeight(18);
    titleRow->addWidget(m_pingBadge, 0, Qt::AlignVCenter);

    m_switchButton = new QToolButton(this);
    m_switchButton->setObjectName(QStringLiteral("serverCardSwitchBtn"));
    m_switchButton->setText(QString::fromUtf8("\u25BE"));
    m_switchButton->setFixedSize(22, 22);
    m_switchButton->setPopupMode(QToolButton::InstantPopup);
    m_switchButton->setCursor(Qt::PointingHandCursor);
    m_switchButton->setFocusPolicy(Qt::NoFocus);
    m_switchButton->setVisible(false);
    titleRow->addWidget(m_switchButton);

    m_refreshButton = new QToolButton(this);
    m_refreshButton->setObjectName(QStringLiteral("serverCardRefreshBtn"));
    m_refreshButton->setText(QString::fromUtf8("\u21BB"));
    m_refreshButton->setFixedSize(22, 22);
    m_refreshButton->setCursor(Qt::PointingHandCursor);
    m_refreshButton->setFocusPolicy(Qt::NoFocus);
    connect(m_refreshButton, &QToolButton::clicked, this, &ServerStatusCard::refreshRequested);
    titleRow->addWidget(m_refreshButton);

    infoCol->addLayout(titleRow);

    m_motdLabel = new QLabel(this);
    m_motdLabel->setObjectName(QStringLiteral("serverCardMotd"));
    m_motdLabel->setMinimumWidth(0);
    m_motdLabel->setSizePolicy(QSizePolicy::Ignored, QSizePolicy::Fixed);
    m_motdLabel->setFixedHeight(16);
    m_motdLabel->setVisible(false);
    infoCol->addWidget(m_motdLabel);

    headerRow->addLayout(infoCol, 1);
    root->addLayout(headerRow);

    auto* statsRow = new QHBoxLayout();
    statsRow->setSpacing(6);

    m_playersLabel = new QLabel(this);
    m_playersLabel->setObjectName(QStringLiteral("serverCardPlayersLabel"));
    m_playersLabel->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_playersLabel->setFixedHeight(16);
    statsRow->addWidget(m_playersLabel, 0);
    statsRow->addStretch(1);

    m_ipButton = new QPushButton(this);
    m_ipButton->setObjectName(QStringLiteral("serverCardIpButton"));
    m_ipButton->setSizePolicy(QSizePolicy::Maximum, QSizePolicy::Fixed);
    m_ipButton->setFixedHeight(16);
    m_ipButton->setFlat(true);
    m_ipButton->setCursor(Qt::PointingHandCursor);
    m_ipButton->setFocusPolicy(Qt::NoFocus);
    connect(m_ipButton, &QPushButton::clicked, this, &ServerStatusCard::copyAddressToClipboard);
    statsRow->addWidget(m_ipButton, 0);
    root->addLayout(statsRow);

    m_capacityBar = new QProgressBar(this);
    m_capacityBar->setObjectName(QStringLiteral("serverCardCapacityBar"));
    m_capacityBar->setFixedHeight(5);
    m_capacityBar->setTextVisible(false);
    m_capacityBar->setRange(0, 100);
    m_capacityBar->setValue(0);
    m_capacityBar->setVisible(false);
    root->addWidget(m_capacityBar);

    m_playersStrip = new QWidget(this);
    m_playersStrip->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_playersStrip->setFixedHeight(20);
    m_playersStripLayout = new QHBoxLayout(m_playersStrip);
    m_playersStripLayout->setContentsMargins(0, 0, 0, 0);
    m_playersStripLayout->setSpacing(4);
    m_playersStrip->setVisible(false);
    root->addWidget(m_playersStrip);

    m_joinButton = new QPushButton(this);
    m_joinButton->setObjectName(QStringLiteral("serverCardJoinButton"));
    m_joinButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_joinButton->setMinimumHeight(30);
    m_joinButton->setCursor(Qt::PointingHandCursor);
    m_joinButton->setFocusPolicy(Qt::NoFocus);
    connect(m_joinButton, &QPushButton::clicked, this, &ServerStatusCard::joinRequested);
    UiAnimations::installButtonHoverGlow(m_joinButton, 7.0, 140);
    root->addWidget(m_joinButton);

    m_copyResetTimer = new QTimer(this);
    m_copyResetTimer->setSingleShot(true);
    m_copyResetTimer->setInterval(1800);
    connect(m_copyResetTimer, &QTimer::timeout, this, [this]() {
        m_showingCopied = false;
        updateStatusVisuals();
    });

    retranslateUi();
    updateIconFromBytes({});
}

void ServerStatusCard::setTarget(const QuickJoinHelper::Target& target, bool hasMultipleTargets)
{
    const bool targetChanged = (m_target.targetValue != target.targetValue || m_target.label != target.label ||
                                m_target.iconPng != target.iconPng);
    m_target = target;
    m_switchButton->setVisible(hasMultipleTargets);

    if (targetChanged) {
        m_showingCopied = false;
        m_copyResetTimer->stop();
        updateIconFromBytes(m_target.iconPng);
    }
    updateStatusVisuals();
}

void ServerStatusCard::setChecking()
{
    m_state = PingState::Checking;
    m_lastPing = {};
    updateStatusVisuals();
}

void ServerStatusCard::setPingResult(const ServerPingTask::ServerPingInfo& pingInfo)
{
    m_state = PingState::Online;
    m_lastPing = pingInfo;
    if (!pingInfo.faviconPng.isEmpty()) {
        updateIconFromBytes(pingInfo.faviconPng);
    } else {
        updateIconFromBytes(m_target.iconPng);
    }
    updateStatusVisuals();
}

void ServerStatusCard::setOffline()
{
    m_state = PingState::Offline;
    m_lastPing = {};
    updateIconFromBytes(m_target.iconPng);
    updateStatusVisuals();
}

void ServerStatusCard::setJoinEnabled(bool enabled)
{
    m_joinButton->setEnabled(enabled);
}

void ServerStatusCard::setSwitcherMenu(QMenu* menu)
{
    m_switchButton->setMenu(menu);
}

void ServerStatusCard::retranslateUi()
{
    m_switchButton->setToolTip(tr("Switch server or world"));
    m_refreshButton->setToolTip(tr("Refresh server status"));
    m_ipButton->setToolTip(tr("Click to copy server address"));
    m_joinButton->setText(tr("Join Server Now"));
    updateStatusVisuals();
}

QString ServerStatusCard::displayServerAddress() const
{
    return m_target.targetValue.isEmpty() ? m_target.label : m_target.targetValue;
}

void ServerStatusCard::copyAddressToClipboard()
{
    const QString address = displayServerAddress();
    if (address.isEmpty()) {
        return;
    }
    if (QClipboard* clipboard = QGuiApplication::clipboard()) {
        clipboard->setText(address);
    }
    m_showingCopied = true;
    m_copyResetTimer->start();
    updateStatusVisuals();
}

void ServerStatusCard::updateIconFromBytes(const QByteArray& pngBytes)
{
    QPixmap serverPixmap;
    if (!pngBytes.isEmpty() && serverPixmap.loadFromData(pngBytes, "PNG") && !serverPixmap.isNull()) {
        m_iconLabel->setPixmap(roundSquarePixmap(serverPixmap, 36, 7));
        return;
    }
    m_iconLabel->setPixmap(renderFallbackServerIcon(36, 7));
}

void ServerStatusCard::rebuildPlayerChips(const QStringList& playerNames)
{
    while (QLayoutItem* item = m_playersStripLayout->takeAt(0)) {
        if (QWidget* widget = item->widget()) {
            widget->deleteLater();
        }
        delete item;
    }

    if (playerNames.isEmpty()) {
        m_playersStrip->setVisible(false);
        return;
    }

    const int maxChips = 3;
    const int shownCount = qMin(maxChips, static_cast<int>(playerNames.size()));
    for (int index = 0; index < shownCount; ++index) {
        auto* chip = new QLabel(truncateNick(playerNames.at(index)), m_playersStrip);
        chip->setObjectName(QStringLiteral("serverCardPlayerChip"));
        chip->setToolTip(playerNames.at(index));
        m_playersStripLayout->addWidget(chip);
    }

    const int remainingCount = static_cast<int>(playerNames.size()) - shownCount;
    const int extraTotal = (m_lastPing.onlinePlayers > shownCount)
                               ? (m_lastPing.onlinePlayers - shownCount)
                               : remainingCount;
    if (extraTotal > 0) {
        auto* moreChip = new QLabel(tr("+%1").arg(extraTotal), m_playersStrip);
        moreChip->setObjectName(QStringLiteral("serverCardPlayerChip"));
        m_playersStripLayout->addWidget(moreChip);
    }
    m_playersStripLayout->addStretch(1);
    m_playersStrip->setVisible(true);
}

void ServerStatusCard::resizeEvent(QResizeEvent* event)
{
    QFrame::resizeEvent(event);
    updateElidedText();
}

void ServerStatusCard::updateElidedText()
{
    const int titleWidthAvail =
        m_titleLabel->width() > 20 ? m_titleLabel->width() : (m_switchButton->isVisible() ? 92 : 114);
    const QString titleText = m_target.label.isEmpty() ? displayServerAddress() : m_target.label;
    m_titleLabel->setText(m_titleLabel->fontMetrics().elidedText(titleText, Qt::ElideRight, titleWidthAvail));
    m_titleLabel->setToolTip(titleText);

    if (m_state == PingState::Online && !m_lastPing.motd.isEmpty()) {
        const int motdWidthAvail = m_motdLabel->width() > 20 ? m_motdLabel->width() : 172;
        m_motdLabel->setText(m_motdLabel->fontMetrics().elidedText(m_lastPing.motd, Qt::ElideRight, motdWidthAvail));
        m_motdLabel->setToolTip(m_lastPing.motd);
    }
}

void ServerStatusCard::updateStatusVisuals()
{
    QString dotColor = QStringLiteral("#F59E0B");
    if (m_state == PingState::Online) {
        dotColor = QStringLiteral("#34D399");
    } else if (m_state == PingState::Offline) {
        dotColor = QStringLiteral("#64748B");
    }
    m_statusDot->setStyleSheet(QStringLiteral("background-color: %1; border-radius: 4px;").arg(dotColor));

    if (m_state == PingState::Online && m_lastPing.latencyMs >= 0) {
        m_pingBadge->setText(tr("%1 ms").arg(m_lastPing.latencyMs));
    } else {
        m_pingBadge->setText(QString::fromUtf8("\u2014"));
    }

    const bool hasMotd = (m_state == PingState::Online && !m_lastPing.motd.isEmpty());
    m_motdLabel->setVisible(hasMotd);
    if (!hasMotd) {
        m_motdLabel->clear();
    }
    if (layout()) {
        layout()->activate();
    }
    updateElidedText();

    if (m_state == PingState::Checking) {
        m_playersLabel->setText(tr("Checking server..."));
        m_capacityBar->setVisible(false);
        rebuildPlayerChips({});
    } else if (m_state == PingState::Offline) {
        m_playersLabel->setText(tr("Server offline"));
        m_capacityBar->setVisible(false);
        rebuildPlayerChips({});
    } else {
        if (m_lastPing.onlinePlayers >= 0 && m_lastPing.maxPlayers > 0) {
            m_playersLabel->setText(tr("Online: %1 / %2").arg(m_lastPing.onlinePlayers).arg(m_lastPing.maxPlayers));
            m_capacityBar->setRange(0, m_lastPing.maxPlayers);
            m_capacityBar->setValue(qBound(0, m_lastPing.onlinePlayers, m_lastPing.maxPlayers));
            m_capacityBar->setVisible(true);
        } else if (m_lastPing.onlinePlayers >= 0) {
            m_playersLabel->setText(tr("Online: %1").arg(m_lastPing.onlinePlayers));
            m_capacityBar->setVisible(false);
        } else {
            m_playersLabel->setText(tr("Server online"));
            m_capacityBar->setVisible(false);
        }
        rebuildPlayerChips(m_lastPing.samplePlayers);
    }

    if (m_showingCopied) {
        m_ipButton->setText(tr("Copied") + QString::fromUtf8(" \u2713"));
    } else {
        const QString addr = displayServerAddress();
        m_ipButton->setText(m_ipButton->fontMetrics().elidedText(addr, Qt::ElideRight, 110));
    }

    updateGeometry();
}
