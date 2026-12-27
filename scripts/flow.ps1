#requires -Version 5.1
<#
.SYNOPSIS
    WitchFinder Fast-Flow v2.1 change-scoped, headless self-check (default).

.DESCRIPTION
    User-approved workflow (2026-12-27, docs/agent-workflow-v2.md + AGENTS.md):
      * test once per content tree (tree-hash cache);
      * silent/headless: QML smoke uses QT_QPA_PLATFORM=offscreen + software;
      * change-scoped: only tests for touched areas, never unchanged features;
      * before 1.0.0: no full 72-scene smoke, no full benchmark, no full regression;
      * never packages, never releases, never bumps versions, never runs git commit;
      * no visible windows.

    Routing (from git diff HEAD + untracked files):
      docs / scripts only        -> quick only (version/worktree/static/i18n ~5 s)
      src/ui / src/main.cpp      -> build + 1..6 relevant offscreen smoke scenes
      QmlBridge/log/state        -> build + tests/test_bridge_probe.ps1 (once) + smoke
      src/core                   -> build + witchfinder_tests + java/coverage probes
      algorithm files            -> + benchmarks/benchmark.ps1 -Quick (once)
      tests/test_ui_smoke.ps1    -> build + smoke-01-initial
      tests/test_bridge_probe.*  -> bridge probe
      benchmarks/benchmark.ps1   -> benchmark -Quick

    Failure: stops at first failed stage, prints its log tail, exits 1, no cache write.
    Use -DryRun to print the route without running anything.
    -Filter adds explicit offscreen smoke scenarios (regex); -Force ignores/writes cache.
    -NoCache disables reading and writing the test-once cache.

.NOTES
    THIS SCRIPT NEVER RUNS package.ps1, NEVER TOUCHES dist/, NEVER TAGS OR RELEASES.
#>
[CmdletBinding()]
param(
    [switch]$Force,
    [switch]$DryRun,
    [string]$Filter = "",
    [switch]$NoCache,
    [switch]$AllowOtherGui
)

$ErrorActionPreference = "Stop"
$script:Root = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot "..")).Path
$root = $script:Root
$script:Steps = New-Object System.Collections.Generic.List[object]
$script:SmokeList = New-Object System.Collections.Generic.List[string]

function Write-Section([string]$Text) {
    Write-Host ""
    Write-Host ("==> " + $Text) -ForegroundColor Cyan
}

function Write-Info([string]$Text) {
    Write-Host ("    " + $Text)
}

function Invoke-Logged {
    param(
        [string]$Label,
        [string]$FilePath,
        [string[]]$Arguments,
        [string]$LogPath
    )
    $old = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    & $FilePath @Arguments *> $LogPath
    $code = $LASTEXITCODE
    $sw.Stop()
    $ErrorActionPreference = $old
    $sec = [math]::Round($sw.Elapsed.TotalSeconds, 2)
    $script:Steps.Add([pscustomobject]@{ Label = $Label; Exit = $code; Seconds = $sec; Log = $LogPath })
    if ($code -eq 0) {
        Write-Host ("    OK    {0,-16} {1,6}s" -f $Label, $sec) -ForegroundColor Green
    } else {
        Write-Host ("    FAIL  {0,-16} {1,6}s exit={2}" -f $Label, $sec, $code) -ForegroundColor Red
    }
    return $code
}

function Show-Failure([string]$LogPath) {
    if ($LogPath -and (Test-Path -LiteralPath $LogPath)) {
        Write-Host ("    log: " + $LogPath) -ForegroundColor Yellow
        $tail = @(Get-Content -LiteralPath $LogPath -Tail 14 -ErrorAction SilentlyContinue)
        foreach ($l in $tail) { Write-Host ("      " + $l) }
    }
}

