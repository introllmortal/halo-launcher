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
#include "InstanceInspector.h"

#include <QAction>
#include <QFrame>
#include <QGridLayout>
#include <QHBoxLayout>
#include <QIcon>
#include <QLabel>
#include <QMenu>
#include <QPushButton>
#include <QScrollArea>
#include <QSizePolicy>
#include <QStackedWidget>
#include <QTimer>
#include <QToolButton>
#include <QVBoxLayout>

#include "Application.h"
#include "BaseInstance.h"
#include "ui/widgets/InstanceHeroHeader.h"
#include "ui/widgets/ServerStatusCard.h"
#include "ui/widgets/UiAnimations.h"

namespace {
QPushButton* makePanelPushButton(const QString& iconName, const QString& objectName, QAction* action, QWidget* parent)
{
    auto* btn = new QPushButton(QIcon::fromTheme(iconName), QString(), parent);
    btn->setObjectName(objectName);
    btn->setIconSize(QSize(14, 14));
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFocusPolicy(Qt::NoFocus);
    if (action) {
        QObject::connect(btn, &QPushButton::clicked, action, &QAction::trigger);
    }
    return btn;
}
}  // namespace

InstanceInspector::InstanceInspector(const Actions& actions, QWidget* parent) : QWidget(parent), m_actions(actions)
{
    setObjectName(QStringLiteral("instanceInspector"));
    setFixedWidth(290);
    setAttribute(Qt::WA_StyledBackground, true);

    auto* outer = new QVBoxLayout(this);
    outer->setContentsMargins(0, 0, 0, 0);

    m_stack = new QStackedWidget(this);
    outer->addWidget(m_stack);

    m_sessionTimer = new QTimer(this);
    m_sessionTimer->setInterval(1000);
    connect(m_sessionTimer, &QTimer::timeout, this, &InstanceInspector::updateSessionMetrics);

    buildEmptyPage();
    buildDetailsPage();

    retranslateUi();
    setInstance(nullptr, QIcon());
    m_initialized = true;
}

void InstanceInspector::buildEmptyPage()
{
    auto* emptyPage = new QWidget(this);
    auto* layout = new QVBoxLayout(emptyPage);
    layout->setContentsMargins(20, 32, 20, 24);
    layout->setSpacing(10);
    layout->addStretch(1);

    auto* iconLabel = new QLabel(emptyPage);
    iconLabel->setAlignment(Qt::AlignCenter);
    iconLabel->setPixmap(QIcon::fromTheme(QStringLiteral("launcher")).pixmap(48, 48));
    layout->addWidget(iconLabel);

    m_emptyTitleLabel = new QLabel(emptyPage);
    m_emptyTitleLabel->setObjectName(QStringLiteral("inspectorTitleLabel"));
    m_emptyTitleLabel->setAlignment(Qt::AlignCenter);
    m_emptyTitleLabel->setWordWrap(true);
    layout->addWidget(m_emptyTitleLabel);

    m_emptyHintLabel = new QLabel(emptyPage);
    m_emptyHintLabel->setObjectName(QStringLiteral("inspectorMetaLabel"));
    m_emptyHintLabel->setAlignment(Qt::AlignCenter);
    m_emptyHintLabel->setWordWrap(true);
    layout->addWidget(m_emptyHintLabel);

    layout->addSpacing(8);

    m_emptyAddButton = new QPushButton(QIcon::fromTheme(QStringLiteral("new")), QString(), emptyPage);
    m_emptyAddButton->setCursor(Qt::PointingHandCursor);
    if (m_actions.addInstance) {
        connect(m_emptyAddButton, &QPushButton::clicked, m_actions.addInstance, &QAction::trigger);
    }
    layout->addWidget(m_emptyAddButton);

    layout->addStretch(2);
    m_stack->addWidget(emptyPage);
}

