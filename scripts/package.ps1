<#
.SYNOPSIS
    Build (unless -SkipBuild) and stage a portable Windows x64 distribution.

.DESCRIPTION
    Output:
      dist\WitchFinder\WitchFinder.exe          (portable folder)
      dist\WitchFinder-v<version>-win64.zip     (version parsed from CMakeLists.txt)
    The folder contains Qt DLLs/plugins, external i18n\*.qm, VC runtime DLLs,
    README/LICENSE/NOTICES, CHANGELOG, docs\USAGE.md, the current release
    notes, the optional developer docs, licenses and docs\images.

    Packaging is fail-closed.  Before anything under dist\ is touched it checks:
      * CMakeLists.txt project VERSION == src\core\model\types.h kAppVersion;
      * required release inputs exist: README.md, LICENSE,
        THIRD_PARTY_NOTICES.md, CHANGELOG.md, docs\USAGE.md,
        docs\release-notes-v<version>.md, docs\images\*.png, licenses\*,
        i18n\*.ts and src\ui\qml;
      * the removed standalone Seeds page does not come back: no
        docs\images\screenshot-seeds.*, no SeedsPage file/reference in the
        built QML metadata, and no screenshot-seeds/SeedsPage entry in the zip;
      * build outputs exist and are current: WitchFinder.exe, the Bedrock DLL,
        WitchFinder\qmldir and one .qm per i18n\*.ts.
    The executable's embedded kAppVersion must equal the CMake version in every
    mode (also with -SkipBuild).  With -SkipBuild the executable, Bedrock DLL
    and .qm files must not be older than their build inputs; a stale build is
    an error and is never silently packaged.  (.qm files are checked separately
    against i18n\*.ts: translations are external files, so i18n edits do not
    require relinking the exe.)  A failed check throws (non-zero exit) before
    dist\WitchFinder or the current zip is replaced.

    The version is always read from CMakeLists.txt (never hard-coded), so the
    same script works for the next release after the version bump, release
    notes and a rebuild.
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

$appName = "WitchFinder"
$distRoot = Join-Path $root "dist"
$appDir = Join-Path $distRoot $appName
$exe = Join-Path $BuildDir "bin\Release\WitchFinder.exe"
$bedrockDll = Join-Path $BuildDir "bin\Release\WitchFinderBedrock.dll"
$moduleDir = Join-Path $BuildDir "WitchFinder"
$qmDir = Join-Path $BuildDir "i18n"

# ---------------------------------------------------------------------------
# Helpers
# ---------------------------------------------------------------------------
function Assert-RequiredFile {
    param([string]$Path, [string]$Label)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) {
        throw "Required $Label missing: $Path"
    }
}

function Assert-RequiredDir {
    param([string]$Path, [string]$Label)
    if (-not (Test-Path -LiteralPath $Path -PathType Container)) {
        throw "Required $Label missing: $Path"
    }
}

# Newest input that feeds WitchFinder.exe.  tests\, docs\ and i18n\ are
# deliberately excluded: tests/docs never require rebuilding the GUI, and
# i18n\*.ts only feed the external .qm files (checked separately below) - a
# translation-only edit does not relink the exe.  CMakeLists is included because
# it controls sources/definitions and carries the version.
function Get-NewestBuildInput {
    param([string]$RepoRoot)
    $newest = $null
    foreach ($d in @("src", "resources", "cmake", "third_party")) {
        foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $RepoRoot $d) -Recurse -File -Force -ErrorAction SilentlyContinue)) {
            if ($null -eq $newest -or $f.LastWriteTimeUtc -gt $newest.LastWriteTimeUtc) { $newest = $f }
        }
    }
    $cmake = Join-Path $RepoRoot "CMakeLists.txt"
    if (Test-Path -LiteralPath $cmake -PathType Leaf) {
        $fi = Get-Item -LiteralPath $cmake
        if ($null -eq $newest -or $fi.LastWriteTimeUtc -gt $newest.LastWriteTimeUtc) { $newest = $fi }
    }
    return $newest
}

