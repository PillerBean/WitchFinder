#requires -Version 5.1
<#
.SYNOPSIS
    Reproducible v0.3.1 performance + determinism benchmark for witchfinder_tests (build-qa).

.DESCRIPTION
    v0.3 model: square centre (0,0) + half-side radius in blocks; default Java
    version is 26.4 (registry id 6); default radius 262,144 -> regions -512..512
    (1,050,625 regions). Java hits are approximated low-Y hits; Bedrock returns
    a coverage plan instead of low-Y hits.

    Scenarios (defaults):
      * Java default config: known seed, version 26.4, centre (0,0), radius
        262144, threshold -40, 12 threads, 3 runs (expect 1 hit at 15008/-54/-2784).
      * no-hit seed 123456789, same config, 12 threads, 3 runs (expect 0 hits).
      * thread consistency: known seed, radius 10239 (regions -20..19, 1600),
        threshold 320, 1/4/12 threads, --max-results 0: identical 33-hit set and
        ordering. The default display cap is 10, so the uncapped flag is needed
        to keep checking the full 33-hit set (same intent as test_core's
        testThreadConsistencyAndSorting, which sets maxResults=0).
      * scaling: known seed, radius 102399 (regions -200..199, 160000),
        threshold -40, 1/4/12 threads once.
      * tiny single-region search: known seed, centre (15008,-2784), radius 0,
        threshold -40, 1 thread, 3 runs (latency regression; expect 1 hit).
      * Bedrock (seed 12345, version 1.21.60-26.10, 12 threads):
          - default D=4, radius 262144: 1,050,625 regions, 8110 huts, coverage 1;
          - D=8, radius 262144: 8110 huts, coverage 2, AFK (-79984,-12000);
          - D=8, radius 30000: 13924 regions, 99 huts, coverage 1.
      9) Java native exact tier (fast candidate discovery, version id 1 = 26.2):
         default range, 12 threads, 3 runs: exact Y=-54, 1 hit; plus 2 no-hit runs.
     10) Bedrock pre-1.20.50 96-block limit (MCPE-102197), seed 12345, r=30000:
         1.18 (id 108) D=8 -> 149 huts, AFK (-17129,12087); D=5 control ->
         AFK (-4848,-29888); modern 1.21.60 (id 104) D=8 stays (-4896,-29888).
    -Quick runs one repetition for the default/no-hit scenarios.
    -SkipBedrock omits the Bedrock scenarios.
    -SkipExact omits the Java exact-tier and Bedrock-96 scenarios.
    -FullScaling additionally runs the full Java default range at 1/4/12 threads.

    Writes an optional machine-readable summary with -JsonPath.
