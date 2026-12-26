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

#include "FileSystem.h"
#include "ZipTestFixtures.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/PackProfile.h"
#include "net/Mode.h"
#include "settings/INISettingsObject.h"
#include "tasks/DeltaSyncTask.h"
#include "tasks/ZipDeltaDownloader.h"
#include "tasks/ZipDeltaPlanner.h"
#include "tasks/ZipRangeUtils.h"

using namespace ZipTestFixtures;

namespace {

const QByteArray kMmc265(
    R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.1","cachedVersion":"1.21.1"},{"uid":"net.neoforged","version":"21.1.265","cachedVersion":"21.1.265"}]})");
const QByteArray kMmc268(
    R"({"formatVersion":1,"components":[{"uid":"net.minecraft","version":"1.21.1","cachedVersion":"1.21.1"},{"uid":"net.neoforged","version":"21.1.268","cachedVersion":"21.1.268"}]})");

std::unique_ptr<INISettingsObject> makeGlobalSettings(const QString& path)
{
    auto settings = std::make_unique<INISettingsObject>(path);
    for (const char* key : { "ShowGameTime", "RecordGameTime", "EnableCrashAssistant", "LogPrePostOutput", "ShowConsoleOnError" }) {
        settings->registerSetting(key, true);
    }
    for (const char* key : { "ShowConsole", "AutoCloseConsole", "ConsoleOverflowStop" }) {
        settings->registerSetting(key, false);
    }
    for (const char* key : { "PreLaunchCommand", "WrapperCommand", "PostExitCommand" }) {
        settings->registerSetting(key, "");
    }
    settings->registerSetting("ConsoleMaxLines", 10000);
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

struct McFixture {
    QTemporaryDir tempDir;
    std::unique_ptr<INISettingsObject> global;
    std::unique_ptr<MinecraftInstance> instance;
    QString instRoot;
    QString gameRoot;

    McFixture()
    {
        global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        instRoot = FS::PathCombine(tempDir.path(), QStringLiteral("inst"));
        FS::ensureFolderPathExists(instRoot);
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instRoot, QStringLiteral("instance.cfg")));
        instance = std::make_unique<MinecraftInstance>(global.get(), std::move(instSettings), instRoot);
        instance->setManagedPack(QStringLiteral("github"), QStringLiteral("pack"), QStringLiteral("Pack"), QStringLiteral("2.2.0"),
                                 QStringLiteral("2.2.0"));
        gameRoot = instance->gameRoot();
    }
};

}  // namespace

class MmcPackDeltaTest : public QObject {
    Q_OBJECT

   private slots:
    void testPathNormalizationBlocksSpoofingAndTraversal()
    {
        QCOMPARE(ZipRangeUtils::normalizeInstanceMetadataPath(QStringLiteral("mmc-pack.json")), QStringLiteral("mmc-pack.json"));
        QCOMPARE(ZipRangeUtils::normalizeInstanceMetadataPath(QStringLiteral("./mmc-pack.json")), QStringLiteral("mmc-pack.json"));
        QCOMPARE(ZipRangeUtils::normalizeInstanceMetadataPath(QStringLiteral("Pack-3.0.0/mmc-pack.json")), QStringLiteral("mmc-pack.json"));

        for (const QString& bad : {
                 QStringLiteral(".minecraft/mmc-pack.json"),
                 QStringLiteral(".Minecraft/mmc-pack.json"),
                 QStringLiteral("minecraft/mmc-pack.json"),
                 QStringLiteral("MINECRAFT/mmc-pack.json"),
                 QStringLiteral("overrides/mmc-pack.json"),
                 QStringLiteral("Overrides/mmc-pack.json"),
                 QStringLiteral("../mmc-pack.json"),
                 QStringLiteral("/mmc-pack.json"),
                 QStringLiteral("\\mmc-pack.json"),
                 QStringLiteral("C:/mmc-pack.json"),
                 QStringLiteral("././../mmc-pack.json"),
                 QStringLiteral("saves/mmc-pack.json"),
                 QStringLiteral("patches/mmc-pack.json"),
                 QStringLiteral("backups/mmc-pack.json"),
                 QStringLiteral("logs/mmc-pack.json"),
                 QStringLiteral("screenshots/mmc-pack.json"),
                 QStringLiteral(".delta_staging/mmc-pack.json"),
                 QStringLiteral(".delta_backup/mmc-pack.json"),
                 QStringLiteral("mods/mmc-pack.json"),
                 QStringLiteral("a/b/mmc-pack.json"),
                 QStringLiteral("mmc-pack.json/"),
             }) {
            QVERIFY2(ZipRangeUtils::normalizeInstanceMetadataPath(bad).isEmpty(), qPrintable(bad));
        }
    }

