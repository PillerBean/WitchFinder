#requires -Version 5.1
<#
.SYNOPSIS
    Layered, repeatable self-check + packaging pipeline for WitchFinder (Windows, PowerShell 5.1+).

.DESCRIPTION
    Replaces the old "run every real-UI check manually after each edit" loop with tiers:

      quick     version + worktree + UI static + i18n (no build, no GUI, no smoke)       ~5-20 s
      standard  quick's static part -> build -> i18n -> core -> coverage/java probes
                -> headless bridge probe -> targeted smoke
                (default: -SkipSlow subset; or -Filter <regex>)                          ~3-5 min
      release   standard layers + FULL smoke -> optional frame probe / benchmark
                -> package.ps1 -> zip/SHA/doc verification -> i18n re-check on the
                extracted package -> zip-extracted smoke subset                          ~10-15 min

    Everything is parsed from the exit code and summary lines of the existing scripts
    (scenario / check counts are NEVER hard-coded).  A timestamped OutDir is used by
    default so old results are never overwritten.  Logs: <OutDir>\logs\NN-<stage>.log,
    machine-readable report: <OutDir>\selfcheck.json, human summary: <OutDir>\summary.txt.

    QUIET WINDOW: quick never launches the GUI.  standard/release wait until no
    WitchFinder.exe is running before smoke; frame probe and benchmark additionally
    wait for other test/probe processes.  A per-repo lock in %TEMP% stops two
    selfcheck runs from overlapping.  Frame probe backs up and restores the whole
    HKCU\Software\PillerBean\WitchFinder QSettings tree (the smoke script does the
    same for its own run).

    The headless bridge probe (standard/release) is the only new v0.5.14 layer:
    tests\test_bridge_probe.ps1 builds tests\bridge_probe (an independent CMake
    project in build-bridge, never the product build) and runs 11 QmlBridge
    scenarios in offscreen QGuiApplication processes -- no window, no QML, no
    input.  It backs up/restores QSettings, env, the OpenCL cache and the
    test-mode log tree itself.  -SkipProbe skips it together with the console
    probes; -SkipBridgeProbe skips only this stage.  It needs a working GUI
    build (static libs) and a working OpenCL GPU probe (the gpu-signals scenario
    exercises the real GPU preflight).

    -Level release calls scripts\package.ps1 with -SkipBuild -SkipTests (never
    -SkipBuild-less / -SkipTests-less duplicates: the build and core tests already
    ran in this same invocation).  Before packaging, an existing archive for the
    current version is preserved under <OutDir>\release\prior-dist\.  The new zip
    and .sha256 are snapshotted to <OutDir>\release\ and verified there.  If
    -SkipPackage is passed but an archive for the current version already exists
    in dist\, that archive is still verified (and zip-extracted smoke / dist i18n
    still run); use -SkipBuild -SkipStatic -SkipI18n -SkipCore -SkipProbe -NoSmoke
    with it for a fast "verify the existing archive only" pass.

    -Level release also gates the release docs: docs\release-notes-v<ver>.md must
    exist, and README.md / CHANGELOG.md must mention the current version.  The zip
    must contain that release-notes file and byte-match the repo docs.

    Frame probe / benchmark are OPT-IN (never run by default, never in quick).
    Frame probe thresholds are regression gates calibrated on this project's
    reference machine (v0.5.12: avg 8.34-8.35 ms, p95 25 ms, >50ms 0); override
    -FrameMaxAvgMs / -FrameMaxP95Ms / -FrameMaxOver50 if hardware differs.
    The frame probe brings the game window to the foreground and moves the mouse
    for ~15 s per run -- only use it while you are not using the desktop.

    -Verbose echoes every line of every child script to the console (logs always
    contain everything).

.PARAMETER Level
    quick (default), standard, or release.

.PARAMETER OutDir
    Exact evidence directory.  Must not exist or must be empty.  Default:
    _scratch\selfcheck\<yyyyMMdd-HHmmss>-<level> (auto-unique).

.PARAMETER BuildDir
    CMake build directory (default: <repo>\build).  test_i18n.ps1 compares against
    the literal build\bin\Release\i18n; custom BuildDir is supported for build/
    core/probe/smoke/package, but the i18n built-artifact comparison still reads
    the default build directory.

.PARAMETER QtPrefix
    Qt msvc2022_64 prefix (e.g. C:\Qt\6.11.2\msvc2022_64).  Default lets build.ps1 /
    i18n use their own discovery; pass it if Qt lives elsewhere.

.PARAMETER SkipBuild
    Do not run scripts\build.ps1.  Later stages use whatever is in BuildDir; a
    missing exe fails with an actionable message.  With release, packaging then
    uses existing build outputs (you are responsible for them being current).

.PARAMETER NoSmoke
    Skip UI smoke (standard: targeted; release: full smoke + zip-extracted smoke).

.PARAMETER SkipStatic
    Skip tests\test_ui_static.ps1.

.PARAMETER SkipI18n
    Skip tests\test_i18n.ps1 (both the pre-package and dist re-check).

.PARAMETER SkipCore
    Skip build\bin\Release\witchfinder_tests.exe.

.PARAMETER SkipProbe
    Skip all probes: Java 26.3 selftest, Bedrock coverage probe and the headless
    QmlBridge bridge probe (standard/release).

.PARAMETER SkipBridgeProbe
    Skip only the headless QmlBridge bridge probe (standard/release).  It runs
    offscreen (no window) and builds tests\bridge_probe into build-bridge; use
    -SkipProbe to skip it together with the other probes.

.PARAMETER SkipCoverageProbe
    Skip only the Bedrock coverage probe (Java probe still runs).

.PARAMETER SkipPackage
    Release only.  Do not run scripts\package.ps1.  If the current version's zip
    already exists in dist\, verify it (snapshot -> zip checks -> i18n -> dist
    smoke); otherwise artifact stages are skipped and the run is marked as a
    release dry-run.

.PARAMETER SkipDistSmoke
    Release only.  Skip the smoke subset run from the extracted zip.

.PARAMETER SkipWorktree
    Skip the worktree basics stage.

.PARAMETER Filter
    Standard only.  Regex passed to tests\test_ui_smoke.ps1 -Filter for a
    change-focused smoke subset.  When omitted, standard runs -SkipSlow (the fast
    non-Slow subset).  Use a filter such as 'smoke-(01|03)' (matching is via
    -match, so regex metacharacters work).  release always runs the full suite.

.PARAMETER SkipSlow
    Standard only (with -Filter).  Adds -SkipSlow to a filtered smoke run.

.PARAMETER WithFrameProbe
    Standard/release only.  Run the opt-in quiet-window frame probe (idle + hover,
    ~15 s each) on build\bin\Release\WitchFinder.exe.  Requires a desktop session
    and a GPU; the window is raised topmost and the cursor is moved.

.PARAMETER NoFrameHover
    With -WithFrameProbe: run only the idle frame capture.

.PARAMETER FrameHoverX / FrameHoverY
    Client coordinates of the cancel button used for the hover capture (default
    426,778 for the 1280x860 window).  Re-check these if the action bar layout
    changes.

.PARAMETER FrameMaxAvgMs / FrameMaxP95Ms / FrameMaxOver50 / FrameMinFrames
    Frame-probe regression gates (defaults: avg <= 12 ms, p95 <= 45 ms,
    over_50ms <= 3, frames >= 200 in the ~12 s capture window).

.PARAMETER WithBenchmark
    Standard/release only.  Run benchmarks\benchmark.ps1 against
    build\bin\Release\witchfinder_tests.exe.  Default uses -Quick (one repetition
    for repeat scenarios); -FullBenchmark runs the full repeat set.
    W-01 was fixed in v0.5.14: the expectations now match the native-exact tier
    (hit Y=-54; the consistency scenario passes --max-results 0 and expects the
    full 33-hit set), so -WithBenchmark is usable again (60 checks, ~6 s for the
    full run on the reference machine).

.PARAMETER FullBenchmark
    Implies -WithBenchmark; do not pass -Quick to benchmark.ps1.

.PARAMETER AllowOtherGui
    Smoke only: do not wait for other WitchFinder processes (passes -AllowOtherGui
    to test_ui_smoke.ps1).  Frame probe and benchmark still enforce the quiet
    window because their numbers are meaningless otherwise.

.PARAMETER QuietTimeoutSeconds
    How long to wait for the quiet window before failing (default 120 s).

.PARAMETER NoLock
    Disable the per-repo concurrency lock in %TEMP% (not recommended: overlapping
    frame/benchmark/smoke runs distort results and QSettings snapshots).

.PARAMETER KeepUnzip
    Keep <OutDir>\release\unzip after a successful release run (default: removed
    after all release stages pass; retained on failure for debugging).

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts\selfcheck.ps1
    # daily quick loop: version/worktree/static/i18n, no build, no real UI

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts\selfcheck.ps1 -Level standard
    # build + core + probes + i18n + non-Slow smoke subset (~38 scenarios on v0.5.12)

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts\selfcheck.ps1 -Level standard -SkipBuild -Filter 'smoke-(01|03|53)'
    # change-focused subset after an already-finished build

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts\selfcheck.ps1 -Level release -WithFrameProbe -WithBenchmark
    # full release gate: full smoke + frame + benchmark + package + zip/SHA/docs + dist smoke + i18n re-check

.EXAMPLE
    powershell -NoProfile -ExecutionPolicy Bypass -File scripts\selfcheck.ps1 -Level release -SkipPackage -SkipBuild -SkipStatic -SkipI18n -SkipCore -SkipProbe -NoSmoke
    # verify an ALREADY PACKAGED current-version zip only (sidecar, hashes, docs, extraction)

.NOTES
    Exit codes: 0 = all executed checks passed; 1 = a stage failed (or bad arguments).
    Skipped stages are listed explicitly in the summary and selfcheck.json.
#>
[CmdletBinding()]
param(
    [ValidateSet("quick", "standard", "release")]
    [string]$Level = "quick",

    [string]$OutDir = "",
    [string]$BuildDir = "",
    [string]$QtPrefix = "",

    [switch]$SkipBuild,
    [switch]$NoSmoke,
    [switch]$SkipStatic,
    [switch]$SkipI18n,
    [switch]$SkipCore,
    [switch]$SkipProbe,
    [switch]$SkipBridgeProbe,
    [switch]$SkipCoverageProbe,
    [switch]$SkipPackage,
    [switch]$SkipDistSmoke,
    [switch]$SkipWorktree,

    [string]$Filter = "",
    [switch]$SkipSlow,

    [switch]$WithFrameProbe,
    [switch]$NoFrameHover,
    [int]$FrameHoverX = 426,
    [int]$FrameHoverY = 778,
    [double]$FrameMaxAvgMs = 12.0,
    [double]$FrameMaxP95Ms = 45.0,
    [int]$FrameMaxOver50 = 3,
    [int]$FrameMinFrames = 200,

    [switch]$WithBenchmark,
    [switch]$FullBenchmark,

    [switch]$AllowOtherGui,
    [int]$QuietTimeoutSeconds = 120,
    [switch]$NoLock,
    [switch]$KeepUnzip
)

$ErrorActionPreference = "Stop"
$script:Root = (Resolve-Path -LiteralPath (Split-Path -Parent $PSScriptRoot)).Path
$root = $script:Root
$script:VerboseOutput = ($VerbosePreference -ne "SilentlyContinue")

# ---------------------------------------------------------------------------
# Argument validation (fail before creating anything)
# ---------------------------------------------------------------------------
$paramErrors = New-Object System.Collections.Generic.List[string]
if ($Level -eq "quick") {
    if ($Filter) { $paramErrors.Add("-Filter only applies to -Level standard (change-focused smoke).") }
    if ($WithFrameProbe) { $paramErrors.Add("-WithFrameProbe is not allowed with -Level quick (quick never runs real UI). Use -Level standard or release.") }
    if ($WithBenchmark -or $FullBenchmark) { $paramErrors.Add("-WithBenchmark / -FullBenchmark are not allowed with -Level quick. Use -Level standard or release.") }
}
if ($Level -eq "release") {
    if ($Filter) { $paramErrors.Add("-Level release always runs the FULL smoke suite; -Filter is only for -Level standard. Use -NoSmoke to skip smoke.") }
    if ($SkipSlow) { $paramErrors.Add("-SkipSlow is not allowed with -Level release (full smoke is mandatory); use -NoSmoke or -Level standard.") }
}
if ($Filter -and $NoSmoke) { $paramErrors.Add("-Filter has no effect together with -NoSmoke.") }
if ($FullBenchmark) { $WithBenchmark = $true }
if ($QtPrefix -and -not (Test-Path -LiteralPath $QtPrefix)) { $paramErrors.Add("-QtPrefix does not exist: $QtPrefix") }
if ($QuietTimeoutSeconds -lt 0) { $paramErrors.Add("-QuietTimeoutSeconds must be >= 0.") }
if ($paramErrors.Count -gt 0) {
    Write-Host "selfcheck: invalid arguments:" -ForegroundColor Red
    foreach ($e in $paramErrors) { Write-Host ("  - " + $e) -ForegroundColor Yellow }
    exit 1
}

function Resolve-RepoPath {
    param([string]$Path)
    if ([System.IO.Path]::IsPathRooted($Path)) { return [System.IO.Path]::GetFullPath($Path) }
    return [System.IO.Path]::GetFullPath((Join-Path $script:Root $Path))
}

if (-not $BuildDir) { $BuildDir = Join-Path $root "build" } else { $BuildDir = Resolve-RepoPath $BuildDir }
$script:BuildDir = $BuildDir
$script:AppDir = Join-Path $BuildDir "bin\Release"

if (-not $OutDir) {
    $base = Join-Path $root "_scratch\selfcheck"
    $stamp = Get-Date -Format "yyyyMMdd-HHmmss"
    $cand = Join-Path $base ("{0}-{1}" -f $stamp, $Level)
    $n = 2
    while (Test-Path -LiteralPath $cand) {
        $cand = Join-Path $base ("{0}-{1}-{2}" -f $stamp, $Level, $n)
        $n++
    }
    $OutDir = $cand
} else {
    $OutDir = Resolve-RepoPath $OutDir
    if (Test-Path -LiteralPath $OutDir) {
        $existing = @(Get-ChildItem -LiteralPath $OutDir -Force -ErrorAction SilentlyContinue)
        if ($existing.Count -gt 0) {
            Write-Host ("selfcheck: -OutDir already exists and is not empty: {0}" -f $OutDir) -ForegroundColor Red
            Write-Host "  Use a new -OutDir (or omit -OutDir for an auto timestamped folder) so old results are not overwritten." -ForegroundColor Yellow
            exit 1
        }
    }
}
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
$script:LogDir = Join-Path $OutDir "logs"
New-Item -ItemType Directory -Force -Path $script:LogDir | Out-Null

$script:Stages = New-Object System.Collections.Generic.List[object]
$script:StageCounter = 0
$script:ActiveCtx = $null
$script:Failure = $null
$script:Version = ""
$script:ZipPath = ""
$script:ZipSha = ""
$script:UnzipDir = ""
$script:ReleaseIncomplete = $false
$script:StartedAt = Get-Date
$script:TotalSw = [System.Diagnostics.Stopwatch]::StartNew()
$script:LockPath = $null
$script:LockOwned = $false

