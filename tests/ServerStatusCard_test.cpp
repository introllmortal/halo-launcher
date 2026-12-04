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

#include <QLabel>
#include <QPushButton>
#include <QScrollArea>
#include <QScrollBar>
#include <QStackedWidget>
#include <QTest>
#include <QToolButton>
#include <QVBoxLayout>
#include <QWidget>

#include "ui/widgets/InstanceInspector.h"
#include "ui/widgets/ServerStatusCard.h"

class ServerStatusCardTest : public QObject {
    Q_OBJECT

   private slots:
    void doesNotCrushOrOverlapInShortInspector()
    {
        QWidget host;
        auto* hostLayout = new QVBoxLayout(&host);
        hostLayout->setContentsMargins(0, 0, 0, 0);
        auto* inspector = new InstanceInspector(InstanceInspector::Actions{}, &host);
        hostLayout->addWidget(inspector);
        host.resize(290, 520);

        auto* stack = inspector->findChild<QStackedWidget*>();
        QVERIFY(stack != nullptr);
        stack->setCurrentIndex(1);

        auto* serverCard = inspector->findChild<ServerStatusCard*>(QStringLiteral("serverStatusCard"));
        QVERIFY(serverCard != nullptr);

        QuickJoinHelper::Target target;
        target.kind = QuickJoinHelper::Target::Kind::Server;
        target.label = QStringLiteral("Halo");
        target.targetValue = QStringLiteral("game2.solidhost.pro:20001");
        serverCard->setTarget(target, false);

        ServerPingTask::ServerPingInfo pingInfo;
        pingInfo.online = true;
        pingInfo.onlinePlayers = 0;
        pingInfo.maxPlayers = 30;
        pingInfo.latencyMs = 1555;
        pingInfo.motd = QStringLiteral("MineDice - Приватный сервер");
        pingInfo.samplePlayers = { QStringLiteral("Alex"), QStringLiteral("Steve") };
        serverCard->setPingResult(pingInfo);
        serverCard->setJoinEnabled(false);
        serverCard->show();

        host.show();
        QVERIFY(QTest::qWaitForWindowExposed(&host));
        QCoreApplication::processEvents();
        QTest::qWait(30);

        QVERIFY2(serverCard->height() >= serverCard->minimumSizeHint().height(),
                 qPrintable(QStringLiteral("Card crushed vertically: height=%1 minHint=%2")
                                .arg(serverCard->height())
                                .arg(serverCard->minimumSizeHint().height())));

        auto* titleLabel = serverCard->findChild<QLabel*>(QStringLiteral("serverCardTitle"));
        auto* motdLabel = serverCard->findChild<QLabel*>(QStringLiteral("serverCardMotd"));
        auto* playersLabel = serverCard->findChild<QLabel*>(QStringLiteral("serverCardPlayersLabel"));
        auto* joinBtn = serverCard->findChild<QPushButton*>(QStringLiteral("serverCardJoinButton"));
        auto* refreshBtn = serverCard->findChild<QToolButton*>(QStringLiteral("serverCardRefreshBtn"));
        auto* switchBtn = serverCard->findChild<QToolButton*>(QStringLiteral("serverCardSwitchBtn"));
        auto* ipBtn = serverCard->findChild<QPushButton*>(QStringLiteral("serverCardIpButton"));
        auto* detailsScroll = inspector->findChild<QScrollArea*>(QStringLiteral("inspectorDetailsScroll"));
        QVERIFY(titleLabel != nullptr && motdLabel != nullptr && playersLabel != nullptr && joinBtn != nullptr
                && refreshBtn != nullptr && switchBtn != nullptr && ipBtn != nullptr && detailsScroll != nullptr);

        QCOMPARE(detailsScroll->horizontalScrollBarPolicy(), Qt::ScrollBarAlwaysOff);
        QVERIFY(detailsScroll->verticalScrollBar()->maximum() > 0);
        QVERIFY(refreshBtn->isVisible());
        QVERIFY(!switchBtn->isVisible());

        auto rectInCard = [serverCard](QWidget* child) {
            return QRect(child->mapTo(serverCard, QPoint(0, 0)), child->size());
        };
        const QRect titleRect = rectInCard(titleLabel);
        const QRect motdRect = rectInCard(motdLabel);
        const QRect playersRect = rectInCard(playersLabel);
        const QRect joinRect = rectInCard(joinBtn);
        const QRect refreshRect = rectInCard(refreshBtn);
        const QRect ipRect = rectInCard(ipBtn);

        QVERIFY(!titleRect.intersects(motdRect));
        QVERIFY(!motdRect.intersects(playersRect));
        QVERIFY(!playersRect.intersects(joinRect));
        QVERIFY(joinBtn->height() >= 30);
        QVERIFY(refreshRect.left() > serverCard->width() / 2);
        QVERIFY2(refreshRect.right() <= serverCard->width() - 4,
                 qPrintable(QStringLiteral("Refresh button clipped: right=%1 cardWidth=%2")
                                .arg(refreshRect.right())
                                .arg(serverCard->width())));
        QVERIFY2(ipRect.right() <= serverCard->width() - 4,
                 qPrintable(QStringLiteral("IP button clipped: right=%1 cardWidth=%2")
                                .arg(ipRect.right())
                                .arg(serverCard->width())));

        QuickJoinHelper::Target longTarget;
        longTarget.kind = QuickJoinHelper::Target::Kind::Server;
        longTarget.label = QStringLiteral("Very Long Clockwork Empire Server Title For Elision Check");
        longTarget.targetValue = QStringLiteral("very-long-subdomain.game2.solidhost.pro:20001");
        serverCard->setTarget(longTarget, true);

        ServerPingTask::ServerPingInfo longPingInfo = pingInfo;
        longPingInfo.latencyMs = 92;
        longPingInfo.motd = QStringLiteral("Extremely Long Server Message Of The Day Exceeding Inspector Width");
        serverCard->setPingResult(longPingInfo);
        QCoreApplication::processEvents();
        QTest::qWait(30);

        QVERIFY(switchBtn->isVisible());
        QVERIFY(refreshBtn->isVisible());
        const QRect switchRect = rectInCard(switchBtn);
        const QRect updatedRefreshRect = rectInCard(refreshBtn);
        const QRect longTitleRect = rectInCard(titleLabel);
        const QRect longMotdRect = rectInCard(motdLabel);
        const QRect longIpRect = rectInCard(ipBtn);

        QVERIFY(!switchRect.intersects(updatedRefreshRect));
        QVERIFY(switchRect.right() <= serverCard->width() - 4);
        QVERIFY(updatedRefreshRect.right() <= serverCard->width() - 4);
        QVERIFY(longTitleRect.right() <= serverCard->width() - 4);
        QVERIFY(longMotdRect.right() <= serverCard->width() - 4);
        QVERIFY(longIpRect.right() <= serverCard->width() - 4);
    }
};

QTEST_MAIN(ServerStatusCardTest)
#include "ServerStatusCard_test.moc"