    void testRootPreferredOverWrapperAndWrapperSupported()
    {
        McFixture f;
        QVERIFY(f.tempDir.isValid());
        writeLocalFile(f.instRoot, QStringLiteral("mmc-pack.json"), kMmc265);
        writeLocalFile(f.gameRoot, QStringLiteral("mods/same.jar"), QByteArrayLiteral("same"));

        // Wrapper entry appears AFTER root entry — root must still win.
        LocalRangeServer rootServer(buildTestZip({
                                        { QStringLiteral("mmc-pack.json"), kMmc268, true },
                                        { QStringLiteral("Pack-3.0.0/mmc-pack.json"), kMmc265, true },
                                        { QStringLiteral(".minecraft/mods/same.jar"), QByteArrayLiteral("same"), true },
                                    }),
                                    true);
        QVERIFY(rootServer.listen(QHostAddress::LocalHost));
        QNetworkAccessManager nam;
        ZipDeltaPlanTask rootPlan(&nam, QUrl(QStringLiteral("http://127.0.0.1:%1/p.zip").arg(rootServer.serverPort())), f.instRoot, f.gameRoot,
                                  QStringLiteral("3.0.0"));
        runToCompletion(rootPlan);
        QVERIFY2(rootPlan.wasSuccessful(), qPrintable(rootPlan.failReason()));
        QVERIFY(rootPlan.plan().hasMmcPackToUpdate);
        QCOMPARE(rootPlan.plan().mmcPackEntry.rawName, QStringLiteral("mmc-pack.json"));

        // Wrapper-only archive works end-to-end.
        LocalRangeServer wrapServer(buildTestZip({
                                        { QStringLiteral("Pack-3.0.0/mmc-pack.json"), kMmc268, true },
                                        { QStringLiteral("Pack-3.0.0/.minecraft/mods/same.jar"), QByteArrayLiteral("same"), true },
                                    }),
                                    true);
        QVERIFY(wrapServer.listen(QHostAddress::LocalHost));
        ZipDeltaPlanTask wrapPlan(&nam, QUrl(QStringLiteral("http://127.0.0.1:%1/p.zip").arg(wrapServer.serverPort())), f.instRoot, f.gameRoot,
                                  QStringLiteral("3.0.0"));
        runToCompletion(wrapPlan);
        QVERIFY2(wrapPlan.wasSuccessful(), qPrintable(wrapPlan.failReason()));
        QVERIFY(wrapPlan.plan().hasMmcPackToUpdate);
        QCOMPARE(wrapPlan.plan().mmcPackEntry.rawName, QStringLiteral("Pack-3.0.0/mmc-pack.json"));
    }

    void testCommitReloadsDirtyPackProfileWithoutClobber()
    {
        McFixture f;
        QVERIFY(f.tempDir.isValid());
        writeLocalFile(f.instRoot, QStringLiteral("mmc-pack.json"), kMmc265);
        writeLocalFile(f.gameRoot, QStringLiteral("mods/same.jar"), QByteArrayLiteral("same"));

        // Load old 21.1.265 into memory and mark PackProfile dirty (pending save timer).
        QVERIFY(f.instance->getPackProfile()->reloadFromDisk(Net::Mode::Offline));
        QCOMPARE(f.instance->getPackProfile()->getComponentVersion(QStringLiteral("net.neoforged")), QStringLiteral("21.1.265"));
        QVERIFY(f.instance->getPackProfile()->setComponentVersion(QStringLiteral("net.neoforged"), QStringLiteral("21.1.250")));

        LocalRangeServer server(buildTestZip({
                                    { QStringLiteral("mmc-pack.json"), kMmc268, true },
                                    { QStringLiteral(".minecraft/mods/same.jar"), QByteArrayLiteral("same"), true },
                                }),
                                true);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, QUrl(QStringLiteral("http://127.0.0.1:%1/p.zip").arg(server.serverPort())), f.instRoot, f.gameRoot,
                                  QStringLiteral("3.0.0"));
        runToCompletion(planTask);
        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
        QVERIFY(planTask.plan().entriesToDownload.isEmpty());
        QVERIFY(planTask.plan().hasMmcPackToUpdate);

