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

#include <QEventLoop>
#include <QFile>
#include <QNetworkAccessManager>
#include <QTemporaryDir>
#include <QTest>

#include "FileSystem.h"
#include "ZipTestFixtures.h"
#include "tasks/DeltaSyncTask.h"
#include "tasks/ManagedFilesIndex.h"
#include "tasks/ZipDeltaDownloader.h"
#include "tasks/ZipDeltaPlanner.h"
#include "tasks/ZipRangeUtils.h"

using namespace ZipTestFixtures;

class ZipRangeDeltaTest : public QObject {
    Q_OBJECT

   private slots:
    void testNormalizeAndCoalesce()
    {
        QCOMPARE(ZipRangeUtils::normalizePackRelativePath(".minecraft/mods/create.jar"), QString("mods/create.jar"));
        QCOMPARE(ZipRangeUtils::normalizePackRelativePath("Pack-1.0/.minecraft/config/a.toml"), QString("config/a.toml"));
        QCOMPARE(ZipRangeUtils::normalizePackRelativePath("overrides/kubejs/server.js"), QString("kubejs/server.js"));
        QCOMPARE(ZipRangeUtils::normalizePackRelativePath(".minecraft/diorama/config.json"), QString("diorama/config.json"));
        QCOMPARE(ZipRangeUtils::normalizePackRelativePath("diorama/config.json"), QString("diorama/config.json"));
        QCOMPARE(ZipRangeUtils::normalizePackRelativePath("diorama/server-abc/tile.png"), QString());
        QCOMPARE(ZipRangeUtils::normalizePackRelativePath(".minecraft/mods/"), QString());
        QVERIFY(!DeltaSyncTask::isPathSafe(ZipRangeUtils::normalizePackRelativePath(".minecraft/options.txt")));

        QList<ZipRemoteEntry> entries;
        ZipRemoteEntry first;
        first.rawName = "mods/a.jar";
        first.normalizedPath = "mods/a.jar";
        first.localHeaderOffset = 0;
        first.compressedSize = 100;
        entries.append(first);

        ZipRemoteEntry second;
        second.rawName = "mods/b.jar";
        second.normalizedPath = "mods/b.jar";
        second.localHeaderOffset = 1000;
        second.compressedSize = 200;
        entries.append(second);

        ZipRemoteEntry farEntry;
        farEntry.rawName = "mods/c.jar";
        farEntry.normalizedPath = "mods/c.jar";
        farEntry.localHeaderOffset = 500000;
        farEntry.compressedSize = 300;
        entries.append(farEntry);

        const auto ranges = ZipRangeUtils::coalesceByteRanges(entries, 1000000, 65536, 4 * 1024 * 1024);
        QCOMPARE(ranges.size(), 2);
        QCOMPARE(ranges[0].entryIndices.size(), 2);
        QCOMPARE(ranges[1].entryIndices.size(), 1);
    }

