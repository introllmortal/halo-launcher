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

#include <QAbstractItemModel>
#include <QItemSelectionModel>
#include <QLineEdit>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTest>
#include <QTreeView>

#include "FileSystem.h"
#include "NullInstance.h"
#include "minecraft/auth/AuthSession.h"
#include "minecraft/launch/ClaimAccount.h"
#include "settings/INISettingsObject.h"
#include "ui/pages/instance/ServersPage.h"

class ServersPageTest : public QObject {
    Q_OBJECT

   private:
    static std::unique_ptr<NullInstance> makeTestInstance(const QString& rootDir, std::unique_ptr<INISettingsObject>& outGlobal)
    {
        outGlobal = std::make_unique<INISettingsObject>(FS::PathCombine(rootDir, QStringLiteral("global.cfg")));
        outGlobal->registerSetting(QStringLiteral("ShowGameTime"), true);
        outGlobal->registerSetting(QStringLiteral("RecordGameTime"), true);
        outGlobal->registerSetting(QStringLiteral("PreLaunchCommand"), QString());
        outGlobal->registerSetting(QStringLiteral("WrapperCommand"), QString());
        outGlobal->registerSetting(QStringLiteral("PostExitCommand"), QString());
        outGlobal->registerSetting(QStringLiteral("ShowConsole"), false);
        outGlobal->registerSetting(QStringLiteral("AutoCloseConsole"), false);
        outGlobal->registerSetting(QStringLiteral("ShowConsoleOnError"), true);
        outGlobal->registerSetting(QStringLiteral("EnableCrashAssistant"), true);
        outGlobal->registerSetting(QStringLiteral("LogPrePostOutput"), true);
        outGlobal->registerSetting(QStringLiteral("ConsoleMaxLines"), 10000);
        outGlobal->registerSetting(QStringLiteral("ConsoleOverflowStop"), false);
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(rootDir, QStringLiteral("instance.cfg")));
        return std::make_unique<NullInstance>(outGlobal.get(), std::move(instSettings), rootDir);
    }

   private slots:
    void moveBoundsAndSelectionSync()
    {
        QTemporaryDir sandboxDir;
        QVERIFY(sandboxDir.isValid());
        std::unique_ptr<INISettingsObject> globalSettings;
        auto instance = makeTestInstance(sandboxDir.path(), globalSettings);

        ServersPage page(instance.get());
        auto* view = page.findChild<QTreeView*>(QStringLiteral("serversView"));
        auto* nameLine = page.findChild<QLineEdit*>(QStringLiteral("nameLine"));
        QVERIFY(view != nullptr);
        QVERIFY(nameLine != nullptr);
        auto* serverModel = view->model();
        auto* selectionModel = view->selectionModel();
        QVERIFY(serverModel != nullptr);
        QVERIFY(selectionModel != nullptr);

        // Add two servers through the page actions and verify editor fields stay in sync.
        page.on_actionAdd_triggered();
        QCOMPARE(serverModel->rowCount(), 1);
        QCOMPARE(page.currentServer, 0);
        page.nameEdited(QStringLiteral("Alpha"));
        page.addressEdited(QStringLiteral("alpha.example.org"));

        page.on_actionAdd_triggered();
        QCOMPARE(serverModel->rowCount(), 2);
        QCOMPARE(page.currentServer, 1);
        page.nameEdited(QStringLiteral("Beta"));
        page.addressEdited(QStringLiteral("beta.example.org"));

        // Invalid currentServer bounds for moveUp / moveDown must no-op cleanly without crashing.
        for (int badIndex : { -5, -1, 2, 99 }) {
            page.currentServer = badIndex;
            page.on_actionMove_Up_triggered();
            page.on_actionMove_Down_triggered();
            QCOMPARE(page.currentServer, badIndex);
        }

        // Restore valid selection on row 1 (Beta) via row 0 -> row 1 and move it up without double-decrementing.
        selectionModel->setCurrentIndex(serverModel->index(0, 0),
                                        QItemSelectionModel::SelectCurrent | QItemSelectionModel::Clear | QItemSelectionModel::Rows);
        selectionModel->setCurrentIndex(serverModel->index(1, 0),
                                        QItemSelectionModel::SelectCurrent | QItemSelectionModel::Clear | QItemSelectionModel::Rows);
        QCOMPARE(page.currentServer, 1);
        page.on_actionMove_Up_triggered();
        QCOMPARE(page.currentServer, 0);
        QCOMPARE(selectionModel->currentIndex().row(), 0);
        QVERIFY(nameLine->isEnabled());
        QCOMPARE(nameLine->text(), QStringLiteral("Beta"));

        // Move row 0 back down to row 1 cleanly.
        page.on_actionMove_Down_triggered();
        QCOMPARE(page.currentServer, 1);
        QCOMPARE(selectionModel->currentIndex().row(), 1);
        QCOMPARE(nameLine->text(), QStringLiteral("Beta"));

        // Selecting row 0 (Alpha) and removing row 0 keeps selection/editor synced if Qt selects row 0 (Beta).
        selectionModel->setCurrentIndex(serverModel->index(0, 0),
                                        QItemSelectionModel::SelectCurrent | QItemSelectionModel::Clear | QItemSelectionModel::Rows);
        QCOMPARE(page.currentServer, 0);
        QVERIFY(serverModel->removeRow(0));
        QCOMPARE(serverModel->rowCount(), 1);

        const QModelIndex postRemoveIdx = selectionModel->currentIndex();
        if (postRemoveIdx.isValid()) {
            QCOMPARE(page.currentServer, postRemoveIdx.row());
            QVERIFY(nameLine->isEnabled());
            QCOMPARE(nameLine->text(), QStringLiteral("Beta"));
        } else {
            QCOMPARE(page.currentServer, -1);
            QVERIFY(!nameLine->isEnabled());
            QVERIFY(nameLine->text().isEmpty());
        }

        // Removing a preceding row while row 1 (Gamma) is selected must keep Gamma active at row 0 (not wipe to -1).
        selectionModel->setCurrentIndex(serverModel->index(0, 0),
                                        QItemSelectionModel::SelectCurrent | QItemSelectionModel::Clear | QItemSelectionModel::Rows);
        page.on_actionAdd_triggered();
        QCOMPARE(serverModel->rowCount(), 2);
        QCOMPARE(page.currentServer, 1);
        page.nameEdited(QStringLiteral("Gamma"));
        QVERIFY(serverModel->removeRow(0));
        QCOMPARE(serverModel->rowCount(), 1);
        QCOMPARE(page.currentServer, 0);
        QVERIFY(nameLine->isEnabled());
        QCOMPARE(nameLine->text(), QStringLiteral("Gamma"));

        // Removing the last remaining server leaves currentServer == -1 and disables editor inputs.
        QVERIFY(serverModel->removeRow(0));
        QCOMPARE(serverModel->rowCount(), 0);
        QCOMPARE(page.currentServer, -1);
        QVERIFY(!nameLine->isEnabled());
        QVERIFY(nameLine->text().isEmpty());
    }

    void claimAccountWithoutApplicationDoesNotCrash()
    {
        auto accountSession = std::make_shared<AuthSession>();
        accountSession->launchMode = LaunchMode::Normal;
        accountSession->uuid = QStringLiteral("00000000-0000-0000-0000-000000000001");

        ClaimAccount claimStep(nullptr, accountSession);
        QSignalSpy succeededSpy(&claimStep, &Task::succeeded);
        QSignalSpy finishedSpy(&claimStep, &Task::finished);

        claimStep.start();
        QCOMPARE(succeededSpy.count(), 1);
        QCOMPARE(finishedSpy.count(), 1);
        claimStep.finalize();
    }
};

QTEST_MAIN(ServersPageTest)
#include "ServersPage_test.moc"
