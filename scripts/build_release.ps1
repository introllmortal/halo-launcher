<#
.SYNOPSIS
    Builds, tests, and packages Windows release artifacts (Portable ZIP + NSIS Setup EXE) for Halo Launcher.

.DESCRIPTION
    Builds MSVC Release binaries and unit tests, runs CTest, runs CMake install for regular
    and portable layouts with normalized manifest.txt files, packages Portable .zip and Setup .exe
    into dist/, writes SHA256SUMS.txt, and optionally uploads assets to a GitHub Release (-Upload).
#>

[CmdletBinding()]
param(
    [Parameter()]
    [string]$Version,

    [Parameter()]
    [string]$BuildDir,

    [Parameter()]
    [string]$OutputDir,

    [Parameter()]
    [switch]$SkipBuild,

    [Parameter()]
    [switch]$SkipTests,

    [Parameter()]
    [switch]$SkipSetup,

    [Parameter()]
    [switch]$Upload,

    [Parameter()]
    [string]$Repo = "introllmortal/halo-launcher",

    [Parameter()]
    [string]$Token = $env:GITHUB_TOKEN,

    [Parameter()]
    [string]$ReleaseNotesPath,

    [Parameter()]
    [switch]$Draft,

    [Parameter()]
    [switch]$Prerelease
)

$ErrorActionPreference = "Stop"

function Resolve-LauncherVersion {
    param([string]$RepoRoot, [string]$ExplicitVersion)
    if ($ExplicitVersion) {
        return $ExplicitVersion.Trim().TrimStart('v')
    }
    $cmakeContent = Get-Content -LiteralPath (Join-Path $RepoRoot "CMakeLists.txt") -Raw
    $majorMatch = [regex]::Match($cmakeContent, 'set\(Launcher_VERSION_MAJOR\s+(\d+)\)')
    $minorMatch = [regex]::Match($cmakeContent, 'set\(Launcher_VERSION_MINOR\s+(\d+)\)')
    $patchMatch = [regex]::Match($cmakeContent, 'set\(Launcher_VERSION_PATCH\s+(\d+)\)')
    if (-not ($majorMatch.Success -and $minorMatch.Success -and $patchMatch.Success)) {
        throw "Could not parse Launcher_VERSION_* from CMakeLists.txt"
    }
    return "$($majorMatch.Groups[1].Value).$($minorMatch.Groups[1].Value).$($patchMatch.Groups[1].Value)"
}

function Find-Vcvars64 {
    $candidates = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat",
        "C:\Program Files (x86)\Microsoft Visual Studio\2022\BuildTools\VC\Auxiliary\Build\vcvars64.bat"
    )
    foreach ($candidate in $candidates) {
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    throw "vcvars64.bat not found in standard Visual Studio locations."
}

function Find-CMakeTool {
    param([Parameter(Mandatory)][string]$ToolName)
    $cmd = Get-Command $ToolName -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $toolDirs = @(
        "C:\Program Files (x86)\Microsoft Visual Studio\18\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\Microsoft Visual Studio\2022\BuildTools\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin",
        "C:\Program Files\CMake\bin"
    )
    foreach ($dir in $toolDirs) {
        $candidate = Join-Path $dir "$ToolName.exe"
        if (Test-Path -LiteralPath $candidate) { return $candidate }
    }
    throw "$ToolName.exe not found."
}

function Invoke-VcvarsCmd {
    param([Parameter(Mandatory)][string]$VcvarsPath, [Parameter(Mandatory)][string]$CommandLine)
    & cmd.exe /c "`"$VcvarsPath`" && $CommandLine"
    if ($LASTEXITCODE -ne 0) {
        throw "Command failed with exit code $LASTEXITCODE`: $CommandLine"
    }
}

function Find-MakensisExe {
    $cmd = Get-Command makensis -ErrorAction SilentlyContinue
    if ($cmd) { return $cmd.Source }
    $directCandidates = @(
        "C:\Program Files (x86)\NSIS\makensis.exe",
        (Join-Path $env:LOCALAPPDATA "Programs\NSIS\makensis.exe")
    )
    foreach ($candidate in $directCandidates) {
        if ($candidate -and (Test-Path -LiteralPath $candidate)) { return $candidate }
    }
    if (Test-Path -LiteralPath "C:\Tools\nsis") {
        $toolsFound = Get-ChildItem -LiteralPath "C:\Tools\nsis" -Filter "makensis.exe" -Recurse -ErrorAction SilentlyContinue |
            Sort-Object FullName -Descending | Select-Object -First 1
        if ($toolsFound) { return $toolsFound.FullName }
    }
    throw "makensis.exe not found. Install NSIS or pass -SkipSetup."
}

