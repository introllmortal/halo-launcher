<div align="center">
  <img src="program_info/io.github.introllmortal.HaloLauncher_256.png" alt="Halo Launcher" width="128" />
  <h1>Halo Launcher</h1>
  <p>
    <strong>Native C++20 / Qt 6 Minecraft launcher built for speed, clarity, and modded communities.</strong><br />
    3-column dark workspace, live server Ping/Pong card, smart crash fixes, and GitHub delta-sync modpacks.
  </p>

  <p>
    <a href="https://github.com/introllmortal/halo-launcher/releases/latest">
      <img src="https://img.shields.io/github/v/release/introllmortal/halo-launcher?style=flat-square&color=16a34a&label=Release" alt="Latest Release" />
    </a>
    <a href="https://github.com/introllmortal/halo-launcher/actions/workflows/build.yml">
      <img src="https://img.shields.io/github/actions/workflow/status/introllmortal/halo-launcher/build.yml?branch=main&style=flat-square&label=CI%20Build" alt="CI Build" />
    </a>
    <a href="LICENSE">
      <img src="https://img.shields.io/badge/License-GPL--3.0-0ea5e9?style=flat-square" alt="GPL-3.0 License" />
    </a>
    <img src="https://img.shields.io/badge/C%2B%2B20-Qt%206-41cd52?style=flat-square&logo=qt&logoColor=white" alt="C++20 / Qt 6" />
    <img src="https://img.shields.io/badge/Platform-Windows%20%7C%20Linux%20%7C%20macOS-1e293b?style=flat-square" alt="Platforms" />
  </p>

  <p>
    <a href="#features">Features</a> &bull;
    <a href="#installation">Installation</a> &bull;
    <a href="#github-modpacks">GitHub Modpacks</a> &bull;
    <a href="#building-from-source">Build from Source</a> &bull;
    <a href="https://github.com/introllmortal/halo-launcher/releases/latest">Downloads</a>
  </p>
</div>

---

## Features

| Area | Capabilities |
| :--- | :--- |
| **Workspace & Customization** | 3-column dark UI (`HaloTheme`), per-instance custom hero banners (`InstanceHeroHeader`), collapsible mascot, and full **English / Russian** localization. |
| **Live Server Card & Quick Join** | Displays server icon, MOTD, live player count & sample names, one-click IP copy, true Minecraft `Ping/Pong` (`0x01`) latency, and direct **Join Server Now** launch. |
| **GitHub Modpacks & Delta Sync** | Silent background update checks, SHA-1 delta updates, and pre-update snapshots with rollback while preserving `saves/`, `screenshots/`, `options.txt`, and `servers.dat`. |
| **Diagnostics & Auto-Tune** | Crash analyzer with one-click fixes + `mclo.gs` upload, **Mod Bisect** crash finder, and hardware/modpack-aware **Auto-Tune to PC** graphics presetting. |
| **Accounts, Skins & Ecosystem** | **Microsoft (MSA)**, **Ely.by (OAuth2 PKCE + skin/cape sync)**, and Offline profiles; CPU 3D skin/cape preview; **NeoForge / Forge / Fabric / Quilt**; **Modrinth / CurseForge**; optional **Discord Rich Presence**. |

---

## Installation