function Get-WorkTreeHash {
    # Content tree hash of HEAD + index + working tree + untracked files, without
    # touching the real index. Identical before/after a commit of the same content,
    # so the test-once cache survives the commit step.
    $tmp = Join-Path ([System.IO.Path]::GetTempPath()) ("wf-flow-index-" + [Guid]::NewGuid().ToString("N"))
    $prev = $env:GIT_INDEX_FILE
    $old = $ErrorActionPreference
    try {
        $env:GIT_INDEX_FILE = $tmp
        $ErrorActionPreference = "Continue"
        & git -C $root read-tree HEAD 2>$null | Out-Null
        & git -C $root add -A 2>$null | Out-Null
        $out = @(& git -C $root write-tree 2>$null)
        $code = $LASTEXITCODE
        $ErrorActionPreference = $old
        if ($code -ne 0 -or $out.Count -eq 0 -or -not $out[0]) {
            throw "cannot compute working tree hash (git write-tree failed)"
        }
        return ([string]$out[0]).Trim()
    } finally {
        $ErrorActionPreference = $old
        if ($null -eq $prev) { Remove-Item Env:GIT_INDEX_FILE -ErrorAction SilentlyContinue }
        else { $env:GIT_INDEX_FILE = $prev }
        Remove-Item -LiteralPath $tmp -Force -ErrorAction SilentlyContinue
        Remove-Item -LiteralPath ($tmp + ".lock") -Force -ErrorAction SilentlyContinue
    }
}

function Get-ChangedPaths {
    $old = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    $tracked = @(& git -C $root diff --name-only HEAD 2>$null)
    $untracked = @(& git -C $root ls-files --others --exclude-standard 2>$null)
    $ErrorActionPreference = $old
    $all = @()
    foreach ($p in @($tracked + $untracked)) {
        if ($p -and $p.Trim().Length -gt 0) { $all += $p.Trim() }
    }
    return @($all | Sort-Object -Unique)
}

function Add-SmokePattern([string]$Pattern) {
    if (-not $script:SmokeList.Contains($Pattern)) { $script:SmokeList.Add($Pattern) }
}

function Build-SmokeFilter([string[]]$Changed) {
    $q = ($Changed -join "`n")
    Add-SmokePattern "smoke-01-initial"
    if ($q -match "ActivityDock|LogBus|activity") {
        Add-SmokePattern "smoke-21-activity-feedback"
        Add-SmokePattern "smoke-22-activity-log"
        Add-SmokePattern "smoke-23-activity-terminal"
    }
    if ($q -match "Field\.qml|SearchPage\.qml|MapPanel\.qml|Main\.qml|Theme\.qml") {
        Add-SmokePattern "smoke-05-invalid-seed-abc"
    }
    if ($q -match "MapPanel\.qml|SearchPage\.qml") {
        Add-SmokePattern "smoke-03-done-known"
        Add-SmokePattern "smoke-60-map-min-size"
    }
    if ($q -match "SearchPage\.qml|MapPanel\.qml|qml_bridge|worldType|world_type|worldtype|biome") {
        Add-SmokePattern "smoke-75-worldtype-large"
        Add-SmokePattern "smoke-76-worldtype-single"
    }
    if ($q -match "HelpOverlay|LowYConditionOverlay|AboutOverlay") {
        Add-SmokePattern "smoke-10-overlay-help"
        Add-SmokePattern "smoke-11-overlay-about"
        Add-SmokePattern "smoke-15-overlay-lowy"
    }
    if ($q -match "UpdateOverlay") { Add-SmokePattern "smoke-12-overlay-update" }
    if ($q -match "SettingsPage|GpuOverlay|HardwareActivityPanel|AppSwitch|AppComboBox|SegmentedControl|AppButton") {
        Add-SmokePattern "smoke-09-settings-page"
        Add-SmokePattern "smoke-13-overlay-gpu"
    }
    if ($q -match "qml_bridge") {
        Add-SmokePattern "smoke-09-settings-page"
        Add-SmokePattern "smoke-21-activity-feedback"
        Add-SmokePattern "smoke-22-activity-log"
    }
    $picked = @($script:SmokeList | Select-Object -First 8)
    return ($picked -join "|")
}

