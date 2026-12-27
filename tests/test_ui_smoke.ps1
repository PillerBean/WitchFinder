#requires -Version 5.1
<#
.SYNOPSIS
    Env-driven smoke matrix for the WitchFinder v0.3.1 QML UI (no CUA required).

.DESCRIPTION
    Launches a COPY of the GUI runtime (default build-qa\app-snapshot, or any directory
    containing WitchFinder.exe + Qt runtime + WitchFinder/ QML metadata + i18n/)
    once per scenario with the WITCHFINDER_* developer hooks from src/main.cpp:
      SEED, AUTOSTART, SHOT, SHOT_DELAY, PAGE, OVERLAY, DARK, LOCALE, MODE,
      PLATFORM, ACTIVITY, ACTIVITY_TAB, CHECK_UPDATES, WIDTH, HEIGHT,
      VERSION, CENTER_X, CENTER_Z, RADIUS, SIM_DISTANCE, RESET_SETTINGS.

    For every scenario it checks: exit code 0, empty stderr (no QML/binding
    warnings), empty stdout, screenshot exists with a valid PNG signature, size
    >= 20 KB, and expected dimensions (1280x860, or 1000x650 for the min-size
    scenario). It also checks that all screenshots are pairwise distinct, i.e.
    each env hook really changes the rendered UI.

    Scenarios cover: initial, running (radius 524288), known-seed completed
    (15008 / -55 / -2784), no-hit 123456789, invalid seed "abc", Bedrock idle
    (26.60-26.71, D=4), Settings page (2-page UI after the v0.5.13 Seeds removal),
help/about/update/gpu/more/lowY overlays, dark theme, English done,
    zh_TW done, activity tabs (progress / feedback / log / command terminal),
    update check against GitHub (404 -> noRelease), dark completed, 1000x650
    minimum size, runtime locale switches, Bedrock coverage results (D=8:
    r=30000 -> 99 huts; default r=262144 -> 8110 huts / coverage 2),
    Bedrock 1.16 / 1.14 version hints, Java 26.3 / 1.21.5 version groups,
    custom centre/radius single-region search, and an over-limit radius error;
    v0.3.1 adds Java exact tier (26.2 / 1.21.5 exact Y -54), fallback 1.21.4
    (approx -55), Bedrock 1.18/1.19 D=8 96-block limit, 1.18 D=5 control,
    mixed 1.20 group (hint says 96 not modeled), and a max-range map shot.
    v0.5.14 adds smoke-73-settings-legacy-page2 (legacy PAGE=2 clamps onto
    Settings; English + category 1 keeps it pairwise-distinct from smoke-63)
    and smoke-74-activity-log-detailed (WITCHFINDER_LOG=1 + detailed + the
    autostart small search must show real DEBUG lines, unlike brief smoke-72).
    v0.5.15 adds smoke-75-worldtype-large (WITCHFINDER_WORLD_TYPE=1 + seed,
    delayed so the Large Biomes tile map loads) and smoke-76-worldtype-single
    (WORLD_TYPE=2, single-biome swamp map): both show the selector + amber
    preview-only banner (search is blocked) and must render pairwise-distinct
    biome maps against each other and every other scene.

    Every scenario sets WITCHFINDER_RESET_SETTINGS=1 (factory defaults first) so
    older/dirty QSettings keys cannot leak between scenarios. The whole
    HKCU\Software\PillerBean\WitchFinder registry tree is exported to a .reg
    backup before the run and restored afterwards (or removed if it did not
    exist). The script refuses to start while another WitchFinder process is
    running and waits up to -WaitForNoGuiSeconds for it to exit.

    -SkipSlow skips scenarios with a WITCHFINDER_AUTOSTART search (which wait
    ~9.5 s for the ~5 s default search to finish). -Filter <regex> selects a
    subset by scenario name. -AppDir/-OutDir allow running the same matrix on an
    extracted distribution directory.
#>
[CmdletBinding()]
param(
    [string]$AppDir = "",
    [string]$OutDir = "",
    [string]$Filter = "",
    [string]$JsonPath = "",
    [switch]$SkipSlow,
    [switch]$AllowOtherGui,
    [int]$WaitForNoGuiSeconds = 90
)

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest

$repoRoot = Split-Path -Parent $PSScriptRoot
if (-not $AppDir) { $AppDir = Join-Path $repoRoot "build-qa\app-snapshot" }
if (-not $OutDir) { $OutDir = Join-Path $repoRoot "build-qa\ui-shots" }
if (-not (Test-Path -LiteralPath $AppDir)) { throw "AppDir not found: $AppDir" }
$AppDir = (Resolve-Path -LiteralPath $AppDir).Path
New-Item -ItemType Directory -Force -Path $OutDir | Out-Null
$OutDir = (Resolve-Path -LiteralPath $OutDir).Path
$exe = Join-Path $AppDir "WitchFinder.exe"
if (-not (Test-Path -LiteralPath $exe)) { throw "WitchFinder.exe not found in $AppDir" }