# ---------------------------------------------------------------------------
# Small utilities
# ---------------------------------------------------------------------------
function Format-Duration {
    param([double]$Seconds)
    if ($Seconds -lt 60) {
        return [string]::Format([System.Globalization.CultureInfo]::InvariantCulture, "{0:N2}s", $Seconds)
    }
    $m = [int][Math]::Floor($Seconds / 60)
    $s = [int][Math]::Round($Seconds - ($m * 60))
    return ("{0}m{1:00}s" -f $m, $s)
}

function ConvertTo-InvariantDouble {
    param([string]$Text, [double]$Default = 0)
    if ([string]::IsNullOrWhiteSpace($Text)) { return $Default }
    $v = 0.0
    if ([double]::TryParse($Text, [System.Globalization.NumberStyles]::Float, [System.Globalization.CultureInfo]::InvariantCulture, [ref]$v)) { return $v }
    return $Default
}

function Get-PngInfo {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { return $null }
    $bytes = @([System.IO.File]::ReadAllBytes($Path))
    if ($bytes.Length -lt 24) { return $null }
    $sig = @(137, 80, 78, 71, 13, 10, 26, 10)
    for ($i = 0; $i -lt 8; $i++) { if ($bytes[$i] -ne $sig[$i]) { return $null } }
    $w = ([int]$bytes[16] -shl 24) -bor ([int]$bytes[17] -shl 16) -bor ([int]$bytes[18] -shl 8) -bor [int]$bytes[19]
    $h = ([int]$bytes[20] -shl 24) -bor ([int]$bytes[21] -shl 16) -bor ([int]$bytes[22] -shl 8) -bor [int]$bytes[23]
    $sha = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash
    return [pscustomobject]@{ Bytes = $bytes.Length; Width = $w; Height = $h; Hash = $sha }
}

function Get-FileSha256 {
    param([string]$Path)
    return (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash.ToUpperInvariant()
}

function Get-ZipEntrySha256 {
    param($Entry)
    $s = $Entry.Open()
    $sha = [System.Security.Cryptography.SHA256]::Create()
    try {
        $h = $sha.ComputeHash($s)
        return ([BitConverter]::ToString($h) -replace "-", "")
    } finally {
        $sha.Dispose()
        $s.Dispose()
    }
}

function Get-ScenarioEnvValue {
    param($Result, [string]$Name)
    if ($null -eq $Result) { return "" }
    $envObj = $Result.env
    if ($null -eq $envObj) { return "" }
    $prop = $envObj.PSObject.Properties[$Name]
    if ($null -eq $prop) { return "" }
    if ($null -eq $prop.Value) { return "" }
    return [string]$prop.Value
}

# Picks a small stable smoke subset from the full smoke results JSON WITHOUT
# naming any scenario/page: initial view, a settings-page case (WITCHFINDER_PAGE
# set, any value), a fast English case, a fast Bedrock idle case, and one slow
# Java autostart "done" case.  If scenario names/layout change, the selection
# follows automatically.
function Select-DistSmokeScenarios {
    param([string]$JsonPath)
    $picked = New-Object System.Collections.Generic.List[string]
    if (-not (Test-Path -LiteralPath $JsonPath)) { return @() }
    try {
        $jsonText = [System.IO.File]::ReadAllText($JsonPath, [System.Text.Encoding]::UTF8)
        $doc = ConvertFrom-Json -InputObject $jsonText
    } catch { return @() }
    $results = @($doc.results)
    if ($results.Count -eq 0) { return @() }
    $seen = @{}
    $predicates = @(
        { param($r) $true },
        { param($r) ((Get-ScenarioEnvValue $r "WITCHFINDER_PAGE") -ne "") },
        { param($r) ((Get-ScenarioEnvValue $r "WITCHFINDER_LOCALE") -eq "en") -and ([int]$r.delayMs -le 2500) },
        { param($r) ((Get-ScenarioEnvValue $r "WITCHFINDER_PLATFORM") -eq "1") -and ([int]$r.delayMs -le 2500) },
        {
            param($r)
            ((Get-ScenarioEnvValue $r "WITCHFINDER_AUTOSTART") -eq "1") -and
            ((Get-ScenarioEnvValue $r "WITCHFINDER_PLATFORM") -ne "1") -and
            ([int]$r.delayMs -ge 8000)
        }
    )
    foreach ($pred in $predicates) {
        if ($picked.Count -ge 5) { break }
        foreach ($r in $results) {
            $name = [string]$r.name
            if (-not $name) { continue }
            if ($seen.ContainsKey($name)) { continue }
            $ok = $false
            try { $ok = [bool](& $pred $r) } catch { $ok = $false }
            if ($ok) {
                $seen[$name] = $true
                $picked.Add($name)
                break
            }
        }
    }
    return @($picked.ToArray())
}

# ---------------------------------------------------------------------------
# Quiet window + QSettings/env helpers
# ---------------------------------------------------------------------------
function Wait-QuietWindow {
    param([string]$Purpose, [string[]]$ProcessNames, [switch]$ForceWait)
    if ($AllowOtherGui -and -not $ForceWait) { return }
    $sw = [System.Diagnostics.Stopwatch]::StartNew()
    $notified = $false
    while ($true) {
        $found = @()
        foreach ($n in $ProcessNames) {
            $ps = @(Get-Process -Name $n -ErrorAction SilentlyContinue)
            foreach ($p in $ps) { $found += ("{0}(PID {1})" -f $p.ProcessName, $p.Id) }
        }
        if ($found.Count -eq 0) { return }
        if (-not $notified) {
            Write-Host ("    waiting for quiet window ({0}): {1}" -f $Purpose, ($found -join ", ")) -ForegroundColor Yellow
            $notified = $true
        }
        if ($sw.Elapsed.TotalSeconds -ge $QuietTimeoutSeconds) {
            throw ("quiet window unavailable for {0}: still running: {1} (waited {2}s). Close these processes and rerun; frame/benchmark must not overlap builds or other UI runs." -f $Purpose, ($found -join ", "), $QuietTimeoutSeconds)
        }
        Start-Sleep -Milliseconds 500
    }
}

function Save-WfEnvironment {
    $saved = @{}
    $all = [Environment]::GetEnvironmentVariables()
    foreach ($k in @($all.Keys)) {
        $ks = [string]$k
        if ($ks -match "^(WITCHFINDER_|WF_)") { $saved[$ks] = [string]$all[$k] }
    }
    return $saved
}

function Clear-WfEnvironment {
    $all = [Environment]::GetEnvironmentVariables()
    foreach ($k in @($all.Keys)) {
        $ks = [string]$k
        if ($ks -match "^(WITCHFINDER_|WF_)") { [Environment]::SetEnvironmentVariable($ks, $null, "Process") }
    }
}

function Restore-WfEnvironment {
    param([hashtable]$Saved)
    Clear-WfEnvironment
    if ($null -ne $Saved) {
        foreach ($k in @($Saved.Keys)) { [Environment]::SetEnvironmentVariable([string]$k, [string]$Saved[$k], "Process") }
    }
}

# ---------------------------------------------------------------------------
# Stage / logging framework
# ---------------------------------------------------------------------------
function Begin-Stage {
    param([string]$Name)
    $script:StageCounter++
    $idx = $script:StageCounter
    $log = Join-Path $script:LogDir ("{0:00}-{1}.log" -f $idx, $Name)
    $writer = New-Object System.IO.StreamWriter -ArgumentList $log, $false, (New-Object System.Text.UTF8Encoding($false))
    $writer.AutoFlush = $true
    $ctx = @{
        Name     = $Name
        Index    = $idx
        Log      = $log
        Writer   = $writer
        Sw       = [System.Diagnostics.Stopwatch]::StartNew()
        Lines    = (New-Object System.Collections.Generic.List[string])
        Checks   = 0
        Fails    = (New-Object System.Collections.Generic.List[string])
        Done     = $false
        EchoPat  = ""
    }
    $script:ActiveCtx = $ctx
    Write-Host ""
    Write-Host ("==> [{0}] {1}" -f $idx, $Name) -ForegroundColor Cyan
    return $ctx
}

function Write-StageLine {
    param($Ctx, [string]$Line)
    if ($null -eq $Line) { return }
    $Ctx.Lines.Add($Line)
    $Ctx.Writer.WriteLine($Line)
    if ($script:VerboseOutput) { Write-Host $Line }
}

function Add-Note {
    param($Ctx, [string]$Message)
    Write-StageLine $Ctx ("[INFO] " + $Message)
    if ($script:VerboseOutput) { Write-Host ("    " + $Message) -ForegroundColor DarkGray }
}

function Add-Warning {
    param($Ctx, [string]$Message)
    Write-StageLine $Ctx ("[WARN] " + $Message)
    Write-Host ("    [WARN] " + $Message) -ForegroundColor Yellow
}

function Add-Check {
    param($Ctx, [bool]$Ok, [string]$Message)
    $Ctx.Checks = [int]$Ctx.Checks + 1
    if ($Ok) {
        Write-StageLine $Ctx ("[PASS] " + $Message)
        if ($script:VerboseOutput) { Write-Host ("    [PASS] " + $Message) -ForegroundColor DarkGray }
    } else {
        $Ctx.Fails.Add($Message)
        Write-StageLine $Ctx ("[FAIL] " + $Message)
        Write-Host ("    [FAIL] " + $Message) -ForegroundColor Red
    }
}

function Add-SkippedStage {
    param([string]$Name, [string]$Reason)
    $script:Stages.Add([pscustomobject][ordered]@{
        name    = $Name
        status  = "skipped"
        seconds = 0
        checks  = 0
        summary = $Reason
        log     = ""
    })
    Write-Host ("    SKIP  {0}  ({1})" -f $Name, $Reason) -ForegroundColor DarkYellow
}

function Get-FailureDigest {
    param([string[]]$Lines, [int]$Max = 12)
    $arr = @($Lines | Where-Object { $null -ne $_ })
    $fails = @($arr | Where-Object { $_ -match "^\s*\[FAIL\]" } | ForEach-Object { $_.Trim() })
    if ($fails.Count -gt 0) { return @($fails | Select-Object -First $Max) }
    $fails2 = @($arr | Where-Object {
        ($_ -match "^\s*FAIL\b|error C\d+|error LNK\d+|error MSB\d+|CMake Error|fatal error|assertion\(s\) failed|FAILED|Exception|not recognized|no scenarios selected|Another WitchFinder|timed out|quiet window unavailable|not found|missing executable") -and
        ($_ -notmatch "^\s*\[PASS\]") -and
        ($_ -notmatch "^\[INFO\]")
    } | ForEach-Object { $_.Trim() })
    if ($fails2.Count -gt 0) { return @($fails2 | Select-Object -First $Max) }
    return @($arr | Where-Object { $_.Trim().Length -gt 0 } | Select-Object -Last $Max | ForEach-Object { $_.Trim() })
}

function Complete-Stage {
    param($Ctx, [bool]$Ok, [string]$Summary = "", [string]$NextAction = "", [hashtable]$Meta = @{})
    if ($Ctx.Done) { return }
    try { $Ctx.Writer.Flush(); $Ctx.Writer.Close() } catch { }
    $Ctx.Done = $true
    $seconds = [math]::Round($Ctx.Sw.Elapsed.TotalSeconds, 2)
    $result = [ordered]@{
        name    = $Ctx.Name
        status  = $(if ($Ok) { "ok" } else { "failed" })
        seconds = $seconds
        checks  = [int]$Ctx.Checks
        summary = $Summary
        log     = $Ctx.Log
    }
    if ($Meta -and $Meta.Count -gt 0) { $result["meta"] = $Meta }
    $script:Stages.Add([pscustomobject]$result)
    if ($script:ActiveCtx -eq $Ctx) { $script:ActiveCtx = $null }
    if ($Ok) {
        Write-Host ("    OK  {0}  {1}" -f (Format-Duration $seconds), $Summary) -ForegroundColor Green
        Write-Host ("        log: {0}" -f $Ctx.Log) -ForegroundColor DarkGray
    } else {
        $digest = @(Get-FailureDigest -Lines $Ctx.Lines.ToArray())
        $script:Failure = @{
            Stage  = $Ctx.Name
            Reason = $(if ($Summary) { $Summary } else { "stage failed" })
            Log    = $Ctx.Log
            Digest = $digest
            Next   = $NextAction
        }
        Write-Host ("    FAILED  {0}  {1}" -f (Format-Duration $seconds), $Summary) -ForegroundColor Red
        throw "SELFCHECK_STAGE_FAILED"
    }
}

# ---------------------------------------------------------------------------
# Child process helpers (in-process .ps1 invocation keeps arguments quoting-safe;
# console exes are launched with redirected stdout/stderr and a timeout)
# ---------------------------------------------------------------------------
function Invoke-ChildScript {
    # Run every .ps1 stage in a fresh Windows PowerShell 5.1 process.
    # Why not call it in-process: Windows PowerShell 5.1 turns native stderr
    # (e.g. a harmless CMake warning) into a terminating error when the caller
    # redirects *>&1 and the child sets $ErrorActionPreference='Stop'.  A child
    # process isolates EAP/cwd/env, preserves real exit codes, and still lets us
    # stream stdout+stderr line by line into the stage log.
    param($Ctx, [string]$FilePath, [string[]]$Arguments = @(), [string]$ShowPattern = "")
    $psExe = Join-Path $env:SystemRoot "System32\WindowsPowerShell\v1.0\powershell.exe"
    if (-not (Test-Path -LiteralPath $psExe)) { $psExe = (Get-Process -Id $PID).Path }
    $callArgs = @("-NoProfile", "-ExecutionPolicy", "Bypass", "-File", $FilePath) + @($Arguments)
    $global:LASTEXITCODE = 0
    $code = 1
    $errText = ""
    $oldEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        & $psExe @callArgs *>&1 | ForEach-Object {
            $line = "$_"
            if ($null -eq $line) { $line = "" }
            Write-StageLine $Ctx $line
            if ((-not $script:VerboseOutput) -and $ShowPattern -and ($line -match $ShowPattern)) {
                Write-Host $line
            }
        }
        $code = $LASTEXITCODE
    } catch {
        $errText = $_.Exception.Message
        Write-StageLine $Ctx ("[selfcheck] script invocation failed: " + $errText)
        $code = 1
    } finally {
        $ErrorActionPreference = $oldEap
        try { Set-Location -LiteralPath $script:Root } catch { }
    }
    if ($null -eq $code) { $code = 1 }
    return [pscustomobject]@{ ExitCode = [int]$code; Error = $errText; TimedOut = $false }
}

