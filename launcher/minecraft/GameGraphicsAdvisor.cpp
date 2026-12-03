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
#include <QDirIterator>
#include <QGuiApplication>
#include <QScreen>
#include <QThread>
#include <mutex>

#include "FileSystem.h"
#include "HardwareInfo.h"
#include "diagnostics/GpuSanityChecker.h"
#include "minecraft/MinecraftInstance.h"
#include "minecraft/mod/ShaderConfigManager.h"

namespace GameGraphicsAdvisor {

HardwareProfile detectSystemHardware()
{
    static std::once_flag onceFlag;
    static HardwareProfile cachedHw;
    std::call_once(onceFlag, []() {
        cachedHw.cpuName = HardwareInfo::cpuInfo().trimmed();
        cachedHw.cpuThreads = qMax(1, QThread::idealThreadCount());
        cachedHw.totalRamMiB = HardwareInfo::totalRamMiB();

        const auto adapters = GpuSanityChecker::detectAdapters();
        const GpuAdapterInfo* bestHardware = nullptr;
        for (const auto& adapter : adapters) {
            if (adapter.isSoftware) {
                continue;
            }
            if (!bestHardware) {
                bestHardware = &adapter;
                continue;
            }
            if (adapter.isDiscrete && !bestHardware->isDiscrete) {
                bestHardware = &adapter;
            } else if (adapter.isDiscrete == bestHardware->isDiscrete &&
                       adapter.dedicatedVideoMemory > bestHardware->dedicatedVideoMemory) {
                bestHardware = &adapter;
            }
        }

        if (bestHardware) {
            cachedHw.gpuName = bestHardware->name.trimmed();
            cachedHw.vramMiB = bestHardware->dedicatedVideoMemory / (1024ULL * 1024ULL);
            cachedHw.hasDiscreteGpu = bestHardware->isDiscrete;
            cachedHw.isSoftwareGpu = false;
        } else if (!adapters.empty()) {
            cachedHw.gpuName = adapters.front().name.trimmed();
            cachedHw.vramMiB = adapters.front().dedicatedVideoMemory / (1024ULL * 1024ULL);
            cachedHw.hasDiscreteGpu = false;
            cachedHw.isSoftwareGpu = adapters.front().isSoftware;
        } else {
            const QStringList fallbackGpus = HardwareInfo::gpuInfo();
            cachedHw.gpuName = fallbackGpus.isEmpty() ? QString() : fallbackGpus.first().trimmed();
        }
    });
    return cachedHw;
}

QualityPreset recommendPreset(const HardwareProfile& hw)
{
    if (hw.isSoftwareGpu || hw.totalRamMiB < 6144 || hw.cpuThreads <= 2) {
        return QualityPreset::MaxFps;
    }
    if (!hw.hasDiscreteGpu) {
        if (hw.totalRamMiB >= 14336 && hw.cpuThreads >= 8) {
            return QualityPreset::Medium;
        }
        return QualityPreset::Low;
    }
    if (hw.vramMiB < 3584 || hw.totalRamMiB < 8192) {
        return QualityPreset::Low;
    }
    if (hw.vramMiB >= 10240 && hw.totalRamMiB >= 24576 && hw.cpuThreads >= 12) {
        return QualityPreset::Ultra;
    }
    if (hw.vramMiB >= 6144 && hw.totalRamMiB >= 14336 && hw.cpuThreads >= 8) {
        return QualityPreset::High;
    }
    return QualityPreset::Medium;
}

PresetValues presetValues(QualityPreset preset, int cpuThreads)
{
    PresetValues v;
    const int recommendedThreads = cpuThreads > 0 ? qBound(1, cpuThreads / 3, 8) : 0;

    switch (preset) {
        case QualityPreset::MaxFps:
            v.renderDistance = 6;
            v.simulationDistance = 5;
            v.entityDistancePercent = 50;
            v.graphicsMode = 0;
            v.renderClouds = QStringLiteral("false");
            v.particles = 2;
            v.smoothLighting = false;
            v.entityShadows = false;
            v.biomeBlendRadius = 0;
            v.mipmapLevels = 2;
            v.maxFps = 260;
            v.vsync = false;
            v.leavesQuality = QStringLiteral("FAST");
            v.weatherQuality = QStringLiteral("FAST");
            v.enableVignette = false;
            v.chunkBuilderThreads = recommendedThreads;
            v.chunkDeferMode = QStringLiteral("ALWAYS");
            v.useEntityCulling = true;
            v.useFogOcclusion = true;
            v.useBlockFaceCulling = true;
            v.animateOnlyVisibleTextures = true;
            v.cpuRenderAheadLimit = 2;
            break;
        case QualityPreset::Low:
            v.renderDistance = 8;
            v.simulationDistance = 6;
            v.entityDistancePercent = 75;
            v.graphicsMode = 0;
            v.renderClouds = QStringLiteral("fast");
            v.particles = 1;
            v.smoothLighting = true;
            v.entityShadows = false;
            v.biomeBlendRadius = 1;
            v.mipmapLevels = 3;
            v.maxFps = 120;
            v.vsync = false;
            v.leavesQuality = QStringLiteral("FAST");
            v.weatherQuality = QStringLiteral("FAST");
            v.enableVignette = false;
            v.chunkBuilderThreads = recommendedThreads;
            v.chunkDeferMode = QStringLiteral("ALWAYS");
            v.useEntityCulling = true;
            v.useFogOcclusion = true;
            v.useBlockFaceCulling = true;
            v.animateOnlyVisibleTextures = true;
            v.cpuRenderAheadLimit = 3;
            break;
        case QualityPreset::Medium:
            v.renderDistance = 12;
            v.simulationDistance = 8;
            v.entityDistancePercent = 100;
            v.graphicsMode = 1;
            v.renderClouds = QStringLiteral("fast");
            v.particles = 0;
            v.smoothLighting = true;
            v.entityShadows = true;
            v.biomeBlendRadius = 2;
            v.mipmapLevels = 4;
            v.maxFps = 120;
            v.vsync = true;
            v.leavesQuality = QStringLiteral("DEFAULT");
            v.weatherQuality = QStringLiteral("DEFAULT");
            v.enableVignette = true;
            v.chunkBuilderThreads = recommendedThreads;
            v.chunkDeferMode = QStringLiteral("ONE_FRAME");
            v.useEntityCulling = true;
            v.useFogOcclusion = true;
            v.useBlockFaceCulling = true;
            v.animateOnlyVisibleTextures = true;
            v.cpuRenderAheadLimit = 3;
            break;
        case QualityPreset::High:
            v.renderDistance = 16;
            v.simulationDistance = 10;
            v.entityDistancePercent = 125;
            v.graphicsMode = 1;
            v.renderClouds = QStringLiteral("true");
            v.particles = 0;
            v.smoothLighting = true;
            v.entityShadows = true;
            v.biomeBlendRadius = 3;
            v.mipmapLevels = 4;
            v.maxFps = 165;
            v.vsync = true;
            v.leavesQuality = QStringLiteral("FANCY");
            v.weatherQuality = QStringLiteral("FANCY");
            v.enableVignette = true;
            v.chunkBuilderThreads = recommendedThreads;
            v.chunkDeferMode = QStringLiteral("ONE_FRAME");
            v.useEntityCulling = true;
            v.useFogOcclusion = true;
            v.useBlockFaceCulling = true;
            v.animateOnlyVisibleTextures = true;
            v.cpuRenderAheadLimit = 3;
            break;
        case QualityPreset::Ultra:
            v.renderDistance = 24;
            v.simulationDistance = 12;
            v.entityDistancePercent = 200;
            v.graphicsMode = 2;
            v.renderClouds = QStringLiteral("true");
            v.particles = 0;
            v.smoothLighting = true;
            v.entityShadows = true;
            v.biomeBlendRadius = 5;
            v.mipmapLevels = 4;
            v.maxFps = 260;
            v.vsync = false;
            v.leavesQuality = QStringLiteral("FANCY");
            v.weatherQuality = QStringLiteral("FANCY");
            v.enableVignette = true;
            v.chunkBuilderThreads = recommendedThreads;
            v.chunkDeferMode = QStringLiteral("ZERO_FRAMES");
            v.useEntityCulling = true;
            v.useFogOcclusion = false;
            v.useBlockFaceCulling = true;
            v.animateOnlyVisibleTextures = false;
            v.cpuRenderAheadLimit = 4;
            break;
    }

    return v;
}

QString presetDisplayName(QualityPreset preset)
{
    switch (preset) {
        case QualityPreset::MaxFps:
            return QCoreApplication::translate("GameOptionsPage", "Max FPS");
        case QualityPreset::Low:
            return QCoreApplication::translate("GameOptionsPage", "Low");
        case QualityPreset::Medium:
            return QCoreApplication::translate("GameOptionsPage", "Medium");
        case QualityPreset::High:
            return QCoreApplication::translate("GameOptionsPage", "High");
        case QualityPreset::Ultra:
            return QCoreApplication::translate("GameOptionsPage", "Ultra");
    }
    return QString();
}

QString formatHardwareSummary(const HardwareProfile& hw)
{
    const double ramGb = static_cast<double>(hw.totalRamMiB) / 1024.0;
    const QString gpuText = hw.gpuName.isEmpty() ? QCoreApplication::translate("GameOptionsPage", "Unknown GPU") : hw.gpuName;
    if (hw.vramMiB > 0) {
        const double vramGb = static_cast<double>(hw.vramMiB) / 1024.0;
        return QCoreApplication::translate("GameOptionsPage", "%1 (%2 GB VRAM) • %3 GB RAM • %4 threads")
            .arg(gpuText)
            .arg(vramGb, 0, 'f', 1)
            .arg(ramGb, 0, 'f', 0)
            .arg(hw.cpuThreads);
    }
    return QCoreApplication::translate("GameOptionsPage", "%1 • %2 GB RAM • %3 threads")
        .arg(gpuText)
        .arg(ramGb, 0, 'f', 0)
        .arg(hw.cpuThreads);
}

PackProfile inspectInstance(const MinecraftInstance* instance)
{
    PackProfile profile;

    if (auto* guiApp = qobject_cast<QGuiApplication*>(QCoreApplication::instance())) {
        if (QScreen* screen = guiApp->primaryScreen()) {
            const qreal hz = screen->refreshRate();
            if (hz >= 30.0 && hz <= 500.0) {
                profile.displayRefreshHz = qRound(hz);
            }
            const QSize logicalSize = screen->size();
            const qreal dpr = screen->devicePixelRatio();
            if (logicalSize.isValid() && !logicalSize.isEmpty()) {
                profile.displayWidth = qMax(640, qRound(logicalSize.width() * dpr));
                profile.displayHeight = qMax(480, qRound(logicalSize.height() * dpr));
            }
        }
    }

    if (!instance || instance->gameRoot().isEmpty()) {
        return profile;
    }

    const QString gameRoot = instance->gameRoot();
    const QString modsDir = FS::PathCombine(gameRoot, QStringLiteral("mods"));
    QDirIterator iter(modsDir, { QStringLiteral("*.jar"), QStringLiteral("*.zip") }, QDir::Files);
    while (iter.hasNext()) {
        iter.next();
        const QString fileName = iter.fileName().toLower();
        if (fileName.endsWith(QStringLiteral(".disabled"))) {
            continue;
        }
        ++profile.modCount;
        if (fileName.contains(QStringLiteral("sodium")) || fileName.contains(QStringLiteral("embeddium")) ||
            fileName.contains(QStringLiteral("rubidium"))) {
            profile.hasSodiumOrEmbeddium = true;
        }
        if (fileName.contains(QStringLiteral("immediatelyfast")) || fileName.contains(QStringLiteral("entityculling")) ||
            fileName.contains(QStringLiteral("ferritecore")) || fileName.contains(QStringLiteral("modernfix")) ||
            fileName.contains(QStringLiteral("lithium"))) {
            profile.hasOptimizationMods = true;
        }
        if (fileName.contains(QStringLiteral("distanthorizons")) || fileName.contains(QStringLiteral("distant_horizons"))) {
            profile.hasDistantHorizons = true;
        }
    }

    const auto shaderState = ShaderConfigManager::loadState(gameRoot, modsDir);
    profile.hasShadersEnabled =
        shaderState.shadersEnabled && !shaderState.activePack.isEmpty() &&
        shaderState.activePack.compare(QStringLiteral("OFF"), Qt::CaseInsensitive) != 0;

    return profile;
}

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

    if (pack.modCount >= 240) {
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
        gpuScore = (hw.totalRamMiB >= 14336 && hw.cpuThreads >= 8) ? 36 : 24;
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

    // Decouple CPU-bound knobs from GPU-bound knobs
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
    const int renderCap = pack.hasDistantHorizons ? 24 : (overallScore >= 82 ? 20 : 18);
    values.renderDistance = qBound(6, baseRender + (pack.hasSodiumOrEmbeddium ? 1 : 0), renderCap);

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
    values.cpuRenderAheadLimit = cpuScore >= 75 ? 3 : 2;

    // Match refresh rate cleanly without capping competitive low-end to 60 if GPU can exceed it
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

}  // namespace GameGraphicsAdvisor