function Get-Route([string[]]$Changed, [string]$FilterArg) {
    $coreFiles = @($Changed | Where-Object { $_ -match "^src/core/" -or $_ -in @("tests/test_core.cpp", "tests/java263_probe.cpp") })
    $uiFiles = @($Changed | Where-Object { $_ -match "^src/ui/" -or $_ -match "^src/main\.cpp$" -or $_ -match "^resources/" })
    $bridgeFiles = @($Changed | Where-Object { $_ -match "^src/ui/qml_bridge\." -or $_ -match "^src/app/" -or $_ -eq "src/main.cpp" })
    $algoFiles = @($Changed | Where-Object { $_ -match "^src/core/(gpu|search|worldgen)/" })
    $smokeScript = @($Changed | Where-Object { $_ -eq "tests/test_ui_smoke.ps1" }).Count -gt 0
    $bridgeScript = @($Changed | Where-Object { $_ -eq "tests/test_bridge_probe.ps1" -or $_ -match "^tests/bridge_probe/" }).Count -gt 0
    $benchScript = @($Changed | Where-Object { $_ -eq "benchmarks/benchmark.ps1" }).Count -gt 0

    $needBuild = ($coreFiles.Count -gt 0) -or ($uiFiles.Count -gt 0) -or ($bridgeFiles.Count -gt 0) -or $bridgeScript -or $smokeScript
    $runCore = $coreFiles.Count -gt 0
    $runProbes = $runCore
    $runBenchmark = ($algoFiles.Count -gt 0) -or $benchScript
    $runBridge = ($bridgeFiles.Count -gt 0) -or $bridgeScript
    $runSmoke = ($uiFiles.Count -gt 0) -or $smokeScript -or ($FilterArg.Length -gt 0)
    $runWorldTypeProbe = @($Changed | Where-Object {
        $_ -eq "tests/worldtype_probe.cpp" -or
        $_ -match "^src/core/gpu/" -or
        $_ -match "java263_search\.cpp$" -or
        $_ -match "java263_predictor|density263|gate263" -or
        $_ -eq "src/core/model/types.h" -or
        $_ -match "^src/core/worldgen/cubiomes_adapter" -or
        $_ -eq "src/core/search/search_engine.cpp" -or
        $_ -match "^src/ui/qml_bridge\." -or
        $_ -eq "src/ui/qml/pages/SearchPage.qml"
    }).Count -gt 0
    $smokeFilter = ""
    if ($FilterArg.Length -gt 0) {
        $smokeFilter = $FilterArg
    } elseif ($runSmoke) {
        $smokeFilter = Build-SmokeFilter $Changed
    }
    return [pscustomobject]@{
        CoreFiles = $coreFiles
        UiFiles = $uiFiles
        BridgeFiles = $bridgeFiles
        AlgoFiles = $algoFiles
        NeedBuild = $needBuild
        RunCore = $runCore
        RunProbes = $runProbes
        RunBenchmark = $runBenchmark
        RunBridge = $runBridge
        RunSmoke = $runSmoke
        RunWorldTypeProbe = $runWorldTypeProbe
        SmokeFilter = $smokeFilter
    }
}

# ---------------------------------------------------------------------------
# 0) Intro / tree hash / changed files / cache
# ---------------------------------------------------------------------------
Write-Host ""
Write-Host "WitchFinder flow v2.1 (change-scoped, headless, test-once; never packages/releases)" -ForegroundColor Cyan
$tree = Get-WorkTreeHash
$changed = @(Get-ChangedPaths)
$route = Get-Route $changed $Filter

Write-Section "changed files ($($changed.Count))"
if ($changed.Count -eq 0) { Write-Info "(clean tree at HEAD; only quick will run)" }
foreach ($p in $changed) { Write-Info $p }
Write-Section "route"
Write-Info ("tree         = " + $tree)
Write-Info ("build        = " + $(if ($route.NeedBuild) { "yes (cmake --build build)" } else { "no" }))
Write-Info ("core/probes  = " + $(if ($route.RunCore) { "yes (core tests + java/coverage probes)" } else { "no" }))
Write-Info ("benchmark    = " + $(if ($route.RunBenchmark) { "yes (benchmark.ps1 -Quick, once)" } else { "no" }))
Write-Info ("bridge probe = " + $(if ($route.RunBridge) { "yes (tests/test_bridge_probe.ps1, once)" } else { "no" }))
Write-Info ("worldtype probe = " + $(if ($route.RunWorldTypeProbe) { "yes (headless GPU/CPU large+single parity, once)" } else { "no" }))
Write-Info ("offscreen smoke = " + $(if ($route.RunSmoke) { "yes: " + $route.SmokeFilter } else { "no" }))
Write-Info "never: full smoke, frame probe, package, release, version bump, tag, git commit"