function Invoke-ChildExe {
    param($Ctx, [string]$Exe, [string[]]$Arguments = @(), [string]$ShowPattern = "", [int]$TimeoutSeconds = 600)
    $result = [pscustomobject]@{ ExitCode = 1; TimedOut = $false; Error = "" }
    if (-not (Test-Path -LiteralPath $Exe)) {
        $result.Error = "executable not found: $Exe"
        Write-StageLine $Ctx ("[selfcheck] " + $result.Error)
        return $result
    }
    $tmpOut = $Ctx.Log + ".stdout.tmp"
    $tmpErr = $Ctx.Log + ".stderr.tmp"
    foreach ($p in @($tmpOut, $tmpErr)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }
    try {
        $spArgs = @{
            FilePath               = $Exe
            WorkingDirectory       = $script:Root
            PassThru               = $true
            RedirectStandardOutput = $tmpOut
            RedirectStandardError  = $tmpErr
            NoNewWindow            = $true
        }
        if ($Arguments.Count -gt 0) { $spArgs["ArgumentList"] = $Arguments }
        $proc = Start-Process @spArgs
        $finished = $proc.WaitForExit($TimeoutSeconds * 1000)
        if (-not $finished) {
            $result.TimedOut = $true
            try { $proc.Kill() } catch { }
            try { $proc.WaitForExit(5000) | Out-Null } catch { }
            $result.ExitCode = -1
        } else {
            $proc.WaitForExit()
            $result.ExitCode = [int]$proc.ExitCode
        }
    } catch {
        $result.Error = $_.Exception.Message
        $result.ExitCode = 1
        Write-StageLine $Ctx ("[selfcheck] process start failed: " + $result.Error)
    }
    $stdoutLines = @()
    $stderrLines = @()
    if (Test-Path -LiteralPath $tmpOut) {
        $raw = @(Get-Content -LiteralPath $tmpOut -Encoding UTF8 -ErrorAction SilentlyContinue)
        if ($raw.Count -gt 0) { $stdoutLines = @($raw | Where-Object { $null -ne $_ }) }
    }
    if (Test-Path -LiteralPath $tmpErr) {
        $raw = @(Get-Content -LiteralPath $tmpErr -Encoding UTF8 -ErrorAction SilentlyContinue)
        if ($raw.Count -gt 0) { $stderrLines = @($raw | Where-Object { $null -ne $_ }) }
    }
    foreach ($ln in $stdoutLines) {
        Write-StageLine $Ctx $ln
        if ((-not $script:VerboseOutput) -and $ShowPattern -and ($ln -match $ShowPattern)) { Write-Host $ln }
    }
    if ($stderrLines.Count -gt 0) {
        Write-StageLine $Ctx "--- stderr ---"
        foreach ($ln in $stderrLines) {
            Write-StageLine $Ctx $ln
            if ((-not $script:VerboseOutput) -and $ShowPattern -and ($ln -match $ShowPattern)) { Write-Host $ln }
        }
    }
    foreach ($p in @($tmpOut, $tmpErr)) {
        if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force -ErrorAction SilentlyContinue }
    }
    if ($result.TimedOut) { Write-StageLine $Ctx ("[selfcheck] timed out after {0}s: {1}" -f $TimeoutSeconds, $Exe) }
    return $result
}

# ---------------------------------------------------------------------------
# Stage: version (CMake vs types.h; release docs gate)
# ---------------------------------------------------------------------------
function Invoke-VersionStage {
    $ctx = Begin-Stage "version"
    $cmakePath = Join-Path $script:Root "CMakeLists.txt"
    $typesPath = Join-Path $script:Root "src\core\model\types.h"
    $cmakeVer = $null
    $typesVer = $null
    if (Test-Path -LiteralPath $cmakePath) {
        $raw = [System.IO.File]::ReadAllText($cmakePath, [System.Text.Encoding]::UTF8)
        if ($raw -match "project\s*\(\s*WitchFinder\s+VERSION\s+(\d+\.\d+\.\d+)") { $cmakeVer = $Matches[1] }
    }
    if (Test-Path -LiteralPath $typesPath) {
        $raw = [System.IO.File]::ReadAllText($typesPath, [System.Text.Encoding]::UTF8)
        if ($raw -match 'kAppVersion\s*=\s*"([^"]+)"') { $typesVer = $Matches[1] }
    }
    Add-Check $ctx ($null -ne $cmakeVer) ("CMakeLists.txt project version parsed: {0}" -f $cmakeVer)
    Add-Check $ctx ($null -ne $typesVer) ("src\core\model\types.h kAppVersion parsed: {0}" -f $typesVer)
    Add-Check $ctx (($null -ne $cmakeVer) -and ($null -ne $typesVer) -and ($cmakeVer -eq $typesVer)) ("version consistent: CMake {0} == types.h {1}" -f $cmakeVer, $typesVer)
    if (-not ($cmakeVer -and $typesVer -and ($cmakeVer -eq $typesVer))) {
        Complete-Stage $ctx $false ("version mismatch/unparsed (CMake={0}, types.h={1})" -f $cmakeVer, $typesVer) ("Set the same x.y.z in CMakeLists.txt project(WitchFinder VERSION ...) and src\core\model\types.h kAppVersion, then rerun -Level quick.")
    }
    $script:Version = $cmakeVer
    $summary = ("version {0} (CMake == types.h)" -f $cmakeVer)
    if ($Level -eq "release") {
        $notesRel = "docs\release-notes-v{0}.md" -f $cmakeVer
        $notesPath = Join-Path $script:Root $notesRel
        Add-Check $ctx (Test-Path -LiteralPath $notesPath -PathType Leaf) ("release notes exist: {0}" -f $notesRel)
        $changelogPath = Join-Path $script:Root "CHANGELOG.md"
        $changeOk = $false
        if (Test-Path -LiteralPath $changelogPath) {
            $cl = [System.IO.File]::ReadAllText($changelogPath, [System.Text.Encoding]::UTF8)
            if ($cl -match ("(?m)^##\s+\[" + [regex]::Escape($cmakeVer) + "\]")) { $changeOk = $true }
        }
        Add-Check $ctx $changeOk ("CHANGELOG.md has a '## [{0}]' section" -f $cmakeVer)
        $readmePath = Join-Path $script:Root "README.md"
        $readmeOk = $false
        if (Test-Path -LiteralPath $readmePath) {
            $rd = [System.IO.File]::ReadAllText($readmePath, [System.Text.Encoding]::UTF8)
            if ($rd -match ("v" + [regex]::Escape($cmakeVer))) { $readmeOk = $true }
        }
        Add-Check $ctx $readmeOk ("README.md mentions v{0}" -f $cmakeVer)
        # Advisory checks: the zip verification below is authoritative.  The
        # release-notes path is derived from the parsed version in package.ps1
        # ("docs\release-notes-v$version.md"), so accept either that dynamic
        # pattern or a literal current-version path -- never a hard-coded version.
        $pkgPath = Join-Path $script:Root "scripts\package.ps1"
        if (Test-Path -LiteralPath $pkgPath) {
            $pkg = [System.IO.File]::ReadAllText($pkgPath, [System.Text.Encoding]::UTF8)
            $dynamicNotes = ($pkg -match 'release-notes-v\$[A-Za-z_][A-Za-z0-9_]*\.md')
            $literalNotes = ($pkg -match [regex]::Escape("release-notes-v$cmakeVer.md"))
            if (-not ($dynamicNotes -or $literalNotes)) {
                Add-Warning $ctx ("scripts\package.ps1 neither derives release-notes-v<version>.md from the parsed version nor references v{0}; the zip verification will fail if the release notes are not packaged." -f $cmakeVer)
            }
        }
        $verPath = Join-Path $script:Root "docs\verification.md"
        if (Test-Path -LiteralPath $verPath) {
            $vt = [System.IO.File]::ReadAllText($verPath, [System.Text.Encoding]::UTF8)
            if ($vt -notmatch [regex]::Escape($cmakeVer)) {
                Add-Warning $ctx ("docs\verification.md does not mention {0} yet (not a gate; update the evidence doc when convenient)." -f $cmakeVer)
            }
        }
        if ($ctx.Fails.Count -gt 0) {
            Complete-Stage $ctx $false ("release docs are not ready for v{0}" -f $cmakeVer) ("Create docs\release-notes-v{0}.md and update CHANGELOG.md / README.md for v{0}, then rerun -Level release (or use -Level standard for a docs-independent check)." -f $cmakeVer)
        }
        $summary = ("version {0} (CMake == types.h; release docs OK)" -f $cmakeVer)
    }
    Complete-Stage $ctx $true $summary
}

# ---------------------------------------------------------------------------
# Stage: worktree basics (required files, conflict markers, optional read-only
# git status, build freshness note).  Never fails because of git state.
# ---------------------------------------------------------------------------
function Invoke-WorktreeStage {
    $ctx = Begin-Stage "worktree"
    $required = @(
        "CMakeLists.txt", "src\core\model\types.h", "scripts\build.ps1", "scripts\package.ps1",
        "tests\test_ui_static.ps1", "tests\test_i18n.ps1", "tests\test_ui_smoke.ps1",
        "tests\bridge_probe", "tests\test_bridge_probe.ps1",
        "tests\test_core.cpp", "tests\java263_probe.cpp", "benchmarks\benchmark.ps1",
        "i18n", "docs", "resources"
    )
    $missing = @()
    foreach ($rel in $required) {
        if (-not (Test-Path -LiteralPath (Join-Path $script:Root $rel))) { $missing += $rel }
    }
    Add-Check $ctx ($missing.Count -eq 0) ("required files/dirs present ({0} checked){1}" -f $required.Count, $(if ($missing.Count -gt 0) { "; missing: " + ($missing -join ", ") } else { "" }))

    # merge-conflict markers in hand-written text sources (not build/, dist/, _scratch/)
    $scanDirs = @("src", "tests", "scripts", "i18n", "docs", "cmake")
    $exts = @(".cpp", ".h", ".hpp", ".c", ".qml", ".ps1", ".md", ".ts", ".txt", ".cmake", ".json", ".yml", ".yaml")
    $scanFiles = New-Object System.Collections.Generic.List[object]
    foreach ($d in $scanDirs) {
        $dp = Join-Path $script:Root $d
        if (Test-Path -LiteralPath $dp) {
            foreach ($f in @(Get-ChildItem -LiteralPath $dp -Recurse -File -ErrorAction SilentlyContinue)) {
                if ($exts -contains $f.Extension.ToLowerInvariant()) { $scanFiles.Add($f) }
            }
        }
    }
    foreach ($name in @("README.md", "CHANGELOG.md", "CMakeLists.txt")) {
        $p = Join-Path $script:Root $name
        if (Test-Path -LiteralPath $p) { $scanFiles.Add((Get-Item -LiteralPath $p)) }
    }
    $markerHits = @()
    foreach ($f in $scanFiles) {
        try {
            $m = @(Select-String -LiteralPath $f.FullName -Pattern "^(<<<<<<<|>>>>>>>) " -ErrorAction SilentlyContinue | Select-Object -First 1)
            if ($m.Count -gt 0) {
                $rel = $f.FullName.Substring($script:Root.Length).TrimStart([char]92)
                $markerHits += ("{0}:{1}" -f $rel, $m[0].LineNumber)
            }
        } catch { }
    }
    Add-Check $ctx ($markerHits.Count -eq 0) ("no merge-conflict markers in scanned sources ({0} files){1}" -f $scanFiles.Count, $(if ($markerHits.Count -gt 0) { "; hits: " + (($markerHits | Select-Object -First 6) -join ", ") } else { "" }))

    $gitSummary = "git not available"
    $gitCmd = Get-Command git -ErrorAction SilentlyContinue
    if ($gitCmd -and (Test-Path -LiteralPath (Join-Path $script:Root ".git"))) {
        $oldEap = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        $head = ""; $branch = ""; $dirty = @(); $gitRc = -1
        try {
            $head = @(& git -C $script:Root rev-parse --short HEAD 2>$null | Select-Object -First 1)
            $branch = @(& git -C $script:Root branch --show-current 2>$null | Select-Object -First 1)
            $dirty = @(& git -C $script:Root -c core.quotepath=false status --porcelain=v1 --untracked-files=normal 2>$null | Where-Object { $_ -and $_.Trim().Length -gt 0 })
            $gitRc = $LASTEXITCODE
        } catch { $gitRc = -1 } finally { $ErrorActionPreference = $oldEap; $global:LASTEXITCODE = 0 }
        if ($gitRc -eq 0) {
            $head = ("$head").Trim()
            $branch = ("$branch").Trim()
            $gitSummary = ("git {0}@{1}: {2} changed path(s)" -f $branch, $head, $dirty.Count)
            Write-StageLine $ctx ("[INFO] " + $gitSummary + " (read-only status; untracked _scratch/build/dist are ignored by .gitignore)")
            foreach ($d in @($dirty | Select-Object -First 12)) { Write-StageLine $ctx ("  " + $d) }
            if ($dirty.Count -gt 12) { Write-StageLine $ctx ("  ... and {0} more" -f ($dirty.Count - 12)) }
            if ($dirty.Count -eq 0) { Add-Warning $ctx "git status is clean; if you expected local edits, check the working tree/branch before release." }
        } else {
            Add-Warning $ctx "git status failed (concurrent git operation or missing repo metadata); continuing with filesystem checks only."
            $gitSummary = "git status unavailable"
        }
    } else {
        Write-StageLine $ctx "[INFO] git not found or not a git checkout; skipped dirty-tree listing."
    }

    # freshness note only (never a gate: -SkipBuild/standard may intentionally reuse outputs)
    $newest = $null
    $srcRoots = @("src", "i18n", "resources", "cmake")
    foreach ($d in $srcRoots) {
        $dp = Join-Path $script:Root $d
        if (Test-Path -LiteralPath $dp) {
            $cand = @(Get-ChildItem -LiteralPath $dp -Recurse -File -ErrorAction SilentlyContinue | Sort-Object LastWriteTime -Descending | Select-Object -First 1)
            if ($cand.Count -gt 0 -and ($null -eq $newest -or $cand[0].LastWriteTime -gt $newest.LastWriteTime)) { $newest = $cand[0] }
        }
    }
    foreach ($f in @("CMakeLists.txt", "tests\test_core.cpp", "tests\java263_probe.cpp")) {
        $p = Join-Path $script:Root $f
        if (Test-Path -LiteralPath $p) {
            $fi = Get-Item -LiteralPath $p
            if ($null -eq $newest -or $fi.LastWriteTime -gt $newest.LastWriteTime) { $newest = $fi }
        }
    }
    $exePath = Join-Path $script:AppDir "WitchFinder.exe"
    $freshText = "build outputs missing"
    if (Test-Path -LiteralPath $exePath) {
        $exeTime = (Get-Item -LiteralPath $exePath).LastWriteTime
        if ($null -ne $newest -and $newest.LastWriteTime -gt $exeTime) {
            $freshText = ("build outputs OLDER than newest source ({0})" -f $newest.Name)
        } else {
            $freshText = "build outputs newer than tracked sources"
        }
    }
    Write-StageLine $ctx ("[INFO] build freshness: {0}; exe={1}" -f $freshText, $exePath)
    $summary = ("{0}; 0 conflict markers; {1}; {2}" -f $(if ($missing.Count -eq 0) { "required files OK" } else { "$($missing.Count) required file(s) missing" }), $gitSummary, $freshText)
    if ($ctx.Fails.Count -gt 0) {
        Complete-Stage $ctx $false "worktree basics failed (required files missing or conflict markers found)" "Restore the missing files / resolve conflict markers listed above, then rerun -Level quick."
    }
    Complete-Stage $ctx $true $summary
}

# ---------------------------------------------------------------------------
# Stage: UI static
# ---------------------------------------------------------------------------
function Invoke-StaticStage {
    $ctx = Begin-Stage "static"
    $scriptPath = Join-Path $script:Root "tests\test_ui_static.ps1"
    if (-not (Test-Path -LiteralPath $scriptPath)) {
        Complete-Stage $ctx $false "tests\test_ui_static.ps1 not found" "Restore the UI static test script."
    }
    $r = Invoke-ChildScript -Ctx $ctx -FilePath $scriptPath -Arguments @("-RepoRoot", $script:Root) -ShowPattern "^\[FAIL\]|UI STATIC"
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and ($text -match "UI STATIC CHECKS PASSED \((?<checks>\d+) checks\)")
    if ($ok) {
        $checks = [int]$Matches["checks"]
        $ctx.Checks = $checks
        Complete-Stage $ctx $true ("UI static: {0} checks passed" -f $checks)
        return
    }
    if ($text -match "(?<checks>\d+) checks\)") { $ctx.Checks = [int]$Matches["checks"] }
    $why = "UI static failed (exit code {0})" -f $r.ExitCode
    if ($r.ExitCode -eq 0) { $why = "UI static exit 0 but the success summary line was not found (output format changed?)" }
    Complete-Stage $ctx $false $why ("Read the [FAIL] lines above / in the log; fix the UI source or the static expectation and rerun -Level quick. Direct: powershell -NoProfile -ExecutionPolicy Bypass -File tests\test_ui_static.ps1")
}

