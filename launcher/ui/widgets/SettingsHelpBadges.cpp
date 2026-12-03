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
#include "SettingsHelpBadges.h"

#include <QCoreApplication>
#include <QWidget>

#include "ui/widgets/HelpBadge.h"

namespace SettingsHelpBadges {

namespace {
QString helpTr(const char* sourceText)
{
    return QCoreApplication::translate("HelpTooltip", sourceText);
}

void attachNamed(QWidget* root, const char* objectName, const char* helpText)
{
    if (!root || !objectName || !helpText) {
        return;
    }
    if (auto* target = root->findChild<QWidget*>(QLatin1String(objectName))) {
        HelpBadge::attachTo(target, helpTr(helpText));
    }
}

void attachInGroup(QWidget* root, const char* groupName, const char* objectName, const char* helpText)
{
    if (!root || !objectName || !helpText) {
        return;
    }
    QWidget* scope = root;
    if (groupName) {
        if (auto* group = root->findChild<QWidget*>(QLatin1String(groupName))) {
            scope = group;
        }
    }
    attachNamed(scope, objectName, helpText);
}
}  // namespace

void applyToLauncherPage(QWidget* page)
{
    attachNamed(page, "labelJavaDir",
                "Folder where Halo Launcher stores Java builds downloaded automatically.\n"
                "Do NOT point this to your existing system Java folder.");
    attachNamed(page, "downloadsDirWatchRecursiveCheckBox",
                "Also scans subfolders inside your browser Downloads folder when picking up CurseForge mods "
                "that require manual browser download.");
    attachNamed(page, "downloadsDirMoveCheckBox",
                "Moves manually downloaded mod files from Downloads into the pack instead of leaving a copy.");
    attachNamed(page, "metadataEnableBtn",
                "Saves Modrinth/CurseForge version tracking files (.pw.toml) next to mods. "
                "Keep enabled if you want one-click mod updates and dependency checks.");
    attachNamed(page, "dependenciesEnableBtn",
                "Automatically downloads library mods (like Architectury or Cloth Config) required by newly installed mods.");
    attachNamed(page, "numberOfConcurrentTasksLabel",
                "How many high-level background jobs (checking updates, hashing, installing packs) can run at once.");
    attachNamed(page, "numberOfConcurrentDownloadsLabel",
                "How many files can download simultaneously. Lower this to 3-4 if a server resets connections (HTTP 429).");
    attachNamed(page, "timeoutSecondsLabel",
                "How long the launcher waits for a stalled server reply before retrying.");
    attachNamed(page, "discordRpcCheckBox",
                "Shows the modpack and server you are currently playing in your Discord profile status. "
                "Works automatically when Discord is running.");
}

void applyToJavaSettings(QWidget* widget)
{
    attachNamed(widget, "labelMinMem",
                "Initial RAM allocated when Minecraft starts (-Xms).\n"
                "512-1024 MiB is usually ideal; setting this equal to Max RAM can smooth pauses on heavy packs.");
    attachNamed(widget, "labelMaxMem",
                "Maximum RAM Minecraft may use (-Xmx).\n"
                "Recommended: 4096-6144 MiB for typical modpacks. Leaving at least 4 GiB free for Windows prevents system freezes.");
    attachInGroup(widget,
                  "memoryGroupBox",
                  "label_11",
                  "Legacy Permanent Generation limit used only by ancient Java 7 (Minecraft 1.7 and older). Safe to ignore on Java 8+.");
    attachNamed(widget, "skipCompatibilityCheckBox",
                "Skips the warning when an instance launches with an untested Java version. Only enable if you know the pack works.");
    attachNamed(widget, "autodetectJavaCheckBox",
                "Automatically picks a compatible Java version for each Minecraft version instead of always using one fixed path.");
    attachNamed(widget, "autodownloadJavaCheckBox",
                "Downloads missing Mojang/Temurin Java runtimes automatically when a modpack needs a different Java version.");
    attachNamed(widget, "optimizedArgsCheckBox",
                "Applies tuned JVM performance flags chosen by the launcher for lower frame stutters.");
    attachNamed(widget, "g1gcPresetRadioButton",
                "Balanced default garbage collector for Java 8-21. Reliable frame pacing for almost all modpacks.");
    attachNamed(widget, "shenandoahPresetRadioButton",
                "Low-pause garbage collector supported by Temurin/Adoptium Java. Reduces GC lag spikes on large modpacks.");
    attachNamed(widget, "zgcPresetRadioButton",
                "Ultra-low latency collector (best on Java 21+ with generational ZGC) when you have plenty of spare RAM.");
    attachNamed(widget, "customArgsLabel",
                "Extra JVM flags appended at launch. Leave empty unless a modpack author or shader guide specifically asks for them.");
}

void applyToJavaPage(QWidget* page)
{
    attachNamed(page, "btnEnforceGpu",
                "Writes Windows High-Performance GPU preference (GpuPreference=2) for javaw.exe/java.exe so laptops "
                "use your dedicated NVIDIA/AMD GPU instead of slow integrated graphics.");
}

void applyToMinecraftSettings(QWidget* widget)
{
    attachInGroup(widget,
                  "elyGroupBox",
                  "label_5",
                  "Applies authlib-injector so custom skins, capes, and multiplayer authentication work with Ely.by or offline profiles.");
    attachNamed(widget, "enableCrashAssistantCheck",
                "Opens a guided diagnostic report if Minecraft crashes, highlighting conflicting mods or Java issues.");
    attachInGroup(widget,
                  "globalDataPacksGroupBox",
                  "label_4",
                  "Shares a single datapacks folder across every singleplayer world in this instance (requires a global datapack mod).");
    attachNamed(widget, "onlineFixes",
                "Patches legacy skin and authentication URLs for very old Minecraft versions (beta / 1.5 and earlier).");
    attachNamed(widget, "useNativeGLFWCheck",
                "Uses your system's GLFW window/input library instead of the bundled one. Useful mainly on Linux or custom setups.");
    attachNamed(widget, "useNativeOpenALCheck",
                "Uses your system's OpenAL audio library if game sound fails or crackles with the bundled driver.");
}

void applyToCustomCommands(QWidget* widget)
{
    attachNamed(widget, "labelPreLaunchCmd",
                "Shell command executed right BEFORE Minecraft starts (e.g. syncing files or starting a helper script).");
    attachNamed(widget, "labelWrapperCmd",
                "Prefix command that wraps the Java launch command (for tools like gamemoderun or mangohud).");
    attachNamed(widget, "labelPostExitCmd",
                "Shell command executed AFTER Minecraft closes.");
}

void applyToAPIPage(QWidget* page)
{
    attachNamed(page, "autoServersCheckBox",
                "Automatically tests mirror servers and chooses the fastest working source for game metadata and libraries.");
    attachNamed(page, "fetchFlameKey",
                "Extracts the official CurseForge API key so the launcher can download modpacks that restrict third-party access.");
    attachNamed(page, "pasteServiceTypeLabel",
                "Website used when you click Upload Log to share crash logs with friends or support.");
    attachNamed(page, "FallbackMRBlockedMods",
                "If a mod is blocked on CurseForge API, automatically looks up the same mod version on Modrinth.");
    attachNamed(page, "metaRefreshOnLaunchCB",
                "Checks metadata servers on every game launch so updated loader manifests apply immediately.");
    attachNamed(page, "msaClientIDLabel",
                "Custom Microsoft Azure OAuth Client ID. Leave empty unless you host your own app registration.");
    attachNamed(page, "elyClientIDLabel",
                "Custom Ely.by OAuth Client ID. Leave empty unless default Ely.by sign-in requires an override.");
}

void applyToProxyPage(QWidget* page)
{
    attachNamed(page, "proxySOCKS5Btn",
                "Routes launcher downloads through a SOCKS5 tunnel. Note: Minecraft itself ignores launcher proxy settings.");
    attachNamed(page, "proxyHTTPBtn",
                "Routes launcher downloads through an HTTP/HTTPS proxy server.");
}

void applyToExternalToolsPage(QWidget* page)
{
    attachInGroup(page,
                  "editorsBox",
                  "label_3",
                  "External editor opened when clicking Edit on component JSON manifests in the Version tab.");
    attachInGroup(page,
                  "profilersBox",
                  "label",
                  "Java profiler used via the Launch dropdown menu to diagnose CPU or memory bottlenecks inside Minecraft.");
    attachInGroup(page,
                  "profilersBox",
                  "label_2",
                  "Free VisualVM tool for inspecting live Java heap usage and thread activity during launch.");
}

void applyToSkinManageDialog(QWidget* dialog)
{
    attachNamed(dialog, "alexBtn",
                "Standard Classic model uses 4-pixel wide arms (Steve). Slim model uses 3-pixel arms (Alex).");
    attachNamed(dialog, "userBtn",
                "Imports a skin (and cape if worn) from an official Java Edition player username.");
}

}  // namespace SettingsHelpBadges
