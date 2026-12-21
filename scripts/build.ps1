<#
.SYNOPSIS
    Configure, build and test WitchFinder (v0.5).

.DESCRIPTION
    Windows + MSVC + Qt 6 (msvc2022_64). The Java cubiomes port is compiled as
    C++ into the project; Bedrock cubiomes is an isolated C DLL
    (WitchFinderBedrock.dll). The reference/cubiomes submodule is NOT built.

    Examples:
      pwsh -File scripts/build.ps1
      pwsh -File scripts/build.ps1 -NoGui
      pwsh -File scripts/build.ps1 -QtPrefix C:\Qt\6.11.2\msvc2022_64
#>
[CmdletBinding()]
param(
    [string]$BuildDir = "",
    [string]$QtPrefix = "",
    [string]$Generator = "",
    [switch]$NoGui,
    [switch]$SkipTests
)

$ErrorActionPreference = "Stop"
$root = Split-Path -Parent $PSScriptRoot
if (-not $BuildDir) { $BuildDir = Join-Path $root "build" }

function Find-CMake {
    $candidates = @()
    if ($env:CMAKE_EXE) { $candidates += $env:CMAKE_EXE }
    $cmd = Get-Command cmake -ErrorAction SilentlyContinue
    if ($cmd) { $candidates += $cmd.Source }
    $vswhere = Join-Path ${env:ProgramFiles(x86)} "Microsoft Visual Studio\Installer\vswhere.exe"
    if (Test-Path $vswhere) {
        $vs = & $vswhere -latest -products * -property installationPath 2>$null
        if ($vs) { $candidates += Join-Path $vs "Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe" }
    }
    $candidates += @(
        "D:\Visual Studio\Visual Studio\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
        "C:\Program Files\CMake\bin\cmake.exe",
        "C:\Program Files (x86)\CMake\bin\cmake.exe"
    )
    foreach ($c in $candidates) {
        if ($c -and (Test-Path -LiteralPath $c)) { return $c }
    }
    throw "CMake was not found. Install CMake or set CMAKE_EXE."
}

function Find-QtPrefix {
    param([string]$Requested)
    $candidates = @()
    if ($Requested) { $candidates += $Requested }
    if ($env:QT_PREFIX) { $candidates += $env:QT_PREFIX }
    if ($env:CMAKE_PREFIX_PATH) { $candidates += ($env:CMAKE_PREFIX_PATH -split ';') }
    $candidates += @("C:\Qt\6.11.2\msvc2022_64", "C:\Qt\6.10.0\msvc2022_64", "C:\Qt\6.9.0\msvc2022_64")
    if (Test-Path "C:\Qt") {
        $candidates += (Get-ChildItem "C:\Qt" -Directory -ErrorAction SilentlyContinue |
            Where-Object { $_.Name -match '^6\.' } |
            ForEach-Object { Get-ChildItem $_.FullName -Directory -ErrorAction SilentlyContinue } |
            Where-Object { $_.Name -match '^msvc.*_64$' } |
            Sort-Object FullName -Descending |
            Select-Object -ExpandProperty FullName)
    }
    foreach ($c in $candidates) {
        if ($c -and (Test-Path (Join-Path $c "lib\cmake\Qt6\Qt6Config.cmake"))) { return $c }
    }
    return ""
}

$cmake = Find-CMake
Write-Host "==> CMake: $cmake"
& $cmake --version | Select-Object -First 1

if (-not $Generator) {
    $help = (& $cmake --help) -join "`n"
    foreach ($g in @("Visual Studio 18 2026", "Visual Studio 17 2022", "Visual Studio 16 2019")) {
        if ($help -match [regex]::Escape($g)) { $Generator = $g; break }
    }
    if (-not $Generator) {
        throw "No supported Visual Studio generator found. Pass -Generator explicitly (e.g. 'Visual Studio 17 2022')."
    }
}
Write-Host "==> Generator: $Generator"

$configureArgs = @("-S", $root, "-B", $BuildDir, "-G", $Generator, "-A", "x64")
if ($NoGui) {
    $configureArgs += "-DWITCHFINDER_BUILD_GUI=OFF"
} else {
    $qt = Find-QtPrefix -Requested $QtPrefix
    if (-not $qt) {
        throw "Qt 6 (msvc2022_64) was not found. Pass -QtPrefix or set QT_PREFIX. Use -NoGui to build only core/tests."
    }
    Write-Host "==> Qt: $qt"
    $configureArgs += "-DCMAKE_PREFIX_PATH=$qt"
}
$configureArgs += "-DWITCHFINDER_BUILD_TESTS=ON"

& $cmake @configureArgs
if ($LASTEXITCODE -ne 0) { throw "CMake configure failed ($LASTEXITCODE)." }

& $cmake --build $BuildDir --config Release --parallel
if ($LASTEXITCODE -ne 0) { throw "CMake build failed ($LASTEXITCODE)." }

if (-not $SkipTests) {
    $tests = Join-Path $BuildDir "bin\Release\witchfinder_tests.exe"
    if (-not (Test-Path -LiteralPath $tests)) { throw "Test executable missing: $tests" }
    & $tests
    if ($LASTEXITCODE -ne 0) { throw "witchfinder_tests failed ($LASTEXITCODE)." }
}

Write-Host "==> Build complete: $BuildDir"
