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
#include <QFile>
#include <QJsonArray>
#include <QJsonDocument>
#include <QTemporaryDir>
#include <QTest>
#include <QThread>
#include <memory>
#include <utility>

#ifdef Q_OS_WIN
#include <fcntl.h>
#include <io.h>
#include <share.h>
#include <sys/stat.h>
#endif

#include "FileSystem.h"
#include "NullInstance.h"
#include "settings/INISettingsObject.h"
#include "ui/pages/instance/PackSnapshot.h"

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

void writeFileBytes(const QString& path, const QByteArray& bytes)
{
    const QFileInfo fi(path);
    QVERIFY(FS::ensureFolderPathExists(fi.absolutePath()));
    QFile f(path);
    QVERIFY(f.open(QIODevice::WriteOnly));
    QCOMPARE(f.write(bytes), bytes.size());
    f.close();
}

QByteArray readFileBytes(const QString& path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        return {};
    }
    return f.readAll();
}

class SnapshotTestInstance final : public NullInstance {
   public:
    SnapshotTestInstance(SettingsObject* globalSettings, std::unique_ptr<SettingsObject> settings, const QString& rootDir)
        : NullInstance(globalSettings, std::move(settings), rootDir)
    {
    }
    QString modsRoot() const override { return FS::PathCombine(gameRoot(), QStringLiteral("mods")); }
};
}  // namespace

class PackSnapshotTest : public QObject {
    Q_OBJECT

