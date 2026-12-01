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

#include <QList>
#include <QString>

#include "updater/prismupdater/GitHubRelease.h"

namespace HaloUpdater {

struct ArtifactTarget {
    QString buildArtifact;
    QString cpuArchitecture;
    bool isPortable = false;
    bool isAppimage = false;
};

/// Filters GitHub Release assets matching the canonical launcher target configuration.
QList<GitHubReleaseAsset> validReleaseArtifacts(const GitHubRelease& release, const ArtifactTarget& target);

/// Finds a per-asset .sha256 sidecar or SHA256SUMS.txt asset for the target artifact.
GitHubReleaseAsset findChecksumAsset(const GitHubRelease& release, const GitHubReleaseAsset& targetAsset);

/// Extracts the expected 64-hex lowercase SHA-256 digest for assetName from a checksum payload.
QString parseExpectedSha256(const QByteArray& checksumContent, const QString& assetName);

/// Verifies filePath contents match expectedHex (SHA-256), optionally returning the computed hex digest.
bool verifyFileSha256(const QString& filePath, const QString& expectedHex, QString* outActualHex = nullptr);

}  // namespace HaloUpdater