void InstanceInspector::buildDetailsPage()
{
    auto* detailsPage = new QWidget(this);
    auto* layout = new QVBoxLayout(detailsPage);
    layout->setContentsMargins(12, 12, 12, 12);
    layout->setSpacing(9);

    // Unified Hero Header: artwork banner + icon + title + rename + status badges
    {
        m_heroHeader = new InstanceHeroHeader(detailsPage);
        auto* headerRow = new QHBoxLayout();
        headerRow->setSpacing(10);

        m_iconButton = new QToolButton(m_heroHeader);
        m_iconButton->setObjectName(QStringLiteral("inspectorIconButton"));
        m_iconButton->setFixedSize(56, 56);
        m_iconButton->setIconSize(QSize(42, 42));
        m_iconButton->setCursor(Qt::PointingHandCursor);
        m_iconButton->setFocusPolicy(Qt::NoFocus);
        if (m_actions.changeInstIcon) {
            connect(m_iconButton, &QToolButton::clicked, m_actions.changeInstIcon, &QAction::trigger);
        }
        headerRow->addWidget(m_iconButton, 0, Qt::AlignTop);

        auto* titleCol = new QVBoxLayout();
        titleCol->setSpacing(4);
        titleCol->setContentsMargins(0, 2, 0, 0);

        auto* titleTop = new QHBoxLayout();
        titleTop->setSpacing(4);

        m_titleLabel = new QLabel(m_heroHeader);
        m_titleLabel->setObjectName(QStringLiteral("inspectorTitleLabel"));
        m_titleLabel->setWordWrap(true);
        titleTop->addWidget(m_titleLabel, 1);

        m_pinButton = new QToolButton(m_heroHeader);
        m_pinButton->setObjectName(QStringLiteral("inspectorPinButton"));
        m_pinButton->setIcon(QIcon::fromTheme(QStringLiteral("star")));
        m_pinButton->setIconSize(QSize(14, 14));
        m_pinButton->setFixedSize(28, 28);
        m_pinButton->setCheckable(true);
        m_pinButton->setCursor(Qt::PointingHandCursor);
        m_pinButton->setFocusPolicy(Qt::NoFocus);
        connect(m_pinButton, &QToolButton::clicked, this, [this](bool checked) {
            if (m_instance) {
                m_instance->setPinned(checked);
            }
            updatePinButtonState();
        });
        titleTop->addWidget(m_pinButton, 0, Qt::AlignTop);

        m_renameButton = new QToolButton(m_heroHeader);
        m_renameButton->setObjectName(QStringLiteral("inspectorActionButton"));
        m_renameButton->setIcon(QIcon::fromTheme(QStringLiteral("rename")));
        m_renameButton->setIconSize(QSize(14, 14));
        m_renameButton->setFixedSize(28, 28);
        m_renameButton->setCursor(Qt::PointingHandCursor);
        m_renameButton->setFocusPolicy(Qt::NoFocus);
        if (m_actions.renameInstance) {
            connect(m_renameButton, &QToolButton::clicked, m_actions.renameInstance, &QAction::trigger);
        }
        titleTop->addWidget(m_renameButton, 0, Qt::AlignTop);
        titleCol->addLayout(titleTop);

        auto* badgesRow = new QHBoxLayout();
        badgesRow->setSpacing(6);
        m_runningBadge = new QLabel(m_heroHeader);
        m_runningBadge->setObjectName(QStringLiteral("inspectorBadgeRunning"));
        m_updateBadge = new QLabel(m_heroHeader);
        m_updateBadge->setObjectName(QStringLiteral("inspectorBadgeUpdate"));
        m_crashedBadge = new QLabel(m_heroHeader);
        m_crashedBadge->setObjectName(QStringLiteral("inspectorBadgeError"));
        badgesRow->addWidget(m_runningBadge);
        badgesRow->addWidget(m_updateBadge);
        badgesRow->addWidget(m_crashedBadge);
        badgesRow->addStretch(1);
        titleCol->addLayout(badgesRow);

        headerRow->addLayout(titleCol, 1);
        m_heroHeader->setContentLayout(headerRow);
        layout->addWidget(m_heroHeader);
    }

    // Metadata card
    {
        m_metaCard = new QFrame(detailsPage);
        m_metaCard->setObjectName(QStringLiteral("inspectorMetaCard"));
        auto* metaLayout = new QVBoxLayout(m_metaCard);
        metaLayout->setContentsMargins(12, 10, 12, 10);
        metaLayout->setSpacing(4);

        m_versionLabel = new QLabel(m_metaCard);
        m_versionLabel->setObjectName(QStringLiteral("inspectorMetaLabel"));
        m_versionLabel->setWordWrap(true);

        m_packLabel = new QLabel(m_metaCard);
        m_packLabel->setObjectName(QStringLiteral("inspectorMetaLabel"));
        m_packLabel->setWordWrap(true);

        m_playtimeLabel = new QLabel(m_metaCard);
        m_playtimeLabel->setObjectName(QStringLiteral("inspectorMetaLabel"));
        m_playtimeLabel->setWordWrap(true);

        metaLayout->addWidget(m_versionLabel);
        metaLayout->addWidget(m_packLabel);
        metaLayout->addWidget(m_playtimeLabel);
        layout->addWidget(m_metaCard);
    }

    // Active session card (live timer, RAM readout, and quick log open)
    {
        m_sessionCard = new QFrame(detailsPage);
        m_sessionCard->setObjectName(QStringLiteral("inspectorSessionCard"));
        auto* sessionLayout = new QVBoxLayout(m_sessionCard);
        sessionLayout->setContentsMargins(12, 9, 12, 9);
        sessionLayout->setSpacing(6);

        auto* statsRow = new QHBoxLayout();
        statsRow->setSpacing(8);
        m_sessionDurationLabel = new QLabel(m_sessionCard);
        m_sessionDurationLabel->setObjectName(QStringLiteral("inspectorSessionLabel"));
        m_sessionRamLabel = new QLabel(m_sessionCard);
        m_sessionRamLabel->setObjectName(QStringLiteral("inspectorSessionLabel"));
        m_sessionRamLabel->setAlignment(Qt::AlignRight | Qt::AlignVCenter);
        statsRow->addWidget(m_sessionDurationLabel, 1);
        statsRow->addWidget(m_sessionRamLabel, 0);
        sessionLayout->addLayout(statsRow);

        m_sessionLogButton = makePanelPushButton(QStringLiteral("log"), QStringLiteral("inspectorSessionLogButton"), nullptr, m_sessionCard);
        connect(m_sessionLogButton, &QPushButton::clicked, this, &InstanceInspector::openLogRequested);
        sessionLayout->addWidget(m_sessionLogButton);

        m_sessionCard->hide();
        layout->addWidget(m_sessionCard);
    }

    // Play / Stop primary button
    {
        m_playButton = new QToolButton(detailsPage);
        m_playButton->setObjectName(QStringLiteral("playPrimaryButton"));
        m_playButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
        m_playButton->setIconSize(QSize(15, 15));
        m_playButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
        m_playButton->setCursor(Qt::PointingHandCursor);
        m_playButton->setFocusPolicy(Qt::NoFocus);
        connect(m_playButton, &QToolButton::clicked, this, [this]() {
            if (m_instance && m_instance->isRunning()) {
                if (m_actions.killInstance) {
                    m_actions.killInstance->trigger();
                }
            } else if (m_actions.launchInstance) {
                m_actions.launchInstance->trigger();
            }
        });
        UiAnimations::installButtonHoverGlow(m_playButton, 8.0, 140);
        layout->addWidget(m_playButton);
    }

    m_quickJoinMenu = new QMenu(this);

    m_quickJoinButton = new QToolButton(detailsPage);
    m_quickJoinButton->setObjectName(QStringLiteral("inspectorActionButton"));
    m_quickJoinButton->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    m_quickJoinButton->setIconSize(QSize(14, 14));
    m_quickJoinButton->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    m_quickJoinButton->setCursor(Qt::PointingHandCursor);
    m_quickJoinButton->setFocusPolicy(Qt::NoFocus);
    m_quickJoinButton->setPopupMode(QToolButton::MenuButtonPopup);
    m_quickJoinButton->setMenu(m_quickJoinMenu);
    connect(m_quickJoinButton, &QToolButton::clicked, this, &InstanceInspector::triggerQuickJoin);
    m_quickJoinButton->hide();
    layout->addWidget(m_quickJoinButton);

    m_serverCard = new ServerStatusCard(detailsPage);
    m_serverCard->setSwitcherMenu(m_quickJoinMenu);
    connect(m_serverCard, &ServerStatusCard::joinRequested, this, &InstanceInspector::triggerQuickJoin);
    connect(m_serverCard, &ServerStatusCard::refreshRequested, this, [this]() { startQuickJoinPing(true); });
    m_serverCard->hide();
    layout->addWidget(m_serverCard);

    // One-step Modpack Update & management buttons
    m_updatePackButton =
        makePanelPushButton(QStringLiteral("checkupdate"), QStringLiteral("inspectorUpdateButton"), nullptr, detailsPage);
    connect(m_updatePackButton, &QPushButton::clicked, this, &InstanceInspector::updatePackRequested);
    UiAnimations::installButtonHoverGlow(m_updatePackButton, 7.0, 140);
    layout->addWidget(m_updatePackButton);

    m_rollbackButton =
        makePanelPushButton(QStringLiteral("refresh"), QStringLiteral("inspectorActionButton"), nullptr, detailsPage);
    connect(m_rollbackButton, &QPushButton::clicked, this, &InstanceInspector::rollbackSnapshotRequested);
    layout->addWidget(m_rollbackButton);

    m_editButton = makePanelPushButton(QStringLiteral("settings"), QStringLiteral("inspectorActionButton"), m_actions.editInstance,
                                       detailsPage);
    layout->addWidget(m_editButton);

    // 2-column compact action grid
    {
        auto* grid = new QGridLayout();
        grid->setSpacing(6);
        grid->setContentsMargins(0, 2, 0, 0);

        m_folderButton = makeGridButton(QStringLiteral("viewfolder"), m_actions.viewFolder, detailsPage);
        m_groupButton = makeGridButton(QStringLiteral("tag"), m_actions.changeInstGroup, detailsPage);
        m_copyButton = makeGridButton(QStringLiteral("copy"), m_actions.copyInstance, detailsPage);

        m_exportButton = makeGridButton(QStringLiteral("export"), nullptr, detailsPage);
        if (m_actions.exportInstance && m_actions.exportInstance->menu()) {
            m_exportButton->setMenu(m_actions.exportInstance->menu());
            m_exportButton->setPopupMode(QToolButton::InstantPopup);
        } else if (m_actions.exportInstance) {
            connect(m_exportButton, &QToolButton::clicked, m_actions.exportInstance, &QAction::trigger);
        }

        m_shortcutButton = makeGridButton(QStringLiteral("shortcut"), m_actions.createShortcut, detailsPage);

        m_shareLogButton = makeGridButton(QStringLiteral("log"), nullptr, detailsPage);
        connect(m_shareLogButton, &QToolButton::clicked, this, &InstanceInspector::shareLogRequested);

        m_diffModsButton = makeGridButton(QStringLiteral("checkupdate"), nullptr, detailsPage);
        connect(m_diffModsButton, &QToolButton::clicked, this, &InstanceInspector::compareModsRequested);

        m_cleanStorageButton = makeGridButton(QStringLiteral("delete"), nullptr, detailsPage);
        connect(m_cleanStorageButton, &QToolButton::clicked, this, &InstanceInspector::cleanStorageRequested);

        grid->addWidget(m_folderButton, 0, 0);
        grid->addWidget(m_groupButton, 0, 1);
        grid->addWidget(m_copyButton, 1, 0);
        grid->addWidget(m_exportButton, 1, 1);
        grid->addWidget(m_shortcutButton, 2, 0);
        grid->addWidget(m_shareLogButton, 2, 1);
        grid->addWidget(m_diffModsButton, 3, 0);
        grid->addWidget(m_cleanStorageButton, 3, 1);

        layout->addLayout(grid);
    }

    layout->addStretch(1);

    m_deleteButton =
        makePanelPushButton(QStringLiteral("delete"), QStringLiteral("inspectorDangerButton"), m_actions.deleteInstance, detailsPage);
    layout->addWidget(m_deleteButton);

    auto* detailsScroll = new QScrollArea(this);
    detailsScroll->setObjectName(QStringLiteral("inspectorDetailsScroll"));
    detailsScroll->setWidgetResizable(true);
    detailsScroll->setFrameShape(QFrame::NoFrame);
    detailsScroll->setHorizontalScrollBarPolicy(Qt::ScrollBarAlwaysOff);
    detailsScroll->setVerticalScrollBarPolicy(Qt::ScrollBarAsNeeded);
    detailsScroll->setStyleSheet(QStringLiteral(
        "QScrollArea#inspectorDetailsScroll { background: transparent; border: none; }"
        "QScrollArea#inspectorDetailsScroll > QWidget > QWidget { background: transparent; }"
        "QScrollArea#inspectorDetailsScroll QScrollBar:vertical { width: 6px; background: transparent; margin: 4px 1px 4px 0px; }"
        "QScrollArea#inspectorDetailsScroll QScrollBar::handle:vertical { background: #2D3B55; border-radius: 3px; min-height: 24px; }"
        "QScrollArea#inspectorDetailsScroll QScrollBar::add-line:vertical, QScrollArea#inspectorDetailsScroll QScrollBar::sub-line:vertical { height: 0px; }"));
    detailsPage->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Minimum);
    detailsScroll->setWidget(detailsPage);
    m_stack->addWidget(detailsScroll);
}

