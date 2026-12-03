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
#include "ManagedPackUpdateChecker.h"

#include <QHash>
#include <QList>
#include <QNetworkAccessManager>
#include <QPointer>
#include <QUrl>

#include "BaseInstance.h"
#include "InstanceList.h"
#include "Version.h"
#include "net/ApiDownload.h"
#include "net/NetJob.h"
#include "settings/SettingsObject.h"
#include "ui/pages/instance/ManagedPackManifest.h"

namespace ManagedPackUpdater {

bool isVersionNewer(const QString& remoteVersion, const QString& currentVersionName, const QString& currentVersionId)
{
    const QString cleanedRemote = remoteVersion.trimmed();
    if (cleanedRemote.isEmpty()) {
        return false;
    }

    const QString candidateCurrent = !currentVersionName.trimmed().isEmpty() ? currentVersionName.trimmed() : currentVersionId.trimmed();
    if (candidateCurrent.isEmpty()) {
        return false;
    }

    auto stripPrefix = [](const QString& raw) {
        if (raw.startsWith(QLatin1Char('v'), Qt::CaseInsensitive) && raw.size() > 1 && raw.at(1).isDigit()) {
            return raw.mid(1);
        }
        return raw;
    };

    const QString normRemote = stripPrefix(cleanedRemote);
    const QString normCurrent = stripPrefix(candidateCurrent);
    if (normRemote == normCurrent) {
        return false;
    }

    return Version(normRemote) > Version(normCurrent);
}

void checkHaloPacksInBackground(InstanceList* instances,
                                QNetworkAccessManager* network,
                                QObject* context,
                                std::function<void(BaseInstance*)> onUpdateChanged)
{
    if (!instances || !network || !context) {
        return;
    }

    QHash<QString, QList<QPointer<BaseInstance>>> groupedTargets;
    for (int idx = 0; idx < instances->count(); ++idx) {
        BaseInstance* inst = instances->at(idx);
        if (!inst || !inst->isManagedPack()) {
            continue;
        }
        if (inst->getManagedPackType() != QLatin1String("github")) {
            continue;
        }
        const QString manifestUrl = inst->settings()->get(QStringLiteral("ManagedPackURL")).toString().trimmed();
        if (manifestUrl.isEmpty() || !QUrl(manifestUrl).isValid()) {
            continue;
        }
        groupedTargets[manifestUrl].append(QPointer<BaseInstance>(inst));
    }

    for (auto iter = groupedTargets.cbegin(); iter != groupedTargets.cend(); ++iter) {
        const QUrl url(iter.key());
        const QList<QPointer<BaseInstance>> targetInstances = iter.value();

        auto netJob = makeShared<NetJob>(QStringLiteral("HaloPack::BackgroundCheck"), network);
        netJob->setAskRetry(false);
        auto [action, responseBytes] = Net::ApiDownload::makeByteArray(url);
        netJob->addNetAction(action);

        QObject::connect(netJob.get(), &Task::finished, context, [netJob, responseBytes, targetInstances, onUpdateChanged]() {
            if (!netJob->wasSuccessful() || !responseBytes || responseBytes->isEmpty()) {
                return;
            }
            const QVector<HaloPackVersion> versions = ManagedPackUpdater::parseHaloPackVersions(*responseBytes);
            if (versions.isEmpty()) {
                return;
            }
            const QString latestVersion = versions.constFirst().version;
            for (const QPointer<BaseInstance>& instGuard : targetInstances) {
                if (!instGuard) {
                    continue;
                }
                const bool newerAvailable =
                    isVersionNewer(latestVersion, instGuard->getManagedPackVersionName(), instGuard->getManagedPackVersionID());
                const bool previousState = instGuard->hasUpdateAvailable();
                if (previousState != newerAvailable) {
                    instGuard->setUpdateAvailable(newerAvailable);
                    if (onUpdateChanged) {
                        onUpdateChanged(instGuard.data());
                    }
                }
            }
        },
        Qt::SingleShotConnection);
        netJob->start();
    }
}

}  // namespace ManagedPackUpdater