        DeltaSyncTask syncTask(f.instance.get(), planTask.plan(), &nam);
        runToCompletion(syncTask);
        QVERIFY2(syncTask.wasSuccessful(), qPrintable(syncTask.failReason()));
        QCOMPARE(readLocalFile(f.instRoot, QStringLiteral("mmc-pack.json")), kMmc268);
        QCOMPARE(f.instance->getPackProfile()->getComponentVersion(QStringLiteral("net.neoforged")), QStringLiteral("21.1.268"));
        QVERIFY(!QFileInfo::exists(FS::PathCombine(f.gameRoot, QStringLiteral("mmc-pack.json"))));
        QVERIFY(!QDir(FS::PathCombine(f.gameRoot, QStringLiteral(".delta_staging"))).exists());
    }

    void testSchemaRejectionLeavesModsAndMmcPackUntouched()
    {
        for (const QByteArray& invalid : {
                 QByteArrayLiteral("{not json"),
                 QByteArrayLiteral(R"({"components":[{"uid":"net.minecraft","version":"1.21.1"}]})"),
                 QByteArrayLiteral(R"({"formatVersion":2,"components":[{"uid":"net.minecraft","version":"1.21.1"}]})"),
                 QByteArrayLiteral(R"({"formatVersion":1,"components":[{"uid":"net.neoforged","version":"21.1.268"}]})"),
             }) {
            McFixture f;
            QVERIFY(f.tempDir.isValid());
            writeLocalFile(f.instRoot, QStringLiteral("mmc-pack.json"), kMmc265);
            LocalRangeServer server(buildTestZip({
                                        { QStringLiteral("mmc-pack.json"), invalid, true },
                                        { QStringLiteral(".minecraft/mods/new.jar"), QByteArrayLiteral("new"), true },
                                    }),
                                    true);
            QVERIFY(server.listen(QHostAddress::LocalHost));
            QNetworkAccessManager nam;
            ZipDeltaPlanTask planTask(&nam, QUrl(QStringLiteral("http://127.0.0.1:%1/p.zip").arg(server.serverPort())), f.instRoot,
                                      f.gameRoot, QStringLiteral("3.0.0"));
            runToCompletion(planTask);
            QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
            DeltaSyncTask syncTask(f.instance.get(), planTask.plan(), &nam);
            runToCompletion(syncTask);
            QVERIFY(!syncTask.wasSuccessful());
            QVERIFY(!QFileInfo::exists(FS::PathCombine(f.gameRoot, QStringLiteral("mods/new.jar"))));
            QCOMPARE(readLocalFile(f.instRoot, QStringLiteral("mmc-pack.json")), kMmc265);
            QVERIFY(!QDir(FS::PathCombine(f.gameRoot, QStringLiteral(".delta_staging"))).exists());
        }
    }

    void testRollbackRestoresExistingAndHandlesMissingPriorMmcPack()
    {
        // Existing mmc-pack.json restored on later failure
        {
            McFixture f;
            QVERIFY(f.tempDir.isValid());
            writeLocalFile(f.instRoot, QStringLiteral("mmc-pack.json"), kMmc265);
            writeLocalFile(f.gameRoot, QStringLiteral("mods/blocked"), QByteArrayLiteral("not-a-dir"));
            LocalRangeServer server(buildTestZip({
                                        { QStringLiteral("mmc-pack.json"), kMmc268, true },
                                        { QStringLiteral(".minecraft/mods/blocked/inner.jar"), QByteArrayLiteral("in"), true },
                                    }),
                                    true);
            QVERIFY(server.listen(QHostAddress::LocalHost));
            QNetworkAccessManager nam;
            ZipDeltaPlanTask planTask(&nam, QUrl(QStringLiteral("http://127.0.0.1:%1/p.zip").arg(server.serverPort())), f.instRoot,
                                      f.gameRoot, QStringLiteral("3.0.0"));
            runToCompletion(planTask);
            QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
            DeltaSyncTask syncTask(f.instance.get(), planTask.plan(), &nam);
            runToCompletion(syncTask);
            QVERIFY(!syncTask.wasSuccessful());
            QCOMPARE(readLocalFile(f.instRoot, QStringLiteral("mmc-pack.json")), kMmc265);
        }

        // Missing prior mmc-pack.json stays absent on later failure
        {
            McFixture f;
            QVERIFY(f.tempDir.isValid());
            writeLocalFile(f.gameRoot, QStringLiteral("mods/blocked"), QByteArrayLiteral("not-a-dir"));
            LocalRangeServer server(buildTestZip({
                                        { QStringLiteral("mmc-pack.json"), kMmc268, true },
                                        { QStringLiteral(".minecraft/mods/blocked/inner.jar"), QByteArrayLiteral("in"), true },
                                    }),
                                    true);
            QVERIFY(server.listen(QHostAddress::LocalHost));
            QNetworkAccessManager nam;
            ZipDeltaPlanTask planTask(&nam, QUrl(QStringLiteral("http://127.0.0.1:%1/p.zip").arg(server.serverPort())), f.instRoot,
                                      f.gameRoot, QStringLiteral("3.0.0"));
            runToCompletion(planTask);
            QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
            DeltaSyncTask syncTask(f.instance.get(), planTask.plan(), &nam);
            runToCompletion(syncTask);
            QVERIFY(!syncTask.wasSuccessful());
            QVERIFY(!QFileInfo::exists(FS::PathCombine(f.instRoot, QStringLiteral("mmc-pack.json"))));
        }
    }
};

QTEST_GUILESS_MAIN(MmcPackDeltaTest)
#include "MmcPackDelta_test.moc"