$script:failures = 0
$script:checks = 0
function Pass([string]$message) { Write-Host "[PASS] $message" -ForegroundColor Green }
function Fail([string]$message) { Write-Host "[FAIL] $message" -ForegroundColor Red; $script:failures++ }
function Check([bool]$condition, [string]$message) {
    $script:checks++
    if ($condition) { Pass $message } else { Fail $message }
}

# ---- wait for other GUI instances (Lead's screenshot rounds) ----------------
if (-not $AllowOtherGui) {
    $waitStart = Get-Date
    while ($true) {
        $others = @(Get-Process -Name "WitchFinder" -ErrorAction SilentlyContinue)
        if ($others.Count -eq 0) { break }
        if (((Get-Date) - $waitStart).TotalSeconds -ge $WaitForNoGuiSeconds) {
            throw "Another WitchFinder process is still running after $WaitForNoGuiSeconds s; retry when it has exited (or pass -AllowOtherGui)."
        }
        Start-Sleep -Milliseconds 500
    }
}

# ---- QSettings snapshot: export the whole WitchFinder registry tree ----------
# Every scenario runs with WITCHFINDER_RESET_SETTINGS=1, so the bridge clears
# QSettings before reading. We back up all values (v0.2 keys + v0.3 platform/
# version/centre/radius/sim keys) with reg.exe and restore the tree afterwards.
$regRoot = "HKCU:\Software\PillerBean\WitchFinder"
$regNative = "HKCU\Software\PillerBean\WitchFinder"
$regBackup = Join-Path $OutDir "_qsettings-prev.reg"
if (Test-Path -LiteralPath $regBackup) { Remove-Item -LiteralPath $regBackup -Force }
$hadReg = Test-Path -LiteralPath $regRoot
if ($hadReg) {
    $prevEap = $ErrorActionPreference
    $ErrorActionPreference = "Continue"
    & reg.exe export $regNative $regBackup /y 2>&1 | Out-Null
    $exportRc = $LASTEXITCODE
    $ErrorActionPreference = $prevEap
    if ($exportRc -ne 0 -or -not (Test-Path -LiteralPath $regBackup)) {
        throw "Failed to export existing WitchFinder QSettings registry tree to '$regBackup'"
    }
}

$hookNames = @(
    "WITCHFINDER_SEED", "WITCHFINDER_AUTOSTART", "WITCHFINDER_SHOT", "WITCHFINDER_SHOT_DELAY",
    "WITCHFINDER_PAGE", "WITCHFINDER_OVERLAY", "WITCHFINDER_DARK", "WITCHFINDER_LOCALE",
    "WITCHFINDER_SETTINGS_CATEGORY",
    "WITCHFINDER_PLATFORM", "WITCHFINDER_ACTIVITY", "WITCHFINDER_ACTIVITY_TAB",
    "WITCHFINDER_CHECK_UPDATES", "WITCHFINDER_WIDTH", "WITCHFINDER_HEIGHT",
    "WITCHFINDER_LOCALE_AFTER", "WITCHFINDER_LOCALE_AFTER_MS",
    "WITCHFINDER_VERSION", "WITCHFINDER_CENTER_X", "WITCHFINDER_CENTER_Z",
    "WITCHFINDER_RADIUS", "WITCHFINDER_SIM_DISTANCE", "WITCHFINDER_RESET_SETTINGS",
    "WITCHFINDER_LOWY_MIN", "WITCHFINDER_LOWY_MAX",
    "WITCHFINDER_JAVA_MODE", "WITCHFINDER_FRAME_LOG", "WITCHFINDER_LOG", "WITCHFINDER_LOG_MODE",
    "WITCHFINDER_WORLD_TYPE",
    "WF_GPU_DISABLE", "WF_GPU_FORCE_FAIL", "WF_GPU_DEBUG"
)
function Clear-Hooks {
    foreach ($h in $hookNames) { Remove-Item -Path "env:$h" -ErrorAction SilentlyContinue }
}