# Newest input that feeds WitchFinderBedrock.dll (the isolated C port).
function Get-NewestBedrockInput {
    param([string]$RepoRoot)
    $newest = $null
    foreach ($f in @(Get-ChildItem -LiteralPath (Join-Path $RepoRoot "src\core\worldgen\cubiomes_bedrock_port") -Recurse -File -Force -ErrorAction SilentlyContinue)) {
        if ($null -eq $newest -or $f.LastWriteTimeUtc -gt $newest.LastWriteTimeUtc) { $newest = $f }
    }
    foreach ($f in @(
        (Join-Path $RepoRoot "src\core\worldgen\cubiomes_bedrock_api.c"),
        (Join-Path $RepoRoot "src\core\worldgen\cubiomes_bedrock_api.h"),
        (Join-Path $RepoRoot "cmake\Bedrock.cmake"))) {
        if (-not (Test-Path -LiteralPath $f -PathType Leaf)) { continue }
        $fi = Get-Item -LiteralPath $f
        if ($null -eq $newest -or $fi.LastWriteTimeUtc -gt $newest.LastWriteTimeUtc) { $newest = $fi }
    }
    return $newest
}

function Assert-OutputFresh {
    param([string]$OutputPath, [string]$Label, $NewestInput, [string]$Hint)
    $out = Get-Item -LiteralPath $OutputPath
    if ($null -ne $NewestInput -and $NewestInput.LastWriteTimeUtc -gt $out.LastWriteTimeUtc) {
        throw ("Stale build output: {0} ({1}) is older than build input {2} ({3}). {4}" -f `
            $out.FullName, $out.LastWriteTime.ToString("yyyy-MM-dd HH:mm:ss"), $NewestInput.FullName,
            $NewestInput.LastWriteTime.ToString("yyyy-MM-dd HH:mm:ss"), $Hint)
    }
}

# WitchFinder.exe has no PE VERSIONINFO resource; kAppVersion is embedded as a
# standalone NUL-terminated ASCII literal ("0.5.13") by MSVC.  QML/text version
# labels are written as "v0.5.13" (preceded by 'v'), so the standalone literal is
# what identifies the executable's application version.  The kAppVersion literal
# sits in the main.cpp string-literal block next to
# "WitchFinder: QML root failed to load"; scanning a window around that anchor
# avoids confusing the app version with Minecraft labels such as "1.21.5".
function Get-ExeVersionProbe {
    param([string]$Path)
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    $text = [System.Text.Encoding]::GetEncoding(28591).GetString($bytes)
    $rx = [regex]'(?<![0-9A-Za-z.])([0-9]+\.[0-9]+\.[0-9]+)\x00'
    $all = @($rx.Matches($text) | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique)
    $anchor = $text.IndexOf("WitchFinder: QML root failed to load")
    $near = @()
    if ($anchor -ge 0) {
        $lo = [Math]::Max(0, $anchor - 262144)
        $hi = [Math]::Min($text.Length, $anchor + 262144)
        $near = @($rx.Matches($text.Substring($lo, $hi - $lo)) | ForEach-Object { $_.Groups[1].Value } | Select-Object -Unique)
    }
    return [pscustomobject]@{ NearAnchor = $near; All = $all }
}

function Assert-ExeVersion {
    param([string]$Path, [string]$ExpectedVersion, [string]$Label)
    if (-not (Test-Path -LiteralPath $Path -PathType Leaf)) { throw "Executable missing: $Path" }
    $probe = Get-ExeVersionProbe -Path $Path
    $actual = $null
    if ($probe.NearAnchor.Count -eq 1) {
        $actual = $probe.NearAnchor[0]
    } elseif ($probe.NearAnchor -contains $ExpectedVersion) {
        $actual = $ExpectedVersion
    } elseif ($probe.NearAnchor.Count -eq 0 -and ($probe.All -contains $ExpectedVersion)) {
        # The anchor moved (compiler/layout change) but the kAppVersion literal
        # is still present as a standalone NUL-terminated string.
        $actual = $ExpectedVersion
    }
    if ($null -eq $actual) {
        $seen = @($probe.NearAnchor)
        if ($seen.Count -eq 0) { $seen = @($probe.All) }
        throw ("Cannot verify {0} version: expected standalone kAppVersion literal '{1}' was not found in {2} (candidate versions: {3}). Rebuild the GUI (scripts\build.ps1 -SkipTests) so src\core\model\types.h kAppVersion is embedded; refusing to package a stale executable." -f `
            $Label, $ExpectedVersion, $Path, $(if ($seen.Count -gt 0) { $seen -join ', ' } else { 'none' }))
    }
    if ($actual -ne $ExpectedVersion) {
        throw ("{0} version mismatch: executable embeds kAppVersion '{1}' but CMakeLists.txt project VERSION is '{2}'. Rebuild the GUI (or drop -SkipBuild) before packaging." -f `
            $Label, $actual, $ExpectedVersion)
    }
    return $actual
}

# Verify the archive contains the required entries and none of the removed
# standalone Seeds page artifacts (screenshot-seeds.* / SeedsPage.*).
function Assert-ZipContents {
    param([string]$ZipPath, [string]$ExpectedVersion, [string[]]$Locales)
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zip = $null
    try {
        $zip = [System.IO.Compression.ZipFile]::OpenRead($ZipPath)
        $names = @($zip.Entries | ForEach-Object { $_.FullName.Replace("\", "/") })
    } finally {
        if ($null -ne $zip) { $zip.Dispose() }
    }
    $seedEntries = @($names | Where-Object { $_ -match '(?i)(screenshot-seeds|seedspage)' })
    if ($seedEntries.Count -gt 0) {
        throw ("Archive contains removed Seeds page artifact(s): {0}. The standalone Seeds page was removed; clean docs\images and the build QML metadata before packaging." -f `
            (($seedEntries | Select-Object -First 5) -join ', '))
    }
    $required = @(
        "WitchFinder.exe", "WitchFinderBedrock.dll", "WitchFinder/qmldir",
        "README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md",
        "docs/USAGE.md", "docs/release-notes-v$ExpectedVersion.md"
    )
    foreach ($loc in $Locales) { $required += "i18n/$loc.qm" }
    $namesLower = @{}
    foreach ($n in $names) { $namesLower[$n.ToLowerInvariant()] = $true }
    $missing = @($required | Where-Object { -not $namesLower.ContainsKey($_.ToLowerInvariant()) })
    if ($missing.Count -gt 0) {
        throw ("Archive is missing required entries: {0}" -f ($missing -join ', '))
    }
    $imgCount = @($names | Where-Object { $_ -match '^docs/images/.+\.png$' }).Count
    if ($imgCount -lt 1) { throw "Archive contains no docs/images/*.png screenshots: $ZipPath" }
    $licCount = @($names | Where-Object { $_ -match '^licenses/.+' -and -not $_.EndsWith('/') }).Count
    if ($licCount -lt 1) { throw "Archive contains no licenses/* files: $ZipPath" }
    Write-Host "==> Archive contents OK: $($names.Count) entries; required exe/DLL/qmldir/docs/locales present; no SeedsPage/screenshot-seeds; $imgCount image(s), $licCount license file(s)"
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

# ---------------------------------------------------------------------------
# 1) Version + release inputs.  Fail fast before building or touching dist\.
# ---------------------------------------------------------------------------
$cmakePath = Join-Path $root "CMakeLists.txt"
Assert-RequiredFile $cmakePath "CMakeLists.txt"
$cmakeText = [System.IO.File]::ReadAllText($cmakePath, [System.Text.Encoding]::UTF8)
if ($cmakeText -notmatch 'project\s*\(\s*WitchFinder\s+VERSION\s+([0-9]+\.[0-9]+\.[0-9]+)') {
    throw "Cannot parse project(WitchFinder VERSION x.y.z) from $cmakePath"
}
$version = $Matches[1]

$typesPath = Join-Path $root "src\core\model\types.h"
Assert-RequiredFile $typesPath "version header src\core\model\types.h"
$typesText = [System.IO.File]::ReadAllText($typesPath, [System.Text.Encoding]::UTF8)
if ($typesText -notmatch 'kAppVersion\s*=\s*"([^"]+)"') {
    throw "Cannot parse kAppVersion from $typesPath"
}
$declaredVersion = $Matches[1]
if ($declaredVersion -ne $version) {
    throw "Version mismatch: CMakeLists.txt project VERSION is $version but src\core\model\types.h kAppVersion is $declaredVersion. Align both before packaging."
}
Write-Host "==> Version: $version (CMakeLists.txt == src\core\model\types.h kAppVersion)"

$rootDocs = @("README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md")
foreach ($rel in $rootDocs) { Assert-RequiredFile (Join-Path $root $rel) $rel }

$usageRel = "docs\USAGE.md"
Assert-RequiredFile (Join-Path $root $usageRel) $usageRel

$releaseNotesRel = "docs\release-notes-v$version.md"
$releaseNotesPath = Join-Path $root $releaseNotesRel
if (-not (Test-Path -LiteralPath $releaseNotesPath -PathType Leaf)) {
    throw "Missing required release notes for v${version}: $releaseNotesPath (name derived from CMakeLists.txt project VERSION). Create it before packaging."
}

$licensesDir = Join-Path $root "licenses"
Assert-RequiredDir $licensesDir "licenses directory"
$licenseFiles = @(Get-ChildItem -LiteralPath $licensesDir -Recurse -File -Force -ErrorAction SilentlyContinue)
if ($licenseFiles.Count -eq 0) { throw "Required licenses directory is empty: $licensesDir" }

$imagesDir = Join-Path $root "docs\images"
Assert-RequiredDir $imagesDir "docs\images directory"
$imageFiles = @(Get-ChildItem -LiteralPath $imagesDir -Recurse -File -Force -ErrorAction SilentlyContinue)
$pngFiles = @($imageFiles | Where-Object { $_.Extension -ieq ".png" })
if ($pngFiles.Count -eq 0) { throw "Required docs\images has no PNG screenshots: $imagesDir" }
$seedImages = @($imageFiles | Where-Object { $_.Name -match '(?i)^screenshot-seeds' -or $_.Name -match '(?i)seedspage' })
if ($seedImages.Count -gt 0) {
    throw ("Removed Seeds page artifact(s) found under docs\images: {0}. The standalone Seeds page was removed; delete these files (do not ship screenshot-seeds.png)." -f `
        (($seedImages | ForEach-Object { $_.Name }) -join ', '))
}
foreach ($rel in @("README.md", $usageRel)) {
    $docText = [System.IO.File]::ReadAllText((Join-Path $root $rel), [System.Text.Encoding]::UTF8)
    if ($docText -match '(?i)!\[[^\]]*\]\([^)]*screenshot-seeds[^)]*\)') {
        throw "User documentation $rel still embeds the removed screenshot 'screenshot-seeds.png'. Update the image link before packaging."
    }
}

$i18nDir = Join-Path $root "i18n"
Assert-RequiredDir $i18nDir "i18n source directory"
$tsFiles = @(Get-ChildItem -LiteralPath $i18nDir -Filter "*.ts" -File -ErrorAction SilentlyContinue)
if ($tsFiles.Count -eq 0) { throw "No i18n\*.ts translation sources found in $i18nDir" }
$locales = @($tsFiles | ForEach-Object { $_.BaseName } | Sort-Object -Unique)

$qmlDir = Join-Path $root "src\ui\qml"
Assert-RequiredDir $qmlDir "QML source directory (windeployqt --qmldir)"

Write-Host ("==> Release inputs OK: {0} root docs, USAGE, release notes v{1}, {2} screenshot(s), {3} license file(s), {4} locale(s) [{5}]" -f `
    $rootDocs.Count, $version, $pngFiles.Count, $licenseFiles.Count, $locales.Count, ($locales -join ', '))

# ---------------------------------------------------------------------------
# 2) Build (optional) and build-output validation.
# ---------------------------------------------------------------------------
if (-not $SkipBuild) {
    $buildArgs = @{ SkipTests = $SkipTests; BuildDir = $BuildDir }
    if ($QtPrefix) { $buildArgs.QtPrefix = $QtPrefix }
    & (Join-Path $PSScriptRoot "build.ps1") @buildArgs
    if ($LASTEXITCODE -ne 0) { throw "build.ps1 failed ($LASTEXITCODE)." }
}

$staleHint = if ($SkipBuild) {
    "With -SkipBuild this would package a stale artifact; rebuild first (scripts\build.ps1 -SkipTests) or drop -SkipBuild."
} else {
    "The build did not refresh it; rebuild before packaging."
}

Assert-RequiredFile $exe "build executable (build first or drop -SkipBuild)"
# Version first: a bumped CMake/types.h with an old exe should say "version mismatch".
$exeVersion = Assert-ExeVersion -Path $exe -ExpectedVersion $version -Label "build\bin\Release\WitchFinder.exe"
$newestInput = Get-NewestBuildInput -RepoRoot $root
Assert-OutputFresh -OutputPath $exe -Label "WitchFinder.exe" -NewestInput $newestInput -Hint $staleHint
Write-Host "==> Build exe OK: kAppVersion=$exeVersion, not older than build inputs"

Assert-RequiredFile $bedrockDll "Bedrock worldgen DLL (build first)"
$newestBedrock = Get-NewestBedrockInput -RepoRoot $root
Assert-OutputFresh -OutputPath $bedrockDll -Label "WitchFinderBedrock.dll" -NewestInput $newestBedrock -Hint $staleHint

Assert-RequiredDir $moduleDir "QML module metadata directory"
$qmldirPath = Join-Path $moduleDir "qmldir"
Assert-RequiredFile $qmldirPath "QML module metadata (WitchFinder\qmldir)"
$staleModule = @(Get-ChildItem -LiteralPath $moduleDir -Recurse -File -Force -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '(?i)seedspage|screenshot-seeds' })
if ($staleModule.Count -gt 0) {
    throw ("Stale removed Seeds page file(s) in build\WitchFinder: {0}. Rebuild/clean the QML module metadata before packaging." -f `
        (($staleModule | Select-Object -First 5 | ForEach-Object { $_.FullName }) -join ', '))
}
$qmldirText = [System.IO.File]::ReadAllText($qmldirPath, [System.Text.Encoding]::UTF8)
if ($qmldirText -match '(?i)seedspage|screenshot-seeds') {
    throw "Stale removed Seeds page reference in ${qmldirPath}. Rebuild the QML module metadata before packaging."
}

Assert-RequiredDir $qmDir "compiled translations directory (build\i18n)"
$missingQm = @()
$staleQm = @()
foreach ($loc in $locales) {
    $qmPath = Join-Path $qmDir "$loc.qm"
    $tsPath = Join-Path $i18nDir "$loc.ts"
    if (-not (Test-Path -LiteralPath $qmPath -PathType Leaf)) { $missingQm += "$loc.qm"; continue }
    if ((Get-Item -LiteralPath $qmPath).LastWriteTimeUtc -lt (Get-Item -LiteralPath $tsPath).LastWriteTimeUtc) { $staleQm += $loc }
}
if ($missingQm.Count -gt 0) {
    throw ("Compiled translation(s) missing in ${qmDir}: {0}. Build first (lrelease) - {1} locale(s) expected from i18n\*.ts." -f `
        ($missingQm -join ', '), $locales.Count)
}
if ($staleQm.Count -gt 0) {
    throw ("Compiled translation(s) older than their .ts source: {0} (build\i18n). Rebuild first (lrelease) or drop -SkipBuild." -f `
        ($staleQm -join ', '))
}
Write-Host "==> Build outputs OK: Bedrock DLL fresh, QML module metadata clean, $($locales.Count) compiled translation(s) fresh"

# Resolve Qt before touching dist\ so a missing windeployqt cannot destroy the
# previous staged folder.
$qt = Find-QtPrefix -Requested $QtPrefix
$windeployqt = Join-Path $qt "bin\windeployqt.exe"

# ---------------------------------------------------------------------------
# 3) Stage dist\WitchFinder (only after every input/build check passed).
# ---------------------------------------------------------------------------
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
Copy-Item -LiteralPath $bedrockDll -Destination (Join-Path $appDir "WitchFinderBedrock.dll") -Force

# The QML module's qmldir/qmltypes metadata is loaded from a "WitchFinder"
# directory next to the executable (QML code itself is embedded in the exe).
Copy-Item -LiteralPath $moduleDir -Destination (Join-Path $appDir $appName) -Recurse -Force

$previousErrorAction = $ErrorActionPreference
$ErrorActionPreference = "Continue"
$deployOutput = & $windeployqt --release --no-translations --qmldir "$qmlDir" --dir $appDir (Join-Path $appDir "$appName.exe") 2>&1
$deployCode = $LASTEXITCODE
$ErrorActionPreference = $previousErrorAction
$deployOutput | ForEach-Object { Write-Host $_ }
if ($deployCode -ne 0) { throw "windeployqt failed ($deployCode)." }

# External translations are copied separately and remain plain files on disk.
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

# Documentation and licenses (required root docs were validated above).
foreach ($f in $rootDocs) {
    Copy-Item -LiteralPath (Join-Path $root $f) -Destination $appDir -Force
}
New-Item -ItemType Directory -Force -Path (Join-Path $appDir "docs") | Out-Null
Copy-Item -LiteralPath (Join-Path $root $usageRel) -Destination (Join-Path $appDir "docs\USAGE.md") -Force
Copy-Item -LiteralPath $releaseNotesPath -Destination (Join-Path $appDir $releaseNotesRel) -Force

# Optional developer / research docs.  Versioned audit reports are discovered
# dynamically so a future release does not need a hard-coded 0.5.13 file list.
$optionalDocs = @(
    "docs\dev-workflow.md",
    "docs\research\README.md",
    "docs\research\opencl-gpu-feasibility.md",
    "docs\research\cpu-full-map-limit.md",
    "docs\research\v0.3.3-java-26.3-reverse-engineering.md"
)
$auditDocs = @(Get-ChildItem -LiteralPath (Join-Path $root "docs") -Filter "bug-audit-v*.md" -File -ErrorAction SilentlyContinue |
    Sort-Object Name | ForEach-Object { "docs\" + $_.Name })
foreach ($doc in @($optionalDocs) + @($auditDocs)) {
    $srcDoc = Join-Path $root $doc
    if (Test-Path -LiteralPath $srcDoc -PathType Leaf) {
        $dstDoc = Join-Path $appDir $doc
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $dstDoc) | Out-Null
        Copy-Item -LiteralPath $srcDoc -Destination $dstDoc -Force
    }
}
Copy-Item -LiteralPath $imagesDir -Destination (Join-Path $appDir "docs\images") -Recurse -Force
Copy-Item -LiteralPath $licensesDir -Destination (Join-Path $appDir "licenses") -Recurse -Force

# ---------------------------------------------------------------------------
# 4) Post-stage validation (catches windeployqt / copy omissions early).
# ---------------------------------------------------------------------------
$stagedExe = Join-Path $appDir "$appName.exe"
$stagedVersion = Assert-ExeVersion -Path $stagedExe -ExpectedVersion $version -Label "staged dist\WitchFinder\WitchFinder.exe"
$exeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $exe).Hash
$stagedExeHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $stagedExe).Hash
if ($stagedExeHash -ne $exeHash) { throw "Staged executable does not match build executable: $stagedExe" }

$requiredStaged = @(
    "$appName.exe", "WitchFinderBedrock.dll", "$appName\qmldir",
    "Qt6Core.dll", "Qt6Gui.dll", "Qt6Qml.dll", "Qt6Quick.dll", "Qt6QuickControls2.dll", "Qt6Network.dll",
    "platforms\qwindows.dll",
    "README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md",
    "docs\USAGE.md", $releaseNotesRel
)
foreach ($loc in $locales) { $requiredStaged += "i18n\$loc.qm" }
$missingStaged = @()
foreach ($rel in $requiredStaged) {
    if (-not (Test-Path -LiteralPath (Join-Path $appDir $rel) -PathType Leaf)) { $missingStaged += $rel }
}
if ($missingStaged.Count -gt 0) {
    throw ("Staged package is incomplete; missing: {0}. windeployqt or the copy step did not produce the expected files." -f ($missingStaged -join ', '))
}
$stagedSeeds = @(Get-ChildItem -LiteralPath (Join-Path $appDir "docs\images") -Recurse -File -Force -ErrorAction SilentlyContinue |
    Where-Object { $_.Name -match '(?i)screenshot-seeds|seedspage' })
if ($stagedSeeds.Count -gt 0) {
    throw ("Staged docs\images still contains removed Seeds page artifact(s): {0}" -f (($stagedSeeds | ForEach-Object { $_.Name }) -join ', '))
}
$stagedImages = @(Get-ChildItem -LiteralPath (Join-Path $appDir "docs\images") -Filter "*.png" -File -ErrorAction SilentlyContinue)
if ($stagedImages.Count -lt 1) { throw "Staged docs\images has no PNG screenshots: $appDir" }
$stagedLicenses = @(Get-ChildItem -LiteralPath (Join-Path $appDir "licenses") -Recurse -File -ErrorAction SilentlyContinue)
if ($stagedLicenses.Count -lt 1) { throw "Staged licenses directory is empty: $appDir" }
Write-Host "==> Staged package OK: dist exe $stagedVersion matches build exe (SHA256), required runtime/docs/locales present, no Seeds screenshot"

# ---------------------------------------------------------------------------
# 5) Archive + sidecar + archive content validation.
# ---------------------------------------------------------------------------
$zip = Join-Path $distRoot "$appName-v$version-win64.zip"
if (Test-Path -LiteralPath $zip) { Remove-Item -LiteralPath $zip -Force }
Compress-Archive -Path (Join-Path $appDir "*") -DestinationPath $zip -CompressionLevel Optimal
if (-not (Test-Path -LiteralPath $zip)) { throw "Zip creation failed: $zip" }
Assert-ZipContents -ZipPath $zip -ExpectedVersion $version -Locales $locales

Write-Host "==> Portable folder: $appDir"
Write-Host "==> Archive: $zip"
$zipHash = (Get-FileHash -Algorithm SHA256 -LiteralPath $zip).Hash
Set-Content -LiteralPath "$zip.sha256" -Value ("{0}  {1}" -f $zipHash, (Split-Path -Leaf $zip)) -Encoding ASCII
Get-FileHash -Algorithm SHA256 -LiteralPath $zip, (Join-Path $appDir "$appName.exe") |
    ForEach-Object { Write-Host ("    {0}  {1}" -f $_.Hash, $_.Path) }
Write-Host "    SHA256 sidecar: $zip.sha256"
