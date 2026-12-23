<#
.SYNOPSIS
    Build (unless -SkipBuild) and stage a portable Windows x64 distribution.

.DESCRIPTION
    Output:
      dist\WitchFinder\WitchFinder.exe   (portable folder)
    dist\WitchFinder-v<version>-win64.zip  (version parsed from CMakeLists.txt)
    The folder contains Qt DLLs/plugins, external i18n\*.qm, VC runtime DLLs,
    README/LICENSE/NOTICES and docs\USAGE.md.
#>
[CmdletBinding()]
param(
    [switch]$SkipBuild,
    [switch]$SkipTests,
    [string]$QtPrefix = "",
    [string]$BuildDir = ""
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }

if (-not $SkipBuild) {
    $buildArgs = @{ SkipTests = $SkipTests; BuildDir = $BuildDir }
    if ($QtPrefix) { $buildArgs.QtPrefix = $QtPrefix }
    & (Join-Path $PSScriptRoot "build.ps1") @buildArgs
    if ($LASTEXITCODE -ne 0) { throw "build.ps1 failed ($LASTEXITCODE)." }
}

function Find-QtPrefix {
    param([string]$Requested)
    $candidates = @()
    if ($Requested) { $candidates += $Requested }
    if ($env:QT_PREFIX) { $candidates += $env:QT_PREFIX }
    $candidates += @("C:\Qt\6.11.2\msvc2022_64")
    foreach ($c in $candidates) {
        if ($c -and (Test-Path (Join-Path $c "bin\windeployqt.exe"))) { return $c }
    }
    throw "Qt with windeployqt was not found. Pass -QtPrefix."
}

$qt = Find-QtPrefix -Requested $QtPrefix
$exe = Join-Path $BuildDir "bin\Release\WitchFinder.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw "Executable missing: $exe. Build first." }

$distRoot = Join-Path $root "dist"
$appName = "WitchFinder"
$appDir = Join-Path $distRoot $appName
if (Test-Path -LiteralPath $appDir) {
    $resolved = (Resolve-Path -LiteralPath $appDir).Path
    if (-not $resolved.StartsWith((Join-Path $distRoot ""), [System.StringComparison]::OrdinalIgnoreCase)) {
        throw "Refusing to remove unexpected path: $resolved"
    }
    Remove-Item -LiteralPath $resolved -Recurse -Force
}
New-Item -ItemType Directory -Force -Path $appDir | Out-Null
Write-Host "==> Staging $appDir"

Copy-Item -LiteralPath $exe -Destination (Join-Path $appDir "$appName.exe") -Force

# Bedrock worldgen lives in an isolated C DLL (same-name C symbols would clash
# with the C++-compiled Java cubiomes port if statically linked). It is required
# at runtime for Bedrock version/map/coverage support.
$bedrockDll = Join-Path $BuildDir "bin\Release\WitchFinderBedrock.dll"
if (-not (Test-Path -LiteralPath $bedrockDll)) {
    throw "Bedrock worldgen DLL missing: $bedrockDll. Build first."
}
Copy-Item -LiteralPath $bedrockDll -Destination (Join-Path $appDir "WitchFinderBedrock.dll") -Force

# The QML module's qmldir/qmltypes metadata is loaded from a "WitchFinder"
# directory next to the executable (QML code itself is embedded in the exe).
$moduleDir = Join-Path $BuildDir "WitchFinder"
if (-not (Test-Path -LiteralPath $moduleDir)) {
    throw "QML module metadata missing: $moduleDir. Build first."
}
Copy-Item -LiteralPath $moduleDir -Destination (Join-Path $appDir $appName) -Recurse -Force

$windeployqt = Join-Path $qt "bin\windeployqt.exe"
$previousErrorAction = $ErrorActionPreference
$ErrorActionPreference = "Continue"
$deployOutput = & $windeployqt --release --no-translations --qmldir "$root\src\ui\qml" --dir $appDir (Join-Path $appDir "$appName.exe") 2>&1
$deployCode = $LASTEXITCODE
$ErrorActionPreference = $previousErrorAction
$deployOutput | ForEach-Object { Write-Host $_ }
if ($deployCode -ne 0) { throw "windeployqt failed ($deployCode)." }