# ---- scenarios --------------------------------------------------------------
$knownSeed = "-143551518615525778"
$scenarios = @(
    @{ Name = "smoke-01-initial"; Delay = 1800; Env = @{} },
    # Full-map GPU at 3.5 s is still mid-scan now that v0.5.5 is faster (shows the
    # determinate fill + sheen + two-decimal percentage and the spinning GPU fan).
    @{ Name = "smoke-02-running"; Delay = 3500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1"; WITCHFINDER_RADIUS = "30000000" } },
    # CPU running: thermal ramp + rising heat waves in the hardware panel.
    @{ Name = "smoke-02b-cpu-running"; Delay = 3200; Timeout = 35000; Slow = $true; Env = @{ WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1"; WITCHFINDER_RADIUS = "1000000"; WF_GPU_DISABLE = "1" } },
    @{ Name = "smoke-03-done-known"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-04-nohit-123456789"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_SEED = "123456789"; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-05-invalid-seed-abc"; Delay = 2600; Timeout = 35000; Env = @{ WITCHFINDER_SEED = "abc"; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-06-bedrock-idle-d4"; Delay = 1800; Env = @{ WITCHFINDER_PLATFORM = "1" } },
    @{ Name = "smoke-09-settings-page"; Delay = 1800; Env = @{ WITCHFINDER_PAGE = "1" } },
    @{ Name = "smoke-10-overlay-help"; Delay = 1800; Env = @{ WITCHFINDER_OVERLAY = "help" } },
    @{ Name = "smoke-11-overlay-about"; Delay = 1800; Env = @{ WITCHFINDER_OVERLAY = "about" } },
    @{ Name = "smoke-12-overlay-update"; Delay = 1800; Env = @{ WITCHFINDER_OVERLAY = "update" } },
    @{ Name = "smoke-13-overlay-gpu"; Delay = 1800; Env = @{ WITCHFINDER_OVERLAY = "gpu" } },
    @{ Name = "smoke-13b-overlay-gpu-unavailable"; Delay = 1800; Env = @{ WITCHFINDER_OVERLAY = "gpu"; WF_GPU_DISABLE = "1" } },
    @{ Name = "smoke-14-overlay-more"; Delay = 1800; Env = @{ WITCHFINDER_OVERLAY = "more" } },
    @{ Name = "smoke-15-overlay-lowy"; Delay = 1800; Env = @{ WITCHFINDER_OVERLAY = "lowY" } },
    @{ Name = "smoke-17-dark"; Delay = 1800; Env = @{ WITCHFINDER_DARK = "1" } },
    @{ Name = "smoke-18-english-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-19-zh-tw-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_LOCALE = "zh_TW"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-20-activity-progress"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_ACTIVITY = "1"; WITCHFINDER_ACTIVITY_TAB = "0"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-21-activity-feedback"; Delay = 1800; Env = @{ WITCHFINDER_ACTIVITY = "1"; WITCHFINDER_ACTIVITY_TAB = "1" } },
    @{ Name = "smoke-22-activity-log"; Delay = 1800; Env = @{ WITCHFINDER_ACTIVITY = "1"; WITCHFINDER_ACTIVITY_TAB = "2" } },
    @{ Name = "smoke-23-activity-terminal"; Delay = 1800; Env = @{ WITCHFINDER_ACTIVITY = "1"; WITCHFINDER_ACTIVITY_TAB = "3" } },
    @{ Name = "smoke-24-update-check"; Delay = 8000; Timeout = 40000; Slow = $true; Env = @{ WITCHFINDER_OVERLAY = "update"; WITCHFINDER_CHECK_UPDATES = "1" } },
    @{ Name = "smoke-25-dark-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_DARK = "1"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-26-min-size"; Delay = 1800; Width = 1000; Height = 650; Env = @{ WITCHFINDER_WIDTH = "1000"; WITCHFINDER_HEIGHT = "650" } },
    @{ Name = "smoke-27-locale-switch-en"; Delay = 4200; Timeout = 35000; Env = @{ WITCHFINDER_LOCALE_AFTER = "en"; WITCHFINDER_LOCALE_AFTER_MS = "2000" } },
    @{ Name = "smoke-28-locale-switch-running"; Delay = 5200; Timeout = 40000; Slow = $true; Env = @{ WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1"; WITCHFINDER_LOCALE_AFTER = "en"; WITCHFINDER_LOCALE_AFTER_MS = "3000" } },
    # Extra final-rebuild checks: English narrow layout / overlays + runtime switch to zh_TW.
    @{ Name = "smoke-29-min-size-en-done"; Delay = 9500; Timeout = 45000; Width = 1000; Height = 650; Slow = $true; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_WIDTH = "1000"; WITCHFINDER_HEIGHT = "650"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-30-settings-en-min"; Delay = 1800; Width = 1000; Height = 650; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_PAGE = "1"; WITCHFINDER_WIDTH = "1000"; WITCHFINDER_HEIGHT = "650" } },
    @{ Name = "smoke-31-about-en"; Delay = 1800; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_OVERLAY = "about" } },
    @{ Name = "smoke-33-locale-switch-zh-tw"; Delay = 4200; Timeout = 35000; Env = @{ WITCHFINDER_LOCALE_AFTER = "zh_TW"; WITCHFINDER_LOCALE_AFTER_MS = "2000" } },
    # ---- v0.3 feature scenarios -------------------------------------------
    # Bedrock coverage: D=8, seed 12345, radius 30000 -> 99 huts, count 1, AFK (-4896,-29888).
    @{ Name = "smoke-34-bedrock-done-small"; Delay = 8000; Timeout = 40000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.21.60"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    # Bedrock default square, D=8: 8110 huts, coverage 2, AFK (-79984,-12000).
    @{ Name = "smoke-35-bedrock-done-full"; Delay = 10000; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "26.60"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_AUTOSTART = "1" } },
    # Version groups + spawn-model hints (1.16 modern but approximate; 1.14 legacy).
    @{ Name = "smoke-36-bedrock-116"; Delay = 1800; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.16"; WITCHFINDER_SIM_DISTANCE = "8" } },
    @{ Name = "smoke-37-bedrock-114-legacy"; Delay = 1800; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.14"; WITCHFINDER_SIM_DISTANCE = "8" } },
    # Java version groups (26.4 is the default; 26.3 and 1.21.5 old groups).
    @{ Name = "smoke-38-java-263-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_VERSION = "26.3"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-39-java-1215-idle"; Delay = 1800; Env = @{ WITCHFINDER_VERSION = "1.21.5" } },
    # Custom centre/radius: single block at the known hit -> 1 region, 1 hit.
    @{ Name = "smoke-40-center-radius-known"; Delay = 8000; Timeout = 40000; Slow = $true; Env = @{ WITCHFINDER_CENTER_X = "15008"; WITCHFINDER_CENTER_Z = "-2784"; WITCHFINDER_RADIUS = "0"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    # Over-limit input: Java radius 30,000,001 must be rejected in the UI.
    @{ Name = "smoke-41-invalid-radius"; Delay = 1800; Env = @{ WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "30000001" } },
    # Bedrock dark coverage result (D=8 small square).
    @{ Name = "smoke-42-dark-bedrock-done"; Delay = 8000; Timeout = 40000; Slow = $true; Env = @{ WITCHFINDER_DARK = "1"; WITCHFINDER_PLATFORM = "1"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    # ---- v0.3.1 feature scenarios -----------------------------------------
    # Java native exact tier: 26.2/1.21.5 exact Y -54.
    @{ Name = "smoke-43-java-exact-262-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_VERSION = "26.2"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-44-java-exact-1215-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_VERSION = "1.21.5"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    # Fallback group 1.21.4 (id 4): still cubiomes approx -> Y -55 / approximate badge.
    @{ Name = "smoke-45-java-1214-approx-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_VERSION = "1.21.4"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    # Bedrock pre-1.20.50 96 limit: 1.18 D=8 (149 huts, AFK -17129,12087), 1.19 D=8
    # (99 huts, AFK -4633,-29849), 1.18 D=5 control (-4848,-29888; 96 not applied),
    # mixed 1.20-1.21.44 D=8 (modern, AFK -4896,-29888; hint says not modeled).
    @{ Name = "smoke-46-bedrock-118-d8-96"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.18"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-47-bedrock-119-d8-96"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.19"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-48-bedrock-118-d5"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.18"; WITCHFINDER_SIM_DISTANCE = "5"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-49-bedrock-120-mixed-d8"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.20"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    # Wide max range (Java 30,000,000 cap): rectangular map fills the card; fit view.
    @{ Name = "smoke-50-java-max-range-idle"; Delay = 1800; Env = @{ WITCHFINDER_RADIUS = "30000000" } },
    # English v0.3.1 copy: exact-tier badge/hint and long Bedrock 96 hint wrapping.
    @{ Name = "smoke-51-java-exact-en-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_VERSION = "26.2"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    @{ Name = "smoke-52-bedrock-118-d8-en"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_LOCALE = "en"; WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.18"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    # ---- v0.3.2 targeted map scenarios (also run via tests/test_map_v032.ps1) ----
    # Local 1.0 px/block view at the search centre; in-map text removed; legend below.
    @{ Name = "smoke-53-map-initial-java"; Delay = 2200; Env = @{} },
    # Java exact done: resetView centres the first hit at 1.0 px/block (local, not full range).
    @{ Name = "smoke-54-map-java-exact-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_VERSION = "26.2"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    # Java approx done (26.4): hit-centred local view, no in-map labels/pills.
    @{ Name = "smoke-55-map-java-approx-done"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_VERSION = "26.4"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1" } },
    # Bedrock 96 coverage: focus AFK at scale=clamp(plotH/(outer*2*1.7),0.5,8), shell+markers, no text.
    @{ Name = "smoke-56-map-bedrock-cover-focus"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.18"; WITCHFINDER_SIM_DISTANCE = "8"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    # Bedrock D5 coverage focus (same shell scale, different AFK).
    @{ Name = "smoke-57-map-bedrock-d5-focus"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_PLATFORM = "1"; WITCHFINDER_VERSION = "1.18"; WITCHFINDER_SIM_DISTANCE = "5"; WITCHFINDER_SEED = "12345"; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_AUTOSTART = "1" } },
    # No-hit completed: map stays local; no in-map no-hit pill text.
    @{ Name = "smoke-58-map-nohit"; Delay = 9500; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_SEED = "123456789"; WITCHFINDER_AUTOSTART = "1" } },
    # Max range idle: viewScale 1.0 must NOT fit the 60M-block range; only a local window.
    @{ Name = "smoke-59-map-max-range-idle"; Delay = 2200; Env = @{ WITCHFINDER_RADIUS = "30000000" } },
    # 1000x650 local map + below-map legend; no in-map text.
    @{ Name = "smoke-60-map-min-size"; Delay = 2200; Width = 1000; Height = 650; Env = @{ WITCHFINDER_WIDTH = "1000"; WITCHFINDER_HEIGHT = "650" } },
    # ---- v0.5.7 feature scenarios ------------------------------------------
    # Exhaustive tier selected with GPU enabled: warning + CPU-only only; no ack/refusal.
    @{ Name = "smoke-61-exhaustive-warn"; Delay = 1800; Env = @{ WITCHFINDER_JAVA_MODE = "1" } },
    # Exhaustive small range (30k) with GPU enabled still runs and completes on CPU (target hit).
    @{ Name = "smoke-62-exhaustive-complete"; Delay = 5000; Timeout = 35000; Slow = $true; Env = @{ WITCHFINDER_JAVA_MODE = "1"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_LOWY_MAX = "-40"; WITCHFINDER_AUTOSTART = "1" } },
    # ---- v0.5.9 settings-page redesign scenarios ---------------------------
    # 3 categories / 4 cards: Search & GPU (available), GPU failure + retry,
    # Advanced, English 1000x650, running locks, exhaustive CPU-only, Bedrock.
    @{ Name = "smoke-63-settings-search-gpu"; Delay = 1800; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "1" } },
    @{ Name = "smoke-64-settings-gpu-failed"; Delay = 1800; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "1"; WF_GPU_DISABLE = "1" } },
    @{ Name = "smoke-65-settings-advanced"; Delay = 1800; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "2" } },
    @{ Name = "smoke-66-settings-advanced-en-min"; Delay = 1800; Width = 1000; Height = 650; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "2"; WITCHFINDER_LOCALE = "en"; WITCHFINDER_WIDTH = "1000"; WITCHFINDER_HEIGHT = "650" } },
    @{ Name = "smoke-67-settings-search-gpu-running"; Delay = 3300; Timeout = 35000; Slow = $true; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "1"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1"; WITCHFINDER_RADIUS = "30000000" } },
    @{ Name = "smoke-68-settings-advanced-running"; Delay = 3300; Timeout = 35000; Slow = $true; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "2"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_AUTOSTART = "1"; WITCHFINDER_RADIUS = "30000000" } },
    @{ Name = "smoke-69-settings-search-gpu-exhaustive"; Delay = 1800; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "1"; WITCHFINDER_JAVA_MODE = "1" } },
    @{ Name = "smoke-70-settings-search-gpu-bedrock"; Delay = 1800; Env = @{ WITCHFINDER_PAGE = "1"; WITCHFINDER_SETTINGS_CATEGORY = "1"; WITCHFINDER_PLATFORM = "1" } },
    # ---- v0.5.11 real activity dock + Java quick-radius presets ------------
    # Feedback error entry + badge when the on-demand GPU probe fails.
    @{ Name = "smoke-71-activity-feedback-gpu-fail"; Delay = 2200; Env = @{ WITCHFINDER_ACTIVITY = "1"; WITCHFINDER_ACTIVITY_TAB = "1"; WF_GPU_DISABLE = "1" } },
    # Log enabled via QA hook: real start/GPU/finish entries from a tiny GPU search.
    @{ Name = "smoke-72-activity-log-enabled"; Delay = 6500; Timeout = 35000; Env = @{ WITCHFINDER_ACTIVITY = "1"; WITCHFINDER_ACTIVITY_TAB = "2"; WITCHFINDER_LOG = "1"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_LOWY_MAX = "-40"; WITCHFINDER_AUTOSTART = "1" } }
    # ---- v0.5.14 regression scenarios --------------------------------------
    # Legacy page hook 2 (the removed Seed-list page index) must clamp onto the
    # remaining Settings page.  Category 1 + English keeps the screenshot
    # pairwise-distinct from smoke-09 (category 0, zh_CN) and smoke-63 (PAGE=1,
    # category 1, zh_CN); the clamp itself is also asserted statically.
    @{ Name = "smoke-73-settings-legacy-page2"; Delay = 1800; Env = @{ WITCHFINDER_PAGE = "2"; WITCHFINDER_SETTINGS_CATEGORY = "1"; WITCHFINDER_LOCALE = "en" } },
    # APP-02/19: real detailed-mode logging (WITCHFINDER_LOG=1 + detailed) with
    # the same autostart small search as smoke-72.  The log tab must show real
    # [DEBUG] lines (search scheduling, progress milestones, GPU/biome events),
    # so its screenshot differs from smoke-72 (brief: INFO only).
    @{ Name = "smoke-74-activity-log-detailed"; Delay = 6500; Timeout = 35000; Env = @{ WITCHFINDER_ACTIVITY = "1"; WITCHFINDER_ACTIVITY_TAB = "2"; WITCHFINDER_LOG = "1"; WITCHFINDER_LOG_MODE = "detailed"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "30000"; WITCHFINDER_LOWY_MAX = "-40"; WITCHFINDER_AUTOSTART = "1" } }
    # ---- world-type map preview scenarios (B-001a) -------------------------
    # Large Biomes (worldType=1) + seed + small range, no autostart: the delay
    # lets the debounced biome tiles paint so the map differs from default.
    # The selector shows 群系巨大化 and the map header shows the world-type pill.
    @{ Name = "smoke-75-worldtype-large"; Delay = 3800; Timeout = 30000; Env = @{ WITCHFINDER_WORLD_TYPE = "1"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "30000" } },
    # Single biome (worldType=2, swamp only) with the same seed/range,
    # delayed for tile load -> an all-swamp map; pairwise-distinct from -75.
    @{ Name = "smoke-76-worldtype-single"; Delay = 3800; Timeout = 30000; Env = @{ WITCHFINDER_WORLD_TYPE = "2"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "30000" } },
    # ---- B-001b world-type search done scenarios (GPU fast, autostart) -----
    # LargeBiomes r=10M: one hit (-8525104, 3189856, Y=-47), GPU ~1.3 s.
    @{ Name = "smoke-77-worldtype-large-done"; Delay = 8000; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_WORLD_TYPE = "1"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "10000000"; WITCHFINDER_AUTOSTART = "1" } },
    # SingleSwamp r=262144: two hits (15008,-2784,Y=-54; -256720,86384,Y=-41), GPU ~0.3 s.
    @{ Name = "smoke-78-worldtype-single-done"; Delay = 8000; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_WORLD_TYPE = "2"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "262144"; WITCHFINDER_AUTOSTART = "1" } },
    # B-001c: Amplified map/selector (biomes = default; terrain amplified; no autostart).
    @{ Name = "smoke-79-worldtype-amplified"; Delay = 3800; Timeout = 30000; Env = @{ WITCHFINDER_WORLD_TYPE = "3"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "30000" } },
    # B-001c: Amplified search done via GPU fast (seed known, default radius; may be zero hits).
    @{ Name = "smoke-80-worldtype-amplified-done"; Delay = 8000; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_WORLD_TYPE = "3"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_RADIUS = "262144"; WITCHFINDER_AUTOSTART = "1" } },
    # B-001c: real 26.3 amplified hit (HPos=63) at (-131056,-26624), Y max 70, GPU generic path (small range).
    @{ Name = "smoke-81-worldtype-amplified-hit"; Delay = 8000; Timeout = 45000; Slow = $true; Env = @{ WITCHFINDER_WORLD_TYPE = "3"; WITCHFINDER_SEED = $knownSeed; WITCHFINDER_CENTER_X = "-131056"; WITCHFINDER_CENTER_Z = "-26624"; WITCHFINDER_RADIUS = "4096"; WITCHFINDER_LOWY_MAX = "70"; WITCHFINDER_AUTOSTART = "1" } }
)
foreach ($s in $scenarios) {
    if (-not $s.ContainsKey("Env")) { $s["Env"] = @{} }
    if (-not $s["Env"].ContainsKey("WITCHFINDER_DARK")) { $s["Env"]["WITCHFINDER_DARK"] = "0" }
    if (-not $s["Env"].ContainsKey("WITCHFINDER_LOCALE")) { $s["Env"]["WITCHFINDER_LOCALE"] = "zh_CN" }
    if (-not $s["Env"].ContainsKey("WITCHFINDER_RESET_SETTINGS")) { $s["Env"]["WITCHFINDER_RESET_SETTINGS"] = "1" }
    if (-not $s.ContainsKey("Timeout")) { $s["Timeout"] = 30000 }
    if (-not $s.ContainsKey("Width")) { $s["Width"] = 1280 }
    if (-not $s.ContainsKey("Height")) { $s["Height"] = 860 }
    if (-not $s.ContainsKey("Slow")) { $s["Slow"] = $false }
}
$selected = @($scenarios)
if ($Filter) { $selected = @($selected | Where-Object { $_.Name -match $Filter }) }
if ($SkipSlow) { $selected = @($selected | Where-Object { -not $_.Slow }) }
if ($selected.Count -eq 0) { throw "no scenarios selected (filter '$Filter')" }

function Get-PngInfo {
    param([string]$Path)
    if (-not (Test-Path -LiteralPath $Path)) { return $null }
    $bytes = [System.IO.File]::ReadAllBytes($Path)
    if ($bytes.Length -lt 24) { return $null }
    $sig = @(137, 80, 78, 71, 13, 10, 26, 10)
    for ($i = 0; $i -lt 8; $i++) { if ($bytes[$i] -ne $sig[$i]) { return $null } }
    $w = ([int]$bytes[16] -shl 24) -bor ([int]$bytes[17] -shl 16) -bor ([int]$bytes[18] -shl 8) -bor [int]$bytes[19]
    $h = ([int]$bytes[20] -shl 24) -bor ([int]$bytes[21] -shl 16) -bor ([int]$bytes[22] -shl 8) -bor [int]$bytes[23]
    return [pscustomobject]@{ Bytes = $bytes.Length; Width = $w; Height = $h; Hash = (Get-FileHash -Algorithm SHA256 -LiteralPath $Path).Hash }
}

# ---- preconditions ----------------------------------------------------------
Write-Host "== WitchFinder v0.3.1 env-driven UI smoke =="
Write-Host "[INFO] app=$exe"
Write-Host "[INFO] out=$OutDir; scenarios=$($selected.Count); skipSlow=$SkipSlow"
Check (Test-Path -LiteralPath (Join-Path $AppDir "WitchFinder\qmldir")) "runtime has WitchFinder/qmldir next to exe"
$i18nOk = $true
foreach ($loc in @("en", "zh_CN", "zh_TW")) {
    if (-not (Test-Path -LiteralPath (Join-Path $AppDir "i18n\$loc.qm"))) { $i18nOk = $false }
}
Check $i18nOk "runtime has external i18n/{en,zh_CN,zh_TW}.qm next to exe"

$results = New-Object System.Collections.Generic.List[object]
try {
    foreach ($s in $selected) {
        $name = [string]$s.Name
        $delay = [int]$s.Delay
        $timeout = [int]$s.Timeout
        $pngPath = Join-Path $OutDir ($name + ".png")
        $errPath = Join-Path $OutDir ($name + ".stderr.txt")
        $outPath = Join-Path $OutDir ($name + ".stdout.txt")
        foreach ($p in @($pngPath, $errPath, $outPath)) { if (Test-Path -LiteralPath $p) { Remove-Item -LiteralPath $p -Force } }

        Clear-Hooks
        foreach ($k in $s["Env"].Keys) { Set-Item -Path "env:$k" -Value ([string]$s["Env"][$k]) }
        $env:WITCHFINDER_SHOT = $pngPath
        $env:WITCHFINDER_SHOT_DELAY = "$delay"

        $psi = New-Object System.Diagnostics.ProcessStartInfo
        $psi.FileName = $exe
        $psi.WorkingDirectory = $AppDir
        $psi.UseShellExecute = $false
        $psi.RedirectStandardOutput = $true
        $psi.RedirectStandardError = $true
        $psi.CreateNoWindow = $true

        $sw = [System.Diagnostics.Stopwatch]::StartNew()
        $proc = [System.Diagnostics.Process]::Start($psi)
        $finished = $proc.WaitForExit($timeout)
        $timedOut = $false
        if (-not $finished) {
            $timedOut = $true
            try { $proc.Kill() } catch { }
            $proc.WaitForExit(5000) | Out-Null
        } else {
            $proc.WaitForExit()
        }
        $sw.Stop()
        $stderr = ""
        $stdout = ""
        try { $stderr = $proc.StandardError.ReadToEnd() } catch { }
        try { $stdout = $proc.StandardOutput.ReadToEnd() } catch { }
        $exitCode = $null
        try { if ($finished) { $exitCode = $proc.ExitCode } } catch { }
        [System.IO.File]::WriteAllText($errPath, $stderr, [System.Text.UTF8Encoding]::new($false))
        [System.IO.File]::WriteAllText($outPath, $stdout, [System.Text.UTF8Encoding]::new($false))
        $wall = $sw.Elapsed.TotalSeconds

        $png = Get-PngInfo -Path $pngPath
        $label = $name
        Check (-not $timedOut) "${label}: process exited within ${timeout} ms"
        Check ($exitCode -eq 0) "${label}: exit code 0 (got $exitCode)"
        Check ([string]::IsNullOrWhiteSpace($stderr)) "${label}: stderr empty (no QML/binding warnings; got $($stderr.Length) chars)"
        Check ([string]::IsNullOrWhiteSpace($stdout)) "${label}: stdout empty (got $($stdout.Length) chars)"
        Check ($null -ne $png) "${label}: screenshot is a valid PNG"
        if ($null -ne $png) {
            Check ($png.Bytes -ge 20000) "${label}: screenshot size $($png.Bytes) bytes >= 20 KB"
            Check ($png.Width -eq [int]$s.Width -and $png.Height -eq [int]$s.Height) "${label}: screenshot is $($s.Width)x$($s.Height) (got $($png.Width)x$($png.Height))"
        }
        $hashText = if ($null -ne $png) { $png.Hash.Substring(0, 12) } else { "-" }
        $pngBytes = if ($null -ne $png) { $png.Bytes } else { 0 }
        Write-Host ("  {0,-30} exit={1} wall={2,5:N1}s png={3,7} stderr={4} sha={5}" -f $name, $exitCode, $wall, $pngBytes, $stderr.Length, $hashText)
        if (-not [string]::IsNullOrWhiteSpace($stderr)) {
            ($stderr -split "`n" | Select-Object -First 6) | ForEach-Object { Write-Host "    stderr: $($_.Trim())" }
        }
        $results.Add([pscustomobject]@{
            name = $name
            env = $s["Env"]
            delayMs = $delay
            wallSeconds = [double]$wall
            exitCode = $exitCode
            stderrLength = $stderr.Length
            stdoutLength = $stdout.Length
            pngBytes = $pngBytes
            width = if ($null -ne $png) { $png.Width } else { 0 }
            height = if ($null -ne $png) { $png.Height } else { 0 }
            sha256 = if ($null -ne $png) { $png.Hash } else { "" }
        })
    }
} finally {
    Clear-Hooks
    if (Test-Path -LiteralPath $regRoot) { Remove-Item -LiteralPath $regRoot -Recurse -Force }
    if ($hadReg -and (Test-Path -LiteralPath $regBackup)) {
        $prevEap = $ErrorActionPreference
        $ErrorActionPreference = "Continue"
        & reg.exe import $regBackup 2>&1 | Out-Null
        $importRc = $LASTEXITCODE
        $ErrorActionPreference = $prevEap
        if ($importRc -ne 0) { Write-Host "[WARN] failed to restore QSettings backup $regBackup" -ForegroundColor Yellow }
    }
    if (Test-Path -LiteralPath $regBackup) { Remove-Item -LiteralPath $regBackup -Force }
}

# ---- cross-scenario checks --------------------------------------------------
$withPng = @($results | Where-Object { $_.pngBytes -gt 0 -and $_.sha256 })
if ($withPng.Count -eq $results.Count) {
    $dupes = @($withPng | Group-Object sha256 | Where-Object { $_.Count -gt 1 })
    if ($dupes.Count -gt 0) {
        $desc = @($dupes | ForEach-Object { ($_.Group | ForEach-Object { $_.name }) -join " == " })
        Check $false ("all scenario screenshots are pairwise distinct; duplicates: " + ($desc -join " ; "))
    } else {
        Check $true "all $($withPng.Count) scenario screenshots are pairwise distinct (each env hook changes the rendered UI)"
    }
}

# Quick content sanity from the scenario names that were actually run:
$hasInitial = @($results | Where-Object { $_.name -eq "smoke-01-initial" }).Count -gt 0
$hasDone = @($results | Where-Object { $_.name -eq "smoke-03-done-known" }).Count -gt 0
if ($hasInitial -and $hasDone) {
    $a = @($results | Where-Object { $_.name -eq "smoke-01-initial" })[0]
    $b = @($results | Where-Object { $_.name -eq "smoke-03-done-known" })[0]
    Check ($a.sha256 -ne $b.sha256) "initial vs completed-known screenshots differ"
}

if (-not $JsonPath) { $JsonPath = Join-Path $OutDir "ui-smoke-results.json" }
$json = [ordered]@{
    appDir = $AppDir
    exe = $exe
    date = (Get-Date).ToString("yyyy-MM-dd HH:mm:ss")
    filter = $Filter
    skipSlow = [bool]$SkipSlow
    scenarioCount = $results.Count
    results = $results
} | ConvertTo-Json -Depth 6
[System.IO.File]::WriteAllText($JsonPath, $json, [System.Text.UTF8Encoding]::new($false))
Write-Host "[INFO] JSON summary written to $JsonPath"

if ($script:failures -eq 0) {
    Write-Host "`nUI SMOKE PASSED ($($script:checks) checks, $($results.Count) scenarios)" -ForegroundColor Green
    exit 0
}
Write-Host "`n$($script:failures) UI smoke check(s) FAILED ($($script:checks) checks)" -ForegroundColor Red
exit 1