# ---------------------------------------------------------------------------
# Stage: i18n (pre-build/quick uses a non-existent DistDir so only source,
# generated .qm, probe and build qm are checked; i18n-dist checks the extracted
# release package)
# ---------------------------------------------------------------------------
function Invoke-I18nStage {
    param([string]$Label, [string]$DistDir, [string]$GuiExe)
    $ctx = Begin-Stage $Label
    $scriptPath = Join-Path $script:Root "tests\test_i18n.ps1"
    if (-not (Test-Path -LiteralPath $scriptPath)) {
        Complete-Stage $ctx $false "tests\test_i18n.ps1 not found" "Restore the i18n test script."
    }
    $i18nBuild = Join-Path $script:Root "build-qa"
    $args = @("-RepoRoot", $script:Root, "-BuildDir", $i18nBuild, "-GuiExe", $GuiExe, "-DistDir", $DistDir)
    $i18nQt = $QtPrefix
    if (-not $i18nQt -and $env:QT_PREFIX) { $i18nQt = $env:QT_PREFIX }
    if ($i18nQt) { $args += @("-QtDir", $i18nQt) }
    $r = Invoke-ChildScript -Ctx $ctx -FilePath $scriptPath -Arguments $args -ShowPattern "^\[FAIL\]|I18N TESTS|^\[INFO\] (QML files|keys per catalog|dist|build)"
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and ($text -match "I18N TESTS PASSED \((?<checks>\d+) checks\)")
    if ($ok) {
        $checks = [int]$Matches["checks"]
        $ctx.Checks = $checks
        $keys = ""
        if ($text -match "unique source strings=(\d+)") { $keys = $Matches[1] }
        elseif ($text -match "extracted source strings: (\d+)") { $keys = $Matches[1] }
        $sum = "i18n: {0} checks passed" -f $checks
        if ($keys) { $sum += (", {0} source strings" -f $keys) }
        if ($Label -eq "i18n-dist") { $sum += " (packaged dist)" }
        Complete-Stage $ctx $true $sum
        return
    }
    if ($text -match "I18N TESTS PASSED \((?<checks>\d+) checks\)") { $ctx.Checks = [int]$Matches["checks"] }
    elseif ($text -match "\((?<checks>\d+) checks\)") { $ctx.Checks = [int]$Matches["checks"] }
    $why = "i18n failed (exit code {0})" -f $r.ExitCode
    if ($text -match "differs from fresh lrelease output" -or $text -match "stale build") {
        $why = "i18n failed: build/dist .qm artifacts look stale relative to i18n/*.ts"
    }
    $next = "Read the [FAIL] lines. If only build\bin\Release\i18n (or the extracted dist .qm) is stale, run -Level standard / release to rebuild and repackage; otherwise fix i18n/*.ts or the qsTranslate/I18n::t source strings. Direct: powershell -NoProfile -ExecutionPolicy Bypass -File tests\test_i18n.ps1"
    Complete-Stage $ctx $false $why $next
}

# ---------------------------------------------------------------------------
# Stage: build (incremental cmake build; core tests are run separately)
# ---------------------------------------------------------------------------
function Invoke-BuildStage {
    $ctx = Begin-Stage "build"
    # A running app loaded from build\bin\Release locks WitchFinder.exe and makes
    # the link step fail.  Wait briefly for that instance to exit (a dist copy does
    # not lock the build output).  Other GUI instances do not block the build.
    $blockers = @()
    foreach ($p in @(Get-Process -Name "WitchFinder" -ErrorAction SilentlyContinue)) {
        $pp = ""
        try { $pp = [string]$p.Path } catch { $pp = "" }
        if ($pp -and $pp.StartsWith($script:AppDir, [System.StringComparison]::OrdinalIgnoreCase)) { $blockers += ("{0}(PID {1})" -f $p.ProcessName, $p.Id) }
    }
    if ($blockers.Count -gt 0) {
        $waitSw = [System.Diagnostics.Stopwatch]::StartNew()
        $notified = $false
        while ($blockers.Count -gt 0) {
            if (-not $notified) {
                Write-Host ("    waiting for the running build exe to exit (Windows lock): {0}" -f ($blockers -join ", ")) -ForegroundColor Yellow
                Write-StageLine $ctx ("[INFO] waiting for running app from {0} to exit before building: {1}" -f $script:AppDir, ($blockers -join ", "))
                $notified = $true
            }
            if ($waitSw.Elapsed.TotalSeconds -ge $QuietTimeoutSeconds) {
                Complete-Stage $ctx $false ("build blocked: a WitchFinder instance is still running from {0} ({1})" -f $script:AppDir, ($blockers -join ", ")) ("Close the running WitchFinder (it locks WitchFinder.exe so the linker cannot overwrite it) and rerun -Level standard, or raise -QuietTimeoutSeconds. A copy running from dist\ or another folder does not block the build.")
            }
            Start-Sleep -Milliseconds 500
            $blockers = @()
            foreach ($p in @(Get-Process -Name "WitchFinder" -ErrorAction SilentlyContinue)) {
                $pp = ""
                try { $pp = [string]$p.Path } catch { $pp = "" }
                if ($pp -and $pp.StartsWith($script:AppDir, [System.StringComparison]::OrdinalIgnoreCase)) { $blockers += ("{0}(PID {1})" -f $p.ProcessName, $p.Id) }
            }
        }
    }
    $args = @("-BuildDir", $script:BuildDir, "-SkipTests")
    if ($QtPrefix) { $args += @("-QtPrefix", $QtPrefix) }
    $r = Invoke-ChildScript -Ctx $ctx -FilePath (Join-Path $script:Root "scripts\build.ps1") -Arguments $args -ShowPattern "^==>|Build complete|error C|error LNK|error MSB|CMake Error|fatal error|FAILED"
    $text = ($ctx.Lines -join "`n")
    Add-Check $ctx ($r.ExitCode -eq 0) ("build.ps1 exit code 0 (got {0})" -f $r.ExitCode)
    Add-Check $ctx ($text -match "==> Build complete:") "build.ps1 reported '==> Build complete:'"
    $exe = Join-Path $script:AppDir "WitchFinder.exe"
    $testsExe = Join-Path $script:AppDir "witchfinder_tests.exe"
    Add-Check $ctx (Test-Path -LiteralPath $exe) ("GUI exe present: {0}" -f $exe)
    Add-Check $ctx (Test-Path -LiteralPath $testsExe) ("core test exe present: {0}" -f $testsExe)
    if ($ctx.Fails.Count -gt 0) {
        Complete-Stage $ctx $false ("build failed (exit code {0})" -f $r.ExitCode) ("Read the compiler/CMake errors above or in the log. Direct: powershell -NoProfile -ExecutionPolicy Bypass -File scripts\build.ps1 -BuildDir '$($script:BuildDir)' -SkipTests. Then rerun -Level standard. Also check -QtPrefix / QT_PREFIX if Qt was not found.")
    }
    Complete-Stage $ctx $true ("build complete: {0}" -f $script:BuildDir)
}

# ---------------------------------------------------------------------------
# Stage: core regression tests
# ---------------------------------------------------------------------------
function Invoke-CoreStage {
    $ctx = Begin-Stage "core"
    $exe = Join-Path $script:AppDir "witchfinder_tests.exe"
    if (-not (Test-Path -LiteralPath $exe)) {
        Complete-Stage $ctx $false ("missing executable: {0}" -f $exe) "Run without -SkipBuild (or scripts\build.ps1 -SkipTests) to build, then rerun -Level standard."
    }
    $r = Invoke-ChildExe -Ctx $ctx -Exe $exe -ShowPattern "^\[FAIL\]|^FAIL|^ALL TESTS|assertion|^WitchFinder .*core regression" -TimeoutSeconds 900
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and (-not $r.TimedOut) -and ($text -match "ALL TESTS PASSED \((?<checks>\d+) checks\)")
    if ($ok) {
        $checks = [int]$Matches["checks"]
        $ctx.Checks = $checks
        Complete-Stage $ctx $true ("core regression tests: ALL TESTS PASSED ({0} checks)" -f $checks)
        return
    }
    if ($text -match "\((?<checks>\d+) checks\)") { $ctx.Checks = [int]$Matches["checks"] }
    $why = "core tests failed (exit code {0})" -f $r.ExitCode
    if ($r.TimedOut) { $why = "core tests timed out after 900s" }
    Complete-Stage $ctx $false $why ("Run '{0}' directly to see the 'FAIL file:line' details (stderr is appended below '--- stderr ---' in the log). Fix the failing assertion or source, rebuild, rerun -Level standard." -f $exe)
}

# ---------------------------------------------------------------------------
# Stage: Bedrock coverage probe (CTest target witchfinder_coverage_probe)
# ---------------------------------------------------------------------------
function Invoke-CoverageProbeStage {
    $ctx = Begin-Stage "coverage-probe"
    $exe = Join-Path $script:AppDir "witchfinder_coverage_probe.exe"
    if (-not (Test-Path -LiteralPath $exe)) {
        Complete-Stage $ctx $false ("missing executable: {0}" -f $exe) "Build all test targets first (run without -SkipBuild / -SkipCoverageProbe)."
    }
    $r = Invoke-ChildExe -Ctx $ctx -Exe $exe -ShowPattern "^==|^  checks:|RESULT:|^\[FAIL\]|directed:|validation error" -TimeoutSeconds 600
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and (-not $r.TimedOut) -and ($text -match "checks: (?<checks>\d+), failures: 0[\s\S]*?RESULT: PASS")
    if ($ok) {
        $checks = [int]$Matches["checks"]
        $ctx.Checks = $checks
        Complete-Stage $ctx $true ("bedrock coverage probe: {0} checks PASS" -f $checks)
        return
    }
    if ($text -match "checks: (?<checks>\d+), failures:") { $ctx.Checks = [int]$Matches["checks"] }
    $why = "bedrock coverage probe failed (exit code {0})" -f $r.ExitCode
    if ($r.TimedOut) { $why = "bedrock coverage probe timed out after 600s" }
    Complete-Stage $ctx $false $why ("Run '{0}' directly; inspect the first [FAIL]/validation error lines and tests\bedrock_coverage_probe.cpp." -f $exe)
}

# ---------------------------------------------------------------------------
# Stage: Java 26.3 probe selftest
# ---------------------------------------------------------------------------
function Invoke-JavaProbeStage {
    $ctx = Begin-Stage "java-probe"
    $exe = Join-Path $script:AppDir "witchfinder_java263_probe.exe"
    if (-not (Test-Path -LiteralPath $exe)) {
        Complete-Stage $ctx $false ("missing executable: {0}" -f $exe) "Build all test targets first (run without -SkipBuild / -SkipProbe)."
    }
    $r = Invoke-ChildExe -Ctx $ctx -Exe $exe -Arguments @("--selftest") -ShowPattern "." -TimeoutSeconds 600
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and (-not $r.TimedOut) -and ($text -match "PASS java263_probe_selftest")
    if ($ok) {
        $ctx.Checks = 1
        Complete-Stage $ctx $true "java263 probe selftest: PASS"
        return
    }
    if ($text -match "FAILED: (?<checks>\d+) checks") { $ctx.Checks = [int]$Matches["checks"] }
    $why = "java263 probe selftest failed (exit code {0})" -f $r.ExitCode
    if ($r.TimedOut) { $why = "java263 probe selftest timed out after 600s" }
    Complete-Stage $ctx $false $why ("Run '{0} --selftest' directly and inspect the FAIL lines / tests\java263_probe.cpp." -f $exe)
}

# ---------------------------------------------------------------------------
# Stage: headless QmlBridge probe (v0.5.14 APP-18; tests\test_bridge_probe.ps1)
# ---------------------------------------------------------------------------
function Invoke-BridgeProbeStage {
    $ctx = Begin-Stage "bridge-probe"
    $scriptPath = Join-Path $script:Root "tests\test_bridge_probe.ps1"
    if (-not (Test-Path -LiteralPath $scriptPath)) {
        Complete-Stage $ctx $false "tests\test_bridge_probe.ps1 not found" "Restore the headless bridge probe (tests\bridge_probe + tests\test_bridge_probe.ps1)."
    }
    $bpOut = Join-Path $OutDir "bridge-probe"
    $bpBuild = Join-Path $script:Root "build-bridge"
    $args = @("-RepoRoot", $script:Root, "-AppBuildDir", $script:BuildDir, "-BuildDir", $bpBuild, "-OutDir", $bpOut)
    if ($QtPrefix) { $args += @("-QtPrefix", $QtPrefix) }
    $r = Invoke-ChildScript -Ctx $ctx -FilePath $scriptPath -Arguments $args -ShowPattern "^\[INFO\]|^\[FAIL\]|^gpu-|^env-|^saved-|^welcome|^radius-|^feedback-|^seed-|^probe-|BRIDGE PROBE|^bridge probe:"
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and ($text -match "BRIDGE PROBE PASSED \((?<scenarios>\d+) scenarios, (?<checks>\d+) checks\)")
    if ($ok) {
        $scenarios = [int]$Matches["scenarios"]
        $checks = [int]$Matches["checks"]
        $ctx.Checks = $checks
        Complete-Stage $ctx $true ("headless QmlBridge probe: {0} scenarios / {1} checks passed (offscreen, no window)" -f $scenarios, $checks)
        return
    }
    $why = "headless bridge probe failed (exit code {0})" -f $r.ExitCode
    Complete-Stage $ctx $false $why ("Read {0}\bridge-probe\_summary.txt and <scenario>.txt. Direct: powershell -NoProfile -ExecutionPolicy Bypass -File tests\test_bridge_probe.ps1 -AppBuildDir '{1}' -BuildDir '{2}' -OutDir '{3}'. If the GUI build is missing/stale, rerun -Level standard without -SkipBuild. GPU-dependent scenarios need a working OpenCL GPU probe on the reference machine; -SkipBridgeProbe skips only this stage." -f $OutDir, $script:BuildDir, $bpBuild, $bpOut)
}