#>
[CmdletBinding()]
param(
    [string]$Exe = "",
    [string]$JsonPath = "",
    [int]$Repeat = 3,
    [int]$NoHitRepeat = 3,
    [switch]$Quick,
    [switch]$SkipNoHit,
    [switch]$SkipScaling,
    [switch]$SkipBedrock,
    [switch]$SkipExact,
    [switch]$FullScaling
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$root = Split-Path -Parent $PSScriptRoot
if (-not $Exe) { $Exe = Join-Path $root "build-qa\bin\Release\witchfinder_tests.exe" }
if (-not (Test-Path -LiteralPath $Exe)) {
    throw "witchfinder_tests.exe not found at '$Exe'. Build it first: cmake --build build-qa --config Release --target witchfinder_tests"
}
$Exe = (Resolve-Path -LiteralPath $Exe).Path
if ($Quick) { $Repeat = 1; $NoHitRepeat = 1 }
if ($Repeat -lt 1) { $Repeat = 1 }
if ($NoHitRepeat -lt 1) { $NoHitRepeat = 1 }

$knownSeed = "-143551518615525778"
$defaultRegions = [int64]1050625
$javaVersion = "6"   # 26.4
$bedrockVersion = "104"  # 1.21.60-26.13

$script:failures = 0
$script:checks = 0
function Pass([string]$message) { Write-Host "[PASS] $message" -ForegroundColor Green }
function Fail([string]$message) { Write-Host "[FAIL] $message" -ForegroundColor Red; $script:failures++ }
function Check([bool]$condition, [string]$message) {
    $script:checks++
    if ($condition) { Pass $message } else { Fail $message }
}
function Invariant([double]$value, [string]$format = "0.000") {
    return $value.ToString($format, [System.Globalization.CultureInfo]::InvariantCulture)
}

function Invoke-Native {
    param([string]$FilePath, [string[]]$Arguments)
    $previous = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    try {
        $captured = @(& $FilePath @Arguments 2>&1 | ForEach-Object { [string]$_ })
        $exitCode = $LASTEXITCODE
    } finally {
        $ErrorActionPreference = $previous
    }
    return [pscustomobject]@{ Code = $exitCode; Output = $captured }
}

function Get-Median {
    param([double[]]$Values)
    $sorted = @($Values | Sort-Object)
    $n = $sorted.Count
    if ($n -eq 0) { return 0.0 }
    if (($n % 2) -eq 1) { return [double]$sorted[[int](($n - 1) / 2)] }
    return ([double]$sorted[$n / 2 - 1] + [double]$sorted[$n / 2]) / 2.0
}

function Invoke-Bench {
    param([string[]]$BenchArgs, [string]$Label)
    $result = Invoke-Native -FilePath $Exe -Arguments (@("--benchmark") + $BenchArgs)
    if ($result.Code -ne 0) {
        Fail "$Label exited with code $($result.Code)"
        $result.Output | ForEach-Object { Write-Host "    $_" }
        return $null
    }
    $runs = @()
    $hits = @()
    $coverage = $null
    foreach ($line in $result.Output) {
        if ($line -match '^benchmark: seed=(-?\d+) regions=(\d+) threads=(-?\d+) threshold=(-?\d+) elapsed=([0-9.]+)s throughput=([0-9.]+)Mregions/s hits=(\d+) error=(\d+) cancelled=(\d+) completed=(\d+) processed=(\d+)$') {
            $runs += [pscustomobject]@{
                Seed       = [int64]$Matches[1]
                Regions    = [int64]$Matches[2]
                Threads    = [int]$Matches[3]
                Threshold  = [int]$Matches[4]
                Elapsed    = [double]$Matches[5]
                Throughput = [double]$Matches[6]
                Hits       = [int]$Matches[7]
                Error      = [int]$Matches[8]
                Cancelled  = [int]$Matches[9]
                Completed  = [int]$Matches[10]
                Processed  = [int64]$Matches[11]
            }
        } elseif ($line -match '^coverage: valid=(\d+) count=(\d+) center=\((-?\d+),(-?\d+)\) totalHuts=(\d+) outer=(\d+) tax=(\d+) legacy=(\d+)$') {
            $coverage = [pscustomobject]@{
                Valid      = [int]$Matches[1]
                Count      = [int]$Matches[2]
                CenterX    = [int]$Matches[3]
                CenterZ    = [int]$Matches[4]
                TotalHuts  = [int]$Matches[5]
                Outer      = [int]$Matches[6]
                Taxicab    = [int]$Matches[7]
                Legacy     = [int]$Matches[8]
            }
        } elseif ($line -match '^hit (-?\d+) (-?\d+) (-?\d+)$') {
            $hits += [pscustomobject]@{ Y = [int]$Matches[1]; X = [int]$Matches[2]; Z = [int]$Matches[3] }
        }
    }
    if ($runs.Count -eq 0) {
        Fail "$Label produced no parseable benchmark lines"
        $result.Output | ForEach-Object { Write-Host "    $_" }
        return $null
    }
    return [pscustomobject]@{
        Label = $Label; Runs = $runs; Hits = $hits; Coverage = $coverage; Raw = $result.Output
    }
}

function Test-HitSort {
    param($Hits)
    for ($i = 1; $i -lt $Hits.Count; $i++) {
        $a = $Hits[$i - 1]
        $b = $Hits[$i]
        $ok = ($a.Y -lt $b.Y) -or
              ($a.Y -eq $b.Y -and $a.X -lt $b.X) -or
              ($a.Y -eq $b.Y -and $a.X -eq $b.X -and $a.Z -lt $b.Z)
        if (-not $ok) { return $false }
    }
    return $true
}

function Hit-Key {
    param($Hit)
    return "$($Hit.Y) $($Hit.X) $($Hit.Z)"
}

$logicalCpus = [Environment]::ProcessorCount
Write-Host "== WitchFinder v0.3.1 benchmark =="
Write-Host "[INFO] exe=$Exe"
Write-Host "[INFO] logical CPUs=$logicalCpus; repeat=$Repeat; noHitRepeat=$NoHitRepeat"
Write-Host "[INFO] date=$((Get-Date).ToString('yyyy-MM-dd HH:mm:ss'))"
$summary = [ordered]@{
    exe = $Exe
    logicalCpus = $logicalCpus
    date = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss")
    scenarios = @()
}

# ---------------------------------------------------------------------------
# 1. Default config (Java 26.4, centre 0/0, radius 262144), known seed.
# ---------------------------------------------------------------------------
Write-Host "`n-- 1) Java default config: seed=$knownSeed version=26.4 radius=262144 (-512..512 regions), threshold -40, threads 12, x$Repeat --"
$default = Invoke-Bench -Label "default known seed" -BenchArgs @(
    "--seed", $knownSeed, "--version", $javaVersion, "--radius", "262144",
    "--threads", "12", "--threshold", "-40", "--repeat", "$Repeat", "--dump")
if ($null -ne $default) {
    foreach ($run in $default.Runs) {
        Write-Host ("  run: {0} s  {1} M regions/s  hits={2}  processed={3}/{4}" -f `
            (Invariant $run.Elapsed), (Invariant $run.Throughput "0.00"), $run.Hits, $run.Processed, $run.Regions)
    }
    Check ($default.Runs.Count -eq $Repeat) "default: $Repeat run(s) completed"
    Check (@($default.Runs | Where-Object { $_.Error -ne 0 -or $_.Cancelled -ne 0 -or $_.Completed -ne 1 -or $_.Processed -ne $_.Regions }).Count -eq 0) "default: every run completed cleanly, all 1,050,625 regions processed"
    Check (@($default.Runs | Where-Object { $_.Regions -ne $defaultRegions -or $_.Threads -ne 12 -or $_.Threshold -ne -40 }).Count -eq 0) "default: all runs used regions=1050625, threads=12, threshold=-40"
    Check ($default.Hits.Count -eq 1) "default: exactly 1 hit"
    if ($default.Hits.Count -eq 1) {
        $h = $default.Hits[0]
        Check ($h.Y -eq -54 -and $h.X -eq 15008 -and $h.Z -eq -2784) "default: hit is Y=-54 x=15008 z=-2784 (26.4 native exact tier)"
    }
    $times = @($default.Runs | ForEach-Object { [double]$_.Elapsed })
    $best = ($times | Measure-Object -Minimum).Minimum
    $median = Get-Median $times
    Write-Host ("  best={0} s ({1} M regions/s); median={2} s ({3} M regions/s)" -f `
        (Invariant $best), (Invariant ($defaultRegions / $best / 1e6) "0.00"), (Invariant $median), (Invariant ($defaultRegions / $median / 1e6) "0.00"))
    $summary.scenarios += [pscustomobject]@{
        name = "default-known-seed-java26.4"
        seed = -143551518615525778
        versionId = 6
        regions = $defaultRegions
        threads = 12
        threshold = -40
        repeats = $Repeat
        elapsed = $times
        bestSeconds = [double]$best
        medianSeconds = [double]$median
        bestMregionsPerSec = [double]($defaultRegions / $best / 1e6)
        medianMregionsPerSec = [double]($defaultRegions / $median / 1e6)
        hits = $default.Hits
    }
}

# ---------------------------------------------------------------------------
# 2. No-hit seed, default config, 12 threads.
# ---------------------------------------------------------------------------
if (-not $SkipNoHit) {
    Write-Host "`n-- 2) Java no-hit seed: 123456789, version 26.4, radius 262144, threshold -40, threads 12, x$NoHitRepeat --"
    $noHit = Invoke-Bench -Label "default no-hit seed" -BenchArgs @(
        "--seed", "123456789", "--version", $javaVersion, "--radius", "262144",
        "--threads", "12", "--threshold", "-40", "--repeat", "$NoHitRepeat", "--dump")
    if ($null -ne $noHit) {
        foreach ($run in $noHit.Runs) {
            Write-Host ("  run: {0} s  {1} M regions/s  hits={2}  processed={3}/{4}" -f `
                (Invariant $run.Elapsed), (Invariant $run.Throughput "0.00"), $run.Hits, $run.Processed, $run.Regions)
        }
        Check ($noHit.Runs.Count -eq $NoHitRepeat) "no-hit: $NoHitRepeat run(s) completed"
        Check (@($noHit.Runs | Where-Object { $_.Error -ne 0 -or $_.Cancelled -ne 0 -or $_.Completed -ne 1 -or $_.Processed -ne $_.Regions }).Count -eq 0) "no-hit: every run completed cleanly"
        Check (@($noHit.Runs | Where-Object { $_.Regions -ne $defaultRegions }).Count -eq 0) "no-hit: all runs used regions=1050625"
        Check ($noHit.Hits.Count -eq 0) "no-hit: 0 hits returned for seed 123456789"
        $times = @($noHit.Runs | ForEach-Object { [double]$_.Elapsed })
        $best = ($times | Measure-Object -Minimum).Minimum
        $median = Get-Median $times
        Write-Host ("  best={0} s ({1} M regions/s); median={2} s ({3} M regions/s)" -f `
            (Invariant $best), (Invariant ($defaultRegions / $best / 1e6) "0.00"), (Invariant $median), (Invariant ($defaultRegions / $median / 1e6) "0.00"))
        $summary.scenarios += [pscustomobject]@{
            name = "default-nohit-seed-java26.4"
            seed = 123456789
            versionId = 6
            regions = $defaultRegions
            threads = 12
            threshold = -40
            repeats = $NoHitRepeat
            elapsed = $times
            bestSeconds = [double]$best
            medianSeconds = [double]$median
            bestMregionsPerSec = [double]($defaultRegions / $best / 1e6)
            medianMregionsPerSec = [double]($defaultRegions / $median / 1e6)
            hits = @()
        }
    }
}

# ---------------------------------------------------------------------------
# 3+4. Thread consistency (patch) and thread scaling (160,000 regions).
# ---------------------------------------------------------------------------
if (-not $SkipScaling) {
    Write-Host "`n-- 3) thread consistency: known seed, radius 10239 (regions -20..19), threshold 320, threads 1/4/12 --"
    $patchRuns = @()
    $patchHits = $null
    foreach ($t in @(1, 4, 12)) {
        $run = Invoke-Bench -Label "consistency threads=$t" -BenchArgs @(
            "--seed", $knownSeed, "--version", $javaVersion, "--radius", "10239",
            "--threads", "$t", "--threshold", "320", "--max-results", "0", "--dump")
        if ($null -eq $run) { continue }
        $patchRuns += $run
        $keys = @($run.Hits | ForEach-Object { Hit-Key $_ })
        Write-Host ("  threads={0}: hits={1} elapsed={2} s" -f $t, $run.Hits.Count, (Invariant $run.Runs[0].Elapsed))
        Check ($run.Runs[0].Regions -eq 1600) "consistency threads=${t}: regions=1600"
        Check ($run.Hits.Count -eq 33) "consistency threads=${t}: 33 hits at threshold 320 (uncapped, --max-results 0)"
        Check (Test-HitSort $run.Hits) "consistency threads=${t}: hits sorted by (approxY, x, z)"
        if ($null -eq $patchHits) {
            $patchHits = $keys
        } else {
            $same = (($keys -join "|") -eq ($patchHits -join "|"))
            Check $same "consistency threads=${t}: hit set and order identical to threads=1"
        }
    }
    $summary.scenarios += [pscustomobject]@{
        name = "thread-consistency-patch-java26.4"
        seed = -143551518615525778
        versionId = 6
        regions = 1600
        threshold = 320
        threads = @(1, 4, 12)
        hits = $patchHits
    }

    Write-Host "`n-- 4) thread scaling: known seed, radius 102399 (regions -200..199, 160000), threshold -40, threads 1/4/12 --"
    $scaleRows = @()
    foreach ($t in @(1, 4, 12)) {
        $run = Invoke-Bench -Label "scaling threads=$t" -BenchArgs @(
            "--seed", $knownSeed, "--version", $javaVersion, "--radius", "102399",
            "--threads", "$t", "--threshold", "-40", "--dump")
        if ($null -eq $run) { continue }
        $r = $run.Runs[0]
        $scaleRows += [pscustomobject]@{
            threads = $t
            seconds = [double]$r.Elapsed
            mregionsPerSec = [double]$r.Throughput
            hits = $run.Hits
        }
        Write-Host ("  threads={0,2}: {1} s  {2} M regions/s  hits={3}" -f $t, (Invariant $r.Elapsed), (Invariant $r.Throughput "0.00"), $run.Hits.Count)
        Check ($r.Regions -eq 160000) "scaling threads=${t}: regions=160000"
        Check ($run.Hits.Count -eq 1 -and $run.Hits[0].Y -eq -54 -and $run.Hits[0].X -eq 15008 -and $run.Hits[0].Z -eq -2784) "scaling threads=${t}: same hit (15008, -54, -2784)"
    }
    if ($scaleRows.Count -ge 2) {
        $base = $scaleRows[0].seconds
        foreach ($row in $scaleRows) {
            $row | Add-Member -NotePropertyName speedupVs1 -NotePropertyValue ([double]($base / $row.seconds)) -Force
        }
    }
    $summary.scenarios += [pscustomobject]@{
        name = "thread-scaling-radius102399-java26.4"
        seed = -143551518615525778
        versionId = 6
        regions = 160000
        threshold = -40
        rows = $scaleRows
    }

    Write-Host "`n-- 5) tiny search latency: known seed, centre (15008,-2784), radius 0 (1 region), threshold -40, single thread, x3 --"
    $tiny = Invoke-Bench -Label "tiny single region" -BenchArgs @(
        "--seed", $knownSeed, "--version", $javaVersion, "--center-x", "15008", "--center-z", "-2784",
        "--radius", "0", "--threads", "1", "--threshold", "-40", "--repeat", "3", "--dump")
    if ($null -ne $tiny) {
        foreach ($run in $tiny.Runs) {
            Write-Host ("  run: {0} s  hits={1}" -f (Invariant $run.Elapsed), $run.Hits)
        }
        Check ($tiny.Runs[0].Regions -eq 1) "tiny: regions=1"
        Check ($tiny.Hits.Count -eq 1 -and $tiny.Hits[0].Y -eq -54 -and $tiny.Hits[0].X -eq 15008 -and $tiny.Hits[0].Z -eq -2784) "tiny: still finds the hit (15008, -54, -2784)"
        $tinySlow = @($tiny.Runs | Where-Object { $_.Elapsed -ge 0.5 })
        Check ($tinySlow.Count -eq 0) "tiny: every 1-region run completes in < 0.5 s (no fixed 100 ms coordinator-tick floor)"
        $summary.scenarios += [pscustomobject]@{
            name = "tiny-single-region"
            seed = -143551518615525778
            versionId = 6
            regions = 1
            threads = 1
            threshold = -40
            elapsed = @($tiny.Runs | ForEach-Object { [double]$_.Elapsed })
            hits = $tiny.Hits
        }
    }
}

# ---------------------------------------------------------------------------
# Bedrock: region scan + single best coverage plan (seed 12345, 1.21.60-26.13)
# ---------------------------------------------------------------------------
if (-not $SkipBedrock) {
    Write-Host "`n-- 6) Bedrock D=4 default: seed 12345, version 1.21.60-26.13, radius 262144, 12 threads --"
    $be4 = Invoke-Bench -Label "bedrock D4 full" -BenchArgs @(
        "--platform", "bedrock", "--version", $bedrockVersion, "--sim-distance", "4",
        "--seed", "12345", "--radius", "262144", "--threads", "12", "--repeat", "1", "--dump")
    if ($null -ne $be4) {
        $r = $be4.Runs[0]
        $c = $be4.Coverage
        Write-Host ("  run: {0} s  {1} M regions/s  totalHuts={2}  regions={3}" -f `
            (Invariant $r.Elapsed), (Invariant $r.Throughput "0.00"), $r.Hits, $r.Regions)
        Check ($r.Regions -eq $defaultRegions -and $r.Processed -eq $r.Regions -and $r.Completed -eq 1 -and $r.Error -eq 0) "bedrock D4: 1,050,625 regions processed cleanly"
        Check ($r.Hits -eq 8110) "bedrock D4: 8110 swamp huts found in the default square"
        Check ($null -ne $c -and $c.Valid -eq 1 -and $c.TotalHuts -eq 8110) "bedrock D4: valid coverage plan, totalHuts=8110"
        if ($null -ne $c) {
            Check ($c.Outer -eq 44 -and $c.Taxicab -eq 0 -and $c.Legacy -eq 0) "bedrock D4: spawn model 24..44, no chunk taxicab"
            Check ($c.Count -eq 1) "bedrock D4: coverage count=1"
            Check ($c.CenterX -eq -262144 -and $c.CenterZ -eq 142678) "bedrock D4: AFK center (-262144, 142678)"
        }
        $summary.scenarios += [pscustomobject]@{
            name = "bedrock-default-D4-full"
            seed = 12345
            versionId = 104
            simDistance = 4
            regions = $defaultRegions
            threads = 12
            elapsed = [double]$r.Elapsed
            mregionsPerSec = [double]$r.Throughput
            totalHuts = $r.Hits
            coverage = $c
        }
    }

    Write-Host "`n-- 7) Bedrock D=8: seed 12345, radius 262144, 12 threads (24..128 + taxicab 7) --"
    $be8 = Invoke-Bench -Label "bedrock D8 full" -BenchArgs @(
        "--platform", "bedrock", "--version", $bedrockVersion, "--sim-distance", "8",
        "--seed", "12345", "--radius", "262144", "--threads", "12", "--repeat", "1", "--dump")
    if ($null -ne $be8) {
        $r = $be8.Runs[0]
        $c = $be8.Coverage
        Write-Host ("  run: {0} s  {1} M regions/s  totalHuts={2}" -f `
            (Invariant $r.Elapsed), (Invariant $r.Throughput "0.00"), $r.Hits)
        Check ($r.Regions -eq $defaultRegions -and $r.Completed -eq 1 -and $r.Error -eq 0) "bedrock D8: 1,050,625 regions completed"
        Check ($r.Hits -eq 8110) "bedrock D8: 8110 swamp huts in the default square"
        Check ($null -ne $c -and $c.Valid -eq 1 -and $c.TotalHuts -eq 8110) "bedrock D8: valid coverage plan"
        if ($null -ne $c) {
            Check ($c.Outer -eq 128 -and $c.Taxicab -eq 7 -and $c.Legacy -eq 0) "bedrock D8: spawn model 24..128, taxicab<=7"
            Check ($c.Count -eq 2) "bedrock D8: coverage count=2"
            Check ($c.CenterX -eq -79984 -and $c.CenterZ -eq -12000) "bedrock D8: AFK center (-79984, -12000)"
        }
        $summary.scenarios += [pscustomobject]@{
            name = "bedrock-D8-full"
            seed = 12345
            versionId = 104
            simDistance = 8
            regions = $defaultRegions
            threads = 12
            elapsed = [double]$r.Elapsed
            mregionsPerSec = [double]$r.Throughput
            totalHuts = $r.Hits
            coverage = $c
        }
    }

    Write-Host "`n-- 8) Bedrock D=8 small square: seed 12345, radius 30000, 12 threads --"
    $beSmall = Invoke-Bench -Label "bedrock D8 radius 30000" -BenchArgs @(
        "--platform", "bedrock", "--version", $bedrockVersion, "--sim-distance", "8",
        "--seed", "12345", "--radius", "30000", "--threads", "12", "--repeat", "1", "--dump")
    if ($null -ne $beSmall) {
        $r = $beSmall.Runs[0]
        $c = $beSmall.Coverage
        Write-Host ("  run: {0} s  {1} M regions/s  totalHuts={2}  regions={3}" -f `
            (Invariant $r.Elapsed), (Invariant $r.Throughput "0.00"), $r.Hits, $r.Regions)
        Check ($r.Regions -eq 13924 -and $r.Completed -eq 1 -and $r.Error -eq 0) "bedrock small: 13,924 regions completed"
        Check ($r.Hits -eq 99) "bedrock small: 99 swamp huts found"
        Check ($null -ne $c -and $c.Valid -eq 1 -and $c.TotalHuts -eq 99 -and $c.Count -eq 1) "bedrock small: valid plan, count=1, totalHuts=99"
        if ($null -ne $c) {
            Check ($c.CenterX -eq -4896 -and $c.CenterZ -eq -29888) "bedrock small: AFK center (-4896, -29888)"
        }
        $summary.scenarios += [pscustomobject]@{
            name = "bedrock-D8-radius30000"
            seed = 12345
            versionId = 104
            simDistance = 8
            regions = 13924
            threads = 12
            elapsed = [double]$r.Elapsed
            mregionsPerSec = [double]$r.Throughput
            totalHuts = $r.Hits
            coverage = $c
        }
    }
}

# ---------------------------------------------------------------------------
# 9+10. v0.3.1: Java exact tier + Bedrock pre-1.20.50 96-block limit.
# ---------------------------------------------------------------------------
if (-not $SkipExact) {
    Write-Host "`n-- 9) Java exact tier: version 26.2 (id 1), default range, threshold -40, 12 threads, x$Repeat --"
    $exact = Invoke-Bench -Label "Java exact known seed" -BenchArgs @(
        "--seed", $knownSeed, "--version", "1", "--radius", "262144",
        "--threads", "12", "--threshold", "-40", "--repeat", "$Repeat", "--dump")
    if ($null -ne $exact) {
        foreach ($run in $exact.Runs) {
            Write-Host ("  run: {0} s  {1} M regions/s  hits={2}  processed={3}/{4}" -f `
                (Invariant $run.Elapsed), (Invariant $run.Throughput "0.00"), $run.Hits, $run.Processed, $run.Regions)
        }
        Check ($exact.Runs.Count -eq $Repeat) "exact: $Repeat run(s) completed"
        Check (@($exact.Runs | Where-Object { $_.Error -ne 0 -or $_.Cancelled -ne 0 -or $_.Completed -ne 1 -or $_.Processed -ne $_.Regions }).Count -eq 0) "exact: every run completed cleanly"
        Check (@($exact.Runs | Where-Object { $_.Regions -ne $defaultRegions -or $_.Threads -ne 12 -or $_.Threshold -ne -40 }).Count -eq 0) "exact: all runs used regions=1050625, threads=12, threshold=-40"
        Check ($exact.Hits.Count -eq 1) "exact: exactly 1 hit"
        if ($exact.Hits.Count -eq 1) {
            $h = $exact.Hits[0]
            Check ($h.Y -eq -54 -and $h.X -eq 15008 -and $h.Z -eq -2784) "exact: hit is exact Y=-54 x=15008 z=-2784"
        }
        $times = @($exact.Runs | ForEach-Object { [double]$_.Elapsed })
        $best = ($times | Measure-Object -Minimum).Minimum
        $median = Get-Median $times
        Write-Host ("  best={0} s ({1} M regions/s); median={2} s ({3} M regions/s)" -f `
            (Invariant $best), (Invariant ($defaultRegions / $best / 1e6) "0.00"), (Invariant $median), (Invariant ($defaultRegions / $median / 1e6) "0.00"))
        $summary.scenarios += [pscustomobject]@{
            name = "java-exact-26.2-default-range"
            seed = -143551518615525778
            versionId = 1
            exact = $true
            regions = $defaultRegions
            threads = 12
            threshold = -40
            repeats = $Repeat
            elapsed = $times
            bestSeconds = [double]$best
            medianSeconds = [double]$median
            bestMregionsPerSec = [double]($defaultRegions / $best / 1e6)
            medianMregionsPerSec = [double]($defaultRegions / $median / 1e6)
            hits = $exact.Hits
        }
    }

    Write-Host "`n-- 9b) Java exact tier no-hit: version 26.2 (id 1), seed 123456789, x$NoHitRepeat --"
    $exactNoHit = Invoke-Bench -Label "Java exact no-hit seed" -BenchArgs @(
        "--seed", "123456789", "--version", "1", "--radius", "262144",
        "--threads", "12", "--threshold", "-40", "--repeat", "$NoHitRepeat", "--dump")
    if ($null -ne $exactNoHit) {
        foreach ($run in $exactNoHit.Runs) {
            Write-Host ("  run: {0} s  hits={1}  processed={2}/{3}" -f (Invariant $run.Elapsed), $run.Hits, $run.Processed, $run.Regions)
        }
        Check ($exactNoHit.Hits.Count -eq 0) "exact no-hit: 0 hits for seed 123456789"
        Check (@($exactNoHit.Runs | Where-Object { $_.Error -ne 0 -or $_.Cancelled -ne 0 -or $_.Completed -ne 1 -or $_.Processed -ne $_.Regions }).Count -eq 0) "exact no-hit: every run completed cleanly"
        $summary.scenarios += [pscustomobject]@{
            name = "java-exact-26.2-nohit"
            seed = 123456789
            versionId = 1
            exact = $true
            regions = $defaultRegions
            threads = 12
            threshold = -40
            repeats = $NoHitRepeat
            elapsed = @($exactNoHit.Runs | ForEach-Object { [double]$_.Elapsed })
            hits = @()
        }
    }

    Write-Host "`n-- 10) Bedrock pre-1.20.50 96-block limit: seed 12345, version 1.18 (id 108), r=30000, D=8 vs D=5; modern 1.21.60 control --"
    $be96 = Invoke-Bench -Label "bedrock 1.18 D8 96" -BenchArgs @(
        "--platform", "bedrock", "--version", "108", "--sim-distance", "8",
        "--seed", "12345", "--radius", "30000", "--threads", "12", "--repeat", "1", "--dump")
    $be96d5 = Invoke-Bench -Label "bedrock 1.18 D5 control" -BenchArgs @(
        "--platform", "bedrock", "--version", "108", "--sim-distance", "5",
        "--seed", "12345", "--radius", "30000", "--threads", "12", "--repeat", "1", "--dump")
    $be96m = Invoke-Bench -Label "bedrock modern D8 control" -BenchArgs @(
        "--platform", "bedrock", "--version", "104", "--sim-distance", "8",
        "--seed", "12345", "--radius", "30000", "--threads", "12", "--repeat", "1", "--dump")
    if ($null -ne $be96 -and $null -ne $be96d5 -and $null -ne $be96m) {
        $r = $be96.Runs[0]; $c = $be96.Coverage
        $r5 = $be96d5.Runs[0]; $c5 = $be96d5.Coverage
        $rm = $be96m.Runs[0]; $cm = $be96m.Coverage
        Write-Host ("  D=8 (96 active): {0} s  totalHuts={1}  center=({2},{3})  count={4}" -f (Invariant $r.Elapsed), $r.Hits, $c.CenterX, $c.CenterZ, $c.Count)
        Write-Host ("  D=5 (no 96)    : {0} s  totalHuts={1}  center=({2},{3})  count={4}" -f (Invariant $r5.Elapsed), $r5.Hits, $c5.CenterX, $c5.CenterZ, $c5.Count)
        Write-Host ("  1.21.60 D=8    : {0} s  totalHuts={1}  center=({2},{3})  count={4}" -f (Invariant $rm.Elapsed), $rm.Hits, $cm.CenterX, $cm.CenterZ, $cm.Count)
        Check ($r.Regions -eq 13924 -and $r.Completed -eq 1 -and $r.Error -eq 0) "96 D8: 13,924 regions completed"
        Check ($r.Hits -eq 149 -and $c.TotalHuts -eq 149) "96 D8: 149 swamp huts in the r=30000 square"
        Check ($c.Valid -eq 1 -and $c.Count -eq 1 -and $c.Outer -eq 128 -and $c.Taxicab -eq 7 -and $c.Legacy -eq 0) "96 D8: valid plan, count=1, model 24..128 + taxicab 7"
        Check ($c.CenterX -eq -17129 -and $c.CenterZ -eq 12087) "96 D8: AFK center (-17129, 12087) reflects the 96-block limit"
        Check ($r5.Hits -eq 149 -and $c5.Valid -eq 1 -and $c5.Count -eq 1) "96 D5 control: 149 huts, valid plan, count=1"
        Check ($c5.CenterX -eq -4848 -and $c5.CenterZ -eq -29888) "96 D5 control: AFK center (-4848, -29888) (96 not applied at D<=5)"
        Check ($c.CenterX -ne $c5.CenterX -or $c.CenterZ -ne $c5.CenterZ) "96: D=8 differs from D=5 for the same 1.18 group (limit is wired at D>=6)"
        Check ($rm.Hits -eq 99 -and $cm.Valid -eq 1 -and $cm.Count -eq 1 -and $cm.CenterX -eq -4896 -and $cm.CenterZ -eq -29888) "96: modern 1.21.60 D=8 is unchanged (99 huts, center -4896/-29888)"
        $summary.scenarios += [pscustomobject]@{
            name = "bedrock-pre12050-96"
            seed = 12345
            versionId = 108
            radius = 30000
            d8 = [pscustomobject]@{ elapsed = [double]$r.Elapsed; totalHuts = $r.Hits; count = $c.Count; centerX = $c.CenterX; centerZ = $c.CenterZ }
            d5 = [pscustomobject]@{ elapsed = [double]$r5.Elapsed; totalHuts = $r5.Hits; count = $c5.Count; centerX = $c5.CenterX; centerZ = $c5.CenterZ }
            modern104 = [pscustomobject]@{ elapsed = [double]$rm.Elapsed; totalHuts = $rm.Hits; count = $cm.Count; centerX = $cm.CenterX; centerZ = $cm.CenterZ }
            totalHuts = $r.Hits
            coverage = $c
        }
    }
}

# ---------------------------------------------------------------------------
# Optional: full Java default range at 1/4/12 threads.
# ---------------------------------------------------------------------------
if ($FullScaling) {
    Write-Host "`n-- 11) full Java default range scaling: radius 262144, threshold -40, threads 1/4/12 (single run each) --"
    $fullRows = @()
    foreach ($t in @(1, 4, 12)) {
        $run = Invoke-Bench -Label "full scaling threads=$t" -BenchArgs @(
            "--seed", $knownSeed, "--version", $javaVersion, "--radius", "262144",
            "--threads", "$t", "--threshold", "-40", "--dump")
        if ($null -eq $run) { continue }
        $r = $run.Runs[0]
        $fullRows += [pscustomobject]@{
            threads = $t
            seconds = [double]$r.Elapsed
            mregionsPerSec = [double]$r.Throughput
        }
        Write-Host ("  threads={0,2}: {1} s  {2} M regions/s  hits={3}" -f $t, (Invariant $r.Elapsed), (Invariant $r.Throughput "0.00"), $run.Hits.Count)
        Check ($run.Hits.Count -eq 1 -and $run.Hits[0].Y -eq -54 -and $run.Hits[0].X -eq 15008 -and $run.Hits[0].Z -eq -2784) "full scaling threads=${t}: same hit (15008, -54, -2784)"
    }
    if ($fullRows.Count -ge 2) {
        $base = $fullRows[0].seconds
        foreach ($row in $fullRows) {
            $row | Add-Member -NotePropertyName speedupVs1 -NotePropertyValue ([double]($base / $row.seconds)) -Force
        }
    }
    $summary.scenarios += [pscustomobject]@{
        name = "thread-scaling-full-java26.4"
        seed = -143551518615525778
        versionId = 6
        regions = $defaultRegions
        threshold = -40
        rows = $fullRows
    }
}

if ($JsonPath) {
    $json = $summary | ConvertTo-Json -Depth 8
    $fullJsonPath = [System.IO.Path]::GetFullPath($JsonPath)
    $parent = Split-Path -Parent $fullJsonPath
    if ($parent -and -not (Test-Path -LiteralPath $parent)) { New-Item -ItemType Directory -Force -Path $parent | Out-Null }
    [System.IO.File]::WriteAllText($fullJsonPath, $json, [System.Text.UTF8Encoding]::new($false))
    Write-Host "`n[INFO] JSON summary written to $fullJsonPath"
}

if ($script:failures -eq 0) {
    Write-Host "`nBENCHMARK PASSED ($($script:checks) checks)" -ForegroundColor Green
    exit 0
}
Write-Host "`n$($script:failures) benchmark check(s) FAILED ($($script:checks) checks)" -ForegroundColor Red
exit 1