# External translations are copied separately and remain plain files on disk.
$qmDir = Join-Path $BuildDir "i18n"
if (-not (Test-Path $qmDir)) { throw "Missing compiled translations: $qmDir" }
New-Item -ItemType Directory -Force -Path (Join-Path $appDir "i18n") | Out-Null
Copy-Item -Path (Join-Path $qmDir "*.qm") -Destination (Join-Path $appDir "i18n") -Force

# MSVC runtime (VC145 / VC143) for a portable folder without a VC++ redist install.
$vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
$vsRoot = ""
if (Test-Path $vswhere) {
    $vsRoot = (& $vswhere -latest -products * -property installationPath 2>$null | Select-Object -First 1)
}
if (-not $vsRoot -and (Test-Path "D:\Visual Studio\Visual Studio")) { $vsRoot = "D:\Visual Studio\Visual Studio" }
$redistRoot = if ($vsRoot) { Join-Path $vsRoot "VC\Redist\MSVC" } else { "" }
$crtDirs = @()
if ($redistRoot -and (Test-Path $redistRoot)) {
    $crtDirs = Get-ChildItem -LiteralPath $redistRoot -Recurse -Directory -ErrorAction SilentlyContinue |
        Where-Object { $_.Name -match '^Microsoft\.VC14\d\.CRT$' -and $_.FullName -match '\\x64\\' } |
        Sort-Object FullName -Descending
}
if ($crtDirs.Count -gt 0) {
    $crt = $crtDirs[0].FullName
    Write-Host "==> VC runtime: $crt"
    Copy-Item -Path (Join-Path $crt "*.dll") -Destination $appDir -Force
} else {
    Write-Warning "VC runtime redist folder not found; the package will rely on the system VC++ runtime."
}

# Documentation and licenses.
foreach ($f in @("README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md")) {
    $p = Join-Path $root $f
    if (Test-Path $p) { Copy-Item -LiteralPath $p -Destination $appDir -Force }
}
if (Test-Path (Join-Path $root "docs\USAGE.md")) {
    New-Item -ItemType Directory -Force -Path (Join-Path $appDir "docs") | Out-Null
    Copy-Item -LiteralPath (Join-Path $root "docs\USAGE.md") -Destination (Join-Path $appDir "docs") -Force
}
foreach ($doc in @("docs\release-notes-v0.5.13.md", "docs\bug-audit-v0.5.13.md", "docs\bug-audit-v0.5.13-app.md", "docs\bug-audit-v0.5.13-core.md", "docs\dev-workflow.md", "docs\research\README.md", "docs\research\opencl-gpu-feasibility.md", "docs\research\cpu-full-map-limit.md", "docs\research\v0.3.3-java-26.3-reverse-engineering.md")) {
    $srcDoc = Join-Path $root $doc
    if (Test-Path -LiteralPath $srcDoc) {
        $dstDoc = Join-Path $appDir $doc
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dstDoc) | Out-Null
        Copy-Item -LiteralPath $srcDoc -Destination $dstDoc -Force
    }
}
if (Test-Path (Join-Path $root "docs\images")) {
    Copy-Item -LiteralPath (Join-Path $root "docs\images") -Destination (Join-Path $appDir "docs\images") -Recurse -Force
}
if (Test-Path (Join-Path $root "licenses")) {
    Copy-Item -LiteralPath (Join-Path $root "licenses") -Destination $appDir -Recurse -Force
}

$cmakeText = Get-Content -LiteralPath (Join-Path $root "CMakeLists.txt") -Raw
if ($cmakeText -notmatch 'project\s*\(\s*WitchFinder\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
    throw "Cannot parse project version from CMakeLists.txt"
}
$version = $Matches[1]
$zip = Join-Path $distRoot "$appName-v$version-win64.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
Compress-Archive -Path (Join-Path $appDir "*") -DestinationPath $zip -CompressionLevel Optimal
if (-not (Test-Path $zip)) { throw "Zip creation failed: $zip" }

Write-Host "==> Portable folder: $appDir"
Write-Host "==> Archive: $zip"
$zipHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash
Set-Content -LiteralPath "$zip.sha256" -Value ("{0}  {1}" -f $zipHash, (Split-Path -Leaf $zip)) -Encoding ASCII
Get-FileHash -Algorithm SHA256 -LiteralPath $zip, (Join-Path $appDir "$appName.exe") |
    ForEach-Object { Write-Host ("    {0}  {1}" -f $_.Hash, $_.Path) }
Write-Host "    SHA256 sidecar: $zip.sha256"