   private slots:
    void createAndListLightweightSnapshot()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString instDir = FS::PathCombine(tempDir.path(), QStringLiteral("inst1"));
        QVERIFY(FS::ensureFolderPathExists(instDir));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instDir, QStringLiteral("instance.cfg")));
        SnapshotTestInstance inst(global.get(), std::move(instSettings), instDir);
        inst.setName(QStringLiteral("Snapshot Pack"));
        inst.setManagedPack(QStringLiteral("modrinth"), QStringLiteral("pack-1"), QStringLiteral("Pack"), QStringLiteral("ver-1"),
                            QStringLiteral("1.0.0"));

        writeFileBytes(FS::PathCombine(instDir, QStringLiteral("mmc-pack.json")), QByteArrayLiteral("{\"version\":1}"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("options.txt")), QByteArrayLiteral("fov:70.0\n"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/sub/test.toml")), QByteArrayLiteral("enabled = true\n"));
        writeFileBytes(FS::PathCombine(inst.modsRoot(), QStringLiteral("sodium.jar")), QByteArrayLiteral("dummy-jar-1"));
        writeFileBytes(FS::PathCombine(inst.modsRoot(), QStringLiteral("iris.jar.disabled")), QByteArrayLiteral("dummy-jar-2"));
        writeFileBytes(FS::PathCombine(inst.modsRoot(), QStringLiteral("notes.txt")), QByteArrayLiteral("ignore"));

        const auto created = PackSnapshot::createSnapshot(&inst, QStringLiteral("1.1.0"));
        QVERIFY(created.has_value());

        // Refuses while running
        inst.setRunning(true);
        QVERIFY(!PackSnapshot::createSnapshot(&inst, QStringLiteral("1.2.0")).has_value());
        inst.setRunning(false);
        QCOMPARE(created->packVersion, QStringLiteral("1.0.0"));
        QCOMPARE(created->targetVersion, QStringLiteral("1.1.0"));
        QCOMPARE(created->modCount, 2);

        QVERIFY(PackSnapshot::hasSnapshot(&inst));
        const auto listed = PackSnapshot::listSnapshots(&inst);
        QCOMPARE(listed.size(), 1);
        QCOMPARE(listed.first().id, created->id);

        // Verify JAR files are NOT duplicated into snapshot directory
        QVERIFY(!QDir(FS::PathCombine(created->dirPath, QStringLiteral("mods"))).exists());
        const QByteArray manifestBytes = readFileBytes(FS::PathCombine(created->dirPath, QStringLiteral("mods-manifest.json")));
        const QJsonArray manifestArr = QJsonDocument::fromJson(manifestBytes).array();
        QCOMPARE(manifestArr.size(), 2);
    }

    void prunesOldSnapshotsAboveLimit()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString instDir = FS::PathCombine(tempDir.path(), QStringLiteral("inst2"));
        QVERIFY(FS::ensureFolderPathExists(instDir));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instDir, QStringLiteral("instance.cfg")));
        SnapshotTestInstance inst(global.get(), std::move(instSettings), instDir);

        for (int i = 1; i <= 5; ++i) {
            QThread::msleep(25);
            const auto snap = PackSnapshot::createSnapshot(&inst, QStringLiteral("v%1").arg(i));
            QVERIFY(snap.has_value());
        }

        const auto listed = PackSnapshot::listSnapshots(&inst);
        QCOMPARE(listed.size(), PackSnapshot::kMaxSnapshotsPerInstance);
        QCOMPARE(listed.at(0).targetVersion, QStringLiteral("v5"));
        QCOMPARE(listed.at(1).targetVersion, QStringLiteral("v4"));
        QCOMPARE(listed.at(2).targetVersion, QStringLiteral("v3"));
    }

    void restoreLatestRestoresConfigsAndRefusesWhenRunning()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString instDir = FS::PathCombine(tempDir.path(), QStringLiteral("inst3"));
        QVERIFY(FS::ensureFolderPathExists(instDir));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instDir, QStringLiteral("instance.cfg")));
        SnapshotTestInstance inst(global.get(), std::move(instSettings), instDir);
        inst.setManagedPack(QStringLiteral("modrinth"), QStringLiteral("pack-3"), QStringLiteral("Pack"), QStringLiteral("ver-1"),
                            QStringLiteral("1.0.0"));

        writeFileBytes(FS::PathCombine(instDir, QStringLiteral("mmc-pack.json")), QByteArrayLiteral("{\"state\":\"before\"}"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("options.txt")), QByteArrayLiteral("fov:70.0\n"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/mod.toml")), QByteArrayLiteral("mode = \"old\"\n"));

        const auto snap = PackSnapshot::createSnapshot(&inst, QStringLiteral("2.0.0"));
        QVERIFY(snap.has_value());

        // Simulate an update overwriting configs and adding a new config file
        inst.setManagedPack(QStringLiteral("modrinth"), QStringLiteral("pack-3"), QStringLiteral("Pack"), QStringLiteral("ver-2"),
                            QStringLiteral("2.0.0"));
        inst.saveNow();
        writeFileBytes(FS::PathCombine(instDir, QStringLiteral("mmc-pack.json")), QByteArrayLiteral("{\"state\":\"after\"}"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("options.txt")), QByteArrayLiteral("fov:100.0\n"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/mod.toml")), QByteArrayLiteral("mode = \"broken\"\n"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/new_extra.toml")), QByteArrayLiteral("junk = 1\n"));

        // Running instances cannot be rolled back
        inst.setRunning(true);
        QVERIFY(!PackSnapshot::restoreLatestSnapshot(&inst));
        QCOMPARE(readFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("options.txt"))), QByteArrayLiteral("fov:100.0\n"));
        inst.setRunning(false);

        QVERIFY(PackSnapshot::restoreLatestSnapshot(&inst));
        QCOMPARE(inst.getManagedPackVersionName(), QStringLiteral("1.0.0"));
        QCOMPARE(readFileBytes(FS::PathCombine(instDir, QStringLiteral("mmc-pack.json"))), QByteArrayLiteral("{\"state\":\"before\"}"));
        QCOMPARE(readFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("options.txt"))), QByteArrayLiteral("fov:70.0\n"));
        QCOMPARE(readFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/mod.toml"))), QByteArrayLiteral("mode = \"old\"\n"));
        QVERIFY(!QFile::exists(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/new_extra.toml"))));
        QVERIFY(!QDir(FS::PathCombine(inst.gameRoot(), QStringLiteral("config.halo_rollback_bak"))).exists());
    }

    void ignoresPartialConfigWhenHasConfigIsFalse()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString instDir = FS::PathCombine(tempDir.path(), QStringLiteral("inst4"));
        QVERIFY(FS::ensureFolderPathExists(instDir));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instDir, QStringLiteral("instance.cfg")));
        SnapshotTestInstance inst(global.get(), std::move(instSettings), instDir);

        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("options.txt")), QByteArrayLiteral("fov:70.0\n"));
        // Create snapshot when config/ did not exist yet (hasConfig == false)
        const auto snap = PackSnapshot::createSnapshot(&inst, QStringLiteral("1.1.0"));
        QVERIFY(snap.has_value());
        QVERIFY(!snap->hasConfig);

        // Plant a partial config folder inside snapshot dir while snapshot.json records hasConfig=false
        writeFileBytes(FS::PathCombine(snap->dirPath, QStringLiteral("config/broken.toml")), QByteArrayLiteral("broken = true\n"));
        writeFileBytes(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/live.toml")), QByteArrayLiteral("valid = true\n"));

        QVERIFY(PackSnapshot::restoreSnapshot(&inst, *snap));
        QVERIFY(QFile::exists(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/live.toml"))));
        QVERIFY(!QFile::exists(FS::PathCombine(inst.gameRoot(), QStringLiteral("config/broken.toml"))));
    }

    void restoreRefusesWhenInterruptedRollbackBackupExists()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString instDir = FS::PathCombine(tempDir.path(), QStringLiteral("inst5"));
        QVERIFY(FS::ensureFolderPathExists(instDir));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instDir, QStringLiteral("instance.cfg")));
        SnapshotTestInstance inst(global.get(), std::move(instSettings), instDir);

        const QString liveConfig = FS::PathCombine(inst.gameRoot(), QStringLiteral("config/mod.toml"));
        const QString leftoverBackup = FS::PathCombine(inst.gameRoot(), QStringLiteral("config.halo_rollback_bak/mod.toml"));
        writeFileBytes(liveConfig, QByteArrayLiteral("mode = \"old\"\n"));
        const auto snap = PackSnapshot::createSnapshot(&inst, QStringLiteral("2.0.0"));
        QVERIFY(snap.has_value());

        writeFileBytes(liveConfig, QByteArrayLiteral("mode = \"new\"\n"));
        writeFileBytes(leftoverBackup, QByteArrayLiteral("mode = \"rescued\"\n"));

        QString error;
        QVERIFY(!PackSnapshot::restoreSnapshot(&inst, *snap, &error));
        QVERIFY2(error.contains(QStringLiteral("config.halo_rollback_bak")), qPrintable(error));
        QCOMPARE(readFileBytes(liveConfig), QByteArrayLiteral("mode = \"new\"\n"));
        QCOMPARE(readFileBytes(leftoverBackup), QByteArrayLiteral("mode = \"rescued\"\n"));
    }

    void restoreKeepsOriginalConfigWhenSnapshotCopyFails()
    {
#ifndef Q_OS_WIN
        QSKIP("Relies on Windows share-deny file locks to make a copy fail.");
#else
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString instDir = FS::PathCombine(tempDir.path(), QStringLiteral("inst6"));
        QVERIFY(FS::ensureFolderPathExists(instDir));
        auto instSettings = std::make_unique<INISettingsObject>(FS::PathCombine(instDir, QStringLiteral("instance.cfg")));
        SnapshotTestInstance inst(global.get(), std::move(instSettings), instDir);

        const QString liveConfigA = FS::PathCombine(inst.gameRoot(), QStringLiteral("config/a.toml"));
        const QString liveConfigZ = FS::PathCombine(inst.gameRoot(), QStringLiteral("config/z.toml"));
        const QString liveOptions = FS::PathCombine(inst.gameRoot(), QStringLiteral("options.txt"));
        writeFileBytes(liveConfigA, QByteArrayLiteral("a = \"old\"\n"));
        writeFileBytes(liveConfigZ, QByteArrayLiteral("z = \"old\"\n"));
        writeFileBytes(liveOptions, QByteArrayLiteral("fov:70.0\n"));
        const auto snap = PackSnapshot::createSnapshot(&inst, QStringLiteral("2.0.0"));
        QVERIFY(snap.has_value());

        writeFileBytes(liveConfigA, QByteArrayLiteral("a = \"live\"\n"));
        writeFileBytes(liveConfigZ, QByteArrayLiteral("z = \"live\"\n"));
        writeFileBytes(liveOptions, QByteArrayLiteral("fov:100.0\n"));

        // Lock the first snapshot file with a deny-read share mode; the later file copies fine, which used to mask the failure.
        const QString lockedSnapshotFile = FS::PathCombine(snap->dirPath, QStringLiteral("config/a.toml"));
        int lockFd = -1;
        QCOMPARE(_wsopen_s(&lockFd, lockedSnapshotFile.toStdWString().c_str(), _O_RDONLY | _O_BINARY, _SH_DENYRW, _S_IREAD), 0);

        QString error;
        const bool restored = PackSnapshot::restoreSnapshot(&inst, *snap, &error);
        _close(lockFd);

        QVERIFY(!restored);
        QVERIFY(!error.isEmpty());
        QCOMPARE(readFileBytes(liveConfigA), QByteArrayLiteral("a = \"live\"\n"));
        QCOMPARE(readFileBytes(liveConfigZ), QByteArrayLiteral("z = \"live\"\n"));
        QCOMPARE(readFileBytes(liveOptions), QByteArrayLiteral("fov:100.0\n"));
        QVERIFY(!QDir(FS::PathCombine(inst.gameRoot(), QStringLiteral("config.halo_rollback_bak"))).exists());
#endif
    }

    void diffDetectsAddedRemovedAndToggledMods()
    {
        QTemporaryDir tempDir;
        QVERIFY(tempDir.isValid());

        auto global = makeGlobalSettings(FS::PathCombine(tempDir.path(), QStringLiteral("global.cfg")));
        const QString leftDir = FS::PathCombine(tempDir.path(), QStringLiteral("left"));
        const QString rightDir = FS::PathCombine(tempDir.path(), QStringLiteral("right"));
        QVERIFY(FS::ensureFolderPathExists(leftDir));
        QVERIFY(FS::ensureFolderPathExists(rightDir));

        auto leftSettings = std::make_unique<INISettingsObject>(FS::PathCombine(leftDir, QStringLiteral("instance.cfg")));
        auto rightSettings = std::make_unique<INISettingsObject>(FS::PathCombine(rightDir, QStringLiteral("instance.cfg")));
        SnapshotTestInstance leftInst(global.get(), std::move(leftSettings), leftDir);
        SnapshotTestInstance rightInst(global.get(), std::move(rightSettings), rightDir);
        leftInst.setName(QStringLiteral("LeftPack"));
        rightInst.setName(QStringLiteral("RightPack"));

        writeFileBytes(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("sodium.jar")), QByteArrayLiteral("a"));
        writeFileBytes(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("iris.jar.disabled")), QByteArrayLiteral("b"));
        writeFileBytes(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("removed_mod.jar")), QByteArrayLiteral("c"));
        writeFileBytes(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("unchanged.jar")), QByteArrayLiteral("d"));

        const auto snap = PackSnapshot::createSnapshot(&leftInst, QStringLiteral("2.0.0"));
        QVERIFY(snap.has_value());

        // Mutate leftInst to simulate an update/change vs snapshot
        QVERIFY(QFile::rename(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("sodium.jar")),
                              FS::PathCombine(leftInst.modsRoot(), QStringLiteral("sodium.jar.disabled"))));
        QVERIFY(QFile::rename(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("iris.jar.disabled")),
                              FS::PathCombine(leftInst.modsRoot(), QStringLiteral("iris.jar"))));
        QVERIFY(QFile::remove(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("removed_mod.jar"))));
        writeFileBytes(FS::PathCombine(leftInst.modsRoot(), QStringLiteral("added_mod.jar")), QByteArrayLiteral("new"));

        const PackSnapshot::SnapshotDiff snapDiff = PackSnapshot::diffSnapshotToCurrent(&leftInst, *snap);
        QCOMPARE(snapDiff.addedCount(), 1);
        QCOMPARE(snapDiff.removedCount(), 1);
        QCOMPARE(snapDiff.toggledCount(), 2);
        QVERIFY(!snapDiff.isEmpty());

        const QString md = snapDiff.toMarkdown();
        QVERIFY(md.contains(QStringLiteral("added_mod.jar")));
        QVERIFY(md.contains(QStringLiteral("removed_mod.jar")));
        QVERIFY(md.contains(QStringLiteral("iris.jar")));
        QVERIFY(md.contains(QStringLiteral("sodium.jar.disabled")));

        // Identical instance comparison should produce an empty diff
        writeFileBytes(FS::PathCombine(rightInst.modsRoot(), QStringLiteral("sodium.jar.disabled")), QByteArrayLiteral("a"));
        writeFileBytes(FS::PathCombine(rightInst.modsRoot(), QStringLiteral("iris.jar")), QByteArrayLiteral("b"));
        writeFileBytes(FS::PathCombine(rightInst.modsRoot(), QStringLiteral("unchanged.jar")), QByteArrayLiteral("d"));
        writeFileBytes(FS::PathCombine(rightInst.modsRoot(), QStringLiteral("added_mod.jar")), QByteArrayLiteral("new"));

        const PackSnapshot::SnapshotDiff sameDiff = PackSnapshot::diffInstances(&leftInst, &rightInst);
        QVERIFY(sameDiff.isEmpty());
        QCOMPARE(sameDiff.addedCount(), 0);
        QCOMPARE(sameDiff.removedCount(), 0);
        QCOMPARE(sameDiff.toggledCount(), 0);
    }
};

QTEST_GUILESS_MAIN(PackSnapshotTest)

#include "PackSnapshot_test.moc"