$cacheDir = Join-Path $root "_scratch\flow"
$cacheFile = Join-Path $cacheDir "last-pass.json"
$useCache = (-not $Filter) -and (-not $Force) -and (-not $NoCache)
if ($useCache -and (Test-Path -LiteralPath $cacheFile)) {
    try {
        $cached = Get-Content -LiteralPath $cacheFile -Raw -Encoding UTF8 | ConvertFrom-Json
        if ($cached.tree -eq $tree -and $cached.flowVersion -eq "2.1") {
            Write-Section "test-once cache"
            Write-Info ("tree unchanged since last PASS (" + $cached.timestamp + ") - skipping all tests.")
            Write-Info ("evidence: " + $cached.runDir)
            Write-Info "If you really need a rerun after a real change, use -Force (or change code)."
            exit 0
        }
    } catch {
        Write-Info "cache unreadable; ignoring it"
    }
}

if ($DryRun) {
    Write-Section "dry run - nothing executed"
    exit 0
}

# ---------------------------------------------------------------------------
# 1) Run directory; build first when source changed (i18n qm must be fresh for
#    quick), then quick (always, exactly once per tree)
# ---------------------------------------------------------------------------
$stamp = Get-Date -Format "yyyyMMdd-HHmmss"
$runDir = Join-Path $root ("_scratch\flow\" + $stamp)
New-Item -ItemType Directory -Force -Path $runDir | Out-Null
$selfcheck = Join-Path $root "scripts\selfcheck.ps1"
$ps = "powershell.exe"

if ($route.NeedBuild) {
    Write-Section "1) build (incremental, single lead build; before quick so build i18n qm is fresh)"
    $cmake = "D:\Visual Studio\Visual Studio\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe"
    if (-not (Test-Path -LiteralPath $cmake)) {
        $cmd = Get-Command cmake.exe -ErrorAction SilentlyContinue
        if ($cmd) { $cmake = $cmd.Source } else { throw "cmake.exe not found (expected at $cmake)" }
    }
    $buildLog = Join-Path $runDir "01-build.log"
    $code = Invoke-Logged "build" $cmake @("--build", (Join-Path $root "build"), "--config", "Release", "--parallel") $buildLog
    if ($code -ne 0) {
        Show-Failure $buildLog
        Write-Host "flow: FAILED at build. Fix the compile error, then rerun flow once." -ForegroundColor Red
        exit 1
    }
}

Write-Section "2) quick (version/worktree/static/i18n)"
$quickLog = Join-Path $runDir "02-quick.log"
$code = Invoke-Logged "quick" $ps @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $selfcheck, "-Level", "quick", "-OutDir", (Join-Path $runDir "quick")) $quickLog
if ($code -ne 0) {
    Show-Failure $quickLog
    Write-Host "flow: FAILED at quick. Nothing else was run." -ForegroundColor Red
    exit 1
}

# ---------------------------------------------------------------------------
# 3) changed core: tests + probes (+ benchmark if algorithm)
# ---------------------------------------------------------------------------
if ($route.RunCore) {
    Write-Section "3) core tests + probes (once)"
    $testsExe = Join-Path $root "build\bin\Release\witchfinder_tests.exe"
    $coreLog = Join-Path $runDir "03-core.log"
    $code = Invoke-Logged "core-tests" $testsExe @() $coreLog
    if ($code -ne 0) { Show-Failure $coreLog; Write-Host "flow: FAILED at core tests." -ForegroundColor Red; exit 1 }
    $javaProbe = Join-Path $root "build\bin\Release\witchfinder_java263_probe.exe"
    $jLog = Join-Path $runDir "04-java-probe.log"
    $code = Invoke-Logged "java-probe" $javaProbe @("--selftest") $jLog
    if ($code -ne 0) { Show-Failure $jLog; Write-Host "flow: FAILED at java probe." -ForegroundColor Red; exit 1 }
    $covProbe = Join-Path $root "build\bin\Release\witchfinder_coverage_probe.exe"
    $cLog = Join-Path $runDir "05-coverage-probe.log"
    $code = Invoke-Logged "coverage-probe" $covProbe @() $cLog
    if ($code -ne 0) { Show-Failure $cLog; Write-Host "flow: FAILED at coverage probe." -ForegroundColor Red; exit 1 }
}