Download the latest Windows 64-bit build from [**GitHub Releases**](https://github.com/introllmortal/halo-launcher/releases/latest):

- **Installer (`HaloLauncher-Windows-MSVC-Setup-*.exe`)** — Standard Windows setup with Start Menu shortcuts and built-in auto-updates.
- **Portable (`HaloLauncher-Windows-MSVC-Portable-*.zip`)** — Extract anywhere and run `halolauncher.exe`; stores instances and configs locally beside the executable.
- **Checksums (`SHA256SUMS.txt`)** — Verify download integrity before running.

---

## GitHub Modpacks

Halo Launcher treats any GitHub repository (or JSON manifest) as a native managed modpack provider (`ManagedPackType=github`), supporting in-place updates, changelog previews, and automatic rollback snapshots.

### 1. Pack Archive Structure

Package the instance root directly inside your release `.zip`:

```text
modpack-1.0.0.zip
├── instance.cfg
├── mmc-pack.json
├── icon.png                # Optional pack icon
└── .minecraft/
    ├── mods/
    ├── config/
    ├── kubejs/             # Optional
    ├── resourcepacks/      # Optional
    └── shaderpacks/        # Optional
```

> Exclude user-specific runtime data (`saves/`, `screenshots/`, `logs/`, `crash-reports/`, `options.txt`, `optionsshaders.txt`, `servers.dat`) from the archive. Halo Launcher preserves these automatically during in-place updates.

### 2. `instance.cfg` Configuration

Add these keys under `[General]` in `instance.cfg`:

```ini
[General]
ConfigVersion=1.3
InstanceType=OneSix
name=My Modpack
ManagedPack=true
ManagedPackType=github
ManagedPackID=my-modpack
ManagedPackName="My Modpack"
ManagedPackVersionID=1.0.0
ManagedPackVersionName="1.0.0"
ManagedPackURL=https://raw.githubusercontent.com/<owner>/<repo>/main/updates.json
```

### 3. Hosting Updates

Choose either an `updates.json` manifest or direct GitHub Releases API polling:

**Option A — `updates.json` Manifest (Recommended)**

Point `ManagedPackURL` to `https://raw.githubusercontent.com/<owner>/<repo>/main/updates.json`. Place the **latest version first**; omit `delta_manifest_url` if shipping standard archives:

```json
{
  "name": "My Modpack",
  "id": "my-modpack",
  "versions": [
    {
      "version": "1.1.0",
      "name": "1.1.0",
      "tag_name": "v1.1.0",
      "released": "2026-12-01T12:00:00Z",
      "changelog": "## 1.1.0\n\n- Updated mods and server configs.",
      "url": "https://github.com/<owner>/<repo>/releases/download/v1.1.0/my-modpack-1.1.0.zip",
      "delta_manifest_url": "https://github.com/<owner>/<repo>/releases/download/v1.1.0/delta_manifest.json"
    }
  ]
}
```

**Option B — Direct GitHub Releases API (Zero Manifest)**

Set `ManagedPackURL` directly to:

```text
https://api.github.com/repos/<owner>/<repo>/releases
```

Halo Launcher automatically reads each release's `tag_name`, `body` (changelog), and first `.mrpack` or `.zip` asset.

### 4. One-Command Publishing

Use [`scripts/publish_modpack.ps1`](scripts/publish_modpack.ps1) to clean-stage your instance, strip user files, generate `manifest_mods.json`, upload the `.zip` release asset, and update `updates.json`:

```powershell
.\scripts\publish_modpack.ps1 `
  -Version "1.1.0" `
  -Repo "<owner>/<repo>" `
  -PackId "my-modpack" `
  -PackName "My Modpack" `
  -InstancePath "$env:APPDATA\HaloLauncher\instances\MyModpack" `
  -Changelog "Updated mods and configs"
```

### 5. Player Workflow in Halo Launcher

1. Open **Add Instance &rarr; Import**, select the release `.zip` (or paste its URL), and click **OK**.
2. Halo Launcher checks `ManagedPackURL` silently on startup and highlights available updates on the instance card.
3. Click **Update Modpack** in the right inspector (or open **Instance Settings &rarr; Managed Pack**) to update in-place, or **Restore Snapshot** to roll back anytime.

---

## Building from Source

### Prerequisites

- **C++20 compiler:** MSVC (Visual Studio 2022/2026, x64), Clang, or GCC
- **CMake 3.25+** (`3.28+` for presets) &amp; **Ninja**
- **Extra CMake Modules (ECM)**
- **Qt 6.8+** (`Core`, `Widgets`, `Concurrent`, `Network`, `NetworkAuth`, `Xml`, `Test`, `Svg`, `qtimageformats`)
- **JDK 17** (for `libraries/launcher` and `libraries/javacheck`)
- **vcpkg** on Windows MSVC (installs `cmark`, `libarchive`, `libqrencode`, `tomlplusplus`, `zlib` from `vcpkg.json`)

### Build &amp; Package

```bash
git clone --recursive https://github.com/introllmortal/halo-launcher.git
cd halo-launcher
```

```powershell
# Windows (MSVC + vcpkg)
cmake --preset windows_msvc
cmake --build --preset windows_msvc --config Release --parallel 4

# Optional: full release package (Portable ZIP + NSIS Installer + SHA256SUMS.txt)
pwsh -NoProfile -ExecutionPolicy Bypass -File .\scripts\build_release.ps1
```

```bash
# Linux
cmake --preset linux
cmake --build --preset linux --config Release --parallel
```

### Running Tests

```powershell
# Windows (PowerShell): put Qt 6 and vcpkg DLLs on PATH before running ctest
$env:PATH = "C:\Qt\6.10.2\msvc2022_64\bin;$PWD\build\vcpkg_installed\x64-windows\bin;$env:PATH"
ctest --test-dir build -C Release --output-on-failure
```

```bash
# Linux
ctest --test-dir build --output-on-failure
```

Release packaging workflows live in [`.github/workflows/build.yml`](.github/workflows/build.yml) and [`.github/workflows/release.yml`](.github/workflows/release.yml).

---

## Repository Layout

```text
├── buildconfig/    # Compile-time branding, version, and API templates
├── cmake/          # CMake find modules and helpers
├── launcher/       # Core C++20 / Qt 6 application (UI, diagnostics, delta sync, auth)
├── libraries/      # Java launch wrappers and vendored libraries
├── program_info/   # Icons, manifests, NSIS script, desktop/metainfo files
├── scripts/        # Release build & GitHub modpack publishing scripts
└── tests/          # QTest / CTest unit and UI layout test suites
```

---

## License &amp; Credits

- **License:** **GNU General Public License v3.0 ([GPL-3.0-only](LICENSE))** &mdash; see [COPYING.md](COPYING.md) for third-party notices.
- **Maintainer:** [@introllmortal](https://github.com/introllmortal)
- **Heritage:** Independent fork built on the open-source foundation of [Prism Launcher](https://github.com/PrismLauncher/PrismLauncher), [PineconeMC](https://github.com/ElyPrismLauncher/Launcher), and MultiMC. Not affiliated with or endorsed by Mojang Studios, Microsoft, or Prism Launcher.
