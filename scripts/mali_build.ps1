<#
.SYNOPSIS
Reproducible Android APK build wrapper for MaliPeanutGPT (D:\malipeanutgpt).

.DESCRIPTION
Preserves the verified Windows toolchain (JDK 17, Gradle 8.14.3, Android SDK 36, NDK 28.2.13676358,
CMake 3.22.1, Python 3.14), verifies local.properties, runs Gradle build without modifying source code,
archives the built APK into .mali-dev/artifacts/, and writes its SHA-256 and signing certificate metadata.
#>
[CmdletBinding()]
param(
    [string]$Games = '0100C49025D3E000',
    [ValidateSet('fake', 'native')]
    [string]$PackEngine = 'fake',
    [string]$PackStage = '',
    [ValidateSet('debug', 'release')]
    [string]$Variant = 'debug',
    [switch]$Online,
    [string]$Tag = 'baseline',
    [string]$JavaHome = "$env:USERPROFILE\.jdks\ms-17.0.21.0.2"
)

$ErrorActionPreference = 'Stop'
$Repo = Split-Path -Parent $PSScriptRoot
$AppDir = Join-Path $Repo 'android\app'
$LocalProps = Join-Path $AppDir 'local.properties'
$ArtifactsDir = Join-Path $Repo '.mali-dev\artifacts'

if (-not (Test-Path $JavaHome)) {
    throw "JDK 17 not found at $JavaHome"
}
$env:JAVA_HOME = $JavaHome
$env:PATH = (Join-Path $JavaHome 'bin') + ';' + $env:PATH

if (-not (Test-Path $LocalProps)) {
    throw "Missing $LocalProps. Configure sdk.dir, ndk.dir, and cmake.dir first."
}
$propsText = Get-Content -Raw $LocalProps
if ($propsText -match 'peanuts-native-mali') {
    throw "Stale workspace path found in $LocalProps"
}

$sdkLine = ($propsText -split "`r?`n" | Where-Object { $_ -match '^sdk\.dir=' } | Select-Object -First 1)
if (-not $sdkLine) {
    throw "sdk.dir missing in $LocalProps"
}
$SdkDir = ($sdkLine -replace '^sdk\.dir=', '') -replace '\\\\', '\' -replace '\\:', ':'
if (-not (Test-Path $SdkDir)) {
    throw "Android SDK path not found: $SdkDir"
}

if ($PackEngine -eq 'native' -and -not $PackStage) {
    throw "PackEngine 'native' requires -PackStage <path-to-stage>."
}

$commit = (& git -C $Repo rev-parse --short=7 HEAD).Trim()
if ($LASTEXITCODE -ne 0 -or -not $commit) {
    $commit = 'unknown'
}
$dirty = ''
& git -C $Repo status --porcelain --untracked-files=no | Out-Null
$dirtyOut = (& git -C $Repo status --porcelain --untracked-files=no)
if ($dirtyOut) {
    $dirty = '-dirty'
}

$gradleTask = if ($Variant -eq 'release') { 'assembleRelease' } else { 'assembleDebug' }
$gradleArgs = @(
    "-PnxGames=$Games",
    "-PnxPackEngine=$PackEngine"
)
if ($PackEngine -eq 'native') {
    $gradleArgs += "-PnxPackStage=$PackStage"
}
$gradleArgs += $gradleTask
if (-not $Online) {
    $gradleArgs += '--offline'
}
$gradleArgs += '--console=plain'

Write-Host "[mali_build] Repo: $Repo"
Write-Host "[mali_build] Commit: $commit$dirty | Games: $Games | Variant: $Variant | PackEngine: $PackEngine"
Write-Host "[mali_build] Running: .\gradlew.bat $($gradleArgs -join ' ')"

Push-Location $AppDir
try {
    $prevPref = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    & .\gradlew.bat @gradleArgs
    $gradleExit = $LASTEXITCODE
    $ErrorActionPreference = $prevPref
    if ($gradleExit -ne 0) {
        throw "Gradle build failed with exit code $gradleExit"
    }
} finally {
    Pop-Location
}

$apkSub = if ($Variant -eq 'release') { 'release\nxnative-release.apk' } else { 'debug\nxnative-debug.apk' }
$apkOut = Join-Path $AppDir "build\outputs\apk\$apkSub"
if (-not (Test-Path $apkOut)) {
    throw "Expected APK not found: $apkOut"
}

New-Item -ItemType Directory -Force $ArtifactsDir | Out-Null
$gamesTag = ($Games -replace ',', '_')
$archName = "peanut-mali-gpt-$gamesTag-$Tag-$commit$dirty-$Variant.apk"
$archPath = Join-Path $ArtifactsDir $archName
Copy-Item -Force $apkOut $archPath

$sha256 = (Get-FileHash $archPath -Algorithm SHA256).Hash
$size = (Get-Item $archPath).Length

$aapt2 = Get-ChildItem (Join-Path $SdkDir 'build-tools') -Directory | Sort-Object Name -Descending |
    ForEach-Object { Join-Path $_.FullName 'aapt2.exe' } | Where-Object { Test-Path $_ } | Select-Object -First 1
$apksigner = Get-ChildItem (Join-Path $SdkDir 'build-tools') -Directory | Sort-Object Name -Descending |
    ForEach-Object { Join-Path $_.FullName 'apksigner.bat' } | Where-Object { Test-Path $_ } | Select-Object -First 1

$metaLines = @(
    "artifact=$archName"
    "source_apk=$apkOut"
    "commit=$(& git -C $Repo rev-parse HEAD)"
    "short_commit=$commit$dirty"
    "games=$Games"
    "variant=$Variant"
    "pack_engine=$PackEngine"
    "size_bytes=$size"
    "sha256=$sha256"
)

if ($aapt2) {
    $badging = (& $aapt2 dump badging $archPath | Select-Object -First 5) -join "`n"
    $metaLines += "--- aapt2 badging (top) ---"
    $metaLines += $badging
}
if ($apksigner) {
    $prevPref = $ErrorActionPreference
    $ErrorActionPreference = 'Continue'
    $sig = (& $apksigner verify --print-certs $archPath 2>&1) -join "`n"
    $ErrorActionPreference = $prevPref
    $metaLines += "--- apksigner verify ---"
    $metaLines += $sig
}

$metaPath = "$archPath.info.txt"
Set-Content -Path $metaPath -Value ($metaLines -join "`r`n") -Encoding UTF8
Set-Content -Path "$archPath.sha256" -Value "$sha256  $archName" -Encoding ASCII

Write-Host "[mali_build] Archived APK: $archPath"
Write-Host "[mali_build] SHA-256:      $sha256"
Write-Host "[mali_build] Metadata:     $metaPath"