if ($route.RunBenchmark) {
    Write-Section "4) benchmark -Quick (once; stability tests may repeat only if declared)"
    $testsExe = Join-Path $root "build\bin\Release\witchfinder_tests.exe"
    $benchScript = Join-Path $root "benchmarks\benchmark.ps1"
    $bLog = Join-Path $runDir "06-benchmark.log"
    $code = Invoke-Logged "benchmark-quick" $ps @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $benchScript, "-Exe", $testsExe, "-Quick") $bLog
    if ($code -ne 0) { Show-Failure $bLog; Write-Host "flow: FAILED at benchmark." -ForegroundColor Red; exit 1 }
}

# ---------------------------------------------------------------------------
# 5) bridge probe when QmlBridge/log/state or its tests changed
# ---------------------------------------------------------------------------
if ($route.RunBridge) {
    Write-Section "5) headless bridge probe (11 scenarios / 125 checks; once)"
    $bridgeScript = Join-Path $root "tests\test_bridge_probe.ps1"
    $bpLog = Join-Path $runDir "07-bridge-probe.log"
    $bpOut = Join-Path $runDir "bridge"
    $code = Invoke-Logged "bridge-probe" $ps @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $bridgeScript, "-AppBuildDir", (Join-Path $root "build"), "-OutDir", $bpOut) $bpLog
    if ($code -ne 0) { Show-Failure $bpLog; Write-Host "flow: FAILED at bridge probe." -ForegroundColor Red; exit 1 }
}

# ---------------------------------------------------------------------------
# 6) world-type GPU/CPU search probe (headless, once)
# ---------------------------------------------------------------------------
if ($route.RunWorldTypeProbe) {
    Write-Section "6) world-type search probe (GPU fast large/single + CPU parity; no window)"
    $probeExe = Join-Path $root "build\bin\Release\witchfinder_worldtype_probe.exe"
    if (-not (Test-Path -LiteralPath $probeExe)) {
        Write-Host ("    missing probe binary: " + $probeExe) -ForegroundColor Red
        Write-Host "flow: build the witchfinder_worldtype_probe target first." -ForegroundColor Red
        exit 1
    }
    $wtLog = Join-Path $runDir "08-worldtype-probe.log"
    $probeArgs = @(
        "--large-seed", "-143551518615525778", "--large-radius", "10000000",
        "--single-seed", "-143551518615525778", "--single-radius", "262144",
        "--amplified-seed", "-143551518615525778",
        "--amplified-center-x", "-131056", "--amplified-center-z", "-26624",
        "--amplified-radius", "4096", "--amplified-y-max", "70"
    )
    $code = Invoke-Logged "worldtype-probe" $probeExe $probeArgs $wtLog
    if ($code -ne 0) { Show-Failure $wtLog; Write-Host "flow: FAILED at world-type probe." -ForegroundColor Red; exit 1 }
}