# ---------------------------------------------------------------------------
# Stage: UI smoke (standard = non-Slow subset or -Filter; release = full suite)
# ---------------------------------------------------------------------------
function Invoke-SmokeStage {
    param([switch]$Full)
    $ctx = Begin-Stage "smoke"
    $exe = Join-Path $script:AppDir "WitchFinder.exe"
    if (-not (Test-Path -LiteralPath $exe)) {
        Complete-Stage $ctx $false ("missing executable: {0}" -f $exe) "Run without -SkipBuild (or scripts\build.ps1 -SkipTests) first."
    }
    if (-not (Test-Path -LiteralPath (Join-Path $script:AppDir "WitchFinder\qmldir"))) {
        Complete-Stage $ctx $false ("runtime is incomplete: {0}\WitchFinder\qmldir missing" -f $script:AppDir) "Run a full build (scripts\build.ps1 -SkipTests) - the app directory must contain Qt DLLs, WitchFinder\qmldir and i18n\*.qm. Do not use a stale build-qa\app-snapshot."
    }
    try { Wait-QuietWindow -Purpose "UI smoke" -ProcessNames @("WitchFinder") } catch {
        Complete-Stage $ctx $false $_.Exception.Message "Close other WitchFinder instances, or rerun with -AllowOtherGui for smoke only. For frame/benchmark a quiet window is always required."
    }
    $smokeOut = Join-Path $OutDir "smoke"
    $smokeJson = Join-Path $smokeOut "ui-smoke-results.json"
    $args = @("-AppDir", $script:AppDir, "-OutDir", $smokeOut, "-JsonPath", $smokeJson)
    $mode = "full"
    if ($Full) {
        $mode = "full"
    } elseif ($Filter) {
        $mode = "filtered"
        $args += @("-Filter", $Filter)
        if ($SkipSlow) { $args += "-SkipSlow" }
    } else {
        $mode = "non-slow"
        $args += "-SkipSlow"
    }
    if ($AllowOtherGui) { $args += "-AllowOtherGui" } else { $args += @("-WaitForNoGuiSeconds", [string]$QuietTimeoutSeconds) }
    $show = '^\s{2}smoke-|^\[FAIL\]|^UI SMOKE|^\[INFO\] (app|out)='
    $r = Invoke-ChildScript -Ctx $ctx -FilePath (Join-Path $script:Root "tests\test_ui_smoke.ps1") -Arguments $args -ShowPattern $show
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and ($text -match "UI SMOKE PASSED \((?<checks>\d+) checks, (?<scenarios>\d+) scenarios\)")
    if ($ok) {
        $checks = [int]$Matches["checks"]
        $scenarios = [int]$Matches["scenarios"]
        $ctx.Checks = $checks
        $reason = ""
        if (-not (Test-Path -LiteralPath $smokeJson)) {
            $reason = "smoke JSON summary missing: $smokeJson"
        } else {
            try {
                $j = ConvertFrom-Json -InputObject ([System.IO.File]::ReadAllText($smokeJson, [System.Text.Encoding]::UTF8))
                if ([int]$j.scenarioCount -ne $scenarios -or @($j.results).Count -ne $scenarios) {
                    $reason = ("ui-smoke-results.json scenarioCount ({0}) / results ({1}) != summary scenarios ({2})" -f $j.scenarioCount, @($j.results).Count, $scenarios)
                }
            } catch { $reason = "cannot parse ui-smoke-results.json: " + $_.Exception.Message }
        }
        if (-not $reason -and ($text -match "\[INFO\] out=.*scenarios=(\d+)")) {
            if ([int]$Matches[1] -ne $scenarios) { $reason = ("selected scenarios ({0}) != executed scenarios ({1})" -f $Matches[1], $scenarios) }
        }
        if (-not $reason -and ($text -notmatch "all \d+ scenario screenshots are pairwise distinct")) {
            $reason = "pairwise-distinct screenshot check line missing from smoke output"
        }
        if ($reason) {
            Complete-Stage $ctx $false ($reason) ("Inspect {0} and {1}; the smoke summary and JSON disagree or the smoke output format changed." -f $smokeOut, $smokeJson)
        }
        Complete-Stage $ctx $true ("UI smoke: {0} checks / {1} scenarios ({2})" -f $checks, $scenarios, $mode) -Meta @{ outDir = $smokeOut; json = $smokeJson; scenarios = $scenarios; mode = $mode }
        return
    }
    # failure path
    if ($text -match "UI SMOKE PASSED \((?<checks>\d+) checks, (?<scenarios>\d+) scenarios\)") { $ctx.Checks = [int]$Matches["checks"] }
    elseif ($text -match "\((?<checks>\d+) checks\)") { $ctx.Checks = [int]$Matches["checks"] }
    $why = "UI smoke failed (exit code {0})" -f $r.ExitCode
    if ($text -match "no scenarios selected") { $why = "no smoke scenarios matched -Filter '$Filter'" }
    elseif ($text -match "Another WitchFinder process") { $why = "another WitchFinder instance is still running (quiet window unavailable)" }
    $next = ("Re-run one failing scenario directly: powershell -NoProfile -ExecutionPolicy Bypass -File tests\test_ui_smoke.ps1 -AppDir '{0}' -OutDir '{1}\smoke-retry' -Filter '<failed scenario>'. PNG/stderr/stdout per scenario are in {2}. If only a specific hook changed, use -Level standard -Filter '<regex>'." -f $script:AppDir, $OutDir, $smokeOut)
    if ($why -like "*matched*") { $next = "Fix the -Filter regex (scenario names are in tests\test_ui_smoke.ps1; the script prints 'no scenarios selected' when nothing matches) and rerun." }
    Complete-Stage $ctx $false $why $next
}

# ---------------------------------------------------------------------------
# Stage: frame probe (opt-in; quiet window; QSettings backed up/restored)
# ---------------------------------------------------------------------------
function Invoke-FrameProbeStage {
    $ctx = Begin-Stage "frame-probe"
    $exe = Join-Path $script:AppDir "WitchFinder.exe"
    if (-not (Test-Path -LiteralPath $exe)) {
        Complete-Stage $ctx $false ("missing executable: {0}" -f $exe) "Run -Level standard (build) first, or omit -SkipBuild."
    }
    try { Wait-QuietWindow -Purpose "frame probe" -ProcessNames @("WitchFinder") -ForceWait } catch {
        Complete-Stage $ctx $false $_.Exception.Message "Close other WitchFinder instances and any other foreground work, then rerun -WithFrameProbe (frame probe must stay exclusive)."
    }
    $frameDir = Join-Path $OutDir "frame"
    New-Item -ItemType Directory -Force -Path $frameDir | Out-Null

    if (-not ("WfSelfcheck.FrameWin" -as [type])) {
        Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
namespace WfSelfcheck {
    public class FrameWin {
        [DllImport("user32.dll")] public static extern bool SetWindowPos(IntPtr h, IntPtr after, int x, int y, int cx, int cy, uint flags);
        [DllImport("user32.dll")] public static extern bool ShowWindow(IntPtr h, int cmd);
        [DllImport("user32.dll")] public static extern bool SetForegroundWindow(IntPtr h);
        [DllImport("user32.dll")] public static extern bool SetCursorPos(int x, int y);
        [DllImport("user32.dll")] public static extern bool ClientToScreen(IntPtr h, ref POINT p);
        [StructLayout(LayoutKind.Sequential)] public struct POINT { public int X, Y; }
    }
}
'@
    }

    $regRoot = "HKCU:\Software\PillerBean\WitchFinder"
    $regNative = "HKCU\Software\PillerBean\WitchFinder"
    $regBackup = Join-Path $frameDir "_qsettings-prev.reg"
    if (Test-Path -LiteralPath $regBackup) { Remove-Item -LiteralPath $regBackup -Force }
    $hadReg = Test-Path -LiteralPath $regRoot
    $envSaved = Save-WfEnvironment
    $runs = @(@{ Tag = "idle"; Hover = $false })
    if (-not $NoFrameHover) { $runs += @{ Tag = "hover"; Hover = $true } }
    $runSummaries = New-Object System.Collections.Generic.List[string]
    $errTexts = New-Object System.Collections.Generic.List[string]
    $shotHashes = @{}
    $fatal = ""
    $frameSw = [System.Diagnostics.Stopwatch]::StartNew()

    try {
        if ($hadReg) {
            $prevEap = $ErrorActionPreference
            $ErrorActionPreference = "Continue"
            $exportRc = -1
            try { & reg.exe export $regNative $regBackup /y *> $null; $exportRc = $LASTEXITCODE } finally { $ErrorActionPreference = $prevEap }
            if ($exportRc -ne 0 -or -not (Test-Path -LiteralPath $regBackup)) {
                throw ("failed to back up QSettings registry tree to {0} (reg export exit {1})" -f $regBackup, $exportRc)
            }
            Add-Note $ctx ("QSettings backed up to {0}" -f $regBackup)
        } else {
            Add-Note $ctx "no existing WitchFinder QSettings tree; frame probe runs with WITCHFINDER_RESET_SETTINGS=1 and the tree is removed afterwards"
        }

        foreach ($run in $runs) {
            $tag = [string]$run.Tag
            $shot = Join-Path $frameDir ("frame-{0}.png" -f $tag)
            $flog = Join-Path $frameDir ("frame-{0}.txt" -f $tag)
            $err = Join-Path $frameDir ("frame-{0}.err.txt" -f $tag)
            $outf = Join-Path $frameDir ("frame-{0}.out.txt" -f $tag)
            foreach ($p in @($shot, $flog, $err, $outf)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }

            Clear-WfEnvironment
            $envPairs = [ordered]@{
                WITCHFINDER_RESET_SETTINGS = "1"
                WITCHFINDER_SEED           = "-143551518615525778"
                WITCHFINDER_AUTOSTART      = "1"
                WITCHFINDER_RADIUS         = "30000000"
                WITCHFINDER_LOWY_MAX       = "-10"
                WITCHFINDER_SHOT           = $shot
                WITCHFINDER_SHOT_DELAY     = "15000"
                WITCHFINDER_FRAME_LOG      = $flog
                WF_GPU_DEBUG               = "1"
            }
            foreach ($k in @($envPairs.Keys)) { [Environment]::SetEnvironmentVariable([string]$k, [string]$envPairs[$k], "Process") }

            $proc = $null
            $timedOut = $false
            $runSw = [System.Diagnostics.Stopwatch]::StartNew()
            try {
                $proc = Start-Process -FilePath $exe -WorkingDirectory $script:AppDir -PassThru -WindowStyle Normal -RedirectStandardOutput $outf -RedirectStandardError $err
            } catch {
                Add-Check $ctx $false ("{0}: launch failed: {1}" -f $tag, $_.Exception.Message)
                continue
            }
            Start-Sleep -Milliseconds 1400
            $proc.Refresh()
            $hwnd = $proc.MainWindowHandle
            $waited = 0
            while ($hwnd -eq [IntPtr]::Zero -and -not $proc.HasExited -and $waited -lt 4000) {
                Start-Sleep -Milliseconds 200
                $waited += 200
                $proc.Refresh()
                $hwnd = $proc.MainWindowHandle
            }
            if ($proc.HasExited) {
                Add-Check $ctx $false ("{0}: app exited before frame capture" -f $tag)
            } elseif ($hwnd -eq [IntPtr]::Zero) {
                Add-Check $ctx $false ("{0}: main window handle not found within 5.4s" -f $tag)
            } else {
                [WfSelfcheck.FrameWin]::ShowWindow($hwnd, 9) | Out-Null
                [WfSelfcheck.FrameWin]::SetWindowPos($hwnd, [IntPtr](-1), 0, 0, 0, 0, 0x0003) | Out-Null
                [WfSelfcheck.FrameWin]::SetForegroundWindow($hwnd) | Out-Null
                if ($run.Hover) {
                    $pt = New-Object WfSelfcheck.FrameWin+POINT
                    $pt.X = $FrameHoverX
                    $pt.Y = $FrameHoverY
                    [WfSelfcheck.FrameWin]::ClientToScreen($hwnd, [ref]$pt) | Out-Null
                    [WfSelfcheck.FrameWin]::SetCursorPos($pt.X, $pt.Y) | Out-Null
                } else {
                    [WfSelfcheck.FrameWin]::SetCursorPos(5, 5) | Out-Null
                }
            }
            if (-not $proc.HasExited) {
                $finished = $proc.WaitForExit(60000)
                if (-not $finished) {
                    $timedOut = $true
                    try { $proc.Kill() } catch { }
                    try { $proc.WaitForExit(5000) | Out-Null } catch { }
                } else {
                    $proc.WaitForExit()
                }
            }
            $runSw.Stop()
            try { [WfSelfcheck.FrameWin]::SetCursorPos(5, 5) | Out-Null } catch { }
            $exitCode = -1
            if (-not $timedOut) {
                try { if ($proc.HasExited) { $exitCode = [int]$proc.ExitCode } } catch { $exitCode = -1 }
            }
            Add-Check $ctx (($exitCode -eq 0) -and (-not $timedOut)) ("{0}: exited 0 within 60s (exit={1}, wall={2})" -f $tag, $exitCode, (Format-Duration $runSw.Elapsed.TotalSeconds))

            # ---- parse frame log ----
            $metrics = @{}
            if (Test-Path -LiteralPath $flog) {
                foreach ($ln in @(Get-Content -LiteralPath $flog -Encoding UTF8 -ErrorAction SilentlyContinue)) {
                    if ($null -ne $ln -and $ln -match "^\s*([A-Za-z0-9_]+)=([0-9]+(?:\.[0-9]+)?)\s*$") { $metrics[$Matches[1]] = $Matches[2] }
                }
            }
            Write-StageLine $ctx ("[{0}] frame log ({1} metrics):" -f $tag, $metrics.Count)
            foreach ($k in @("frames", "span_ms", "avg_gap_ms", "p50_gap_ms", "p95_gap_ms", "p99_gap_ms", "max_gap_ms", "over_33ms", "over_50ms", "fps")) {
                if ($metrics.ContainsKey($k)) { Write-StageLine $ctx ("  {0}={1}" -f $k, $metrics[$k]) }
            }
            $errText = ""
            if (Test-Path -LiteralPath $err) { $errText = [System.IO.File]::ReadAllText($err, [System.Text.Encoding]::UTF8) }
            $errTexts.Add($errText)
            if ($errText -match "(gpu-pipeline:[^\r\n]+)") { Write-StageLine $ctx ("  " + $Matches[1].Trim()) }

            $metricsOk = ($metrics.ContainsKey("frames") -and $metrics.ContainsKey("avg_gap_ms") -and $metrics.ContainsKey("p95_gap_ms") -and $metrics.ContainsKey("over_50ms") -and $metrics.ContainsKey("fps"))
            Add-Check $ctx $metricsOk ("{0}: frame log parsed ({1} metrics)" -f $tag, $metrics.Count)
            if ($metricsOk) {
                $frames = [int](ConvertTo-InvariantDouble $metrics["frames"])
                $avg = ConvertTo-InvariantDouble $metrics["avg_gap_ms"]
                $p95 = ConvertTo-InvariantDouble $metrics["p95_gap_ms"]
                $over50 = [int](ConvertTo-InvariantDouble $metrics["over_50ms"])
                $fps = ConvertTo-InvariantDouble $metrics["fps"]
                if ($metrics.ContainsKey("span_ms")) {
                    $spanMs = ConvertTo-InvariantDouble $metrics["span_ms"]
                    if ($spanMs -lt 10000) {
                        Add-Warning $ctx ("{0}: frame log span_ms={1} < 10000; the window may have been covered/minimized mid-run, so this sample is shorter than the intended ~12 s (metrics are still checked; rerun with the app foregrounded for a full sample)" -f $tag, $spanMs)
                    }
                }
                Add-Check $ctx ($frames -ge $FrameMinFrames) ("{0}: frames={1} >= {2}" -f $tag, $frames, $FrameMinFrames)
                Add-Check $ctx ($avg -le $FrameMaxAvgMs) ("{0}: avg_gap_ms={1} <= {2}" -f $tag, $avg, $FrameMaxAvgMs)
                Add-Check $ctx ($p95 -le $FrameMaxP95Ms) ("{0}: p95_gap_ms={1} <= {2}" -f $tag, $p95, $FrameMaxP95Ms)
                Add-Check $ctx ($over50 -le $FrameMaxOver50) ("{0}: over_50ms={1} <= {2}" -f $tag, $over50, $FrameMaxOver50)
                $runSummaries.Add(("{0}: avg={1}ms p95={2}ms over50={3} fps={4}" -f $tag, $avg, $p95, $over50, $fps))
            }

            $pngInfo = Get-PngInfo $shot
            Add-Check $ctx ($null -ne $pngInfo) ("{0}: screenshot is a valid PNG" -f $tag)
            if ($null -ne $pngInfo) {
                Add-Check $ctx (($pngInfo.Width -eq 1280) -and ($pngInfo.Height -eq 860)) ("{0}: screenshot is 1280x860 (got {1}x{2})" -f $tag, $pngInfo.Width, $pngInfo.Height)
                Add-Check $ctx ($pngInfo.Bytes -ge 20000) ("{0}: screenshot size {1} bytes >= 20 KB" -f $tag, $pngInfo.Bytes)
                $shotHashes[$tag] = $pngInfo.Hash
            }
        }

        $allErr = ($errTexts.ToArray() -join "`n")
        $qmlClean = ($allErr -notmatch "(?i)(TypeError|ReferenceError|Binding loop|QQmlApplicationEngine failed)")
        Add-Check $ctx $qmlClean "frame probe stderr has no QML/binding errors (GPU debug lines allowed)"
        if ($shotHashes.ContainsKey("idle") -and $shotHashes.ContainsKey("hover")) {
            if ($shotHashes["idle"] -eq $shotHashes["hover"]) {
                Add-Note $ctx "idle and hover screenshots are byte-identical (hover may not have hit the cancel button at $FrameHoverX,$FrameHoverY; verify the layout or use -NoFrameHover)"
            } else {
                Add-Note $ctx "idle/hover screenshots differ (hover capture exercised a repaint)"
            }
        }
    } catch {
        $fatal = $_.Exception.Message
        Add-Check $ctx $false ("frame probe exception: " + $fatal)
    } finally {
        try { Restore-WfEnvironment -Saved $envSaved } catch { }
        try {
            if (Test-Path -LiteralPath $regRoot) { Remove-Item -LiteralPath $regRoot -Recurse -Force }
            if ($hadReg -and (Test-Path -LiteralPath $regBackup)) {
                $prevEap = $ErrorActionPreference
                $ErrorActionPreference = "Continue"
                $importRc = -1
                try { & reg.exe import $regBackup *> $null; $importRc = $LASTEXITCODE } finally { $ErrorActionPreference = $prevEap }
                if ($importRc -ne 0) { Write-Host ("[WARN] failed to restore QSettings backup {0}" -f $regBackup) -ForegroundColor Yellow }
            }
            if (Test-Path -LiteralPath $regBackup) { Remove-Item -LiteralPath $regBackup -Force }
        } catch {
            Write-Host ("[WARN] QSettings restore failed: " + $_.Exception.Message) -ForegroundColor Yellow
        }
    }
    $frameSw.Stop()
    $summary = "frame probe: " + ($runSummaries.ToArray() -join "; ")
    if ($runSummaries.Count -eq 0) { $summary = "frame probe produced no usable run" }
    if ($fatal) { $summary = "frame probe failed: $fatal" }
    if ($ctx.Fails.Count -eq 0) {
        Complete-Stage $ctx $true $summary -Meta @{ runs = @($runSummaries.ToArray()); hover = [bool](-not $NoFrameHover); killMs = $frameSw.ElapsedMilliseconds }
        return
    }
    Complete-Stage $ctx $false ("frame probe regression/failure ({0} check(s) failed)" -f $ctx.Fails.Count) ("Ensure the machine is idle (no other WitchFinder/build/benchmark/GPU app), keep the desktop unlocked, then rerun -WithFrameProbe. Inspect {0}\frame-*.txt/.err.txt. Thresholds are tunable: -FrameMaxAvgMs / -FrameMaxP95Ms / -FrameMaxOver50 / -FrameMinFrames; hover coordinates: -FrameHoverX/-FrameHoverY (or -NoFrameHover)." -f $frameDir)
}

