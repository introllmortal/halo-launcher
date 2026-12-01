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

#include <QNetworkAccessManager>
#include <QSignalSpy>
#include <QTest>

#include "net/NetJob.h"
#include "tasks/ConcurrentTask.h"
#include "tasks/Task.h"

namespace {
class FailingGenericTask final : public Task {
   public:
    explicit FailingGenericTask(QString errorText) : m_errorText(std::move(errorText)) {}

   protected:
    void executeTask() override { emitFailed(m_errorText); }

   private:
    QString m_errorText;
};

class SucceedingGenericTask final : public Task {
   protected:
    void executeTask() override { emitSucceeded(); }
};

class ProbeNetJob final : public NetJob {
   public:
    using NetJob::isOnline;
    using NetJob::NetJob;
};
}  // namespace

class NetJobNonRequestTest : public QObject {
    Q_OBJECT

   private slots:
    void failingNonNetRequestTaskDoesNotCrashOrRetry()
    {
        QNetworkAccessManager networkManager;
        ProbeNetJob job(QStringLiteral("Mixed Tasks"), &networkManager, 1);
        auto nonNetTask = makeShared<FailingGenericTask>(QStringLiteral("Account refresh failed"));
        job.addTask(nonNetTask);

        QSignalSpy failedSpy(&job, &Task::failed);
        QSignalSpy finishedSpy(&job, &Task::finished);

        job.start();
        QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1, 2000);

        QCOMPARE(failedSpy.count(), 1);
        QCOMPARE(failedSpy.at(0).at(0).toString(), QStringLiteral("Account refresh failed"));
        QVERIFY(job.getFailedActions().isEmpty());
        QVERIFY(job.getFailedFiles().isEmpty());
        QVERIFY(!job.isOnline());
    }

    void concurrentTaskIgnoresNullSubtask()
    {
        ConcurrentTask concurrent(QStringLiteral("Null Guard"), 2);
        concurrent.addTask(nullptr);
        concurrent.addTask(makeShared<SucceedingGenericTask>());

        QSignalSpy succeededSpy(&concurrent, &Task::succeeded);
        QSignalSpy finishedSpy(&concurrent, &Task::finished);

        concurrent.start();
        QTRY_VERIFY_WITH_TIMEOUT(finishedSpy.count() == 1, 2000);

        QCOMPARE(succeededSpy.count(), 1);
    }
};

QTEST_GUILESS_MAIN(NetJobNonRequestTest)
#include "NetJobNonRequest_test.moc"
