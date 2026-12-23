#requires -Version 5.1
<#
.SYNOPSIS
    Build and run the headless QmlBridge regression probe (v0.5.14 APP-18).

.DESCRIPTION
    One-command wrapper around tests\bridge_probe (an independent CMake project;
    the root CMakeLists.txt is not touched).  It compiles the current
    src\ui\qml_bridge.cpp against an existing GUI build's static libraries and
    runs the probe once per scenario in its own process with QGuiApplication on
    the offscreen platform -- no window, no QML, no input, nothing pops up.

    Coverage (11 scenarios / 125 checks):
      gpu-signals    (26)  APP-01 gpuChanged on platform/tier/mode/GPU/probe changes
      env-log-detailed(18) APP-02/03/04/19 env locale + log hooks before the first line
      env-log-brief  (14)  APP-02 Brief hides DEBUG; APP-19 env log hooks
      saved-locale-log(13) APP-03 saved ui/language is used before the startup log
      welcome        (13)  APP-11 terminal welcome re-translation lifecycle
      radius-switch  (15)  APP-12 invalid saved radius on platform switch
      feedback-cap   (10)  APP-14 feedback entries + copy-all text capped at 2000
      seed-running    (8)  APP-15 seed while running / blocked start errorKind
      probe-time      (1)  GPU preflight duration (informational + completion)
      probe-close     (4)  APP-16 shutdown() with a probe in flight (bounded wait)
      probe-destroy   (3)  APP-16 destructor with a probe in flight (detach, no UAF)

    Isolation: the probe itself uses a per-scenario ini QSettings file under
    <OutDir>\cfg\<scenario> (WF_PROBE_CFG) and QStandardPaths test mode for its
    log directory.  In addition this runner backs up and restores the real
    HKCU\Software\PillerBean registry tree, every WITCHFINDER_*/WF_* env var it
    touches, %LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache and the
    test-mode log tree (%LOCALAPPDATA%\qttest\PillerBean\WitchFinder).  The
    OpenCL cache is restored byte-for-byte afterwards.

    Output: <OutDir>\<scenario>.txt (stdout + stderr), <OutDir>\_build.log,
    <OutDir>\_summary.txt and a final "BRIDGE PROBE PASSED (N scenarios, M
    checks)" line that scripts\selfcheck.ps1 parses.  Exit code 0 only if every
    selected scenario exits 0 with 0 failed checks.

.PARAMETER RepoRoot
    Repository root (default: parent of tests\).

.PARAMETER AppBuildDir
    Existing GUI CMake build directory providing the static libraries,
    WitchFinderBedrock.dll and i18n\*.qm.  Default: <repo>\build when it has
    Release\witchfinder_app.lib, otherwise <repo>\build-app-v0514.

.PARAMETER BuildDir
    CMake build directory for the probe itself (default: <repo>\build-bridge,
    separate from the GUI build so it never competes for WitchFinder.exe).

.PARAMETER QtPrefix
    Qt 6 msvc2022_64 prefix.  Default: $env:QT_PREFIX, then
    C:\Qt\6.11.2\msvc2022_64.

.PARAMETER OutDir
    Evidence directory (default: <repo>\_scratch\bridge-probe).

.PARAMETER Only
    Regex filter on scenario names (targeted runs).

.PARAMETER NoBuild
    Reuse an existing probe exe in BuildDir (skip cmake configure/build).

.PARAMETER KeepConfig
    Keep the per-scenario QSettings ini directories under <OutDir>\cfg.

.PARAMETER ScenarioTimeoutSeconds
    Per-scenario wall-clock limit (default 90 s; cold OpenCL compiles can be slow).