QToolButton* InstanceInspector::makeGridButton(const QString& iconName, QAction* action, QWidget* parent)
{
    auto* btn = new QToolButton(parent);
    btn->setObjectName(QStringLiteral("inspectorActionButton"));
    btn->setIcon(QIcon::fromTheme(iconName));
    btn->setIconSize(QSize(14, 14));
    btn->setToolButtonStyle(Qt::ToolButtonTextBesideIcon);
    btn->setSizePolicy(QSizePolicy::Expanding, QSizePolicy::Fixed);
    btn->setCursor(Qt::PointingHandCursor);
    btn->setFocusPolicy(Qt::NoFocus);
    if (action) {
        connect(btn, &QToolButton::clicked, action, &QAction::trigger);
        auto sync = [btn, action]() { btn->setEnabled(action->isEnabled()); };
        sync();
        connect(action, &QAction::changed, btn, sync);
    }
    return btn;
}

void InstanceInspector::retranslateUi()
{
    m_emptyTitleLabel->setText(tr("No instance selected"));
    m_emptyHintLabel->setText(tr("Select an instance from the grid or create a new one to play."));
    m_emptyAddButton->setText(tr("Add Instance"));

    m_runningBadge->setText(tr("Running"));
    m_updateBadge->setText(tr("Update"));
    m_crashedBadge->setText(tr("Issue"));

    m_iconButton->setToolTip(tr("Change Icon"));
    m_renameButton->setToolTip(tr("Rename Instance"));
    if (m_sessionLogButton) {
        m_sessionLogButton->setText(tr("Open Log"));
    }

    m_updatePackButton->setText(tr("Update Modpack"));
    m_updatePackButton->setToolTip(tr("Check and install the latest modpack version"));
    if (m_rollbackButton) {
        m_rollbackButton->setText(tr("Rollback Update"));
    }
    m_editButton->setText(tr("Edit & Mods"));
    m_folderButton->setText(tr("Folder"));
    m_groupButton->setText(tr("Group"));
    m_copyButton->setText(tr("Copy"));
    m_exportButton->setText(tr("Export"));
    m_shortcutButton->setText(tr("Shortcut"));
    m_shareLogButton->setText(tr("Share Log"));
    m_shareLogButton->setToolTip(tr("Upload latest log to mclo.gs"));
    if (m_diffModsButton) {
        m_diffModsButton->setText(tr("Mod Diff"));
        m_diffModsButton->setToolTip(tr("Compare mods with a snapshot or another instance"));
    }
    if (m_cleanStorageButton) {
        m_cleanStorageButton->setText(tr("Cleanup"));
        m_cleanStorageButton->setToolTip(tr("Scan and clean logs, caches, and old snapshots"));
    }
    m_deleteButton->setText(tr("Delete Instance"));

    if (m_heroHeader) {
        m_heroHeader->retranslateUi();
    }
    if (m_serverCard) {
        m_serverCard->retranslateUi();
    }
    if (m_instance) {
        updatePinButtonState();
        updateMetadata(m_instance, false);
        if (m_quickJoinButton && m_activeQuickJoin.has_value() && m_activeQuickJoin->kind == QuickJoinHelper::Target::Kind::World) {
            const auto& active = *m_activeQuickJoin;
            m_quickJoinButton->setText(tr("Join: %1").arg(active.label));
            m_quickJoinButton->setToolTip(tr("Quick-join \"%1\" (%2)").arg(active.label, active.targetValue));
        }
        updateSessionMetrics();
    }
    updatePlayButtonState();
}