# ---------------------------------------------------------------------------
# Stage: official CPU benchmark (benchmarks\benchmark.ps1; -Quick unless -FullBenchmark)
# ---------------------------------------------------------------------------
function Invoke-BenchmarkStage {
    $ctx = Begin-Stage "benchmark"
    $exe = Join-Path $script:AppDir "witchfinder_tests.exe"
    if (-not (Test-Path -LiteralPath $exe)) {
        Complete-Stage $ctx $false ("missing executable: {0}" -f $exe) "Run -Level standard (build) first, or omit -SkipBuild."
    }
    try {
        Wait-QuietWindow -Purpose "benchmark" -ProcessNames @("WitchFinder", "witchfinder_tests", "witchfinder_java263_probe", "witchfinder_coverage_probe", "i18n_probe") -ForceWait
    } catch {
        Complete-Stage $ctx $false $_.Exception.Message "Close other WitchFinder/test/benchmark processes and avoid builds or heavy background load while benchmarking; rerun -WithBenchmark."
    }
    $bmOut = Join-Path $OutDir "benchmark"
    New-Item -ItemType Directory -Force -Path $bmOut | Out-Null
    $jsonPath = Join-Path $bmOut "benchmark.json"
    $args = @("-Exe", $exe, "-JsonPath", $jsonPath)
    if (-not $FullBenchmark) { $args += "-Quick" }
    $r = Invoke-ChildScript -Ctx $ctx -FilePath (Join-Path $script:Root "benchmarks\benchmark.ps1") -Arguments $args -ShowPattern "^==|^\[FAIL\]|BENCHMARK|^\[INFO\]"
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and ($text -match "BENCHMARK PASSED \((?<checks>\d+) checks\)")
    if ($ok) {
        $checks = [int]$Matches["checks"]
        $ctx.Checks = $checks
        $bmMode = "full"
        if (-not $FullBenchmark) { $bmMode = "-Quick" }
        Complete-Stage $ctx $true ("benchmark passed: {0} checks ({1})" -f $checks, $bmMode) -Meta @{ json = $jsonPath; full = [bool]$FullBenchmark }
        return
    }
    if ($text -match "\((?<checks>\d+) checks\)") { $ctx.Checks = [int]$Matches["checks"] }
    Complete-Stage $ctx $false ("benchmark failed (exit code {0})" -f $r.ExitCode) ("Run benchmarks\benchmark.ps1 -Exe '{0}' -Quick (or without -Quick) directly and read the [FAIL] lines; keep a quiet machine for stable timing; JSON: {1}" -f $exe, $jsonPath)
}

# ---------------------------------------------------------------------------
# Release artifact helpers: snapshot, package, zip/SHA/doc verification
# ---------------------------------------------------------------------------
function Copy-ArchiveSnapshot {
    param([string]$SourceZip)
    $relDir = Join-Path $OutDir "release"
    New-Item -ItemType Directory -Force -Path $relDir | Out-Null
    $leaf = Split-Path -Leaf $SourceZip
    $dst = Join-Path $relDir $leaf
    Copy-Item -LiteralPath $SourceZip -Destination $dst -Force
    if (Test-Path -LiteralPath ($SourceZip + ".sha256")) { Copy-Item -LiteralPath ($SourceZip + ".sha256") -Destination ($dst + ".sha256") -Force }
    return $dst
}

function Invoke-PackageStage {
    $ctx = Begin-Stage "package"
    $zipName = "WitchFinder-v{0}-win64.zip" -f $script:Version
    $distZip = Join-Path (Join-Path $script:Root "dist") $zipName
    if (Test-Path -LiteralPath $distZip) {
        $priorDir = Join-Path $OutDir "release\prior-dist"
        New-Item -ItemType Directory -Force -Path $priorDir | Out-Null
        Copy-Item -LiteralPath $distZip -Destination $priorDir -Force
        if (Test-Path -LiteralPath ($distZip + ".sha256")) { Copy-Item -LiteralPath ($distZip + ".sha256") -Destination $priorDir -Force }
        Write-StageLine $ctx ("[INFO] previous archive preserved under {0}" -f $priorDir)
    }
    $args = @("-SkipBuild", "-SkipTests", "-BuildDir", $script:BuildDir)
    if ($QtPrefix) { $args += @("-QtPrefix", $QtPrefix) }
    $r = Invoke-ChildScript -Ctx $ctx -FilePath (Join-Path $script:Root "scripts\package.ps1") -Arguments $args -ShowPattern "^==>|SHA256 sidecar|Refusing|error|FAILED|fatal"
    $text = ($ctx.Lines -join "`n")
    $archive = $null
    if ($text -match "(?m)^==> Archive: (.+?)\s*$") { $archive = $Matches[1].Trim() }
    if (-not $archive) { $archive = $distZip }
    Add-Check $ctx ($r.ExitCode -eq 0) ("package.ps1 exit code 0 (got {0})" -f $r.ExitCode)
    Add-Check $ctx (Test-Path -LiteralPath $archive) ("archive created: {0}" -f $archive)
    if (Test-Path -LiteralPath $archive) {
        $snapshot = Copy-ArchiveSnapshot -SourceZip $archive
        $script:ZipPath = $snapshot
        Add-Check $ctx (Test-Path -LiteralPath $snapshot) ("archive snapshot copied to {0}" -f $snapshot)
        Add-Check $ctx (Test-Path -LiteralPath ($snapshot + ".sha256")) "SHA256 sidecar snapshot exists"
    }
    if ($ctx.Fails.Count -eq 0) {
        Complete-Stage $ctx $true ("package: {0} (snapshot in {1})" -f $zipName, (Join-Path $OutDir "release"))
        return
    }
    Complete-Stage $ctx $false "package.ps1 did not produce a valid archive" ("Run scripts\package.ps1 -SkipBuild -SkipTests -BuildDir '$($script:BuildDir)' directly and read its output; check Qt windeployqt, VC runtime and docs\release-notes-v$($script:Version).md. Then rerun -Level release.")
}

