// SPDX-License-Identifier: GPL-3.0-only

#include <QDir>
#include <QFile>
#include <QTemporaryDir>
#include <QTest>

#include "diagnostics/CrashAnalyzer.h"
#include "diagnostics/CrashEvidenceCollector.h"
#include "logs/AnonymizeLog.h"

class CrashAnalyzerTest : public QObject {
    Q_OBJECT

   private slots:
    void testOutOfMemory()
    {
        const QStringList logs = {
            "java.lang.OutOfMemoryError: Java heap space",
            "\tat java.base/java.util.Arrays.copyOf(Arrays.java:3512)",
        };
        const auto res = CrashAnalyzer::analyze(nullptr, logs, {}, 1);
        QCOMPARE(res.category, CrashCategory::OutOfMemory);
        QCOMPARE(res.fixAction, RecommendedFix::IncreaseRam);
        QVERIFY(res.suggestedRamMb >= 8192);
    }

    void testCorruptedConfig()
    {
        const QStringList logs = {
            "com.electronwill.nightconfig.core.io.ParsingException: Not enough data available in create-client.toml",
        };
        const auto res = CrashAnalyzer::analyze(nullptr, logs, {}, 1);
        QCOMPARE(res.category, CrashCategory::CorruptedConfig);
        QVERIFY(res.technicalDetails.contains("create-client.toml"));
    }

    void testModConflictFromMixin()
    {
        const QStringList logs = {
            "org.spongepowered.asm.mixin.transformer.throwables.MixinTransformerError: An unexpected critical error was encountered",
            "Caused by: org.spongepowered.asm.mixin.injection.throwables.InjectionError: Critical injection failure: Callback handler onHandler in create_addon.mixins.json:ExampleMixin failed",
        };
        const auto res = CrashAnalyzer::analyze(nullptr, logs, {}, 1);
        QCOMPARE(res.category, CrashCategory::ModConflict);
        QVERIFY(!res.offendingModName.isEmpty());
    }

    void testGraphicsDriverGlfw()
    {
        const QStringList logs = {
            "GLFW error 65542: WGL: The driver does not appear to support OpenGL",
        };
        const auto res = CrashAnalyzer::analyze(nullptr, logs, {}, -1);
        QCOMPARE(res.category, CrashCategory::GraphicsDriver);
    }

    void testFallbackDeepestCausedBy()
    {
        const QStringList logs = {
            "java.lang.RuntimeException: Outer error",
            "Caused by: java.lang.IllegalStateException: Innermost root cause",
        };
        const auto res = CrashAnalyzer::analyze(nullptr, logs, {}, 1);
        QCOMPARE(res.category, CrashCategory::Unknown);
        QCOMPARE(res.fixAction, RecommendedFix::UploadLog);
        QVERIFY(res.technicalDetails.contains("Innermost root cause"));
    }

    void testJavaVersionMismatch()
    {
        const QStringList logs21 = {
            "java.lang.UnsupportedClassVersionError: net/example/Mod has been compiled by a more recent version of the Java Runtime (class file version 65.0), this version of the Java Runtime only recognizes class file versions up to 61.0",
        };
        const auto res21 = CrashAnalyzer::analyze(nullptr, logs21, {}, 1);
        QCOMPARE(res21.category, CrashCategory::JavaVersion);
        QCOMPARE(res21.fixAction, RecommendedFix::SwitchJava);
        QCOMPARE(res21.requiredJavaVersion, QStringLiteral("21"));

        const QStringList logs17 = {
            "Caused by: java.lang.UnsupportedClassVersionError: com/foo/Bar has been compiled by a more recent version of the Java Runtime (class file version 61.0)",
        };
        const auto res17 = CrashAnalyzer::analyze(nullptr, logs17, {}, 1);
        QCOMPARE(res17.category, CrashCategory::JavaVersion);
        QCOMPARE(res17.requiredJavaVersion, QStringLiteral("17"));

        // Capture group 2: "class file version <N>.0 ... compiled by a more recent version of the Java Runtime"
        const QStringList logsGroup2 = {
            "java.lang.UnsupportedClassVersionError: class file version 61.0 cannot load class compiled by a more recent version of the Java Runtime",
        };
        const auto resGroup2 = CrashAnalyzer::analyze(nullptr, logsGroup2, {}, 1);
        QCOMPARE(resGroup2.category, CrashCategory::JavaVersion);
        QCOMPARE(resGroup2.requiredJavaVersion, QStringLiteral("17"));

        const QStringList logsFallback = {
            "java.lang.UnsupportedClassVersionError: incompatible class format",
        };
        const auto resFallback = CrashAnalyzer::analyze(nullptr, logsFallback, {}, 1);
        QCOMPARE(resFallback.category, CrashCategory::JavaVersion);
        QCOMPARE(resFallback.requiredJavaVersion, QStringLiteral("21"));
    }

