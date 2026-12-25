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
#include "GameGraphicsAdvisor.h"

#include <QCoreApplication>

namespace GameGraphicsAdvisor {

SmartTuningResult computeSmartTuning(const HardwareProfile& hw, const PackProfile& pack)
{
    int cpuScore = 30;
    if (hw.cpuThreads >= 16) {
        cpuScore = 90;
    } else if (hw.cpuThreads >= 12) {
        cpuScore = 80;
    } else if (hw.cpuThreads >= 8) {
        cpuScore = 68;
    } else if (hw.cpuThreads >= 6) {
        cpuScore = 55;
    } else if (hw.cpuThreads >= 4) {
        cpuScore = 40;
    } else {
        cpuScore = 20;
    }

    if (hw.totalRamMiB < 6144) {
        cpuScore -= 18;
    } else if (hw.totalRamMiB < 10240) {
        cpuScore -= 6;
    } else if (hw.totalRamMiB >= 24576) {
        cpuScore += 8;
    } else if (hw.totalRamMiB >= 14336) {
        cpuScore += 4;
    }

    if (pack.modCount >= 450) {
        cpuScore -= 38;
    } else if (pack.modCount >= 350) {
        cpuScore -= 30;
    } else if (pack.modCount >= 240) {
        cpuScore -= 22;
    } else if (pack.modCount >= 140) {
        cpuScore -= 14;
    } else if (pack.modCount >= 60) {
        cpuScore -= 7;
    }
    if (pack.hasOptimizationMods) {
        cpuScore += 7;
    }
    if (pack.hasSodiumOrEmbeddium) {
        cpuScore += 5;
    }
    cpuScore = qBound(5, cpuScore, 100);

    int gpuScore = 25;
    if (hw.isSoftwareGpu) {
        gpuScore = 5;
    } else if (!hw.hasDiscreteGpu) {
        const QString lowerGpu = hw.gpuName.toLower();
        const bool strongApu = lowerGpu.contains(QStringLiteral("780m")) || lowerGpu.contains(QStringLiteral("680m")) ||
                               lowerGpu.contains(QStringLiteral("890m")) || lowerGpu.contains(QStringLiteral("arc")) ||
                               lowerGpu.contains(QStringLiteral("iris xe")) || hw.vramMiB >= 2048;
        if (strongApu && hw.totalRamMiB >= 14336 && hw.cpuThreads >= 8) {
            gpuScore = 46;
        } else {
            gpuScore = (hw.totalRamMiB >= 14336 && hw.cpuThreads >= 8) ? 36 : 24;
        }
    } else if (hw.vramMiB >= 10240) {
        gpuScore = 94;
    } else if (hw.vramMiB >= 7500) {
        gpuScore = 80;
    } else if (hw.vramMiB >= 5500) {
        gpuScore = 68;
    } else if (hw.vramMiB >= 3584) {
        gpuScore = 52;
    } else {
        gpuScore = 36;
    }

    const qint64 pixels = static_cast<qint64>(pack.displayWidth) * static_cast<qint64>(pack.displayHeight);
    if (pixels >= 7000000) {
        gpuScore -= 22;  // ~4K
    } else if (pixels >= 3400000) {
        gpuScore -= 10;  // ~1440p
    }
    if (pack.hasShadersEnabled) {
        gpuScore -= 24;
    }
    if (pack.hasSodiumOrEmbeddium) {
        gpuScore += 6;
    }
    gpuScore = qBound(5, gpuScore, 100);

    const int overallScore = qRound(cpuScore * 0.45 + gpuScore * 0.55);
    QualityPreset closest = QualityPreset::Medium;
    if (overallScore < 28) {
        closest = QualityPreset::MaxFps;
    } else if (overallScore < 46) {
        closest = QualityPreset::Low;
    } else if (overallScore < 64) {
        closest = QualityPreset::Medium;
    } else if (overallScore < 82) {
        closest = QualityPreset::High;
    } else {
        closest = QualityPreset::Ultra;
    }

    PresetValues values = presetValues(closest, hw.cpuThreads);

    if (cpuScore < 32) {
        values.simulationDistance = 5;
        values.entityDistancePercent = 50;
    } else if (cpuScore < 50) {
        values.simulationDistance = 6;
        values.entityDistancePercent = 75;
    } else if (cpuScore < 68) {
        values.simulationDistance = 8;
        values.entityDistancePercent = 100;
    } else if (cpuScore < 84) {
        values.simulationDistance = 10;
        values.entityDistancePercent = 125;
    } else {
        values.simulationDistance = 12;
        values.entityDistancePercent = 150;
    }

    const int baseRender = qRound(6.0 + (gpuScore * 0.55 + cpuScore * 0.45) * 0.14);
    int renderCap = pack.hasDistantHorizons ? 12 : (overallScore >= 82 ? 20 : 18);
    if (pack.modCount >= 450 && hw.totalRamMiB <= 16384) {
        renderCap = qMin(renderCap, 14);
    } else if (pack.modCount >= 350 && hw.totalRamMiB <= 16384) {
        renderCap = qMin(renderCap, 16);
    }
    values.renderDistance = qBound(6, baseRender + (pack.hasSodiumOrEmbeddium ? 1 : 0), renderCap);

    if (pack.modCount >= 450 && hw.totalRamMiB <= 16384) {
        values.simulationDistance = qMin(values.simulationDistance, 8);
        values.entityDistancePercent = qMin(values.entityDistancePercent, 100);
    } else if (pack.modCount >= 180 && hw.totalRamMiB <= 8192) {
        values.entityDistancePercent = qMin(values.entityDistancePercent, 75);
        values.particles = qMax(values.particles, 1);
    }

    if (gpuScore < 30) {
        values.graphicsMode = 0;
        values.renderClouds = QStringLiteral("false");
        values.particles = 2;
        values.entityShadows = false;
        values.leavesQuality = QStringLiteral("FAST");
        values.weatherQuality = QStringLiteral("FAST");
        values.biomeBlendRadius = 1;
        values.mipmapLevels = 2;
    } else if (gpuScore < 48) {
        values.graphicsMode = 0;
        values.renderClouds = QStringLiteral("fast");
        values.particles = 1;
        values.entityShadows = false;
        values.leavesQuality = QStringLiteral("FAST");
        values.weatherQuality = QStringLiteral("FAST");
        values.biomeBlendRadius = 2;
        values.mipmapLevels = 3;
    } else if (gpuScore < 72) {
        values.graphicsMode = 1;
        values.renderClouds = QStringLiteral("fast");
        values.particles = 0;
        values.entityShadows = true;
        values.leavesQuality = QStringLiteral("DEFAULT");
        values.weatherQuality = QStringLiteral("DEFAULT");
        values.biomeBlendRadius = 2;
        values.mipmapLevels = 4;
    } else {
        values.graphicsMode = (gpuScore >= 88 && !pack.hasShadersEnabled) ? 2 : 1;
        values.renderClouds = QStringLiteral("true");
        values.particles = 0;
        values.entityShadows = true;
        values.leavesQuality = QStringLiteral("FANCY");
        values.weatherQuality = QStringLiteral("FANCY");
        values.biomeBlendRadius = 4;
        values.mipmapLevels = 4;
    }

    values.smoothLighting = cpuScore >= 24 && gpuScore >= 18;
    values.useEntityCulling = true;
    values.useFogOcclusion = !pack.hasShadersEnabled && gpuScore < 85;
    values.useBlockFaceCulling = true;
    values.animateOnlyVisibleTextures = true;
    values.chunkBuilderThreads = hw.cpuThreads > 0 ? qBound(1, hw.cpuThreads / 3, 8) : 0;
    values.chunkDeferMode = (cpuScore >= 82 && !pack.hasShadersEnabled) ? QStringLiteral("ONE_FRAME") : QStringLiteral("ALWAYS");
    values.cpuRenderAheadLimit = (cpuScore >= 75 && !(pack.hasShadersEnabled && hw.vramMiB < 10240)) ? 3 : 2;

    const int refreshHz = qBound(60, pack.displayRefreshHz, 260);
    if (refreshHz >= 160) {
        values.maxFps = qMin(260, ((refreshHz + 9) / 10) * 10);
    } else if (refreshHz >= 135) {
        values.maxFps = 144;
    } else if (refreshHz >= 110) {
        values.maxFps = 120;
    } else if (refreshHz >= 70) {
        values.maxFps = 75;
    } else {
        values.maxFps = 60;
    }
    values.vsync = (gpuScore >= 42 && refreshHz <= 165);

    SmartTuningResult tunedResult;
    tunedResult.closestPreset = closest;
    tunedResult.values = values;
    return tunedResult;
}

QString formatTuningSummary(const HardwareProfile&, const PackProfile& pack, const SmartTuningResult& tuned)
{
    const QString mode = tuned.values.graphicsMode == 2
                             ? QCoreApplication::translate("GameOptionsPage", "Fabulous")
                             : (tuned.values.graphicsMode == 1 ? QCoreApplication::translate("GameOptionsPage", "Fancy")
                                                               : QCoreApplication::translate("GameOptionsPage", "Fast"));
    return QCoreApplication::translate("GameOptionsPage", "Render %1 | Sim %2 | %3 | %4 FPS | %5 mods | %6 Hz")
        .arg(tuned.values.renderDistance)
        .arg(tuned.values.simulationDistance)
        .arg(mode)
        .arg(tuned.values.maxFps)
        .arg(pack.modCount)
        .arg(pack.displayRefreshHz);
}

}  // namespace GameGraphicsAdvisor