function Invoke-ZipVerifyStage {
    $ctx = Begin-Stage "zip-verify"
    $zipPath = $script:ZipPath
    $version = $script:Version
    $distDir = Join-Path $script:Root "dist\WitchFinder"
    $leaf = ""
    if ($zipPath) { $leaf = Split-Path -Leaf $zipPath }
    if (-not $zipPath -or -not (Test-Path -LiteralPath $zipPath)) {
        Complete-Stage $ctx $false ("archive missing: {0}" -f $zipPath) ("Run without -SkipPackage so scripts\package.ps1 creates dist\WitchFinder-v{0}-win64.zip, or provide an existing archive for this version." -f $version)
    }
    Add-Type -AssemblyName System.IO.Compression.FileSystem
    $zipItem = Get-Item -LiteralPath $zipPath
    Add-Check $ctx ($zipItem.Length -gt 10MB) ("archive size plausible: {0:N1} MB" -f ($zipItem.Length / 1MB))
    $sha = Get-FileSha256 $zipPath
    $script:ZipSha = $sha
    $sidecar = $zipPath + ".sha256"
    Add-Check $ctx (Test-Path -LiteralPath $sidecar) ("SHA256 sidecar exists: {0}" -f (Split-Path -Leaf $sidecar))
    if (Test-Path -LiteralPath $sidecar) {
        $sideText = ([System.IO.File]::ReadAllText($sidecar, [System.Text.Encoding]::ASCII)).Trim()
        if ($sideText -match "^(?<hash>[0-9A-Fa-f]{64})\s+\*?(?<name>[^\r\n]+)$") {
            $sideHash = $Matches["hash"].ToUpperInvariant()
            $sideName = $Matches["name"].Trim()
            Add-Check $ctx ($sideHash -eq $sha) ("sidecar SHA256 matches archive ({0}...)" -f $sha.Substring(0, 16))
            Add-Check $ctx ($sideName -ieq $leaf) ("sidecar names archive: {0}" -f $sideName)
        } else {
            Add-Check $ctx $false "sidecar format is '<64-hex>  <filename>'"
        }
    }
    $distZip = Join-Path (Join-Path $script:Root "dist") $leaf
    if (Test-Path -LiteralPath $distZip) {
        Add-Check $ctx ((Get-FileSha256 $distZip) -eq $sha) "dist copy matches archived snapshot hash"
    } else {
        Add-Warning $ctx ("dist\{0} not present; skipped dist-copy hash comparison" -f $leaf)
    }

    $zip = $null
    $fileNames = New-Object System.Collections.Generic.List[string]
    $entryByLower = @{}
    $zipOpen = $false
    try {
        try {
            $zip = [System.IO.Compression.ZipFile]::OpenRead($zipPath)
            $zipOpen = $true
        } catch {
            Add-Check $ctx $false ("cannot open archive: " + $_.Exception.Message)
        }
        if ($zipOpen) {
            $allNames = New-Object System.Collections.Generic.List[string]
            $dirCount = 0
            $entryCount = 0
            foreach ($e in $zip.Entries) {
                $entryCount++
                $n = $e.FullName.Replace("\", "/")
                $allNames.Add($n)
                if ($n.EndsWith("/")) { $dirCount++; continue }
                $fileNames.Add($n)
                $entryByLower[$n.ToLowerInvariant()] = $e
            }
            Add-Check $ctx ($entryCount -gt 100) ("archive contains {0} entries ({1} files, {2} dirs)" -f $entryCount, $fileNames.Count, $dirCount)
            $dupes = @($allNames | ForEach-Object { $_.ToLowerInvariant() } | Group-Object | Where-Object { $_.Count -gt 1 } | ForEach-Object { $_.Name })
            Add-Check $ctx ($dupes.Count -eq 0) ("no duplicate (case-insensitive) entry names{0}" -f $(if ($dupes.Count -gt 0) { ": " + (($dupes | Select-Object -First 5) -join ", ") } else { "" }))
            $unsafe = @($allNames | Where-Object { $_ -match "(^/|^[A-Za-z]:|(^|/)\.\.(/|$))" })
            Add-Check $ctx ($unsafe.Count -eq 0) ("no absolute or parent-traversal entry paths{0}" -f $(if ($unsafe.Count -gt 0) { ": " + (($unsafe | Select-Object -First 5) -join ", ") } else { "" }))

            $nameSet = @{}
            foreach ($n in $fileNames) { $nameSet[$n.ToLowerInvariant()] = $true }
            $locales = @(Get-ChildItem -LiteralPath (Join-Path $script:Root "i18n") -Filter "*.ts" -File -ErrorAction SilentlyContinue | ForEach-Object { $_.BaseName } | Sort-Object -Unique)
            $required = @(
                "WitchFinder.exe", "WitchFinderBedrock.dll", "WitchFinder/qmldir",
                "README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md",
                "docs/USAGE.md", ("docs/release-notes-v{0}.md" -f $version),
                "platforms/qwindows.dll", "Qt6Core.dll", "Qt6Gui.dll", "Qt6Qml.dll",
                "Qt6Quick.dll", "Qt6QuickControls2.dll", "Qt6Network.dll"
            )
            foreach ($loc in $locales) { $required += ("i18n/{0}.qm" -f $loc) }
            $missing = @($required | Where-Object { -not $nameSet.ContainsKey($_.ToLowerInvariant()) })
            Add-Check $ctx ($missing.Count -eq 0) ("required archive entries present ({0} checked){1}" -f $required.Count, $(if ($missing.Count -gt 0) { "; missing: " + ($missing -join ", ") } else { "" }))
            $qmlQuick = @($fileNames | Where-Object { $_ -like "qml/QtQuick/*" }).Count
            $qmlQml = @($fileNames | Where-Object { $_ -like "qml/QtQml/*" }).Count
            $docImgs = @($fileNames | Where-Object { $_ -like "docs/images/*.png" }).Count
            $licFiles = @($fileNames | Where-Object { $_ -like "licenses/*" }).Count
            Add-Check $ctx (($qmlQuick -ge 100) -and ($qmlQml -ge 1)) ("QML runtime modules present (QtQuick={0}, QtQml={1} files)" -f $qmlQuick, $qmlQml)
            Add-Check $ctx ($docImgs -ge 1) ("docs images present ({0} PNG)" -f $docImgs)
            Add-Check $ctx ($licFiles -ge 1) ("license files present ({0})" -f $licFiles)
            $vcMissing = @(@("vcruntime140.dll", "msvcp140.dll") | Where-Object { -not $nameSet.ContainsKey($_) })
            if ($vcMissing.Count -gt 0) { Add-Warning $ctx ("VC runtime DLLs missing from archive: {0} (portable package may need the VC++ redistributable)" -f ($vcMissing -join ", ")) }

            # ---- archive entries vs. build outputs / repo docs ----
            $refPairs = New-Object System.Collections.Generic.List[object]
            $appExe = Join-Path $script:AppDir "WitchFinder.exe"
            $refPairs.Add(@{ Entry = "WitchFinder.exe"; Disk = $appExe; Label = "build exe" })
            $refPairs.Add(@{ Entry = "WitchFinderBedrock.dll"; Disk = (Join-Path $script:AppDir "WitchFinderBedrock.dll"); Label = "build Bedrock DLL" })
            $refPairs.Add(@{ Entry = "WitchFinder/qmldir"; Disk = (Join-Path $script:BuildDir "WitchFinder\qmldir"); Label = "build QML metadata" })
            foreach ($loc in $locales) { $refPairs.Add(@{ Entry = ("i18n/{0}.qm" -f $loc); Disk = (Join-Path $script:AppDir ("i18n\{0}.qm" -f $loc)); Label = "build qm" }) }
            foreach ($docName in @("README.md", "LICENSE", "THIRD_PARTY_NOTICES.md", "CHANGELOG.md", "docs/USAGE.md", ("docs/release-notes-v{0}.md" -f $version))) {
                $refPairs.Add(@{ Entry = $docName; Disk = (Join-Path $script:Root ($docName -replace "/", "\")); Label = "repo doc" })
            }
            foreach ($p in $refPairs) {
                $key = ([string]$p.Entry).ToLowerInvariant()
                if (-not $entryByLower.ContainsKey($key)) {
                    Add-Check $ctx $false ("archive entry missing: {0}" -f $p.Entry)
                    continue
                }
                if (-not (Test-Path -LiteralPath $p.Disk)) {
                    if ($SkipPackage) { Add-Warning $ctx ("build reference missing, skipped hash comparison: {0}" -f $p.Disk) }
                    else { Add-Check $ctx $false ("reference file missing: {0}" -f $p.Disk) }
                    continue
                }
                $eh = Get-ZipEntrySha256 $entryByLower[$key]
                $dh = Get-FileSha256 $p.Disk
                Add-Check $ctx ($eh -eq $dh) ("archive {0} == {1}" -f $p.Entry, $p.Label)
            }

            # ---- all docs/* entries must match the repo docs (catches stale docs in the zip) ----
            $docEntries = @($fileNames | Where-Object { $_ -like "docs/*" })
            $docMismatch = @()
            $docChecked = 0
            foreach ($n in $docEntries) {
                $diskPath = Join-Path $script:Root ($n -replace "/", "\")
                if (-not (Test-Path -LiteralPath $diskPath -PathType Leaf)) { $docMismatch += ($n + " (not in repo)"); continue }
                if ((Get-ZipEntrySha256 $entryByLower[$n.ToLowerInvariant()]) -ne (Get-FileSha256 $diskPath)) { $docMismatch += ($n + " (hash differs)") } else { $docChecked++ }
            }
            Add-Check $ctx ($docMismatch.Count -eq 0) ("all archive docs/* match repo files ({0} files){1}" -f $docChecked, $(if ($docMismatch.Count -gt 0) { "; mismatches: " + (($docMismatch | Select-Object -First 6) -join ", ") } else { "" }))

            # ---- archive vs. staged dist\WitchFinder folder ----
            if (Test-Path -LiteralPath $distDir -PathType Container) {
                $distFiles = @(Get-ChildItem -LiteralPath $distDir -Recurse -File -Force -ErrorAction SilentlyContinue)
                $distMap = @{}
                foreach ($f in $distFiles) {
                    $rel = $f.FullName.Substring($distDir.Length)
                    if ($rel.StartsWith("\")) { $rel = $rel.Substring(1) }
                    $rel = $rel.Replace("\", "/")
                    $distMap[$rel.ToLowerInvariant()] = $f.FullName
                }
                $missingInDist = @($fileNames | Where-Object { -not $distMap.ContainsKey($_.ToLowerInvariant()) })
                $extraInDist = @($distMap.Keys | Where-Object { -not $nameSet.ContainsKey($_) })
                Add-Check $ctx (($missingInDist.Count -eq 0) -and ($extraInDist.Count -eq 0)) ("archive file set == dist\WitchFinder file set ({0} files; missing={1}, extra={2})" -f $fileNames.Count, $missingInDist.Count, $extraInDist.Count)
                $hashDiff = @()
                foreach ($n in $fileNames) {
                    $k = $n.ToLowerInvariant()
                    if (-not $distMap.ContainsKey($k)) { continue }
                    if ((Get-ZipEntrySha256 $entryByLower[$k]) -ne (Get-FileSha256 $distMap[$k])) { $hashDiff += $n }
                }
                Add-Check $ctx ($hashDiff.Count -eq 0) ("all archive entries byte-match dist\WitchFinder ({0} compared){1}" -f ($fileNames.Count - $missingInDist.Count), $(if ($hashDiff.Count -gt 0) { "; differing: " + (($hashDiff | Select-Object -First 6) -join ", ") } else { "" }))
            } else {
                Add-Warning $ctx "dist\WitchFinder not present; skipped archive-vs-staged-folder comparison"
            }

            # ---- extract the archive and sanity-check the extracted payload ----
            $unzip = Join-Path $OutDir "release\unzip"
            if (Test-Path -LiteralPath $unzip) {
                $resolvedOld = (Resolve-Path -LiteralPath $unzip).Path
                $baseOut = (Join-Path $OutDir "")
                if ($resolvedOld.StartsWith($baseOut, [System.StringComparison]::OrdinalIgnoreCase)) { Remove-Item -LiteralPath $resolvedOld -Recurse -Force }
                else { throw ("refusing to remove unexpected path: {0}" -f $resolvedOld) }
            }
            $extracted = $false
            try {
                [System.IO.Compression.ZipFile]::ExtractToDirectory($zipPath, $unzip)
                $extracted = $true
            } catch {
                Add-Check $ctx $false ("archive extraction failed: " + $_.Exception.Message)
            }
            if ($extracted) {
                $unzipExe = Join-Path $unzip "WitchFinder.exe"
                Add-Check $ctx (Test-Path -LiteralPath $unzipExe) "archive extracts and contains WitchFinder.exe"
                if ((Test-Path -LiteralPath $unzipExe) -and (Test-Path -LiteralPath $appExe)) {
                    Add-Check $ctx ((Get-FileSha256 $unzipExe) -eq (Get-FileSha256 $appExe)) "extracted WitchFinder.exe == build exe (SHA256)"
                }
                $exFiles = @(Get-ChildItem -LiteralPath $unzip -Recurse -File -Force -ErrorAction SilentlyContinue)
                Add-Check $ctx ($exFiles.Count -eq $fileNames.Count) ("extracted file count == archive file count ({0})" -f $exFiles.Count)
                $script:UnzipDir = $unzip
            }
        }
    } finally {
        if ($null -ne $zip) { try { $zip.Dispose() } catch { } }
    }

    $summary = ("zip verified: SHA256 {0}..., {1} files / {2:N1} MB; extracted to {3}" -f $sha.Substring(0, 16), $fileNames.Count, ($zipItem.Length / 1MB), $script:UnzipDir)
    if ($ctx.Fails.Count -eq 0) {
        Complete-Stage $ctx $true $summary -Meta @{ sha256 = $sha; bytes = $zipItem.Length; files = $fileNames.Count; unzipDir = $script:UnzipDir }
        return
    }
    Complete-Stage $ctx $false ("zip verification failed ({0} check(s))" -f $ctx.Fails.Count) ("Fix the mismatches above and repackage: run -Level release without -SkipPackage. Common causes: docs\release-notes-v{0}.md missing from the zip (update scripts\package.ps1 copy list), README/CHANGELOG not updated, stale dist, or zip built from a different build. Sidecar must be '<hash>  <zip name>'." -f $version)
}

# ---------------------------------------------------------------------------
# Stage: smoke subset from the extracted zip (dynamically selected from the
# full smoke results; names/pages are never hard-coded)
# ---------------------------------------------------------------------------
function Invoke-DistSmokeStage {
    $ctx = Begin-Stage "dist-smoke"
    $fullJson = Join-Path (Join-Path $OutDir "smoke") "ui-smoke-results.json"
    if (-not (Test-Path -LiteralPath $fullJson)) {
        Complete-Stage $ctx $false ("full smoke JSON not found: {0}" -f $fullJson) "Run -Level release without -NoSmoke so the full smoke produces ui-smoke-results.json; the dist subset is selected from it."
    }
    if (-not $script:UnzipDir -or -not (Test-Path -LiteralPath (Join-Path $script:UnzipDir "WitchFinder.exe"))) {
        Complete-Stage $ctx $false "extracted archive is not available (zip-verify must run first)" "Rerun -Level release without -SkipPackage / -SkipDistSmoke."
    }
    $selected = @(Select-DistSmokeScenarios -JsonPath $fullJson)
    if ($selected.Count -eq 0) {
        Complete-Stage $ctx $false ("could not select dist-smoke scenarios from {0}" -f $fullJson) "Check the full smoke results JSON and re-run the full smoke."
    }
    Write-StageLine $ctx ("[INFO] selected dist-smoke scenarios ({0}): {1}" -f $selected.Count, ($selected -join ", "))
    Write-Host ("    selected dist-smoke scenarios: " + ($selected -join ", ")) -ForegroundColor DarkGray
    try { Wait-QuietWindow -Purpose "zip-extracted smoke" -ProcessNames @("WitchFinder") } catch {
        Complete-Stage $ctx $false $_.Exception.Message "Close other WitchFinder instances (or pass -AllowOtherGui for smoke only) and rerun -Level release."
    }
    $out = Join-Path $OutDir "dist-smoke"
    $jsonPath = Join-Path $out "ui-smoke-results.json"
    $filter = ($selected | ForEach-Object { [regex]::Escape($_) }) -join "|"
    $args = @("-AppDir", $script:UnzipDir, "-OutDir", $out, "-JsonPath", $jsonPath, "-Filter", $filter)
    if ($AllowOtherGui) { $args += "-AllowOtherGui" } else { $args += @("-WaitForNoGuiSeconds", [string]$QuietTimeoutSeconds) }
    $r = Invoke-ChildScript -Ctx $ctx -FilePath (Join-Path $script:Root "tests\test_ui_smoke.ps1") -Arguments $args -ShowPattern '^\s{2}smoke-|^\[FAIL\]|UI SMOKE|^\[INFO\] out='
    $text = ($ctx.Lines -join "`n")
    $ok = ($r.ExitCode -eq 0) -and ($text -match "UI SMOKE PASSED \((?<checks>\d+) checks, (?<scenarios>\d+) scenarios\)")
    if ($ok) {
        $checks = [int]$Matches["checks"]
        $scen = [int]$Matches["scenarios"]
        $ctx.Checks = $checks
        $reason = ""
        if ($scen -ne $selected.Count) { $reason = ("dist smoke ran {0} scenarios but {1} were selected" -f $scen, $selected.Count) }
        if (-not $reason -and -not (Test-Path -LiteralPath $jsonPath)) { $reason = "dist smoke JSON missing: $jsonPath" }
        if (-not $reason) {
            try {
                $j = ConvertFrom-Json -InputObject ([System.IO.File]::ReadAllText($jsonPath, [System.Text.Encoding]::UTF8))
                $ranNames = @($j.results | ForEach-Object { [string]$_.name })
                $missing = @($selected | Where-Object { $ranNames -notcontains $_ })
                $extra = @($ranNames | Where-Object { $selected -notcontains $_ })
                if ($missing.Count -gt 0 -or $extra.Count -gt 0) {
                    $reason = ("dist smoke scenario set mismatch (missing: {0}; extra: {1})" -f ($missing -join ","), ($extra -join ","))
                }
            } catch { $reason = "cannot parse dist smoke JSON: " + $_.Exception.Message }
        }
        if ($reason) {
            Complete-Stage $ctx $false $reason ("Inspect {0} and {1}; the subset is selected dynamically from the full smoke results." -f $fullJson, $jsonPath)
        }
        Complete-Stage $ctx $true ("zip-extracted smoke: {0} checks / {1} scenarios ({2})" -f $checks, $scen, ($selected -join ", ")) -Meta @{ scenarios = $selected; json = $jsonPath; unzipDir = $script:UnzipDir }
        return
    }
    if ($text -match "UI SMOKE PASSED \((?<checks>\d+) checks, (?<scenarios>\d+) scenarios\)") { $ctx.Checks = [int]$Matches["checks"] }
    elseif ($text -match "\((?<checks>\d+) checks\)") { $ctx.Checks = [int]$Matches["checks"] }
    $why = "zip-extracted smoke failed (exit code {0})" -f $r.ExitCode
    if ($text -match "no scenarios selected") { $why = "zip-extracted smoke selected no scenarios (filter: $filter)" }
    Complete-Stage $ctx $false $why ("Re-run tests\test_ui_smoke.ps1 -AppDir '{0}' -OutDir '{1}' -Filter '<one scenario>' and inspect PNG/stderr/log. The extracted zip is kept at {2} for debugging." -f $script:UnzipDir, $out, $script:UnzipDir)
}

# ---------------------------------------------------------------------------
# Release artifact flow: package -> verify -> dist i18n -> dist smoke -> cleanup
# ---------------------------------------------------------------------------
function Invoke-ReleaseArtifacts {
    $zipName = "WitchFinder-v{0}-win64.zip" -f $script:Version
    $distZip = Join-Path (Join-Path $script:Root "dist") $zipName
    if ($SkipPackage) {
        if (Test-Path -LiteralPath $distZip) {
            $snapshot = Copy-ArchiveSnapshot -SourceZip $distZip
            $script:ZipPath = $snapshot
            Add-SkippedStage "package" ("-SkipPackage; verifying existing " + $zipName)
            Write-Host ("    using existing archive: {0}" -f $distZip) -ForegroundColor DarkGray
        } else {
            Add-SkippedStage "package" "-SkipPackage (no archive for this version)"
            Add-SkippedStage "zip-verify" "no archive to verify"
            if (-not $SkipI18n) { Add-SkippedStage "i18n-dist" "no extracted archive" }
            if (-not $NoSmoke -and -not $SkipDistSmoke) { Add-SkippedStage "dist-smoke" "no archive" }
            $script:ReleaseIncomplete = $true
            return
        }
    } else {
        Invoke-PackageStage
    }
    Invoke-ZipVerifyStage
    if ($SkipI18n) {
        Add-SkippedStage "i18n-dist" "-SkipI18n"
    } else {
        Invoke-I18nStage -Label "i18n-dist" -DistDir $script:UnzipDir -GuiExe (Join-Path $script:UnzipDir "WitchFinder.exe")
    }
    if ($NoSmoke) {
        Add-SkippedStage "dist-smoke" "-NoSmoke"
    } elseif ($SkipDistSmoke) {
        Add-SkippedStage "dist-smoke" "-SkipDistSmoke"
    } else {
        Invoke-DistSmokeStage
    }
    # Only reached when every release stage passed: clean the extracted copy.
    if ($script:UnzipDir -and (Test-Path -LiteralPath $script:UnzipDir)) {
        if ($KeepUnzip) {
            Write-Host ("    kept extracted zip: {0}" -f $script:UnzipDir) -ForegroundColor DarkGray
        } else {
            $resolved = (Resolve-Path -LiteralPath $script:UnzipDir).Path
            $baseOut = (Join-Path $OutDir "")
            if ($resolved.StartsWith($baseOut, [System.StringComparison]::OrdinalIgnoreCase)) {
                Remove-Item -LiteralPath $resolved -Recurse -Force -ErrorAction SilentlyContinue
                if (-not (Test-Path -LiteralPath $resolved)) { Write-Host ("    cleaned extracted zip: {0}" -f $resolved) -ForegroundColor DarkGray }
            }
        }
    }
}

# ---------------------------------------------------------------------------
# Lock (per repo, in %TEMP%; read-only for the repo itself)
# ---------------------------------------------------------------------------
function Enter-SelfcheckLock {
    if ($NoLock) { return }
    $sha = [System.Security.Cryptography.SHA1]::Create()
    try {
        $hash = ([BitConverter]::ToString($sha.ComputeHash([System.Text.Encoding]::UTF8.GetBytes($script:Root.ToLowerInvariant()))) -replace "-", "")
    } finally { $sha.Dispose() }
    $lock = Join-Path ([System.IO.Path]::GetTempPath()) ("witchfinder-selfcheck-{0}.lock" -f $hash.Substring(0, 12))
    if (Test-Path -LiteralPath $lock) {
        $info = ""
        try { $info = [System.IO.File]::ReadAllText($lock, [System.Text.Encoding]::UTF8) } catch { }
        $pidVal = 0
        if ($info -match "(?m)^pid=(\d+)") { $pidVal = [int]$Matches[1] }
        if ($pidVal -gt 0 -and $pidVal -ne $PID) {
            $p = Get-Process -Id $pidVal -ErrorAction SilentlyContinue
            if ($null -ne $p) {
                throw ("Another selfcheck is already running for this repo (PID {0}). {1} Wait for it to finish; frame/benchmark/smoke runs must not overlap. If the PID is stale, delete {2}." -f $pidVal, $info.Trim(), $lock)
            }
        }
        try { Remove-Item -LiteralPath $lock -Force } catch { }
    }
    try {
        $fs = [System.IO.File]::Open($lock, [System.IO.FileMode]::CreateNew, [System.IO.FileAccess]::Write, [System.IO.FileShare]::None)
        try {
            $bytes = [System.Text.Encoding]::UTF8.GetBytes(("pid={0}`nlevel={1}`nout={2}`nstarted={3}`n" -f $PID, $Level, $OutDir, (Get-Date).ToString("o")))
            $fs.Write($bytes, 0, $bytes.Length)
        } finally { $fs.Dispose() }
        $script:LockPath = $lock
        $script:LockOwned = $true
    } catch {
        throw ("Could not acquire selfcheck lock '{0}': {1}" -f $lock, $_.Exception.Message)
    }
}

function Exit-SelfcheckLock {
    if ($script:LockOwned -and $script:LockPath -and (Test-Path -LiteralPath $script:LockPath)) {
        try { Remove-Item -LiteralPath $script:LockPath -Force } catch { }
    }
    $script:LockOwned = $false
}

# ---------------------------------------------------------------------------
# Reports
# ---------------------------------------------------------------------------
function Get-StageMark {
    param($Stage)
    if ($Stage.status -eq "ok") { return "OK  " }
    if ($Stage.status -eq "skipped") { return "SKIP" }
    return "FAIL"
}

function Save-SelfcheckReport {
    param([string]$Status, [int]$ExitCode)
    $total = [math]::Round($script:TotalSw.Elapsed.TotalSeconds, 2)
    $totalChecks = 0
    foreach ($s in $script:Stages) { $totalChecks += [int]$s.checks }
    $report = [ordered]@{
        tool         = "scripts/selfcheck.ps1"
        level        = $Level
        version      = $script:Version
        root         = $script:Root
        outDir       = $OutDir
        buildDir     = $script:BuildDir
        startedAt    = $script:StartedAt.ToString("yyyy-MM-dd HH:mm:ss")
        finishedAt   = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss")
        totalSeconds = $total
        totalChecks  = $totalChecks
        exitCode     = $ExitCode
        status       = $Status
        failedStage  = $(if ($script:Failure) { $script:Failure.Stage } else { $null })
        reason       = $(if ($script:Failure) { $script:Failure.Reason } else { $null })
        stages       = $script:Stages.ToArray()
    }
    if ($script:ZipPath) { $report["zip"] = $script:ZipPath; $report["zipSha256"] = $script:ZipSha }
    $json = $report | ConvertTo-Json -Depth 8
    [System.IO.File]::WriteAllText((Join-Path $OutDir "selfcheck.json"), $json, (New-Object System.Text.UTF8Encoding($false)))

    $lines = New-Object System.Collections.Generic.List[string]
    $lines.Add("WitchFinder selfcheck")
    $lines.Add(("level:    {0}" -f $Level))
    $lines.Add(("version:  {0}" -f $script:Version))
    $lines.Add(("outDir:   {0}" -f $OutDir))
    $lines.Add(("status:   {0}" -f $Status))
    $lines.Add(("total:    {0} ({1} checks, {2} stages)" -f (Format-Duration $total), $totalChecks, $script:Stages.Count))
    $lines.Add("")
    foreach ($s in $script:Stages) {
        $lines.Add(("  {0} {1,-16} {2,9}  checks={3,-5} {4}" -f (Get-StageMark $s), $s.name, (Format-Duration $s.seconds), $s.checks, $s.summary))
    }
    if ($script:Failure) {
        $lines.Add("")
        $lines.Add(("FAILED stage: {0}" -f $script:Failure.Stage))
        $lines.Add(("reason: {0}" -f $script:Failure.Reason))
        if ($script:Failure.Log) { $lines.Add(("log:    {0}" -f $script:Failure.Log)) }
        foreach ($d in @($script:Failure.Digest)) {
            $t = [string]$d
            if ($t.Length -gt 300) { $t = $t.Substring(0, 300) + "..." }
            $lines.Add(("  - {0}" -f $t))
        }
        if ($script:Failure.Next) { $lines.Add(("next:   {0}" -f $script:Failure.Next)) }
    }
    if ($script:ReleaseIncomplete) { $lines.Add(""); $lines.Add("WARN: release artifact stages were skipped (no archive and -SkipPackage).") }
    if ($Level -eq "release" -and $NoSmoke) { $lines.Add("WARN: -NoSmoke was used; full smoke and zip-extracted smoke did not run.") }
    [System.IO.File]::WriteAllText((Join-Path $OutDir "summary.txt"), (($lines.ToArray() -join "`r`n") + "`r`n"), (New-Object System.Text.UTF8Encoding($false)))
}

function Show-SuccessSummary {
    $total = [math]::Round($script:TotalSw.Elapsed.TotalSeconds, 2)
    $totalChecks = 0
    $okCount = 0
    foreach ($s in $script:Stages) {
        $totalChecks += [int]$s.checks
        if ($s.status -eq "ok") { $okCount++ }
    }
    Write-Host ""
    Write-Host ("=== SELFCHECK PASSED: level={0} | {1} stage(s) OK | {2} checks | {3} ===" -f $Level, $okCount, $totalChecks, (Format-Duration $total)) -ForegroundColor Green
    foreach ($s in $script:Stages) {
        $color = "Gray"
        if ($s.status -eq "ok") { $color = "Green" } elseif ($s.status -eq "skipped") { $color = "DarkYellow" }
        Write-Host ("  {0} {1,-16} {2,9}  {3}" -f (Get-StageMark $s), $s.name, (Format-Duration $s.seconds), $s.summary) -ForegroundColor $color
    }
    if ($script:ReleaseIncomplete) { Write-Host "  [WARN] release artifact stages were skipped (no archive and -SkipPackage): this is a release dry-run, not a full release certificate." -ForegroundColor Yellow }
    if ($Level -eq "release" -and $NoSmoke) { Write-Host "  [WARN] -NoSmoke was used: full smoke and zip-extracted smoke did not run." -ForegroundColor Yellow }
    if ($Level -ne "quick" -and $SkipBuild) { Write-Host "  [WARN] -SkipBuild was used: existing build outputs were trusted." -ForegroundColor Yellow }
    Write-Host ("  logs:   {0}" -f $script:LogDir)
    Write-Host ("  report: {0}" -f (Join-Path $OutDir "selfcheck.json"))
    Write-Host ("  total:  {0}" -f (Format-Duration $total))
}

function Show-FailureSummary {
    $f = $script:Failure
    if ($null -eq $f) { $f = @{ Stage = "selfcheck"; Reason = "unknown failure"; Log = ""; Digest = @(); Next = "" } }
    $total = [math]::Round($script:TotalSw.Elapsed.TotalSeconds, 2)
    Write-Host ""
    Write-Host ("=== SELFCHECK FAILED: level={0} | stage={1} | elapsed={2} ===" -f $Level, $f.Stage, (Format-Duration $total)) -ForegroundColor Red
    foreach ($s in $script:Stages) {
        $color = "Gray"
        if ($s.status -eq "ok") { $color = "Green" } elseif ($s.status -eq "failed") { $color = "Red" } elseif ($s.status -eq "skipped") { $color = "DarkYellow" }
        Write-Host ("  {0} {1,-16} {2,9}  {3}" -f (Get-StageMark $s), $s.name, (Format-Duration $s.seconds), $s.summary) -ForegroundColor $color
    }
    Write-Host ""
    Write-Host ("  reason: {0}" -f $f.Reason)
    if ($f.Log) { Write-Host ("  log:    {0}" -f $f.Log) }
    if ($f.Digest -and @($f.Digest).Count -gt 0) {
        Write-Host "  failed checks / last errors:" -ForegroundColor Red
        foreach ($d in @($f.Digest)) {
            $t = [string]$d
            if ($t.Length -gt 300) { $t = $t.Substring(0, 300) + "..." }
            Write-Host ("    - {0}" -f $t) -ForegroundColor Red
        }
    }
    if ($f.Next) { Write-Host ("  next:   {0}" -f $f.Next) -ForegroundColor Yellow }
    Write-Host ("  report: {0}" -f (Join-Path $OutDir "selfcheck.json"))
    Write-Host ("  total:  {0}" -f (Format-Duration $total))
}

# ===========================================================================
# Main flow
# ===========================================================================
$exitCode = 1
try {
    Enter-SelfcheckLock
    Write-Host ("==> WitchFinder selfcheck | level={0} | {1}" -f $Level, (Get-Date -Format "yyyy-MM-dd HH:mm:ss")) -ForegroundColor Cyan
    Write-Host ("    root: {0}" -f $script:Root) -ForegroundColor DarkGray
    Write-Host ("    out:  {0}" -f $OutDir) -ForegroundColor DarkGray
    if ($Level -ne "quick" -and $SkipBuild) {
        Write-Host "    [WARN] -SkipBuild: existing build outputs will be used (not rebuilt from current sources)." -ForegroundColor Yellow
    }

    Invoke-VersionStage

    if ($SkipWorktree) { Add-SkippedStage "worktree" "-SkipWorktree" } else { Invoke-WorktreeStage }

    if ($SkipStatic) { Add-SkippedStage "static" "-SkipStatic" } else { Invoke-StaticStage }

    if ($Level -eq "quick") {
        if ($SkipI18n) {
            Add-SkippedStage "i18n" "-SkipI18n"
        } else {
            Invoke-I18nStage -Label "i18n" -DistDir (Join-Path $OutDir "_no_dist_") -GuiExe (Join-Path $script:AppDir "WitchFinder.exe")
        }
    } else {
        if ($SkipBuild) { Add-SkippedStage "build" "-SkipBuild" } else { Invoke-BuildStage }
        if ($SkipI18n) {
            Add-SkippedStage "i18n" "-SkipI18n"
        } else {
            Invoke-I18nStage -Label "i18n" -DistDir (Join-Path $OutDir "_no_dist_") -GuiExe (Join-Path $script:AppDir "WitchFinder.exe")
        }
        if ($SkipCore) { Add-SkippedStage "core" "-SkipCore" } else { Invoke-CoreStage }
        if ($SkipProbe) {
            Add-SkippedStage "coverage-probe" "-SkipProbe"
            Add-SkippedStage "java-probe" "-SkipProbe"
            Add-SkippedStage "bridge-probe" "-SkipProbe"
        } else {
            if ($SkipCoverageProbe) { Add-SkippedStage "coverage-probe" "-SkipCoverageProbe" } else { Invoke-CoverageProbeStage }
            Invoke-JavaProbeStage
            if ($SkipBridgeProbe) { Add-SkippedStage "bridge-probe" "-SkipBridgeProbe" } else { Invoke-BridgeProbeStage }
        }
        if ($NoSmoke) { Add-SkippedStage "smoke" "-NoSmoke" } else { Invoke-SmokeStage -Full:($Level -eq "release") }
        if ($WithFrameProbe) { Invoke-FrameProbeStage }
        if ($WithBenchmark) { Invoke-BenchmarkStage }
        if ($Level -eq "release") { Invoke-ReleaseArtifacts }
    }
    $exitCode = 0
} catch {
    $exitCode = 1
    if (-not $script:Failure) {
        $ctx = $script:ActiveCtx
        $msg = $_.Exception.Message
        $logPath = ""
        $digest = @()
        if ($null -ne $ctx) {
            try { $ctx.Writer.WriteLine("[selfcheck] unexpected error: $msg"); $ctx.Writer.Flush(); $ctx.Writer.Close() } catch { }
            $ctx.Done = $true
            $script:Stages.Add([pscustomobject][ordered]@{
                name    = $ctx.Name
                status  = "failed"
                seconds = [math]::Round($ctx.Sw.Elapsed.TotalSeconds, 2)
                checks  = [int]$ctx.Checks
                summary = $msg
                log     = $ctx.Log
            })
            $script:ActiveCtx = $null
            $logPath = $ctx.Log
            $digest = @(Get-FailureDigest -Lines $ctx.Lines.ToArray())
        }
        $stageName = "selfcheck"
        if ($ctx) { $stageName = $ctx.Name }
        $script:Failure = @{
            Stage  = $stageName
            Reason = $msg
            Log    = $logPath
            Digest = $digest
            Next   = "Unexpected error. Inspect the log above; rerun with -Verbose for full output. If it persists, report this stage and log path."
        }
    }
} finally {
    try { Exit-SelfcheckLock } catch { }
    $finalStatus = "failed"
    if ($exitCode -eq 0) { $finalStatus = "passed" }
    try { Save-SelfcheckReport -Status $finalStatus -ExitCode $exitCode } catch {
        Write-Host ("[WARN] failed to save report: " + $_.Exception.Message) -ForegroundColor Yellow
        Write-Host ("       " + $_.ScriptStackTrace) -ForegroundColor DarkGray
    }
}
if ($exitCode -eq 0) { Show-SuccessSummary } else { Show-FailureSummary }
exit $exitCode