    void testSourceAndWhyPopulatedAcrossCategories()
    {
        const auto oom = CrashAnalyzer::analyze(nullptr, { "java.lang.OutOfMemoryError: Java heap space" }, {}, 1);
        QVERIFY(!oom.sourceSummary.isEmpty());
        QVERIFY(!oom.whySummary.isEmpty());

        const auto cfg = CrashAnalyzer::analyze(
            nullptr, { "com.electronwill.nightconfig.core.io.ParsingException: Not enough data available in sodium-options.toml" }, {}, 1);
        QVERIFY(cfg.sourceSummary.contains(QStringLiteral("sodium-options.toml")));
        QVERIFY(!cfg.whySummary.isEmpty());

        const auto mixin = CrashAnalyzer::analyze(
            nullptr,
            { "Caused by: org.spongepowered.asm.mixin.injection.throwables.InjectionError: Critical injection failure: Callback handler "
              "onTick in example_mod.mixins.json:TickMixin failed" },
            {}, 1);
        QCOMPARE(mixin.category, CrashCategory::ModConflict);
        QVERIFY(mixin.sourceSummary.contains(QStringLiteral("example_mod")));
        QVERIFY(mixin.whySummary.contains(QStringLiteral("Mixin")));

        const auto dep = CrashAnalyzer::analyze(
            nullptr,
            { "Unsupported installed optional dependencies:\nMod ID: 'jei', Requested by: 'ftbxmodcompat', Expected range: '[19.0,)', "
              "Actual version: '18.2'" },
            {}, 1);
        QCOMPARE(dep.category, CrashCategory::MissingDependency);
        QVERIFY(dep.sourceSummary.contains(QStringLiteral("ftbxmodcompat")));
        QVERIFY(dep.sourceSummary.contains(QStringLiteral("jei")));
        QVERIFY(!dep.whySummary.isEmpty());

        const auto noSuchMethod = CrashAnalyzer::analyze(
            nullptr,
            { "java.lang.NoSuchMethodError: 'void net.minecraft.world.level.Level.foo()'",
              "Caused by: java.lang.NoSuchMethodError: 'void net.minecraft.world.level.Level.foo()'" },
            {}, 1);
        QCOMPARE(noSuchMethod.category, CrashCategory::Unknown);
        QVERIFY(!noSuchMethod.sourceSummary.isEmpty());
        QVERIFY(noSuchMethod.whySummary.contains(QStringLiteral("method or class")));

        const auto dup = CrashAnalyzer::analyze(nullptr, { "Duplicate mod id 'create'" }, {}, 1);
        QCOMPARE(dup.category, CrashCategory::DuplicateMods);
        QVERIFY(dup.sourceSummary.contains(QStringLiteral("create")));
        QVERIFY(!dup.whySummary.isEmpty());

        const auto modLoad = CrashAnalyzer::analyze(nullptr, { "ModLoadingException: Mod 'flywheel' failed to load" }, {}, 1);
        QCOMPARE(modLoad.category, CrashCategory::ModConflict);
        QVERIFY(modLoad.sourceSummary.contains(QStringLiteral("flywheel")));
        QVERIFY(modLoad.whySummary.contains(QStringLiteral("ModLoadingException")));

        const auto shader = CrashAnalyzer::analyze(nullptr, { "Failed to compile fragment shader: gbuffers_terrain.fsh" }, {}, 1);
        QCOMPARE(shader.category, CrashCategory::GraphicsDriver);
        QVERIFY(!shader.sourceSummary.isEmpty());
        QVERIFY(!shader.whySummary.isEmpty());

        const auto ticking = CrashAnalyzer::analyze(
            nullptr, {}, QStringLiteral("---- Minecraft Crash Report ----\nDescription: Ticking entity\n"), 1);
        QCOMPARE(ticking.category, CrashCategory::WorldTickError);
        QVERIFY(ticking.sourceSummary.contains(QStringLiteral("Ticking entity")));
        QVERIFY(ticking.whySummary.contains(QStringLiteral("Ticking entity")));
    }

