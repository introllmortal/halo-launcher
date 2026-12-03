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

#include <QString>

#include <functional>

class BaseInstance;
class InstanceList;
class QNetworkAccessManager;
class QObject;

namespace ManagedPackUpdater {

/**
 * Returns true if remoteVersion represents a newer release than currentVersionName / currentVersionId.
 */
bool isVersionNewer(const QString& remoteVersion, const QString& currentVersionName, const QString& currentVersionId);

/**
 * Silently checks unique GitHub-hosted Halo modpack manifests in the background and sets updateAvailable() on outdated instances.
 */
void checkHaloPacksInBackground(InstanceList* instances,
                                QNetworkAccessManager* network,
                                QObject* context,
                                std::function<void(BaseInstance*)> onUpdateChanged = {});

}  // namespace ManagedPackUpdater