    void testPatchedModsRangeUpdateAndCleanup()
    {
        QTemporaryDir instDir;
        QVERIFY(instDir.isValid());
        const QString instanceRoot = instDir.path();
        const QString gameRoot = FS::PathCombine(instanceRoot, ".minecraft");

        const QByteArray unchangedBytes("unchanged-mod-binary-content-123456");
        const QByteArray oldLargerBytes(100, 'L');
        const QByteArray newLargerBytes(145, 'L');
        const QByteArray oldSmallerBytes(100, 'S');
        const QByteArray newSmallerBytes(64, 'S');
        const QByteArray oldSameSizeBytes(100, 'A');
        const QByteArray newSameSizeBytes(100, 'B');
        const QByteArray renamedOldBytes("old-renamed-mod");
        const QByteArray renamedNewBytes("new-renamed-mod-v2");
        const QByteArray playerModBytes("player-personal-mod");
        const QByteArray optionsBytes("fov:90\n");

        writeLocalFile(gameRoot, "mods/unchanged.jar", unchangedBytes);
        writeLocalFile(gameRoot, "mods/patched_larger.jar", oldLargerBytes);
        writeLocalFile(gameRoot, "mods/patched_smaller.jar", oldSmallerBytes);
        writeLocalFile(gameRoot, "mods/patched_same_size.jar", oldSameSizeBytes);
        writeLocalFile(gameRoot, "mods/renamed_old-1.0.jar", renamedOldBytes);
        writeLocalFile(gameRoot, "mods/player_personal.jar", playerModBytes);
        writeLocalFile(gameRoot, "options.txt", optionsBytes);

        // Save managed index representing version 1.0 (excludes player_personal.jar and options.txt)
        ManagedFilesManifest oldIndex;
        oldIndex.version = "1.0";
        for (const QString& rel : { "mods/unchanged.jar", "mods/patched_larger.jar", "mods/patched_smaller.jar",
                                    "mods/patched_same_size.jar", "mods/renamed_old-1.0.jar" }) {
            ManagedFileRecord rec;
            rec.path = rel;
            const QByteArray fileBytes = readLocalFile(gameRoot, rel);
            rec.size = static_cast<qint64>(fileBytes.size());
            rec.crc32 = ZipRangeUtils::computeBytesCrc32(fileBytes);
            oldIndex.files.append(rec);
        }
        QVERIFY(ManagedFilesIndex::save(instanceRoot, oldIndex));

        // Build remote 2.0 ZIP with .minecraft/ prefix and mixed Store + Deflate
        const QByteArray zipBytes = buildTestZip({
            { ".minecraft/mods/unchanged.jar", unchangedBytes, true },
            { ".minecraft/mods/patched_larger.jar", newLargerBytes, true },
            { ".minecraft/mods/patched_smaller.jar", newSmallerBytes, false },
            { ".minecraft/mods/patched_same_size.jar", newSameSizeBytes, true },
            { ".minecraft/mods/renamed_new-2.0.jar", renamedNewBytes, true },
            { ".minecraft/config/empty.cfg", QByteArray(), false },
            { ".minecraft/options.txt", QByteArray("fov:70\n"), true },
        });

        LocalRangeServer server(zipBytes, true);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl archiveUrl(QString("http://127.0.0.1:%1/Create_Clockwork_Empire-2.0.zip").arg(server.serverPort()));

        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, archiveUrl, instanceRoot, gameRoot, "2.0");
        QEventLoop loop;
        connect(&planTask, &Task::finished, &loop, &QEventLoop::quit);
        planTask.start();
        loop.exec();

        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
        const ZipDeltaPlan& plan = planTask.plan();
        QVERIFY(plan.valid);
        QCOMPARE(plan.skippedCount, 1);
        QCOMPARE(plan.entriesToDownload.size(), 5);
        QCOMPARE(plan.pathsToRemove, QStringList{ "mods/renamed_old-1.0.jar" });
        QVERIFY(server.rangeRequestCount() >= 3);

        // Download & extract staged chunks
        QTemporaryDir stagingDir;
        QVERIFY(stagingDir.isValid());
        ZipDeltaDownloadTask downloadTask(&nam, plan, stagingDir.path());
        QEventLoop dlLoop;
        connect(&downloadTask, &Task::finished, &dlLoop, &QEventLoop::quit);
        downloadTask.start();
        dlLoop.exec();

        QVERIFY2(downloadTask.wasSuccessful(), qPrintable(downloadTask.failReason()));
        QCOMPARE(readLocalFile(stagingDir.path(), "mods/patched_larger.jar"), newLargerBytes);
        QCOMPARE(readLocalFile(stagingDir.path(), "mods/patched_smaller.jar"), newSmallerBytes);
        QCOMPARE(readLocalFile(stagingDir.path(), "mods/patched_same_size.jar"), newSameSizeBytes);
        QCOMPARE(readLocalFile(stagingDir.path(), "mods/renamed_new-2.0.jar"), renamedNewBytes);
        QVERIFY(QFileInfo::exists(FS::PathCombine(stagingDir.path(), "config/empty.cfg")));