    void testNativeStackOverrunIsNotOutOfMemory()
    {
        const auto genericCrash = CrashAnalyzer::analyze(nullptr, { "Process crashed with exitcode -1073740791" }, {}, -1073740791);
        QVERIFY(genericCrash.category != CrashCategory::OutOfMemory);
        QCOMPARE(genericCrash.category, CrashCategory::Unknown);
        QVERIFY(genericCrash.title.contains(QStringLiteral("0xC0000409")));
        QVERIFY(!genericCrash.whySummary.isEmpty());

        const QStringList driverCrashLog = {
            "# Problematic frame:",
            "# C  [nvoglv64.dll+0x12345]",
        };
        const auto gpuCrash = CrashAnalyzer::analyze(nullptr, driverCrashLog, {}, -1073740791);
        QCOMPARE(gpuCrash.category, CrashCategory::GraphicsDriver);

        const auto linuxOom = CrashAnalyzer::analyze(nullptr, { "Process crashed with exitcode 137" }, {}, 137);
        QCOMPARE(linuxOom.category, CrashCategory::OutOfMemory);
    }

    void testHsErrDriversOverlaysAndAudio()
    {
        const auto arcRes = CrashAnalyzer::analyze(
            nullptr, {}, QStringLiteral("# A fatal error has been detected\n# Problematic frame:\n# C  [igxelpicd64.dll+0x4a210]\n"), -1073741819);
        QCOMPARE(arcRes.category, CrashCategory::GraphicsDriver);
        QVERIFY(arcRes.technicalDetails.contains(QStringLiteral("igxelpicd64.dll")));

        const auto amdRes = CrashAnalyzer::analyze(
            nullptr, {}, QStringLiteral("# Problematic frame:\n# C  [amdxx64.dll+0x8820]\n"), -1073741819);
        QCOMPARE(amdRes.category, CrashCategory::GraphicsDriver);
        QVERIFY(amdRes.technicalDetails.contains(QStringLiteral("amdxx64.dll")));

        const auto rtssRes = CrashAnalyzer::analyze(
            nullptr, { "EXCEPTION_ACCESS_VIOLATION at RTSSHooks64.dll+0x120" }, {}, -1073741819);
        QCOMPARE(rtssRes.category, CrashCategory::GraphicsDriver);
        QCOMPARE(rtssRes.fixAction, RecommendedFix::None);
        QVERIFY(rtssRes.sourceSummary.contains(QStringLiteral("RivaTuner")));

        const auto discordRes = CrashAnalyzer::analyze(
            nullptr, { "# Problematic frame:\n# C  [DiscordHook64.dll+0x900]" }, {}, -1073741819);
        QCOMPARE(discordRes.category, CrashCategory::GraphicsDriver);
        QVERIFY(discordRes.sourceSummary.contains(QStringLiteral("Discord")));

        const auto audioRes = CrashAnalyzer::analyze(
            nullptr, { "# Problematic frame:\n# C  [OpenAL64.dll+0x3310]" }, {}, -1073741819);
        QCOMPARE(audioRes.category, CrashCategory::GraphicsDriver);
        QVERIFY(audioRes.sourceSummary.contains(QStringLiteral("openal64.dll"), Qt::CaseInsensitive));
    }

    void testTwoPassCrashZonePriorityAndConfidence()
    {
        QStringList earlyShaderNoise;
        earlyShaderNoise.append(QStringLiteral("[00:00:01] [INFO] Shader compilation failed: optional preview skipped"));
        for (int i = 0; i < 450; ++i) {
            earlyShaderNoise.append(QStringLiteral("[00:01:00] [INFO] Loading normal game tick line %1").arg(i));
        }

        CrashEvidence evidence;
        evidence.consoleLines = earlyShaderNoise;
        evidence.consoleLog = earlyShaderNoise.join(QLatin1Char('\n'));
        evidence.crashReport = QStringLiteral(
            "---- Minecraft Crash Report ----\n"
            "Description: Mod loading error has occurred\n"
            "ModLoadingException: Mod 'create' failed to load\n");
        evidence.crashReportPath = QStringLiteral("crash-2026-12-07.txt");

        const auto highConf = CrashAnalyzer::analyze(nullptr, evidence, 1);
        QCOMPARE(highConf.category, CrashCategory::ModConflict);
        QCOMPARE(highConf.confidence, DiagnosisConfidence::High);
        QCOMPARE(highConf.offendingModName, QStringLiteral("create"));

        CrashEvidence pass2Only;
        pass2Only.consoleLog = earlyShaderNoise.join(QLatin1Char('\n'));
        pass2Only.consoleLines = earlyShaderNoise;
        const auto medConf = CrashAnalyzer::analyze(nullptr, pass2Only, 1);
        QCOMPARE(medConf.category, CrashCategory::GraphicsDriver);
        QCOMPARE(medConf.confidence, DiagnosisConfidence::Medium);
    }