#>
[CmdletBinding()]
param(
    [string]$RepoRoot = "",
    [string]$AppBuildDir = "",
    [string]$BuildDir = "",
    [string]$QtPrefix = "",
    [string]$OutDir = "",
    [string]$Only = "",
    [switch]$NoBuild,
    [switch]$KeepConfig,
    [int]$ScenarioTimeoutSeconds = 90
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

if (-not $RepoRoot) { $RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path }
$RepoRoot = (Resolve-Path -LiteralPath $RepoRoot).Path

if (-not $QtPrefix) {
    if ($env:QT_PREFIX -and (Test-Path -LiteralPath $env:QT_PREFIX)) { $QtPrefix = $env:QT_PREFIX }
    elseif (Test-Path -LiteralPath "C:\Qt\6.11.2\msvc2022_64") { $QtPrefix = "C:\Qt\6.11.2\msvc2022_64" }
    else { throw "Qt 6 prefix not found. Pass -QtPrefix (e.g. C:\Qt\6.11.2\msvc2022_64) or set QT_PREFIX." }
}
$QtPrefix = (Resolve-Path -LiteralPath $QtPrefix).Path
if (-not (Test-Path -LiteralPath (Join-Path $QtPrefix "lib\cmake\Qt6\Qt6Config.cmake"))) {
    throw "Qt prefix does not look like a Qt 6 installation: $QtPrefix"
}

if (-not $AppBuildDir) {
    $preferred = Join-Path $RepoRoot "build"
    $fallback = Join-Path $RepoRoot "build-app-v0514"
    if (Test-Path -LiteralPath (Join-Path $preferred "Release\witchfinder_app.lib")) { $AppBuildDir = $preferred }
    elseif (Test-Path -LiteralPath (Join-Path $fallback "Release\witchfinder_app.lib")) { $AppBuildDir = $fallback }
    else { $AppBuildDir = $preferred }
}
if (-not (Test-Path -LiteralPath $AppBuildDir)) { throw "AppBuildDir not found: $AppBuildDir" }
$AppBuildDir = (Resolve-Path -LiteralPath $AppBuildDir).Path
$AppBinDir = Join-Path $AppBuildDir "bin\Release"
$requiredInputs = @(
    "Release\witchfinder_app.lib", "Release\witchfinder_core.lib",
    "Release\witchfinder_cubiomes_port.lib", "Release\witchfinder_java263.lib",
    "bin\Release\WitchFinderBedrock.dll"
)
$missingInputs = @($requiredInputs | Where-Object { -not (Test-Path -LiteralPath (Join-Path $AppBuildDir $_)) })
if ($missingInputs.Count -gt 0) {
    throw ("AppBuildDir is not a complete GUI build ({0}); missing: {1}. Build the GUI first (scripts\build.ps1 -SkipTests) or pass -AppBuildDir <build dir>." -f $AppBuildDir, ($missingInputs -join ", "))
}
$cachePath = Join-Path $AppBuildDir "CMakeCache.txt"
$generator = "Visual Studio 18 2026"
$arch = "x64"
if (Test-Path -LiteralPath $cachePath) {
    $cacheText = [System.IO.File]::ReadAllText($cachePath)
    if ($cacheText -match '(?m)^CMAKE_GENERATOR:INTERNAL=(.+)$') { $generator = $Matches[1].Trim() }
    if ($cacheText -match '(?m)^CMAKE_GENERATOR_PLATFORM:INTERNAL=(.*)$') { $arch = $Matches[1].Trim() }
}

if (-not $BuildDir) { $BuildDir = Join-Path $RepoRoot "build-bridge" }
if (-not [System.IO.Path]::IsPathRooted($BuildDir)) { $BuildDir = Join-Path $RepoRoot $BuildDir }
if (-not $OutDir) { $OutDir = Join-Path $RepoRoot "_scratch\bridge-probe" }
if (-not [System.IO.Path]::IsPathRooted($OutDir)) { $OutDir = Join-Path $RepoRoot $OutDir }
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path

$probeSource = Join-Path $RepoRoot "tests\bridge_probe"
$exe = Join-Path $BuildDir "bin\Release\wf_bridge_probe.exe"
$buildLog = Join-Path $OutDir "_build.log"
$probeSrcMain = Join-Path $probeSource "main.cpp"
if (-not (Test-Path -LiteralPath $probeSrcMain)) { throw "probe source not found: $probeSrcMain" }
if (-not (Test-Path -LiteralPath (Join-Path $probeSource "CMakeLists.txt"))) { throw "probe CMakeLists.txt not found under $probeSource" }

# Scenarios: the same matrix as the v0.5.14 scratch app probe (11 scenarios).
$scenarios = @(
    @{ Name = "gpu-signals"; Scenario = "gpu-signals"; Env = @{} },
    @{ Name = "env-log-detailed"; Scenario = "startup-log"; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_LOG = "1"; WITCHFINDER_LOG_MODE = "detailed"; WF_SAVED_LOCALE = "zh_CN"; WF_EXPECT_LOCALE = "en"; WF_EXPECT_MODE = "detailed" } },
    @{ Name = "env-log-brief"; Scenario = "startup-log"; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_LOG = "1"; WITCHFINDER_LOG_MODE = "brief"; WF_SAVED_LOCALE = "zh_CN"; WF_EXPECT_LOCALE = "en"; WF_EXPECT_MODE = "brief" } },
    @{ Name = "saved-locale-log"; Scenario = "startup-log"; Env = @{ WITCHFINDER_LOG = "1"; WITCHFINDER_LOG_MODE = "brief"; WF_SAVED_LOCALE = "en"; WF_EXPECT_LOCALE = "en"; WF_EXPECT_MODE = "brief" } },
    @{ Name = "welcome"; Scenario = "welcome"; Env = @{} },
    @{ Name = "radius-switch"; Scenario = "radius-switch"; Env = @{} },
    @{ Name = "feedback-cap"; Scenario = "feedback-cap"; Env = @{} },
    @{ Name = "seed-running"; Scenario = "seed-running"; Env = @{} },
    @{ Name = "probe-time"; Scenario = "probe-time"; Env = @{} },
    @{ Name = "probe-close"; Scenario = "probe-close"; Env = @{} },
    @{ Name = "probe-destroy"; Scenario = "probe-destroy"; Env = @{} }
)
$selected = @($scenarios)
if ($Only) { $selected = @($selected | Where-Object { $_.Name -match $Only }) }
if ($selected.Count -eq 0) { throw "no probe scenario matched -Only '$Only'" }

