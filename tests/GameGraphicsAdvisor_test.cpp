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

#include <QTest>

#include "minecraft/GameGraphicsAdvisor.h"

class GameGraphicsAdvisorTest : public QObject {
    Q_OBJECT

   private slots:
    void graphicsAdvisorTiersAndPresets()
    {
        using namespace GameGraphicsAdvisor;

        HardwareProfile potato;
        potato.cpuThreads = 4;
        potato.totalRamMiB = 4096;
        potato.isSoftwareGpu = true;
        QCOMPARE(recommendPreset(potato), QualityPreset::MaxFps);

        HardwareProfile igpu;
        igpu.cpuThreads = 8;
        igpu.totalRamMiB = 8192;
        igpu.hasDiscreteGpu = false;
        igpu.vramMiB = 512;
        QCOMPARE(recommendPreset(igpu), QualityPreset::Low);

        HardwareProfile mid;
        mid.cpuThreads = 8;
        mid.totalRamMiB = 16384;
        mid.hasDiscreteGpu = true;
        mid.vramMiB = 4096;
        QCOMPARE(recommendPreset(mid), QualityPreset::Medium);

        HardwareProfile high;
        high.cpuThreads = 12;
        high.totalRamMiB = 16384;
        high.hasDiscreteGpu = true;
        high.vramMiB = 8192;
        QCOMPARE(recommendPreset(high), QualityPreset::High);

        HardwareProfile ultra;
        ultra.cpuThreads = 16;
        ultra.totalRamMiB = 32768;
        ultra.hasDiscreteGpu = true;
        ultra.vramMiB = 12288;
        QCOMPARE(recommendPreset(ultra), QualityPreset::Ultra);

        const PresetValues maxFpsVals = presetValues(QualityPreset::MaxFps, 6);
        QCOMPARE(maxFpsVals.renderDistance, 6);
        QCOMPARE(maxFpsVals.simulationDistance, 5);
        QCOMPARE(maxFpsVals.entityDistancePercent, 50);
        QCOMPARE(maxFpsVals.renderClouds, QStringLiteral("false"));
        QCOMPARE(maxFpsVals.smoothLighting, false);
        QCOMPARE(maxFpsVals.chunkBuilderThreads, 2);

        const PresetValues ultraVals = presetValues(QualityPreset::Ultra, 16);
        QCOMPARE(ultraVals.renderDistance, 24);
        QCOMPARE(ultraVals.simulationDistance, 12);
        QCOMPARE(ultraVals.entityDistancePercent, 200);
        QCOMPARE(ultraVals.graphicsMode, 2);
        QCOMPARE(ultraVals.renderClouds, QStringLiteral("true"));
        QCOMPARE(ultraVals.smoothLighting, true);
        QCOMPARE(ultraVals.chunkBuilderThreads, 5);
    }

    void smartTuningBalancesCpuGpuAndModpackWeight()
    {
        using namespace GameGraphicsAdvisor;

        // Strong CPU + 16 GB RAM on integrated GPU should keep smooth lighting & decent simulation, trimming heavy GPU effects.
        HardwareProfile strongCpuIgpu;
        strongCpuIgpu.cpuThreads = 12;
        strongCpuIgpu.totalRamMiB = 16384;
        strongCpuIgpu.hasDiscreteGpu = false;
        strongCpuIgpu.vramMiB = 1024;

        PackProfile lightPack;
        lightPack.modCount = 25;
        lightPack.hasSodiumOrEmbeddium = true;
        lightPack.displayRefreshHz = 60;

        const auto igpuResult = computeSmartTuning(strongCpuIgpu, lightPack);
        QVERIFY(igpuResult.values.smoothLighting);
        QVERIFY(igpuResult.values.simulationDistance >= 8);
        QCOMPARE(igpuResult.values.leavesQuality, QStringLiteral("FAST"));
        QCOMPARE(igpuResult.values.maxFps, 60);

        // Discrete 8 GB RTX + heavy 280-mod Create pack + active shaders on 144Hz monitor:
        // preserve Fancy visuals for GPU while curbing CPU simulation distance for Create contraptions.
        HardwareProfile rtxPc;
        rtxPc.cpuThreads = 8;
        rtxPc.totalRamMiB = 16384;
        rtxPc.hasDiscreteGpu = true;
        rtxPc.vramMiB = 8192;

        PackProfile heavyShaderPack;
        heavyShaderPack.modCount = 280;
        heavyShaderPack.hasSodiumOrEmbeddium = true;
        heavyShaderPack.hasOptimizationMods = true;
        heavyShaderPack.hasShadersEnabled = true;
        heavyShaderPack.displayRefreshHz = 144;

        const auto heavyResult = computeSmartTuning(rtxPc, heavyShaderPack);
        QVERIFY(heavyResult.values.graphicsMode >= 1);
        QVERIFY(heavyResult.values.simulationDistance <= 8);
        QCOMPARE(heavyResult.values.useEntityCulling, true);
        QVERIFY(heavyResult.values.maxFps >= 144);
        QCOMPARE(heavyResult.values.cpuRenderAheadLimit, 2);

        // Distant Horizons renders distant LODs itself, so vanilla renderDistance should stay bounded <= 12.
        PackProfile dhPack = heavyShaderPack;
        dhPack.hasShadersEnabled = false;
        dhPack.hasDistantHorizons = true;
        const auto dhResult = computeSmartTuning(rtxPc, dhPack);
        QVERIFY(dhResult.values.renderDistance <= 12);

        // Strong modern APU (Radeon 780M + 16 GB RAM) gets better balance than a generic low iGPU.
        HardwareProfile modernApu;
        modernApu.gpuName = QStringLiteral("AMD Radeon 780M Graphics");
        modernApu.cpuThreads = 16;
        modernApu.totalRamMiB = 16384;
        modernApu.hasDiscreteGpu = false;
        modernApu.vramMiB = 2048;
        const auto apuResult = computeSmartTuning(modernApu, lightPack);
        QVERIFY(apuResult.values.simulationDistance >= 10);
        QVERIFY(apuResult.values.renderDistance >= 10);

        // 492-mod mega-pack on RTX 3060 Laptop (5.9 GB VRAM, 15 GB RAM, 16 threads, 120 Hz)
        HardwareProfile laptop3060;
        laptop3060.gpuName = QStringLiteral("NVIDIA GeForce RTX 3060 Laptop GPU");
        laptop3060.cpuThreads = 16;
        laptop3060.totalRamMiB = 15360;
        laptop3060.hasDiscreteGpu = true;
        laptop3060.vramMiB = 6040;
        PackProfile megaPack;
        megaPack.modCount = 492;
        megaPack.hasSodiumOrEmbeddium = true;
        megaPack.hasOptimizationMods = true;
        megaPack.displayRefreshHz = 120;
        const auto megaResult = computeSmartTuning(laptop3060, megaPack);
        QVERIFY(megaResult.values.renderDistance <= 14);
        QVERIFY(megaResult.values.simulationDistance <= 8);
        QVERIFY(megaResult.values.entityDistancePercent <= 100);
        QCOMPARE(megaResult.values.maxFps, 120);
    }
};

QTEST_GUILESS_MAIN(GameGraphicsAdvisorTest)

#include "GameGraphicsAdvisor_test.moc"