function Write-CleanManifest {
    param([string]$RootDir)
    $manifestPath = Join-Path $RootDir "manifest.txt"
    $relativeEntries = Get-ChildItem -LiteralPath $RootDir -Recurse -File |
        Where-Object { $_.FullName -ne $manifestPath } |
        ForEach-Object { [System.IO.Path]::GetRelativePath($RootDir, $_.FullName).Replace('\', '/') } |
        Sort-Object
    $utf8NoBom = [System.Text.UTF8Encoding]::new($false)
    [System.IO.File]::WriteAllLines($manifestPath, [string[]]$relativeEntries, $utf8NoBom)
}

function Add-RuntimeDirsToPath {
    param([string]$ResolvedBuildDir)
    $qtBin = "C:\Qt\6.10.2\msvc2022_64\bin"
    $vcpkgBin = Join-Path $ResolvedBuildDir "vcpkg_installed\x64-windows\bin"
    $pathParts = @($env:PATH)
    if ((Test-Path -LiteralPath $vcpkgBin) -and ($env:PATH -notlike "*$vcpkgBin*")) {
        $pathParts = @($vcpkgBin) + $pathParts
    }
    if ((Test-Path -LiteralPath $qtBin) -and ($env:PATH -notlike "*$qtBin*")) {
        $pathParts = @($qtBin) + $pathParts
    }
    $env:PATH = ($pathParts -join ";")
}

function Ensure-NScurlPlugin {
    param([string]$RepoRoot)
    $pluginsRoot = Join-Path $RepoRoot "NSISPlugins"
    $nscurlDir = Join-Path $pluginsRoot "NScurl"
    $marker = Join-Path $nscurlDir "Plugins"
    if (Test-Path -LiteralPath $marker) {
        return
    }
    New-Item -ItemType Directory -Force -Path $pluginsRoot | Out-Null
    $zipPath = Join-Path $pluginsRoot "NScurl.zip"
    $expectedSha256 = "AEE6C4BE3CB6455858E9C1EE4B3AFE0DB9960FA03FE99CCDEDC28390D57CCBB0"
    $downloadUri = "https://github.com/negrutiu/nsis-nscurl/releases/download/v24.9.26.122/NScurl.zip"
    Write-Host "Downloading NScurl plugin v24.9.26.122..." -ForegroundColor Yellow
    Invoke-WebRequest -Uri $downloadUri -OutFile $zipPath -UseBasicParsing
    $actualHash = (Get-FileHash -LiteralPath $zipPath -Algorithm SHA256).Hash.ToUpperInvariant()
    if ($actualHash -ne $expectedSha256) {
        Remove-Item -LiteralPath $zipPath -Force -ErrorAction SilentlyContinue
        throw "NScurl.zip SHA-256 mismatch: expected $expectedSha256, got $actualHash"
    }
    Expand-Archive -LiteralPath $zipPath -DestinationPath $nscurlDir -Force
    Remove-Item -LiteralPath $zipPath -Force -ErrorAction SilentlyContinue
}

$repoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path
if (-not $BuildDir) { $BuildDir = Join-Path $repoRoot "build" }
if (-not $OutputDir) { $OutputDir = Join-Path $repoRoot "dist" }
if (-not $ReleaseNotesPath) { $ReleaseNotesPath = Join-Path $repoRoot ".github\RELEASE_NOTES.md" }

$resolvedVersion = Resolve-LauncherVersion -RepoRoot $repoRoot -ExplicitVersion $Version
$installDir = Join-Path $repoRoot "install"
$portableDir = Join-Path $repoRoot "install-portable"

Write-Host "==========================================" -ForegroundColor Cyan
Write-Host " Halo Launcher Release Build v$resolvedVersion" -ForegroundColor Green
Write-Host "==========================================" -ForegroundColor Cyan

$vcvars = Find-Vcvars64

if (-not $SkipBuild) {
    $targetList = [System.Collections.Generic.List[string]]@(
        "HaloLauncher",
        "HaloLauncher_updater",
        "HaloLauncher_filelink"
    )
    if (-not $SkipTests) {
        $testsCmake = Join-Path $repoRoot "tests\CMakeLists.txt"
        $testMatches = Select-String -Path $testsCmake -Pattern 'TEST_NAME\s+([A-Za-z0-9_]+)' -AllMatches
        foreach ($matchGroup in $testMatches) {
            foreach ($singleMatch in $matchGroup.Matches) {
                $targetList.Add($singleMatch.Groups[1].Value)
            }
        }
    }
    $targetsArg = ($targetList | Select-Object -Unique) -join " "
    Write-Host "[1/6] Building MSVC Release targets..." -ForegroundColor Yellow
    Invoke-VcvarsCmd -VcvarsPath $vcvars -CommandLine "cmake --build `"$BuildDir`" --config Release --parallel 4 --target $targetsArg"
}

if (-not $SkipTests) {
    Write-Host "[2/6] Running CTest suite..." -ForegroundColor Yellow
    $ctestExe = Find-CMakeTool -ToolName "ctest"
    Add-RuntimeDirsToPath -ResolvedBuildDir $BuildDir
    & $ctestExe --test-dir $BuildDir -C Release --output-on-failure
    if ($LASTEXITCODE -ne 0) {
        throw "CTest failed with exit code $LASTEXITCODE."
    }
}

Write-Host "[3/6] Installing Release bundle..." -ForegroundColor Yellow
Add-RuntimeDirsToPath -ResolvedBuildDir $BuildDir
if (Test-Path -LiteralPath $installDir) {
    Remove-Item -LiteralPath $installDir -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $installDir | Out-Null
Invoke-VcvarsCmd -VcvarsPath $vcvars -CommandLine "cmake --install `"$BuildDir`" --config Release --prefix `"$installDir`""

$qtCoreDll = Join-Path $installDir "Qt6Core.dll"
if (-not (Test-Path -LiteralPath $qtCoreDll)) {
    $windeployqt = Get-Command windeployqt -ErrorAction SilentlyContinue
    if (-not $windeployqt) {
        throw "Qt6Core.dll missing after install and windeployqt not found on PATH."
    }
    & $windeployqt.Source --release --no-compiler-runtime (Join-Path $installDir "halolauncher.exe") (Join-Path $installDir "halolauncher_updater.exe")
    if ($LASTEXITCODE -ne 0) {
        throw "windeployqt failed with exit code $LASTEXITCODE."
    }
}

Write-CleanManifest -RootDir $installDir

Write-Host "[4/6] Creating Portable ZIP package..." -ForegroundColor Yellow
if (Test-Path -LiteralPath $portableDir) {
    Remove-Item -LiteralPath $portableDir -Recurse -Force
}
Copy-Item -LiteralPath $installDir -Destination $portableDir -Recurse -Force
$portableOldManifest = Join-Path $portableDir "manifest.txt"
if (Test-Path -LiteralPath $portableOldManifest) {
    Remove-Item -LiteralPath $portableOldManifest -Force
}
Invoke-VcvarsCmd -VcvarsPath $vcvars -CommandLine "cmake --install `"$BuildDir`" --config Release --prefix `"$portableDir`" --component portable"
Write-CleanManifest -RootDir $portableDir

New-Item -ItemType Directory -Force -Path $OutputDir | Out-Null
$portableZipName = "HaloLauncher-Windows-MSVC-Portable-$resolvedVersion.zip"
$portableZipPath = Join-Path $OutputDir $portableZipName
if (Test-Path -LiteralPath $portableZipPath) {
    Remove-Item -LiteralPath $portableZipPath -Force
}
Add-Type -AssemblyName System.IO.Compression.FileSystem
[System.IO.Compression.ZipFile]::CreateFromDirectory($portableDir, $portableZipPath, [System.IO.Compression.CompressionLevel]::Optimal, $false)

$producedArtifacts = [System.Collections.Generic.List[string]]@($portableZipPath)

if (-not $SkipSetup) {
    Write-Host "[5/6] Building NSIS Setup EXE..." -ForegroundColor Yellow
    $makensis = Find-MakensisExe
    Ensure-NScurlPlugin -RepoRoot $repoRoot
    $nsiScript = Join-Path $BuildDir "program_info\win_install.nsi"
    if (-not (Test-Path -LiteralPath $nsiScript)) {
        throw "Generated NSIS script not found: $nsiScript"
    }
    Push-Location $installDir
    try {
        & $makensis -NOCD $nsiScript
        if ($LASTEXITCODE -ne 0) {
            throw "makensis failed with exit code $LASTEXITCODE."
        }
    } finally {
        Pop-Location
    }
    $rawSetupExe = Join-Path $repoRoot "HaloLauncher-Setup.exe"
    if (-not (Test-Path -LiteralPath $rawSetupExe)) {
        throw "Expected installer output not found: $rawSetupExe"
    }
    $setupExeName = "HaloLauncher-Windows-MSVC-Setup-$resolvedVersion.exe"
    $setupExePath = Join-Path $OutputDir $setupExeName
    if (Test-Path -LiteralPath $setupExePath) {
        Remove-Item -LiteralPath $setupExePath -Force
    }
    Move-Item -LiteralPath $rawSetupExe -Destination $setupExePath
    $producedArtifacts.Add($setupExePath)
} else {
    Write-Host "[5/6] Skipping NSIS Setup EXE (-SkipSetup)." -ForegroundColor Gray
}

Write-Host "[6/6] Generating SHA256SUMS.txt..." -ForegroundColor Yellow
$checksumLines = [System.Collections.Generic.List[string]]::new()
foreach ($artifactPath in $producedArtifacts) {
    $fileHash = (Get-FileHash -LiteralPath $artifactPath -Algorithm SHA256).Hash.ToLowerInvariant()
    $fileName = [System.IO.Path]::GetFileName($artifactPath)
    $checksumLines.Add("$fileHash  $fileName")
}
$sumsPath = Join-Path $OutputDir "SHA256SUMS.txt"
$utf8NoBom = [System.Text.UTF8Encoding]::new($false)
[System.IO.File]::WriteAllText($sumsPath, (($checksumLines -join "`n") + "`n"), $utf8NoBom)
$producedArtifacts.Add($sumsPath)

if ($Upload) {
    if (-not $Token) { $Token = $env:GH_TOKEN }
    if (-not $Token) {
        $secureToken = Read-Host -Prompt "Enter GitHub Personal Access Token (repo scope)" -AsSecureString
        if ($secureToken -and $secureToken.Length -gt 0) {
            $Token = [System.Net.NetworkCredential]::new([string]::Empty, $secureToken).Password
        }
    }
    if (-not $Token) {
        throw "GitHub token is required when -Upload is specified."
    }

    $tagName = "v$resolvedVersion"
    $releaseNotes = if (Test-Path -LiteralPath $ReleaseNotesPath) {
        Get-Content -LiteralPath $ReleaseNotesPath -Raw
    } else {
        "Halo Launcher $tagName"
    }
    $apiHeaders = @{
        "Authorization" = "token $Token"
        "Accept" = "application/vnd.github.v3+json"
        "User-Agent" = "HaloLauncher-ReleaseBuilder"
    }
    $releasePayload = @{
        tag_name = $tagName
        name = "Halo Launcher $tagName"
        body = $releaseNotes
        draft = [bool]$Draft
        prerelease = [bool]$Prerelease
    } | ConvertTo-Json -Compress

    $releaseRecord = $null
    try {
        $releaseRecord = Invoke-RestMethod -Uri "https://api.github.com/repos/$Repo/releases" -Method Post -Headers $apiHeaders -Body $releasePayload -ContentType "application/json; charset=utf-8"
    } catch {
        $releaseRecord = Invoke-RestMethod -Uri "https://api.github.com/repos/$Repo/releases/tags/$tagName" -Headers $apiHeaders
    }

    $curlConfigFile = [System.IO.Path]::GetTempFileName()
    try {
        Set-Content -Path $curlConfigFile -Value ('header = "Authorization: token ' + $Token + '"') -Encoding ASCII
        foreach ($artifactPath in $producedArtifacts) {
            $assetName = [System.IO.Path]::GetFileName($artifactPath)
            $uploadUri = $releaseRecord.upload_url -replace '\{.*\}', ("?name=" + [System.Uri]::EscapeDataString($assetName))
            $contentType = if ($assetName.EndsWith(".zip")) { "application/zip" } elseif ($assetName.EndsWith(".exe")) { "application/octet-stream" } else { "text/plain" }
            & curl.exe -s -S --fail-with-body -K $curlConfigFile -X POST -H "Accept: application/vnd.github.v3+json" -H "Content-Type: $contentType" -H "User-Agent: HaloLauncher-ReleaseBuilder" --data-binary "@$artifactPath" "$uploadUri"
            if ($LASTEXITCODE -ne 0) {
                throw "Failed to upload asset $assetName (curl exit $LASTEXITCODE)"
            }
        }
    } finally {
        Remove-Item -LiteralPath $curlConfigFile -Force -ErrorAction SilentlyContinue
    }
}

Write-Host "Release artifacts ready in ${OutputDir}:" -ForegroundColor Green
foreach ($artifactPath in $producedArtifacts) {
    $sizeMb = [math]::Round((Get-Item -LiteralPath $artifactPath).Length / 1MB, 2)
    Write-Host "  - $([System.IO.Path]::GetFileName($artifactPath)) ($sizeMb MB)" -ForegroundColor Cyan
}
