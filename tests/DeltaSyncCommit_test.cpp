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

#include <QDir>
#include <QEventLoop>
#include <QFileInfo>
#include <QNetworkAccessManager>
#include <QTemporaryDir>
#include <QTest>
#include <memory>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#endif

#include "FileSystem.h"
#include "NullInstance.h"
#include "ZipTestFixtures.h"
#include "settings/INISettingsObject.h"
#include "tasks/DeltaSyncTask.h"
#include "tasks/ManagedFilesIndex.h"
#include "tasks/ZipDeltaPlanner.h"

using namespace ZipTestFixtures;

namespace {

std::unique_ptr<INISettingsObject> makeGlobalSettings(const QString& path)
{
    auto settings = std::make_unique<INISettingsObject>(path);
    settings->registerSetting("ShowGameTime", true);
    settings->registerSetting("RecordGameTime", true);
    settings->registerSetting("PreLaunchCommand", "");
    settings->registerSetting("WrapperCommand", "");
    settings->registerSetting("PostExitCommand", "");
    settings->registerSetting("ShowConsole", false);
    settings->registerSetting("AutoCloseConsole", false);
    settings->registerSetting("ShowConsoleOnError", true);
    settings->registerSetting("EnableCrashAssistant", true);
    settings->registerSetting("LogPrePostOutput", true);
    settings->registerSetting("ConsoleMaxLines", 10000);
    settings->registerSetting("ConsoleOverflowStop", false);
    return settings;
}

void runToCompletion(Task& task)
{
    QEventLoop loop;
    QObject::connect(&task, &Task::finished, &loop, &QEventLoop::quit);
    task.start();
    if (!task.isFinished()) {
        loop.exec();
    }
}

struct CommitFixture {
    QTemporaryDir tempDir;
    std::unique_ptr<INISettingsObject> global;
    std::unique_ptr<NullInstance> instance;
    QString gameRoot;

    CommitFixture()
    {
        global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString instDir = FS::PathCombine(tempDir.path(), QStringLiteral("inst"));
        FS::ensureFolderPathExists(instDir);
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instDir, QStringLiteral("instance.cfg")));
        instance = std::make_unique<NullInstance>(global.get(), std::move(instSettings), instDir);
        instance->setManagedPack(QStringLiteral("github"), QStringLiteral("pack"), QStringLiteral("Pack"), QStringLiteral("1.0"),
                                 QStringLiteral("1.0"));
        gameRoot = instance->gameRoot();
    }
};

}  // namespace

class DeltaSyncCommitTest : public QObject {
    Q_OBJECT

   private slots:
    void commitAppliesUpdateAndRecordsVersion()
    {
        CommitFixture fixture;
        QVERIFY(fixture.tempDir.isValid());
        writeLocalFile(fixture.gameRoot, QStringLiteral("mods/replaced.jar"), QByteArrayLiteral("old-replaced"));

        LocalRangeServer server(buildTestZip({
                                    { QStringLiteral(".minecraft/mods/added.jar"), QByteArrayLiteral("new-added"), true },
                                    { QStringLiteral(".minecraft/mods/replaced.jar"), QByteArrayLiteral("new-replaced"), false },
                                }),
                                true);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl archiveUrl(QStringLiteral("http://127.0.0.1:%1/pack-2.0.zip").arg(server.serverPort()));

        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, archiveUrl, fixture.instance->instanceRoot(), fixture.gameRoot, QStringLiteral("2.0"));
        runToCompletion(planTask);
        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
        QCOMPARE(planTask.plan().entriesToDownload.size(), 2);

        DeltaSyncTask syncTask(fixture.instance.get(), planTask.plan(), &nam);
        runToCompletion(syncTask);