# ---------------------------------------------------------------------------
# 7) offscreen smoke: only relevant scenes (never full, never visible)
# ---------------------------------------------------------------------------
if ($route.RunSmoke) {
    Write-Section "7) offscreen smoke (relevant scenes, no window)"
    Write-Info ("filter: " + $route.SmokeFilter)
    $smokeScript = Join-Path $root "tests\test_ui_smoke.ps1"
    $smokeOut = Join-Path $runDir "smoke"
    $smokeLog = Join-Path $runDir "09-smoke.log"
    $qtBin = "C:\Qt\6.11.2\msvc2022_64\bin"
    $qtPlugins = "C:\Qt\6.11.2\msvc2022_64\plugins"
    $savedPath = $env:PATH
    $savedPlugin = $env:QT_PLUGIN_PATH
    $savedQpa = $env:QT_QPA_PLATFORM
    $savedQuick = $env:QT_QUICK_BACKEND
    $savedFont = $env:QT_QPA_FONTDIR
    try {
        $env:PATH = $qtBin + ";" + $savedPath
        $env:QT_PLUGIN_PATH = $qtPlugins
        $env:QT_QPA_PLATFORM = "offscreen"
        $env:QT_QUICK_BACKEND = "software"
        $env:QT_QPA_FONTDIR = "C:\Windows\Fonts"
        $smokeArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $smokeScript, "-AppDir", (Join-Path $root "build\bin\Release"), "-OutDir", $smokeOut, "-Filter", $route.SmokeFilter)
        if ($AllowOtherGui) { $smokeArgs += "-AllowOtherGui" }
        $code = Invoke-Logged "offscreen-smoke" $ps $smokeArgs $smokeLog
    } finally {
        $env:PATH = $savedPath
        if ($null -eq $savedPlugin) { Remove-Item Env:QT_PLUGIN_PATH -ErrorAction SilentlyContinue } else { $env:QT_PLUGIN_PATH = $savedPlugin }
        if ($null -eq $savedQpa) { Remove-Item Env:QT_QPA_PLATFORM -ErrorAction SilentlyContinue } else { $env:QT_QPA_PLATFORM = $savedQpa }
        if ($null -eq $savedQuick) { Remove-Item Env:QT_QUICK_BACKEND -ErrorAction SilentlyContinue } else { $env:QT_QUICK_BACKEND = $savedQuick }
        if ($null -eq $savedFont) { Remove-Item Env:QT_QPA_FONTDIR -ErrorAction SilentlyContinue } else { $env:QT_QPA_FONTDIR = $savedFont }
    }
    if ($code -ne 0) { Show-Failure $smokeLog; Write-Host "flow: FAILED at offscreen smoke." -ForegroundColor Red; exit 1 }
}

# ---------------------------------------------------------------------------
# 7) summary + test-once cache (only full routing may write the cache)
# ---------------------------------------------------------------------------
$summary = New-Object System.Collections.Generic.List[string]
$summary.Add("WitchFinder flow v2.1 (change-scoped, headless, test-once)")
$summary.Add("tree:      " + $tree)
$summary.Add("timestamp: " + (Get-Date -Format "yyyy-MM-dd HH:mm:ss"))
$summary.Add("runDir:    " + $runDir)
$summary.Add("changed:   " + $changed.Count)
foreach ($p in $changed) { $summary.Add("  " + $p) }
$summary.Add("route: build=$($route.NeedBuild) core=$($route.RunCore) probes=$($route.RunProbes) benchmark=$($route.RunBenchmark) bridge=$($route.RunBridge) worldtype=$($route.RunWorldTypeProbe) smoke=$($route.RunSmoke) filter=$($route.SmokeFilter)")
foreach ($s in $script:Steps) {
    $summary.Add(("  {0,-16} exit={1} {2}s  {3}" -f $s.Label, $s.Exit, $s.Seconds, $s.Log))
}
$summaryPath = Join-Path $runDir "summary.txt"
[System.IO.File]::WriteAllLines($summaryPath, $summary, [System.Text.Encoding]::UTF8)

if (-not $NoCache -and -not $Filter) {
    New-Item -ItemType Directory -Force -Path $cacheDir | Out-Null
    $obj = [pscustomobject]@{
        flowVersion = "2.1"
        tree = $tree
        timestamp = (Get-Date -Format "yyyy-MM-dd HH:mm:ss")
        runDir = $runDir
        changed = $changed.Count
        route = "build=$($route.NeedBuild);core=$($route.RunCore);benchmark=$($route.RunBenchmark);bridge=$($route.RunBridge);smoke=$($route.RunSmoke)"
    }
    [System.IO.File]::WriteAllText($cacheFile, ($obj | ConvertTo-Json), [System.Text.Encoding]::UTF8)
}

Write-Section "flow PASSED"
Write-Info ("evidence: " + $runDir)
Write-Info ("tree hash cached: " + [bool](-not $NoCache -and -not $Filter) + " (test-once: rerunning this tree skips tests)")
Write-Info "no package / no release / no version bump / no tag / no git commit was performed"
exit 0
