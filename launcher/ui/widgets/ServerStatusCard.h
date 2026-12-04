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

#include <QFrame>
#include <QStringList>

#include "ui/pages/instance/ServerPingTask.h"
#include "ui/widgets/QuickJoinHelper.h"

class QHBoxLayout;
class QLabel;
class QMenu;
class QProgressBar;
class QPushButton;
class QResizeEvent;
class QTimer;
class QToolButton;
class QWidget;

class ServerStatusCard : public QFrame {
    Q_OBJECT
   public:
    explicit ServerStatusCard(QWidget* parent = nullptr);

    void setTarget(const QuickJoinHelper::Target& target, bool hasMultipleTargets);
    void setChecking();
    void setPingResult(const ServerPingTask::ServerPingInfo& pingInfo);
    void setOffline();
    void setJoinEnabled(bool enabled);
    void setSwitcherMenu(QMenu* menu);
    void retranslateUi();

   signals:
    void joinRequested();
    void refreshRequested();

   protected:
    void resizeEvent(QResizeEvent* event) override;

   private:
    enum class PingState {
        Checking,
        Online,
        Offline,
    };

    void updateStatusVisuals();
    void updateElidedText();
    void updateIconFromBytes(const QByteArray& pngBytes);
    void rebuildPlayerChips(const QStringList& playerNames);
    void copyAddressToClipboard();
    QString displayServerAddress() const;

    QuickJoinHelper::Target m_target;
    ServerPingTask::ServerPingInfo m_lastPing;
    PingState m_state = PingState::Checking;
    bool m_showingCopied = false;

    QLabel* m_iconLabel = nullptr;
    QLabel* m_statusDot = nullptr;
    QLabel* m_titleLabel = nullptr;
    QLabel* m_pingBadge = nullptr;
    QToolButton* m_switchButton = nullptr;
    QToolButton* m_refreshButton = nullptr;
    QLabel* m_motdLabel = nullptr;
    QLabel* m_playersLabel = nullptr;
    QPushButton* m_ipButton = nullptr;
    QProgressBar* m_capacityBar = nullptr;
    QWidget* m_playersStrip = nullptr;
    QHBoxLayout* m_playersStripLayout = nullptr;
    QPushButton* m_joinButton = nullptr;
    QTimer* m_copyResetTimer = nullptr;
};