$watchedEnv = @(
    "WITCHFINDER_LOCALE", "WITCHFINDER_LOG", "WITCHFINDER_LOG_MODE",
    "WF_SAVED_LOCALE", "WF_EXPECT_LOCALE", "WF_EXPECT_MODE", "WF_PROBE_CFG",
    "WF_GPU_DISABLE", "WF_GPU_FAIL_RUNTIME_ONCE", "WF_GPU_DEBUG", "WF_GPU_FORCE_FAIL", "WF_GPU_CHUNK"
)
$savedEnv = @{}
foreach ($k in $watchedEnv) { $savedEnv[$k] = [Environment]::GetEnvironmentVariable($k, "Process") }
$savedPath = $env:PATH
$savedQt = @{}
foreach ($k in @("QT_PLUGIN_PATH", "QT_QPA_PLATFORM", "QT_QPA_FONTDIR", "QT_QUICK_BACKEND")) {
    $savedQt[$k] = [Environment]::GetEnvironmentVariable($k, "Process")
}

$regNative = "HKCU\Software\PillerBean"
$regRoot = "HKCU:\Software\PillerBean"
$regBackup = Join-Path $OutDir "_qsettings-before.reg"
if (Test-Path -LiteralPath $regBackup) { Remove-Item -LiteralPath $regBackup -Force }
$hadReg = $false
$prevEap = $ErrorActionPreference
$ErrorActionPreference = "Continue"
& reg.exe query $regNative 2>$null | Out-Null
if ($LASTEXITCODE -eq 0) {
    $hadReg = $true
    & reg.exe export $regNative $regBackup /y 2>&1 | Out-Null
}
$ErrorActionPreference = $prevEap
if ($hadReg -and -not (Test-Path -LiteralPath $regBackup)) { throw "Failed to export existing $regNative to $regBackup" }

$localAppData = $env:LOCALAPPDATA
$cacheDir = Join-Path $localAppData "PillerBean\WitchFinder\opencl-cache"
$qtTestDir = Join-Path $localAppData "qttest\PillerBean\WitchFinder"
$backupRoot = Join-Path $OutDir "_backup"
if (Test-Path -LiteralPath $backupRoot) { Remove-Item -LiteralPath $backupRoot -Recurse -Force }
$cacheBackup = Join-Path $backupRoot "opencl-cache"
$qtTestBackup = Join-Path $backupRoot "qttest-WitchFinder"
$hadCache = Test-Path -LiteralPath $cacheDir
$hadQtTest = Test-Path -LiteralPath $qtTestDir
if ($hadCache) { Copy-Item -LiteralPath $cacheDir -Destination $cacheBackup -Recurse -Force }
if ($hadQtTest) { Copy-Item -LiteralPath $qtTestDir -Destination $qtTestBackup -Recurse -Force }