        QVERIFY2(syncTask.wasSuccessful(), qPrintable(syncTask.failReason()));
        QCOMPARE(readLocalFile(fixture.gameRoot, QStringLiteral("mods/added.jar")), QByteArrayLiteral("new-added"));
        QCOMPARE(readLocalFile(fixture.gameRoot, QStringLiteral("mods/replaced.jar")), QByteArrayLiteral("new-replaced"));
        QCOMPARE(fixture.instance->getManagedPackVersionName(), QStringLiteral("2.0"));
        QVERIFY(QFileInfo::exists(ManagedFilesIndex::indexFilePath(fixture.instance->instanceRoot())));
        QVERIFY(!QDir(FS::PathCombine(fixture.gameRoot, QStringLiteral(".delta_backup"))).exists());
        QVERIFY(!QDir(FS::PathCombine(fixture.gameRoot, QStringLiteral(".delta_staging"))).exists());
    }

    void failedCommitRemovesNewFilesAndRestoresOldOnes()
    {
        CommitFixture fixture;
        QVERIFY(fixture.tempDir.isValid());
        writeLocalFile(fixture.gameRoot, QStringLiteral("mods/replaced.jar"), QByteArrayLiteral("old-replaced"));
        // A plain file where the update needs a folder makes the last move fail after earlier files were committed.
        writeLocalFile(fixture.gameRoot, QStringLiteral("mods/blocked"), QByteArrayLiteral("not-a-folder"));

        LocalRangeServer server(buildTestZip({
                                    { QStringLiteral(".minecraft/mods/added.jar"), QByteArrayLiteral("new-added"), true },
                                    { QStringLiteral(".minecraft/mods/replaced.jar"), QByteArrayLiteral("new-replaced"), true },
                                    { QStringLiteral(".minecraft/mods/blocked/inner.jar"), QByteArrayLiteral("inner"), true },
                                }),
                                true);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl archiveUrl(QStringLiteral("http://127.0.0.1:%1/pack-2.0.zip").arg(server.serverPort()));

        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, archiveUrl, fixture.instance->instanceRoot(), fixture.gameRoot, QStringLiteral("2.0"));
        runToCompletion(planTask);
        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
        const auto& entries = planTask.plan().entriesToDownload;
        QCOMPARE(entries.size(), 3);
        QCOMPARE(entries.last().normalizedPath, QStringLiteral("mods/blocked/inner.jar"));

        DeltaSyncTask syncTask(fixture.instance.get(), planTask.plan(), &nam);
        runToCompletion(syncTask);

        QVERIFY(!syncTask.wasSuccessful());
        QVERIFY(!QFileInfo::exists(FS::PathCombine(fixture.gameRoot, QStringLiteral("mods/added.jar"))));
        QCOMPARE(readLocalFile(fixture.gameRoot, QStringLiteral("mods/replaced.jar")), QByteArrayLiteral("old-replaced"));
        QCOMPARE(readLocalFile(fixture.gameRoot, QStringLiteral("mods/blocked")), QByteArrayLiteral("not-a-folder"));
        QCOMPARE(fixture.instance->getManagedPackVersionName(), QStringLiteral("1.0"));
        QVERIFY(!QDir(FS::PathCombine(fixture.gameRoot, QStringLiteral(".delta_backup"))).exists());
        QVERIFY(!QDir(FS::PathCombine(fixture.gameRoot, QStringLiteral(".delta_staging"))).exists());
    }

    void refusesWhenInterruptedBackupExists()
    {
        CommitFixture fixture;
        QVERIFY(fixture.tempDir.isValid());
        writeLocalFile(fixture.gameRoot, QStringLiteral(".delta_backup/mods/precious.jar"), QByteArrayLiteral("precious-bytes"));

        LocalRangeServer server(buildTestZip({
                                    { QStringLiteral(".minecraft/mods/added.jar"), QByteArrayLiteral("new-added"), true },
                                }),
                                true);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl archiveUrl(QStringLiteral("http://127.0.0.1:%1/pack-2.0.zip").arg(server.serverPort()));

        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, archiveUrl, fixture.instance->instanceRoot(), fixture.gameRoot, QStringLiteral("2.0"));
        runToCompletion(planTask);
        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));

        {
            DeltaSyncTask syncTask(fixture.instance.get(), planTask.plan(), &nam);
            runToCompletion(syncTask);
            QVERIFY(!syncTask.wasSuccessful());
            QVERIFY2(syncTask.failReason().contains(QStringLiteral(".delta_backup")), qPrintable(syncTask.failReason()));
        }

        // Must survive ~DeltaSyncTask() destruction as well.
        QCOMPARE(readLocalFile(fixture.gameRoot, QStringLiteral(".delta_backup/mods/precious.jar")), QByteArrayLiteral("precious-bytes"));
        QVERIFY(!QFileInfo::exists(FS::PathCombine(fixture.gameRoot, QStringLiteral("mods/added.jar"))));
    }

    void failedRollbackPreservesBackupDirAfterTaskDestroyed()
    {
#ifndef Q_OS_WIN
        QSKIP("Relies on Windows share-deny locks to make rollback restoration fail.");
#else
        CommitFixture fixture;
        QVERIFY(fixture.tempDir.isValid());
        writeLocalFile(fixture.gameRoot, QStringLiteral("mods/replaced.jar"), QByteArrayLiteral("old-replaced"));
        writeLocalFile(fixture.gameRoot, QStringLiteral("mods/blocked"), QByteArrayLiteral("not-a-folder"));

        LocalRangeServer server(buildTestZip({
                                    { QStringLiteral(".minecraft/mods/replaced.jar"), QByteArrayLiteral("new-replaced"), true },
                                    { QStringLiteral(".minecraft/mods/blocked/inner.jar"), QByteArrayLiteral("inner"), true },
                                }),
                                true);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl archiveUrl(QStringLiteral("http://127.0.0.1:%1/pack-2.0.zip").arg(server.serverPort()));

        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, archiveUrl, fixture.instance->instanceRoot(), fixture.gameRoot, QStringLiteral("2.0"));
        runToCompletion(planTask);
        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));

        int lockFd = -1;
        QString reason;
        bool succeeded = true;
        {
            DeltaSyncTask syncTask(fixture.instance.get(), planTask.plan(), &nam);
            const QString targetToLock = FS::PathCombine(fixture.gameRoot, QStringLiteral("mods/replaced.jar"));
            connect(&syncTask, &Task::status, &syncTask, [&](const QString& statusText) {
                if (statusText == QStringLiteral("Rolling back changes...") && lockFd < 0) {
                    _wsopen_s(&lockFd, targetToLock.toStdWString().c_str(), _O_RDONLY | _O_BINARY, _SH_DENYRW, _S_IREAD);
                }
            });
            runToCompletion(syncTask);
            if (lockFd >= 0) {
                _close(lockFd);
                lockFd = -1;
            }
            succeeded = syncTask.wasSuccessful();
            reason = syncTask.failReason();
        }

        QVERIFY(!succeeded);
        QVERIFY2(reason.contains(QStringLiteral(".delta_backup")), qPrintable(reason));
        QCOMPARE(readLocalFile(fixture.gameRoot, QStringLiteral(".delta_backup/mods/replaced.jar")), QByteArrayLiteral("old-replaced"));
#endif
    }
};

QTEST_GUILESS_MAIN(DeltaSyncCommitTest)
#include "DeltaSyncCommit_test.moc"