    void testNativeOomDoesNotSuggestHigherRam()
    {
        const auto nativeOom = CrashAnalyzer::analyze(
            nullptr, { "# There is insufficient memory for the Java Runtime Environment to continue.\nNative memory allocation (mmap) failed" }, {}, 1);
        QCOMPARE(nativeOom.category, CrashCategory::OutOfMemory);
        QCOMPARE(nativeOom.fixAction, RecommendedFix::None);
        QCOMPARE(nativeOom.suggestedRamMb, 0);
    }

    void testSystemArchiveDiskAndWorldTickDetectors()
    {
        const auto zipRes = CrashAnalyzer::analyze(
            nullptr, { "java.util.zip.ZipException: Invalid CEN header (bad signature) opening create-broken-1.0.jar" }, {}, 1);
        QCOMPARE(zipRes.category, CrashCategory::CorruptedArchive);
        QVERIFY(zipRes.offendingModName.contains(QStringLiteral("create-broken-1.0.jar")));

        const auto diskRes = CrashAnalyzer::analyze(
            nullptr, { "java.io.IOException: No space left on device" }, {}, 1);
        QCOMPARE(diskRes.category, CrashCategory::FileSystemError);

        const auto accessRes = CrashAnalyzer::analyze(
            nullptr, { "java.nio.file.AccessDeniedException: C:\\Games\\mods\\locked.jar" }, {}, 1);
        QCOMPARE(accessRes.category, CrashCategory::FileSystemError);
        QVERIFY(accessRes.sourceSummary.contains(QStringLiteral("locked.jar")));

        const QString tickReport = QStringLiteral(
            "---- Minecraft Crash Report ----\n"
            "Description: Ticking entity\n\n"
            "-- Entity being ticked --\n"
            "\tEntity Type: create:contraption\n"
            "\tExact location: 124.50, 68.00, -312.25\n"
            "\tDimension: minecraft:overworld\n");
        const auto tickRes = CrashAnalyzer::analyze(nullptr, {}, tickReport, -1);
        QCOMPARE(tickRes.category, CrashCategory::WorldTickError);
        QVERIFY(tickRes.sourceSummary.contains(QStringLiteral("create:contraption")));
        QVERIFY(tickRes.sourceSummary.contains(QStringLiteral("124.50, 68.00, -312.25")));
        QVERIFY(tickRes.technicalDetails.contains(QStringLiteral("minecraft:overworld")));
    }

    void testNeoForgeIssueStackExclusionsDuplicatesAndMixinTargets()
    {
        const QString neoIssue = QStringLiteral(
            "Loading errors encountered:\n"
            "Mod File: mods/myaddon-1.21.1.jar\n"
            "Mod ID: 'myaddon'\n"
            "Failure message: Mod myaddon requires fabricloader 0.16.0 or above\n");
        const auto neoRes = CrashAnalyzer::analyze(nullptr, { neoIssue }, {}, 1);
        QCOMPARE(neoRes.category, CrashCategory::MissingDependency);
        QVERIFY(neoRes.title.contains(QStringLiteral("Loader")) || neoRes.whySummary.contains(QStringLiteral("fabricloader")));

        const QString stackWithLibs = QStringLiteral(
            "Exception in thread \"Render thread\" java.lang.NullPointerException\n"
            "\tat it.unimi.dsi.fastutil.objects.Object2ObjectOpenHashMap.get(Object2ObjectOpenHashMap.java:10)\n"
            "\tat io.github.llamalad7.mixinextras.injector.wrapoperation.WrapOperation.call(WrapOperation.java:20)\n"
            "\tat com.google.common.collect.ImmutableList.of(ImmutableList.java:30)\n"
            "\tat com.simibubi.create.Create.onInit(Create.java:42) ~[create-6.0.jar%23100!/:?]\n");
        const auto stackRes = CrashAnalyzer::analyze(nullptr, { stackWithLibs }, {}, 1);
        QCOMPARE(stackRes.category, CrashCategory::ModConflict);
        QCOMPARE(stackRes.offendingModName, QStringLiteral("create-6.0.jar"));

        const auto multiDup = CrashAnalyzer::analyze(
            nullptr, { "Duplicate mod id 'create'\nDuplicate mod id 'flywheel'" }, {}, 1);
        QCOMPARE(multiDup.category, CrashCategory::DuplicateMods);
        QCOMPARE(multiDup.relatedModNames.size(), 2);

        const auto dualMixin = CrashAnalyzer::analyze(
            nullptr, { "Critical injection failure: Callback handler onRender in optifix.mixins.json:HudMixin failed targeting net.sodium.client.SodiumWorldRenderer" }, {}, 1);
        QCOMPARE(dualMixin.category, CrashCategory::ModConflict);
        QVERIFY(!dualMixin.relatedModNames.isEmpty());
        QVERIFY(dualMixin.sourceSummary.contains(QStringLiteral("SodiumWorldRenderer")));
    }