        // Verify player personal mod & options.txt were never scheduled for removal or overwrite
        QCOMPARE(readLocalFile(gameRoot, "mods/player_personal.jar"), playerModBytes);
        QCOMPARE(readLocalFile(gameRoot, "options.txt"), optionsBytes);
    }

    void testRange200Fallback()
    {
        const QByteArray zipBytes = buildTestZip({
            { ".minecraft/mods/example.jar", QByteArray("hello-mod"), true },
        });
        LocalRangeServer server(zipBytes, false);
        QVERIFY(server.listen(QHostAddress::LocalHost));
        const QUrl archiveUrl(QString("http://127.0.0.1:%1/pack.zip").arg(server.serverPort()));

        QTemporaryDir instDir;
        QVERIFY(instDir.isValid());
        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, archiveUrl, instDir.path(), FS::PathCombine(instDir.path(), ".minecraft"), "2.0");
        QEventLoop loop;
        connect(&planTask, &Task::finished, &loop, &QEventLoop::quit);
        planTask.start();
        loop.exec();

        QVERIFY(!planTask.wasSuccessful());
        QVERIFY(planTask.plan().rangeNotSupported);
    }

    void testUnixSymlinkEntrySkipped()
    {
        QByteArray centralDir;
        const QByteArray nameBytes(".minecraft/mods/evil_link.jar");
        appendU32(centralDir, 0x02014B50u);
        appendU16(centralDir, (3u << 8) | 20u);  // Unix made-by
        appendU16(centralDir, 20u);
        appendU16(centralDir, 0x0800u);
        appendU16(centralDir, 0u);
        appendU16(centralDir, 0u);
        appendU16(centralDir, 0u);
        appendU32(centralDir, 0u);
        appendU32(centralDir, 10u);
        appendU32(centralDir, 10u);
        appendU16(centralDir, static_cast<quint16>(nameBytes.size()));
        appendU16(centralDir, 0u);
        appendU16(centralDir, 0u);
        appendU16(centralDir, 0u);
        appendU16(centralDir, 0u);
        appendU32(centralDir, 0xA1FFu << 16);  // S_IFLNK
        appendU32(centralDir, 0u);
        centralDir.append(nameBytes);

        bool parsedOk = false;
        const auto entries = ZipRangeUtils::parseCentralDirectory(centralDir, &parsedOk);
        QVERIFY(parsedOk);
        QVERIFY(entries.isEmpty());
    }

    void testLegacyManifestFallbackRemovesDeletedAndReplacedMods()
    {
        QTemporaryDir instDir;
        QVERIFY(instDir.isValid());
        const QString instanceRoot = instDir.path();
        const QString gameRoot = FS::PathCombine(instanceRoot, ".minecraft");

        const QByteArray oldArsBytes("ars-5.13.0-bytes");
        const QByteArray newArsBytes("ars-5.14.0-bytes");
        const QByteArray deletedModBytes("deleted-pack-mod");
        const QByteArray disabledModBytes("disabled-pack-mod");
        const QByteArray playerModBytes("player-personal-mod");

        writeLocalFile(gameRoot, "mods/ars_nouveau-1.21.1-5.13.0.jar", oldArsBytes);
        writeLocalFile(gameRoot, "mods/deleted_pack_mod-1.0.jar", deletedModBytes);
        writeLocalFile(gameRoot, "mods/disabled_pack_mod-1.0.jar.disabled", disabledModBytes);
        writeLocalFile(gameRoot, "mods/player_personal.jar", playerModBytes);

        // Legacy manifest_mods.json only (no .halo_managed_files.json present)
        const QByteArray legacyJson = QByteArrayLiteral(
            "[{\"Name\":\"ars_nouveau-1.21.1-5.13.0.jar\"},"
            "{\"Name\":\"deleted_pack_mod-1.0.jar\"},"
            "{\"Name\":\"disabled_pack_mod-1.0.jar\"}]");
        writeLocalFile(instanceRoot, "manifest_mods.json", legacyJson);

        const QByteArray zipBytes = buildTestZip({
            { ".minecraft/mods/ars_nouveau-1.21.1-5.14.0.jar", newArsBytes, true },
        });
        LocalRangeServer server(zipBytes, true);
        QVERIFY(server.listen(QHostAddress::LocalHost));

        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, QUrl(QString("http://127.0.0.1:%1/pack.zip").arg(server.serverPort())), instanceRoot,
                                 gameRoot, "2.2.0");
        QEventLoop loop;
        connect(&planTask, &Task::finished, &loop, &QEventLoop::quit);
        planTask.start();
        loop.exec();

        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
        const ZipDeltaPlan& plan = planTask.plan();
        QVERIFY(plan.pathsToRemove.contains(QStringLiteral("mods/ars_nouveau-1.21.1-5.13.0.jar")));
        QVERIFY(plan.pathsToRemove.contains(QStringLiteral("mods/deleted_pack_mod-1.0.jar")));
        QVERIFY(plan.pathsToRemove.contains(QStringLiteral("mods/disabled_pack_mod-1.0.jar.disabled")));
        QVERIFY(!plan.pathsToRemove.contains(QStringLiteral("mods/player_personal.jar")));
    }

    void testStemFallbackCleansPollutedDuplicateModsWithoutIndex()
    {
        QTemporaryDir instDir;
        QVERIFY(instDir.isValid());
        const QString instanceRoot = instDir.path();
        const QString gameRoot = FS::PathCombine(instanceRoot, ".minecraft");

        const QByteArray arsNewBytes("ars-5.14.0-current");
        const QByteArray reviveNewBytes("revive-2.1.3-current");
        const QByteArray stuffNewBytes("stuff-2.1.5a-current");
        const QByteArray playerModBytes("player-personal-mod");

        writeLocalFile(gameRoot, "mods/ars_nouveau-1.21.1-5.13.0.jar", QByteArray("ars-old"));
        writeLocalFile(gameRoot, "mods/ars_nouveau-1.21.1-5.14.0.jar", arsNewBytes);
        writeLocalFile(gameRoot, "mods/PlayerRevive_NEOFORGE_v2.1.2_mc1.21.1.jar", QByteArray("revive-old"));
        writeLocalFile(gameRoot, "mods/PlayerRevive_NEOFORGE_v2.1.3_mc1.21.1.jar", reviveNewBytes);
        writeLocalFile(gameRoot, "mods/create-stuff-additions1.21.1_v2.1.4b.jar", QByteArray("stuff-old"));
        writeLocalFile(gameRoot, "mods/create-stuff-additions_neoforge-1.21.1_v2.1.5a.jar", stuffNewBytes);
        writeLocalFile(gameRoot, "mods/player_personal.jar", playerModBytes);

        // .halo_managed_files.json already lists only 2.0 (simulating an already-polluted update)
        ManagedFilesManifest currentOnly;
        currentOnly.version = QStringLiteral("2.2.0");
        for (const QString& rel : { QStringLiteral("mods/ars_nouveau-1.21.1-5.14.0.jar"),
                                    QStringLiteral("mods/PlayerRevive_NEOFORGE_v2.1.3_mc1.21.1.jar"),
                                    QStringLiteral("mods/create-stuff-additions_neoforge-1.21.1_v2.1.5a.jar") }) {
            ManagedFileRecord rec;
            rec.path = rel;
            const QByteArray raw = readLocalFile(gameRoot, rel);
            rec.size = raw.size();
            rec.crc32 = ZipRangeUtils::computeBytesCrc32(raw);
            currentOnly.files.append(rec);
        }
        QVERIFY(ManagedFilesIndex::save(instanceRoot, currentOnly));

        const QByteArray zipBytes = buildTestZip({
            { ".minecraft/mods/ars_nouveau-1.21.1-5.14.0.jar", arsNewBytes, true },
            { ".minecraft/mods/PlayerRevive_NEOFORGE_v2.1.3_mc1.21.1.jar", reviveNewBytes, true },
            { ".minecraft/mods/create-stuff-additions_neoforge-1.21.1_v2.1.5a.jar", stuffNewBytes, true },
        });
        LocalRangeServer server(zipBytes, true);
        QVERIFY(server.listen(QHostAddress::LocalHost));

        QNetworkAccessManager nam;
        ZipDeltaPlanTask planTask(&nam, QUrl(QString("http://127.0.0.1:%1/pack.zip").arg(server.serverPort())), instanceRoot,
                                 gameRoot, "2.2.0");
        QEventLoop loop;
        connect(&planTask, &Task::finished, &loop, &QEventLoop::quit);
        planTask.start();
        loop.exec();

        QVERIFY2(planTask.wasSuccessful(), qPrintable(planTask.failReason()));
        const ZipDeltaPlan& plan = planTask.plan();
        QVERIFY(plan.entriesToDownload.isEmpty());
        QVERIFY(plan.pathsToRemove.contains(QStringLiteral("mods/ars_nouveau-1.21.1-5.13.0.jar")));
        QVERIFY(plan.pathsToRemove.contains(QStringLiteral("mods/PlayerRevive_NEOFORGE_v2.1.2_mc1.21.1.jar")));
        QVERIFY(plan.pathsToRemove.contains(QStringLiteral("mods/create-stuff-additions1.21.1_v2.1.4b.jar")));
        QVERIFY(!plan.pathsToRemove.contains(QStringLiteral("mods/ars_nouveau-1.21.1-5.14.0.jar")));
        QVERIFY(!plan.pathsToRemove.contains(QStringLiteral("mods/PlayerRevive_NEOFORGE_v2.1.3_mc1.21.1.jar")));
        QVERIFY(!plan.pathsToRemove.contains(QStringLiteral("mods/create-stuff-additions_neoforge-1.21.1_v2.1.5a.jar")));
        QVERIFY(!plan.pathsToRemove.contains(QStringLiteral("mods/player_personal.jar")));
    }
};

QTEST_GUILESS_MAIN(ZipRangeDeltaTest)
#include "ZipRangeDelta_test.moc"