$totalChecks = 0
$totalFailed = 0
$ran = 0
$exitCode = 1
$runErrors = New-Object System.Collections.Generic.List[string]
$summaryLines = New-Object System.Collections.Generic.List[string]

try {
    # ---- build (independent project, separate build dir) -------------------
    if (-not $NoBuild) {
        $cmake = $null
        $cmd = Get-Command cmake -ErrorAction SilentlyContinue
        if ($cmd) { $cmake = $cmd.Path }
        if (-not $cmake) {
            foreach ($cand in @(
                "D:\Visual Studio\Visual Studio\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
                "C:\Program Files\Microsoft Visual Studio\2022\Community\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
                "C:\Program Files\Microsoft Visual Studio\2022\Professional\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe",
                "C:\Program Files\Microsoft Visual Studio\2022\Enterprise\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
            )) { if (Test-Path -LiteralPath $cand) { $cmake = $cand; break } }
        }
        if (-not $cmake) { throw "cmake.exe not found (add it to PATH or install the Visual Studio CMake component)." }
        $cfgArgs = @("-S", $probeSource, "-B", $BuildDir, "-G", $generator)
        if ($generator -like "Visual Studio*" -and $arch) { $cfgArgs += @("-A", $arch) }
        $cfgArgs += @("-DWF_APP_BUILD=$AppBuildDir", "-DCMAKE_PREFIX_PATH=$QtPrefix")
        Write-Host ("[INFO] configure: cmake -S {0} -B {1} -G `"{2}`" -A {3}" -f $probeSource, $BuildDir, $generator, $arch)
        & $cmake @cfgArgs *> $buildLog
        if ($LASTEXITCODE -ne 0) {
            $tail = @(Get-Content -LiteralPath $buildLog -Tail 25 -ErrorAction SilentlyContinue)
            throw ("cmake configure failed (exit {0}); see {1}`n{2}" -f $LASTEXITCODE, $buildLog, ($tail -join "`n"))
        }
        Write-Host ("[INFO] build: wf_bridge_probe (Release) in {0}" -f $BuildDir)
        & $cmake --build $BuildDir --config Release --target wf_bridge_probe --parallel *>> $buildLog
        if ($LASTEXITCODE -ne 0) {
            $tail = @(Get-Content -LiteralPath $buildLog -Tail 30 -ErrorAction SilentlyContinue)
            throw ("cmake build failed (exit {0}); see {1}`n{2}" -f $LASTEXITCODE, $buildLog, ($tail -join "`n"))
        }
    }
    if (-not (Test-Path -LiteralPath $exe)) { throw "probe exe not found: $exe (run without -NoBuild)" }
    Write-Host ("[INFO] app build: {0}" -f $AppBuildDir)
    Write-Host ("[INFO] probe exe: {0}" -f $exe)
    Write-Host ("[INFO] out: {0}; scenarios={1}" -f $OutDir, $selected.Count)

    # ---- offscreen Qt environment (no window is created) ---------------------
    $env:PATH = (Join-Path $QtPrefix "bin") + ";" + $env:PATH
    $env:QT_PLUGIN_PATH = Join-Path $QtPrefix "plugins"
    $env:QT_QPA_PLATFORM = "offscreen"
    $env:QT_QPA_FONTDIR = "C:\Windows\Fonts"
    $env:QT_QUICK_BACKEND = "software"

    # ---- run one process per scenario ---------------------------------------
    $allSw = [System.Diagnostics.Stopwatch]::StartNew()
    foreach ($s in $selected) {
        $ran++
        $name = [string]$s.Name
        $scenario = [string]$s.Scenario
        $cfg = Join-Path $OutDir ("cfg\" + $name)
        if (Test-Path -LiteralPath $cfg) { Remove-Item -LiteralPath $cfg -Recurse -Force }
        New-Item -ItemType Directory -Force -Path $cfg | Out-Null
        foreach ($k in $watchedEnv) { [Environment]::SetEnvironmentVariable($k, $null, "Process") }
        foreach ($k in $s.Env.Keys) { [Environment]::SetEnvironmentVariable($k, [string]$s.Env[$k], "Process") }
        $env:WF_PROBE_CFG = $cfg

        $outFile = Join-Path $OutDir ($name + ".txt")
        $errFile = Join-Path $OutDir ($name + ".stderr.txt")
        foreach ($p in @($outFile, $errFile)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }

        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $exe
        $psi.Arguments = '--scenario "' + $scenario + '"'
        $psi.WorkingDirectory = $AppBinDir
        $psi.UseShellExecute = $false
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.CreateNoWindow = $true
        $psi.StandardOutputEncoding = [System.Text.Encoding]::UTF8
        $psi.StandardErrorEncoding = [System.Text.Encoding]::UTF8
        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $proc = [System.Diagnostics.Process]::Start($psi)
        $outTask = $proc.StandardOutput.ReadToEndAsync()
        $errTask = $proc.StandardError.ReadToEndAsync()
        $finished = $proc.WaitForExit($ScenarioTimeoutSeconds * 1000)
        if (-not $finished) { try { $proc.Kill() } catch { }; try { $proc.WaitForExit(5000) | Out-Null } catch { } }
        $sw.Stop()
        $code = -1
        if ($finished) { try { $code = $proc.ExitCode } catch { $code = -1 } }

        $text = ""
        $errText = ""
        try { $text = [string]$outTask.Result } catch { $text = "" }
        try { $errText = [string]$errTask.Result } catch { $errText = "" }
        [System.IO.File]::WriteAllText($outFile, $text, (New-Object System.Text.UTF8Encoding($false)))
        [System.IO.File]::WriteAllText($errFile, $errText, (New-Object System.Text.UTF8Encoding($false)))

        $passCount = @([regex]::Matches($text, '\[PASS\]')).Count
        $failCount = @([regex]::Matches($text, '\[FAIL\]')).Count
        $rm = [regex]::Match($text, 'RESULT scenario=(\S+) checks=(\d+) failed=(\d+) rc=(-?\d+)')
        $checks = 0; $reportedFailed = -1; $reportedRc = -1; $reportedName = ""
        if ($rm.Success) {
            $reportedName = $rm.Groups[1].Value
            $checks = [int]$rm.Groups[2].Value
            $reportedFailed = [int]$rm.Groups[3].Value
            $reportedRc = [int]$rm.Groups[4].Value
        }
        $ok = $finished -and ($code -eq 0) -and $rm.Success -and ($reportedName -eq $scenario) -and ($reportedFailed -eq 0) -and ($reportedRc -eq 0) -and ($checks -gt 0) -and ($failCount -eq 0) -and ($passCount -eq $checks)
        $totalChecks += $checks
        if (-not $ok) {
            $totalFailed += [Math]::Max($failCount, 1)
            $why = "rc=$code completed=$finished checks=$checks pass=$passCount fail=$failCount RESULT-failed=$reportedFailed"
            $runErrors.Add(("{0}: {1}" -f $name, $why))
            $failLines = @($text -split "`r?`n" | Where-Object { $_ -match '^\[FAIL\]' } | Select-Object -First 8)
            foreach ($fl in $failLines) { $runErrors.Add("  " + $fl) }
        }
        $line = "{0,-20} rc={1} wall={2,6}ms checks={3,3} pass={4,3} fail={5} stderr={6}" -f $name, $code, $sw.ElapsedMilliseconds, $checks, $passCount, $failCount, $errText.Length
        Write-Host $line
        $summaryLines.Add($line)
    }
    $allSw.Stop()
    $summaryLines.Add("")
    $summaryLines.Add(("bridge probe: {0} scenario(s), {1} checks, {2} failed check(s), {3} ms" -f $ran, $totalChecks, $totalFailed, $allSw.ElapsedMilliseconds))
    if ($errText -and $errText.Length -gt 0) { Write-Host ("[INFO] last scenario stderr: " + $errText.Substring(0, [Math]::Min(300, $errText.Length))) }
    if ($ran -eq $selected.Count -and $totalFailed -eq 0 -and $runErrors.Count -eq 0) { $exitCode = 0 } else { $exitCode = 1 }
} catch {
    $exitCode = 1
    Write-Host ("[FAIL] bridge probe run failed: " + $_.Exception.Message) -ForegroundColor Red
    $runErrors.Add($_.Exception.Message) | Out-Null
    $summaryLines.Add("ERROR: " + $_.Exception.Message)
} finally {
    # ---- restore env / QSettings / OpenCL cache / test-mode logs -----------
    foreach ($k in $watchedEnv) {
        $v = $savedEnv[$k]
        if ($null -ne $v) { [Environment]::SetEnvironmentVariable($k, [string]$v, "Process") }
        else { [Environment]::SetEnvironmentVariable($k, $null, "Process") }
    }
    $env:PATH = $savedPath
    foreach ($k in $savedQt.Keys) {
        $v = $savedQt[$k]
        if ($null -ne $v) { [Environment]::SetEnvironmentVariable($k, [string]$v, "Process") }
        else { [Environment]::SetEnvironmentVariable($k, $null, "Process") }
    }
    try {
        $ErrorActionPreference = "Continue"
        if ($hadReg -and (Test-Path -LiteralPath $regBackup)) {
            & reg.exe delete $regNative /f 2>$null | Out-Null
            & reg.exe import $regBackup 2>&1 | Out-Null
        } else {
            & reg.exe delete $regNative /f 2>$null | Out-Null
        }
        $ErrorActionPreference = $prevEap
    } catch { }
    if ($hadCache) {
        if (Test-Path -LiteralPath $cacheDir) { Remove-Item -LiteralPath $cacheDir -Recurse -Force }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $cacheDir) | Out-Null
        Copy-Item -LiteralPath $cacheBackup -Destination $cacheDir -Recurse -Force
    } elseif (Test-Path -LiteralPath $cacheDir) {
        Remove-Item -LiteralPath $cacheDir -Recurse -Force
    }
    if ($hadQtTest) {
        if (Test-Path -LiteralPath $qtTestDir) { Remove-Item -LiteralPath $qtTestDir -Recurse -Force }
        New-Item -ItemType Directory -Force -Path (Split-Path -Parent $qtTestDir) | Out-Null
        Copy-Item -LiteralPath $qtTestBackup -Destination $qtTestDir -Recurse -Force
    } elseif (Test-Path -LiteralPath $qtTestDir) {
        Remove-Item -LiteralPath $qtTestDir -Recurse -Force
    }
    if (Test-Path -LiteralPath $backupRoot) { Remove-Item -LiteralPath $backupRoot -Recurse -Force }
    if (Test-Path -LiteralPath $regBackup) { Remove-Item -LiteralPath $regBackup -Force }
    if ($exitCode -eq 0 -and -not $KeepConfig) {
        $cfgRoot = Join-Path $OutDir "cfg"
        if (Test-Path -LiteralPath $cfgRoot) { Remove-Item -LiteralPath $cfgRoot -Recurse -Force }
    }
}

$summaryLines.Add(("exitCode: {0}; failures: {1}" -f $exitCode, $runErrors.Count))
foreach ($e in $runErrors) { $summaryLines.Add("FAIL: " + $e) }
[System.IO.File]::WriteAllLines((Join-Path $OutDir "_summary.txt"), $summaryLines.ToArray(), (New-Object System.Text.UTF8Encoding($false)))

Write-Host ""
if ($exitCode -eq 0) {
    Write-Host ("BRIDGE PROBE PASSED ({0} scenarios, {1} checks)" -f $ran, $totalChecks) -ForegroundColor Green
    exit 0
}
Write-Host ("BRIDGE PROBE FAILED ({0} failing scenario/check record(s), {1} checks)" -f $runErrors.Count, $totalChecks) -ForegroundColor Red
foreach ($e in @($runErrors | Select-Object -First 15)) { Write-Host ("  " + $e) -ForegroundColor Red }
Write-Host ("  summary: " + (Join-Path $OutDir "_summary.txt"))
exit 1