    void testEvidenceCollectorAndAnonymize()
    {
        QTemporaryDir dir;
        QVERIFY(dir.isValid());
        const QString hsPath = QDir(dir.path()).filePath(QStringLiteral("hs_err_pid4242.log"));
        QFile hsFile(hsPath);
        QVERIFY(hsFile.open(QIODevice::WriteOnly | QIODevice::Text));
        hsFile.write("# Problematic frame:\n# C  [igxelpicd64.dll+0x10]\n");
        hsFile.close();

        const CrashEvidence ev = CrashEvidenceCollector::collectFromLogFile(nullptr, hsPath, QString());
        QCOMPARE(ev.hsErrPath, hsPath);
        QVERIFY(ev.hsErrReport.contains(QStringLiteral("igxelpicd64.dll")));

        QString reportPathText = QStringLiteral("Path: C:\\Users\\SecretPlayer\\AppData\\Roaming\\HaloLauncher\\mods\\test.jar");
        anonymizeLog(reportPathText);
        QVERIFY(!reportPathText.contains(QStringLiteral("SecretPlayer")));

        QString bareAndEnv = QStringLiteral("C:\\Users\\BareUser\nUSERNAME=BareUser\nCOMPUTERNAME=MYPC");
        anonymizeLog(bareAndEnv);
        QVERIFY(!bareAndEnv.contains(QStringLiteral("BareUser")));
        QVERIFY(!bareAndEnv.contains(QStringLiteral("MYPC")));
    }

    void testAuditRegressions()
    {
        const auto dupLine = CrashAnalyzer::analyze(nullptr, { "Duplicate mods found: create, flywheel" }, {}, 1);
        QCOMPARE(dupLine.category, CrashCategory::DuplicateMods);
        QVERIFY(dupLine.offendingModName.contains(QStringLiteral("create")));

        const QString nonGpuHsErr = QStringLiteral(
            "# Problematic frame:\n# V  [jvm.dll+0x12345]\n\nDynamic libraries:\n0x7ff00 nvoglv64.dll\n");
        const auto jvmCrash = CrashAnalyzer::analyze(nullptr, {}, nonGpuHsErr, -1073741819);
        QVERIFY(jvmCrash.category != CrashCategory::GraphicsDriver);

        const auto winCfg = CrashAnalyzer::analyze(
            nullptr, { "ParsingException: bad syntax in C:\\Games\\My Pack\\config\\create-client.toml" }, {}, 1);
        QCOMPARE(winCfg.category, CrashCategory::CorruptedConfig);
        QVERIFY(winCfg.sourceSummary.contains(QStringLiteral("create-client.toml")));

        const auto mandDep = CrashAnalyzer::analyze(
            nullptr,
            { "Missing or unsupported mandatory dependencies:\nMod ID: 'jei', Requested by: 'ftbxmodcompat', Expected range: '[19.0,)', Actual version: '18.2'" },
            {}, 1);
        QCOMPARE(mandDep.category, CrashCategory::MissingDependency);
        QVERIFY(mandDep.sourceSummary.contains(QStringLiteral("[19.0,)")));

        const auto accessDenied = CrashAnalyzer::analyze(
            nullptr, { "java.nio.file.AccessDeniedException: C:\\Games\\mods\\locked.jar: Access is denied" }, {}, 1);
        QCOMPARE(accessDenied.category, CrashCategory::FileSystemError);
        QVERIFY(!accessDenied.sourceSummary.contains(QStringLiteral("Access is denied")));
        QVERIFY(accessDenied.sourceSummary.contains(QStringLiteral("locked.jar")));
    }
};

QTEST_GUILESS_MAIN(CrashAnalyzerTest)
#include "CrashAnalyzer_test.moc"
