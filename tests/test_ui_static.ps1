#requires -Version 5.1
<#
.SYNOPSIS
    Static review checks for the WitchFinder v0.3.2 QML UI <-> QmlBridge boundary.

.DESCRIPTION
    Complements tests/test_ui_smoke.ps1 (runtime screenshots) with cheap,
    deterministic static checks:
      * every `backend.<name>` reference in QML is a Q_PROPERTY / Q_INVOKABLE /
        signal declared on QmlBridge in src/ui/qml_bridge.h;
      * every `function onXxx(...)` inside a `Connections { target: backend }`
        block maps to a declared QmlBridge signal;
      * network is limited to the two fixed GitHub URLs (releases/latest API and
        releases page); QML has no XMLHttpRequest/fetch/WebSocket; the only QML
        update trigger is an explicit button click (plus the main.cpp QA env
        hook), so startup is offline;
      * v0.5.13: the standalone seed-list/batch page is removed (no SeedsPage,
        no 种子列表 nav entry; only 搜索 / 设置 remain and legacy PAGE=2 clamps);
      * Java results are populated only from SearchJob's SearchOutcome.hits;
        Bedrock rows come from SearchOutcome.coverage.huts (page.covHuts);
        version options come from the registry; the biome map uses biomeGrid();
      * copy /tp logic: tpOfRow() uses the bridge-provided hit.tp (built from
        tpCommand()) or the Bedrock /tp x ~ z form; copyRow()/copyAfkCenter()
        call backend.copyText(); copy chips call copyRow(), row clicks only select;
      * the command terminal implements all nine documented commands;
      * all documented WITCHFINDER_* env hooks exist in src/main.cpp;
 * version is 0.3.2 in types.h / CMakeLists / CMake project;
      * v0.3.2 additions: absolute 0.5-8.0 px/block viewScale, local resetView
        at 1.0, focusHits/focusCoverage, world-aligned 48-cell tiles with a
        64-entry LRU cache + legendAll top-8, and no text inside the map frame
        (icons/tooltips/buttons only; legend lives below the map card);
      * v0.3.1 additions: Java exact tier (versionOptions.exact, javaExact,
        javaPrecisionHint, exact labels/log), rectangular MapPanel geometry
        (plotX/Y/W/H, worldToX/Y) with Slimefinder-style absolute zoom limits
        0.5..8.0 px/block (fit-aware, minus disabled at minimum), D slider
        4..12 with explicit tick alignment, and pre-1.20.50 96-block hints.
      * v0.5.14 additions (section 13): 37 sentinels for the APP-01..19 audit
        fixes (central gpuChanged, real DEBUG events, early locale/log hooks,
        no bare-Chinese LogBus, Help/LowY copy, update/biome/follow/welcome,
        radius validation, feedback cap, seed-while-running, GPU probe gate /
        detach, package strict checks), W-01 benchmark expectations, the
        selfcheck bridge-probe stage and the CORE-01..06 regressions.
#>
[CmdletBinding()]
param([string]$RepoRoot = "")

$ErrorActionPreference = "Stop"
Set-StrictMode -Version Latest
if (-not $RepoRoot) { $RepoRoot = (Resolve-Path (Join-Path $PSScriptRoot "..")).Path }

$script:failures = 0
$script:checks = 0
function Pass([string]$message) { Write-Host "[PASS] $message" -ForegroundColor Green }
function Fail([string]$message) { Write-Host "[FAIL] $message" -ForegroundColor Red; $script:failures++ }
function Check([bool]$condition, [string]$message) {
    $script:checks++
    if ($condition) { Pass $message } else { Fail $message }
}

function Read-Text([string]$Path) { return Get-Content -LiteralPath $Path -Raw -Encoding UTF8 }

function Get-BalancedBlocks {
    param([string]$Text, [string]$Pattern)
    $result = New-Object System.Collections.Generic.List[string]
    foreach ($m in [regex]::Matches($Text, $Pattern)) {
        $i = $Text.IndexOf('{', $m.Index)
        if ($i -lt 0) { continue }
        $depth = 0
        $inString = $false
        $escaped = $false
        $end = -1
        for ($j = $i; $j -lt $Text.Length; $j++) {
            $ch = $Text[$j]
            if ($inString) {
                if ($escaped) { $escaped = $false }
                elseif ($ch -eq '\') { $escaped = $true }
                elseif ($ch -eq '"') { $inString = $false }
                continue
            }
            if ($ch -eq '"') { $inString = $true; continue }
            if ($ch -eq '{') { $depth++ }
            elseif ($ch -eq '}') {
                $depth--
                if ($depth -eq 0) { $end = $j; break }
            }
        }
        if ($end -gt $i) { $result.Add($Text.Substring($i, $end - $i + 1)) }
    }
    return $result
}

$qmlDir = Join-Path $RepoRoot "src\ui\qml"
$qmlFiles = @(Get-ChildItem -LiteralPath $qmlDir -Recurse -Filter "*.qml" -File | Sort-Object FullName)
$qmlText = (@($qmlFiles | ForEach-Object { Read-Text $_.FullName }) -join "`n")
$mainQmlText = Read-Text (Join-Path $qmlDir "Main.qml")
$bridgePath = Join-Path $RepoRoot "src\ui\qml_bridge.cpp"
$headerPath = Join-Path $RepoRoot "src\ui\qml_bridge.h"
$mainPath = Join-Path $RepoRoot "src\main.cpp"
$bridgeText = Read-Text $bridgePath
$headerText = Read-Text $headerPath
$mainText = Read-Text $mainPath

Write-Host "== WitchFinder v0.3.2 UI static checks =="
Write-Host "[INFO] QML files=$($qmlFiles.Count)"

# 1. backend.* references vs QmlBridge declarations -------------------------
$backendRefs = @([regex]::Matches($qmlText, 'backend\.([A-Za-z_][A-Za-z0-9_]*)') |
        ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$propNames = @([regex]::Matches($headerText, 'Q_PROPERTY\(\s*[A-Za-z0-9_:<>]+\s+(\w+)\s+READ') |
        ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$invokableNames = @([regex]::Matches($headerText, 'Q_INVOKABLE\s+[A-Za-z0-9_:<>]+\s+(\w+)\s*\(') |
        ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$signalsBlock = [regex]::Match($headerText, '(?s)signals:\s*(.*?)\bprivate:').Groups[1].Value
$signalNames = @([regex]::Matches($signalsBlock, 'void\s+(\w+)\s*\(') |
        ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$declared = @($propNames + $invokableNames + $signalNames | Sort-Object -Unique)
$unknownRefs = @($backendRefs | Where-Object { $_ -notin $declared })
Check ($backendRefs.Count -ge 40) "QML references $($backendRefs.Count) distinct backend.* members"
Check ($unknownRefs.Count -eq 0) ("all backend.<name> references exist on QmlBridge (properties=$($propNames.Count), invokables=$($invokableNames.Count), signals=$($signalNames.Count))" + $(if ($unknownRefs.Count -gt 0) { "; unknown: " + ($unknownRefs -join ", ") } else { "" }))

# 2. Connections { target: backend } signal handlers ------------------------
$connBlocks = @(Get-BalancedBlocks -Text $qmlText -Pattern 'Connections\s*\{' | Where-Object { $_ -match 'target:\s*backend' })
$handlers = New-Object System.Collections.Generic.List[string]
foreach ($b in $connBlocks) {
    foreach ($hm in [regex]::Matches($b, 'function\s+on([A-Z][A-Za-z0-9_]*)\s*\(')) {
        $h = $hm.Groups[1].Value
        $handlers.Add($h.Substring(0, 1).ToLower() + $h.Substring(1))
    }
}
$unknownHandlers = @($handlers | Sort-Object -Unique | Where-Object { $_ -notin $signalNames })
Check ($connBlocks.Count -ge 2) "$($connBlocks.Count) QML Connections blocks target backend"
Check ($handlers.Count -ge 4) "$($handlers.Count) backend signal handlers found in Connections blocks"
Check ($unknownHandlers.Count -eq 0) ("all backend Connections handlers map to declared signals" + $(if ($unknownHandlers.Count -gt 0) { "; unknown: " + ($unknownHandlers -join ", ") } else { "" }))

# 3. Network is GitHub-only and only triggered by an explicit action ---------
$urls = @([regex]::Matches($bridgeText, 'https?://[^"\s]+') | ForEach-Object { $_.Value } | Sort-Object -Unique)
$expectedUrls = @(
    "https://api.github.com/repos/PillerBean/WitchFinder/releases/latest",
    "https://github.com/PillerBean/WitchFinder/releases"
)
$urlsOk = ($urls.Count -eq 2) -and (@($urls | Where-Object { $_ -notin $expectedUrls }).Count -eq 0)
Check $urlsOk "QmlBridge contains exactly the two fixed GitHub URLs: api releases/latest + releases page"
$qmlNet = @([regex]::Matches($qmlText, 'XMLHttpRequest|WebSocket|fetch\s*\('))
Check ($qmlNet.Count -eq 0) "QML has no XMLHttpRequest / fetch / WebSocket network calls"
$updateCalls = @(Get-ChildItem -LiteralPath $qmlDir -Recurse -Filter "*.qml" -File | ForEach-Object {
        $file = $_
        Select-String -LiteralPath $file.FullName -Pattern 'checkForUpdates' -Encoding UTF8 | ForEach-Object {
            [pscustomobject]@{ File = $file.Name; Line = $_.Line.Trim(); LineNo = $_.LineNumber }
        }
    })
$badUpdateCalls = @($updateCalls | Where-Object { $_.Line -notmatch 'onPrimaryClicked|onClicked' })
Check ($updateCalls.Count -ge 1 -and $badUpdateCalls.Count -eq 0) "update check is triggered only from an explicit update button click in QML ($($updateCalls.Count) call site(s))"
if ($badUpdateCalls.Count -gt 0) { Write-Host "[INFO] non-click update trigger: $($badUpdateCalls | ForEach-Object { $_.File + ':' + $_.LineNo + ' ' + $_.Line } | Out-String)" }
Check ($bridgeText -match 'scheme\(\)\s*==\s*QStringLiteral\("https"\)\s*\|\|\s*u\.scheme\(\)\s*==\s*QStringLiteral\("http"\)') "openUrl() restricts links to http/https URLs"
Check ($bridgeText -match 'status\s*==\s*404[\s\S]{0,120}noRelease') "HTTP 404 (no GitHub Release) maps to updateState = noRelease"
Check ($bridgeText -match 'api\.github\.com/repos/PillerBean/WitchFinder/releases/latest') "update check uses the GitHub Releases latest API"

# 4. Placeholder features are explicitly marked and do not fake data --------
$kwPlanned = '\u89c4\u5212\u4e2d'      # planned
$kwPreview = '\u9884\u89c8'             # preview
$kwNotWired = '\u5c1a\u672a\u63a5\u5165' # not wired yet
$kwNotConnected = '\u672a\u63a5\u5165'   # not connected
$markerCount = 0
foreach ($kw in @($kwPlanned, $kwPreview, $kwNotWired, $kwNotConnected)) {
    $markerCount += ([regex]::Matches($qmlText, $kw)).Count
}
Check ($markerCount -ge 4) "remaining placeholder/preview markers appear $markerCount times across QML (preview / planned / not wired; SeedsPage removed in v0.5.13)"
$searchText = Read-Text (Join-Path $qmlDir "pages\SearchPage.qml")
$settingsText = Read-Text (Join-Path $qmlDir "pages\SettingsPage.qml")
$moreText = Read-Text (Join-Path $qmlDir "components\MoreOptionsOverlay.qml")
$helpText = Read-Text (Join-Path $qmlDir "components\HelpOverlay.qml")
$lowYText = Read-Text (Join-Path $qmlDir "components\LowYConditionOverlay.qml")
$activityText = Read-Text (Join-Path $qmlDir "components\ActivityDock.qml")
$aboutText = Read-Text (Join-Path $qmlDir "components\AboutOverlay.qml")
$fieldText = Read-Text (Join-Path $qmlDir "components\Field.qml")
$mapText = Read-Text (Join-Path $qmlDir "components\MapPanel.qml")
$mechanicsText = Read-Text (Join-Path $RepoRoot "src\core\search\bedrock_mechanics.cpp")
$mechanicsHText = Read-Text (Join-Path $RepoRoot "src\core\search\bedrock_mechanics.h")
$engineText = Read-Text (Join-Path $RepoRoot "src\core\search\search_engine.cpp")
$openclText = Read-Text (Join-Path $RepoRoot "src\core\gpu\java263_opencl.cpp")
$openclKernelText = Read-Text (Join-Path $RepoRoot "src\core\gpu\java263_opencl_kernel.hpp")
$densityKernelText = Read-Text (Join-Path $RepoRoot "src\core\gpu\java263_density_kernel.hpp")
$noise263Text = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\noise263.c")
$density263Text = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\density263.c")
$java263SearchText = Read-Text (Join-Path $RepoRoot "src\core\search\java263_search.cpp")
$cmakeText = Read-Text (Join-Path $RepoRoot "CMakeLists.txt")
$biomeHeaderText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\biome_map.h")
Check ($searchText -notmatch '规划中|验证候选|验证入口|真实生成|openValidate|ValidateCandidate|验证（规划中）' -and $searchText -match 'text: qsTranslate\("WitchFinder", "精度"\)' -and $searchText -notmatch '农场规划|农场评分|低 Y 查找|gpuUnsupportedMode|exhaustiveAck|exhaustiveTooLarge') "SearchPage has no planning/validation entry; result column is 精度 and Java farm/refusal gates stay gone"
Check ($moreText -match 'backend\.threadSetting' -and $moreText -match 'backend\.autoThreadCount' -and $moreText -match 'AppComboBox' -and $moreText -match '\u641c\u7d22\u7ebf\u7a0b' -and $moreText -match '\u53ef\u8c03' -and $moreText -notmatch 'Repeater|backend\.versionLabel|backend\.isBedrock|backend\.javaExact|backend\.threadCount \+' -and $moreText -notmatch '\u6e38\u620f\u7248\u672c|\u4e16\u754c\u7c7b\u578b|\u7cbe\u5ea6\u6a21\u5f0f') "MoreOptionsOverlay is a real hidden-parameter editor: only search threads; no read-only duplicate rows"
# v0.5.10: the generation-validation placeholder is cancelled and removed.
Check (-not (Test-Path (Join-Path $qmlDir "components\ValidateCandidateOverlay.qml"))) "ValidateCandidateOverlay.qml is removed"
Check ($qmlText -notmatch 'ValidateCandidate|openValidate|openOverlay\("validate"\)|验证候选|验证入口|未验证（规划中）|开始验证' -and $searchText -notmatch '验证入口|真实生成：未验证|选择一行以查看候选详情与验证') "no validation candidate entry/overlay/hook remains in QML"
Check ($helpText -match '不做真实生成验证' -and $helpText -notmatch '验证候选|验证入口|真实生成验证（官方 oracle）仍规划中|真实生成验证（官方 oracle）：规划中' -and $lowYText -match '不做真实生成验证' -and $lowYText -notmatch '真实生成验证（官方 oracle）仍规划中|真实生成验证（官方 oracle）：规划中|真实生成验证、可建农场|验证」列') "Help and LowY notes state no real-generation validation and carry no planned validation copy"
# v0.5.11: real feedback ring + opt-in diagnostic log (no placeholder tabs).
Check ($activityText -match 'backend\.feedbackEntries' -and $activityText -match 'backend\.feedbackWarningCount' -and $activityText -match 'backend\.feedbackErrorCount' -and $activityText -match 'backend\.clearFeedback\(\)' -and $activityText -match 'backend\.copyText\(backend\.feedbackLog\)' -and $activityText -match 'backend\.logEnabled' -and $activityText -match 'backend\.logMode' -and $activityText -match 'backend\.logFilter' -and $activityText -match 'backend\.logText' -and $activityText -match 'backend\.clearLog\(\)' -and $activityText -match 'backend\.openLogFolder\(\)' -and $activityText -match 'backend\.logFile' -and $activityText -notmatch '规划中|占位|日志未启用|设置 → 日志') "activity dock uses real feedback/log state, badge and log controls; no placeholder copy remains"
Check ($bridgeText -match 'void QmlBridge::addFeedback' -and $bridgeText -match 'feedbackEntries_\.append' -and $bridgeText -match 'feedbackWarningCount_' -and $bridgeText -match 'void QmlBridge::setLogEnabled' -and $bridgeText -match 'void QmlBridge::refreshLog' -and $bridgeText -match 'LogBus::snapshot' -and $bridgeText -match 'LogBus::revision' -and $bridgeText -match 'LogBus::info' -and $bridgeText -match 'LogBus::error' -and $cmakeText -match 'src/app/log_bus\.cpp' -and (Test-Path (Join-Path $RepoRoot "src\app\log_bus.h"))) "feedback ring and LogBus-backed log are real and wired into QmlBridge/CMake"
Check ($bridgeText -match 'addFeedback\(0, msg\)' -and $bridgeText -match 'addFeedback\(1, note\)' -and $bridgeText -match 'addFeedback\(2, I18n::t\("开始搜索' -and $bridgeText -match 'finishGpuProbe' -and $bridgeText -match 'GPU 检测未通过' -and $bridgeText -match 'startBlockMessage\(block\)') "feedback is fed by real search/GPU/blocked-start events, not static text"
Check ($searchText -match 'readonly property var rangePresets' -and $searchText -match '局部[\s\S]{0,80}10000[\s\S]{0,120}附近[\s\S]{0,80}100000[\s\S]{0,120}较大[\s\S]{0,80}2000000[\s\S]{0,120}全图[\s\S]{0,80}30000000' -and $searchText -match 'visible: !page\.isBedrock[\s\S]{0,500}model: page\.rangePresets[\s\S]{0,4000}onClicked: backend\.radius = modelData\.value' -and $searchText -match 'id: radiusField[\s\S]{0,1800}model: page\.rangePresets') "Java quick-radius pills 局部/附近/较大/全图 = 10000/100000/2000000/30000000 sit under the radius field and are Java-only"
Check ($openclText -match 'constexpr int kChunk = 2048;' -and $openclText -match 'gxCount \* gzCount <= 250000000LL' -and $openclText -match 'chunk = 8192;' -and $openclText -match 'WF_GPU_CHUNK' -and $openclText -match 'UI frame pacing') "GPU chunk is adaptive: 2048 for long ranges (UI frame pacing), 8192 for <=250M-cell short ranges; WF_GPU_CHUNK override kept for QA"
# v0.5.12 algorithm optimizations: CPU erosion gate/corner cache/dynamic bands; GPU probe/batch/global pairs.
Check ($noise263Text -match 'nz263_get_xz_gate_h' -and $noise263Text -match 'const float B = 1\.10f' -and $noise263Text -match 'nz263_xz_layer_terms' -and $density263Text -match 'd263_climate_erosion_gate' -and $density263Text -match 'D263CornerVol' -and $density263Text -match 'corner_vol263') "CPU fast tier has provable erosion partial-sum gate, mirrored-perm/floor micro-opts and per-corner final_chunk cache"
Check ($java263SearchText -match 'WF_CPU_BANDS' -and $java263SearchText -match 'bandFactor = 8' -and $java263SearchText -match 'nextBand\.fetch_add' -and $java263SearchText -match 'std::sort\(result\.hits') "CPU exact search uses dynamic worker*8 band scheduling with deterministic final sort (WF_CPU_BANDS override)"
Check ($openclText -match 'kBaseheightBatch = 32768' -and $openclText -match 'pairCapI' -and $openclText -match 'totalEnt > pairCap' -and $openclKernelText -match 'ce2 <= passThr' -and $openclKernelText -match 'if \(pos < pairCap\)' -and $densityKernelText -match 'dg_final_probe_pass' -and $densityKernelText -match 'outPass\[i\] = \(uchar\)dg_final_probe_pass') "GPU has stronger free probe, 32768 baseheight batch and capped global entrance-pair buffer with overflow guard"
# v0.5.9 settings redesign: 3 categories / 4 real cards; no status lists,
# placeholders, fake switches or workbench writes.  Reset = app-level only.
Check (($settingsText -match 'readonly property var categoryDefs') -and ($settingsText -match '"通用"') -and ($settingsText -match '"搜索与 GPU"') -and ($settingsText -match '"高级"') -and ($settingsText -notmatch '设置分类[\s\S]{0,600}"日志"')) "SettingsPage has exactly the 3-category rail (通用 / 搜索与 GPU / 高级), no 日志 category"
Check (([regex]::Matches($settingsText, 'AppCard\s*\{')).Count -eq 4 -and ($settingsText -match 'title: qsTranslate\("WitchFinder", "外观与语言"\)') -and ($settingsText -match 'title: qsTranslate\("WitchFinder", "GPU 加速"\)') -and ($settingsText -match 'title: qsTranslate\("WitchFinder", "搜索线程与工作台"\)') -and ($settingsText -match 'title: qsTranslate\("WitchFinder", "恢复默认设置"\)')) "SettingsPage has exactly 4 real cards (appearance & language, GPU, search threads/workbench, restore defaults)"
Check ($settingsText -notmatch '当前搜索设置|关于本版本|日志与反馈|启用日志|日志目录|反馈面板|更新与版本|更新通道|GitHub-only|结果说明|默认线程数|世界类型|精度模式|最大结果数|规划中|尚未开放|预览|AppSwitch\s*\{\s*checked:\s*false\s*;\s*enabled:\s*false') "SettingsPage no longer renders the old status cards, planned placeholders, capability pills or fake disabled switch"
$settingsWrites = @("platform", "versionId", "seed", "centerX", "centerZ", "radius", "lowYMin", "lowYMax", "maxResults", "javaSearchMode", "bedrockSimDistance", "mode", "threadSetting")
$badSettingsWrites = @($settingsWrites | Where-Object { $settingsText -match ('backend\.' + $_ + '\s*=(?!=)') })
Check ($badSettingsWrites.Count -eq 0) ("SettingsPage never writes workbench parameters or threadSetting (" + ($badSettingsWrites -join ", ") + ")")
Check ($settingsText -match 'backend\.dark' -and $settingsText -match 'backend\.setLocale\(' -and $settingsText -match 'backend\.gpuEnabled' -and $settingsText -match 'backend\.gpuToggleEnabled' -and $settingsText -match 'backend\.gpuProbeError' -and $settingsText -match 'backend\.gpuChecked' -and $settingsText -match 'backend\.gpuProbing' -and $settingsText -match 'backend\.threadCount' -and $settingsText -match 'backend\.hardwareThreads' -and $settingsText -match 'backend\.threadSetting') "SettingsPage binds only real state: theme, locale, GPU detection state, thread summary"
Check ($settingsText -match 'resetBlocked:\s*backend\.running \|\| backend\.cancelling \|\| backend\.gpuProbing' -and $settingsText -match 'enabled:\s*!page\.resetBlocked' -and $settingsText -match 'backend\.resetPreferences\(\)' -and $settingsText -match 'if \(page\.resetBlocked\) return') "restore-defaults button is disabled for running/cancelling/GPU probing, guards the call and uses backend.resetPreferences()"
Check ($settingsText -match 'openOverlay\("gpu"\)' -and $settingsText -match 'openOverlay\("more"\)' -and $settingsText -match 'switchPage\(0\)' -and $qmlText -match 'name === "gpu"[\s\S]{0,300}name === "more"' -and $settingsText -notmatch 'gpuDeviceName|gpuArchitecture|resourceText') "settings navigation opens GpuOverlay and MoreOptions/workbench without copying GPU device/resource lists"
Check ($settingsText -match 'initialSettingsCategory' -and $mainText -match 'initialSettingsCategory' -and $mainText -match 'WITCHFINDER_SETTINGS_CATEGORY') "settings category snapshot hook (WITCHFINDER_SETTINGS_CATEGORY) is wired through main.cpp and SettingsPage"
$resetMatch = [regex]::Match($bridgeText, 'bool QmlBridge::resetPreferences\(\) \{[\s\S]*?\n\}')
$resetBody = $resetMatch.Value
Check ($headerText -match 'Q_INVOKABLE bool resetPreferences\(\);' -and $resetBody.Length -gt 100) "QmlBridge::resetPreferences is Q_INVOKABLE and returns bool"
Check ($resetBody -match 'if \(running_ \|\| cancelling_ \|\| gpuProbing_\) return false;' -and $resetBody -match 'setDark\(false\)' -and $resetBody -match 'I18n::instance\(\)\.load\(sys\)' -and $resetBody -match 'ui/language' -and $resetBody -match 'threadSetting_ = 0' -and $resetBody -match 'search/threadSetting' -and $resetBody -match 'if \(platform_ == 0\)' -and $resetBody -match 'gpuEnabled_ = true;' -and $resetBody -match 'startGpuDetection\(\)' -and $resetBody -match 'return languageOk;') "resetPreferences applies only theme/language/threads (+ Java GPU re-detect) and returns language success"
Check ($resetBody -notmatch 'resetSession|persistScope|setGpuEnabled|setLocale\(' -and $resetBody -notmatch 'platform_\s*=(?!=)|versionId_|centerX_|centerZ_|radius_|lowYMin_|lowYMax_|maxResults_|javaSearchMode_|bedrockSimDistance_|mode_\s*=' -and $resetBody -match 'if \(platform_ == 0\)') "resetPreferences does not reset workbench/result state and skips the GPU preference on Bedrock"
Check ([regex]::IsMatch($aboutText, $kwPreview)) "AboutOverlay states v0.2 is a preview"
# v0.5.13: the standalone seed-list page is removed permanently (not a placeholder).
Check (-not (Test-Path (Join-Path $qmlDir "pages\SeedsPage.qml")) -and $qmlText -notmatch 'SeedsPage|seedsComp' -and $mainQmlText -notmatch '种子列表|批量筛选|SeedsPage|seedsComp' -and $searchText -notmatch '种子列表|批量筛选' -and $settingsText -notmatch '种子列表|批量筛选' -and (Get-ChildItem (Join-Path $qmlDir "pages") -Filter *.qml | Measure-Object).Count -eq 2) "standalone seed-list/batch page is deleted; pages are SearchPage + SettingsPage only, no 种子列表 / 批量筛选 UI references"
Check ($mainQmlText -match 'Component \{ id: searchComp; SearchPage \{\} \}' -and $mainQmlText -match 'Component \{ id: settingsComp; SettingsPage \{\} \}' -and $mainQmlText -notmatch 'seedsComp' -and $mainQmlText -match 'return \[qsTranslate\("WitchFinder", "搜索"\), qsTranslate\("WitchFinder", "设置"\)\]\[index\]' -and $mainQmlText -match 'Math\.min\(1, index\)' -and $mainQmlText -match 'index === 0 \? searchComp : settingsComp' -and $mainQmlText -match '\{ title: qsTranslate\("WitchFinder", "搜索工作台"\), iconName: "search" \}[\s\S]{0,160}\{ title: qsTranslate\("WitchFinder", "设置"\), iconName: "settings" \}') "Main.qml exposes only 搜索工作台 + 设置 (2 pages); switchPage clamps legacy page 2 to Settings"
Check ($helpText -match '种子列表（批量筛选）已移除，不再开发' -and $helpText -notmatch '种子列表（批量筛选）与范围预设档位') "Help states the seed-list/batch feature is removed and no longer developed"

# 5. Real results only come from SearchOutcome.hits --------------------------
$appendCount = ([regex]::Matches($bridgeText, 'hits_\.append\(')).Count
$clearCount = ([regex]::Matches($bridgeText, 'hits_\.clear\(')).Count
Check ($appendCount -eq 1) "QmlBridge appends to hits_ in exactly one place (pollJob); count=$appendCount"
Check ($clearCount -ge 3) "QmlBridge clears hits_ on reset/start/finish (count=$clearCount)"
Check ($bridgeText -match 'for \(const SearchHit& h : outcome\.hits\)') "QmlBridge converts only outcome.hits from SearchJob into QML rows"
Check ($bridgeText -match 'item\.insert\(QStringLiteral\("approxY"\), h\.approxY\)') "QML row approxY comes from the SearchHit field"
Check ($bridgeText -notmatch '15008') "QmlBridge contains no hard-coded example hit (15008)"
Check (($searchText -match 'return !page\.isBedrock \? backend\.hits : \[\]') -and ($searchText -match 'model:\s*page\.activeHits') -and ($searchText -notmatch 'backend\.mode|农场规划|\u4f4e Y \u67e5\u627e')) "SearchPage Java result list is bound to backend.hits; Java has no result-kind/mode toggle or farm-mode placeholder"
Check (($searchText -match 'readonly property var covHuts: \(page\.isBedrock && page\.coverage && page\.coverage\.huts\) \? page\.coverage\.huts : \[\]') -and ($searchText -match 'model:\s*page\.covHuts')) "SearchPage Bedrock rows derive from backend.coverage.huts (model: page.covHuts)"
Check ($bridgeText -match 'coverageToVariant\(outcome\.coverage\)') "QmlBridge converts only SearchOutcome.coverage into the Bedrock coverage map"
Check ($bridgeText -match 'versionsForPlatform\(' -and $bridgeText -match 'versionOptions') "QmlBridge derives versionOptions from the version registry for the current platform"
Check ($bridgeText -match 'sampleBiomeGrid\(' -and $qmlText -match 'backend\.biomeGrid\(') "biome map only calls QmlBridge::biomeGrid -> sampleBiomeGrid (no hard-coded map data)"
Check ($qmlText -notmatch 'ListElement\s*\{\s*[^}]*approxY') "no hard-coded ListElement result rows in QML"

# 6. COPY /tp logic ----------------------------------------------------------
Check ($searchText -match 'function tpOfRow\(row\)' -and $searchText -match 'if \(row\.tp && row\.tp\.length > 0\) return row\.tp') "SearchPage tpOfRow() prefers the bridge-provided hit.tp (with /tp x y z fallback)"
Check ($searchText -match 'function copyRow\(row\)[\s\S]{0,220}backend\.copyText\(tp\)' -and $searchText -match 'function copyAfkCenter\(\)[\s\S]{0,220}backend\.copyText\(tp\)') "copyRow()/copyAfkCenter() write the /tp command through backend.copyText()"
Check ($searchText -match 'function tpAfk\(\)[\s\S]{0,200}"/tp " \+ c\.centerX \+ " ~ " \+ c\.centerZ') "Bedrock AFK copy uses the coverage center (/tp x ~ z)"
Check ($bridgeText -match 'item\.insert\(QStringLiteral\("tp"\), QString::fromStdString\(tpCommand\(h\)\)\)') "QmlBridge builds hit.tp with tpCommand(h)"
Check (([regex]::Matches($searchText, 'page\.activateRow\(index\)\s*page\.copyRow\(modelData\)')).Count -ge 2) "both Java and Bedrock row copy chips call activateRow(index) then copyRow(modelData)"
Check ($searchText -match 'onClicked: page\.activateRow\(index\)' -and $searchText -match 'function activateRow\(index\)[\s\S]{0,260}page\.selectedIndex = index[\s\S]{0,260}mapPanel\.focusSelection\(\)' -and $searchText -notmatch 'function activateRow\(index\)[\s\S]{0,360}page\.copyRow') "clicking a result row selects it AND auto-jumps the map; copy happens only via explicit copy controls"
Check ($bridgeText -match 'clipboard\(\)\)\s*clipboard->setText\(text\)') "QmlBridge::copyText writes to QGuiApplication::clipboard()"
Check ($searchText -notmatch 'copyText\("') "QML never calls copyText with a hard-coded command"

# 6b. Seed input: Enter/Return only (Lead fix after QA found focus-loss auto-start) ----
Check ($fieldText -match 'onAccepted:\s*root\.editingFinished\(\)') "Field.qml emits its editingFinished signal from TextInput.onAccepted (Enter/Return only)"
Check ($fieldText -notmatch 'onEditingFinished\s*:') "Field.qml no longer uses TextInput.onEditingFinished (focus loss must not start a search)"
Check ($searchText -match 'onEditingFinished:\s*if \(backend\.canStart\) backend\.start\(\)') "SearchPage seed field starts the search from the Field Enter signal"

# 7. Command terminal commands ----------------------------------------------
$terminalCommands = @("help", "status", "version", "seed", "start", "cancel", "clear", "theme", "language")
$missingCmds = @($terminalCommands | Where-Object { $bridgeText -notmatch ('cmd == QStringLiteral\("' + [regex]::Escape($_) + '"\)') })
Check ($missingCmds.Count -eq 0) ("runCommand() implements all 9 documented commands (missing: " + ($missingCmds -join ", ") + ")")
Check ($bridgeText -match 'QStringLiteral\("__CLEAR__"\)' -and $bridgeText -match 'terminalBuffer_\.clear\(\)') "runCommand(clear) clears results + terminal buffer"

# 8. Env hooks documented for QA must exist in main.cpp ---------------------
$hooks = @("WITCHFINDER_SEED", "WITCHFINDER_AUTOSTART", "WITCHFINDER_SHOT", "WITCHFINDER_SHOT_DELAY",
    "WITCHFINDER_PAGE", "WITCHFINDER_OVERLAY", "WITCHFINDER_DARK", "WITCHFINDER_LOCALE",
    "WITCHFINDER_JAVA_MODE", "WITCHFINDER_PLATFORM", "WITCHFINDER_ACTIVITY", "WITCHFINDER_ACTIVITY_TAB",
    "WITCHFINDER_SETTINGS_CATEGORY",
    "WITCHFINDER_CHECK_UPDATES", "WITCHFINDER_WIDTH", "WITCHFINDER_HEIGHT",
    "WITCHFINDER_LOCALE_AFTER", "WITCHFINDER_LOCALE_AFTER_MS",
    "WITCHFINDER_VERSION", "WITCHFINDER_CENTER_X", "WITCHFINDER_CENTER_Z",
    "WITCHFINDER_RADIUS", "WITCHFINDER_SIM_DISTANCE", "WITCHFINDER_RESET_SETTINGS",
    "WITCHFINDER_FRAME_LOG", "WITCHFINDER_LOG", "WITCHFINDER_LOG_MODE", "WITCHFINDER_WORLD_TYPE")
$missingHooks = @($hooks | Where-Object { $mainText -notmatch [regex]::Escape($_) })
Check ($missingHooks.Count -eq 0) ("main.cpp implements all $($hooks.Count) WITCHFINDER_* QA env hooks (missing: " + ($missingHooks -join ", ") + ")")
Check ($mainText -match 'WITCHFINDER_RESET_SETTINGS[\s\S]{0,300}settings\.clear\(\)') "WITCHFINDER_RESET_SETTINGS clears QSettings before the bridge is constructed"
Check ([regex]::IsMatch($mainText, 'connect\(\s*&bridge,\s*&(?:witchfinder::)?QmlBridge::localeChanged,\s*&engine,\s*&QQmlEngine::retranslate\s*\)', [System.Text.RegularExpressions.RegexOptions]::Singleline)) "main.cpp retranslates QML on runtime locale change (QQmlEngine::retranslate)"
Check ($mainText -match 'engine\.loadFromModule\(QStringLiteral\("WitchFinder"\),\s*QStringLiteral\("Main"\)\)') "main.cpp loads the compiled WitchFinder/Main QML module"

# 9. Version / branding ------------------------------------------------------
$typesText = Read-Text (Join-Path $RepoRoot "src\core\model\types.h")
$cmakeText = Read-Text (Join-Path $RepoRoot "CMakeLists.txt")
Check ($typesText -match 'kAppVersion\s*=\s*"0\.5\.15"') "kAppVersion is 0.5.15"
Check ($cmakeText -match 'project\(WitchFinder VERSION 0\.5\.15') "CMake project is WitchFinder 0.5.15"
Check ($cmakeText -match 'WITCHFINDER_BUILD_GUI' -and $cmakeText -match 'WITCHFINDER_BUILD_TESTS') "CMake uses WITCHFINDER_BUILD_GUI / WITCHFINDER_BUILD_TESTS options"


# 10. v0.3.1: Java exact tier + map/zoom/D + Bedrock 96 hints ---------------
Check ($headerText -match 'Q_PROPERTY\(bool javaExact READ javaExact') "QmlBridge declares javaExact (v0.3.1 Java exact precision tier)"
Check ($headerText -match 'Q_PROPERTY\(QString javaPrecisionHint READ javaPrecisionHint') "QmlBridge declares javaPrecisionHint"
Check ($bridgeText -match 'platform_ == 0 && javaNativeExactSupported\(v->id\)') "versionOptions[].exact is derived from javaNativeExactSupported() on the Java platform (all 11 groups native)"
Check ($bridgeText -match 'javaNativeExactSupported\(versionId_\)[\s\S]{0,260}\u5f53\u524d\u7248\u672c %1 \u6682\u65e0\u539f\u751f\u7cbe\u786e\u5f15\u64ce') "javaPrecisionHint distinguishes exact vs future fallback groups (native exact copy)"
Check ($bridgeText -match '\u7cbe\u786e\u6863\uff1aWitchFinder \u539f\u751f\u7cbe\u786e\u5f15\u64ce' -and $bridgeText -match '1\.18\u20131\.18\.2' -and $bridgeText -match '1\.20\u20131\.20\.6' -and $bridgeText -match '1\.21\u20131\.21\.3' -and $bridgeText -match '26\.4') "exact-tier hint names the native engine and lists all 11 groups (incl. 1.18-1.20.6)"
Check ($bridgeText -match '\u539f\u751f\u7cbe\u786e\u6863 \u00b7 \u7cbe\u786e Y \u2264') "Java exact search log says native exact tier / exact Y"
Check (($searchText -match 'page\.currentVersionOption\.exact === true') -and ($qmlText -match '\u539f\u751f\u7cbe\u786e\u6863') -and ($qmlText -match '\u7cbe\u786e Y')) "SearchPage consumes versionOptions.exact and renders native-exact copy (long precision hint removed in v0.5.6 UI simplification)"
Check ($searchText -match '\u6ca1\u6709\u627e\u5230\u7cbe\u786e Y \u2264 %1 \u7684\u5019\u9009') "exact-tier empty state uses exact-Y copy (not estimated-Y)"
Check ($searchText -match 'backend\.lowYMin' -and $searchText -match 'backend\.maxResults' -and $searchText -match 'backend\.javaSearchMode') "SearchPage exposes Y-min, max-results and Java two-tier controls"
Check ($searchText -match 'backend\.exhaustiveEtaSeconds' -and $searchText -match '\u4ec5\u63d0\u9192\u3001\u4e0d\u963b\u6b62\u5f00\u59cb' -and $searchText -match '\u5df2\u5f00\u542f\u7684 GPU \u4e5f\u4e0d\u4f1a\u53c2\u4e0e' -and $searchText -notmatch 'exhaustiveAck|exhaustiveNeedsAck|exhaustiveTooLarge|gpuUnsupportedMode|\u6211\u5df2\u77e5\u6653\u9884\u8ba1\u8017\u65f6|\u5b8c\u5168\u7a77\u4e3e\u6863\u8303\u56f4\u8fc7\u5927') "full exhaustive tier only warns (ETA + CPU-only + GPU not participating); no ack/too-large refusal or GPU-mode block"
Check ($bridgeText -match 'exhaustiveEtaSeconds\(\) const' -and $bridgeText -notmatch 'exhaustiveTooLarge|exhaustiveAckRequired|gpuUnsupportedMode' -and $bridgeText -match 'if \(gpuActive\(\) && ymax > 0 && regionCount\(\) > genericRegionCap\)') "QmlBridge keeps ETA warning but removes exhaustive ack/too-large and GPU-mode refusal gates"
Check (($searchText.IndexOf('// ---------- 2. Java 搜索档 ----------') -ge 0) -and ($searchText.IndexOf('// ---------- 2. Java 搜索档 ----------') -lt $searchText.IndexOf('// ---------- 3. 搜索范围 ----------'))) "search tier card is now above the search range card"
Check ($searchText -match 'backend\.lowYMax' -and $headerText -match 'Q_PROPERTY\(QString lowYMax READ lowYMax WRITE setLowYMax NOTIFY rangeChanged\)' -and $headerText -match 'Q_PROPERTY\(int threshold READ threshold NOTIFY rangeChanged\)') "Y upper bound is editable and threshold updates dynamically"
Check ($typesText -match 'int maxResults = 10;' -and $bridgeText -match 'QStringLiteral\("search/maxResults"\), QStringLiteral\("10"\)' -and $searchText -match 'placeholder: "10"') "default max results is 10 (core, saved-setting default and UI placeholder)"
Check ($typesText -match 'constexpr int kWorldBorder = 30000000;' -and $searchText -notmatch '29,999,984' -and $searchText -match '\u00b130,000,000') "range input cap is 30,000,000 (not 29,999,984) in core and UI copy"
Check ($searchText -match 'rowMouse\.containsMouse \? Theme\.surface2 : Theme\.surface' -and $searchText -match 'brMouse\.containsMouse \? Theme\.surface2 : Theme\.surface') "result-row hover ColorAnimation starts from the card surface colour (no transparent flash)"
Check ($searchText -match 'id: actionBar' -and $searchText -match 'backend\.running && actionMouse\.containsMouse && !backend\.cancelling \? 1 : 0' -and $searchText -match 'text: qsTranslate\("WitchFinder", "\u6b63\u5728\u53d6\u6d88\u4e2d\u2026"\)' -and $searchText -match 'onClicked: \{\s*if \(backend\.running\)') "unified SlimeFinder-style action bar: idle start/progress/hover-cancel/cancelling in one button"
Check ($searchText -match 'progressFrac: Math\.max\(0, Math\.min\(1, backend\.progress\)\)' -and $searchText -match 'text: \(actionBar\.progressFrac \* 100\)\.toFixed\(2\) \+ "%"' -and $searchText -match 'id: progressCanvas' -and $searchText -match 'id: sheenTimer[\s\S]{0,120}interval: 33' -and $searchText -match '1350' -and $searchText -match 'ctx\.clip\(\)' -and $searchText -match 'createLinearGradient\(sheenX, 0, sheenX \+ sw, 0\)' -and $searchText -match 'width \* 0\.70') "search button keeps REAL determinate progress (GPU included) with full-width 30 fps sheen clipped to the fill edge (no indeterminate copy)"
Check ($searchText -match 'Two clips: \(1\) the COMPLETE rounded button shape' -and $searchText -match 'ctx\.moveTo\(r, 0\); ctx\.lineTo\(width - r, 0\)' -and $searchText -match 'ctx\.quadraticCurveTo\(0, 0, r, 0\)[\s\S]{0,280}ctx\.clip\(\)[\s\S]{0,140}ctx\.rect\(0, 0, w, height\)[\s\S]{0,80}ctx\.clip\(\)' -and $searchText -notmatch 'if \(w <= 2 \* r\)|else if \(frac >= 0\.9995\)') "progress fill uses a double clip (complete rounded button shape + flat progress rect): never paints outside rounded corners, even at 0.27%"
Check ($searchText -match 'id: cancelSheen' -and $searchText -match 'id: cancellingSheen' -and $searchText -match 'duration: 2000' -and $searchText -match 'duration: 1600') "hover-cancel and cancelling layers get the sweeps from the reference proposal"
Check ($searchText -match 'readonly property bool emptyResult: backend\.phase === "completed"' -and $searchText -match 'page\.rowCount === 0' -and $searchText -match 'backend\.errorKind\.length === 0' -and $searchText -match 'id: emptyGlow' -and $searchText -match 'id: emptyEnterAnim' -and $searchText -match 'id: emptyContentAnim' -and $searchText -match 'name: "warning"' -and $searchText -match '\u6ca1\u6709\u627e\u5230\u7ed3\u679c' -and $searchText -match 'id: emptyFill') "completed zero-row search gets the red severe empty state with glow/pop transition (cancel/failure excluded)"
Check ($searchText -match 'onEmptyResultChanged:[\s\S]{0,500}emptyEnterAnim\.restart\(\)' -and $searchText -match '\u641c\u7d22\u8fdb\u884c\u4e2d \u00b7 \u5df2\u7528 %1') "empty transition is triggered on state entry; running hint shows elapsed time"
$hardwareText = Read-Text (Join-Path $RepoRoot "src\ui\qml\components\HardwareActivityPanel.qml")
Check ($hardwareText -match 'property bool gpuSelfTest: false' -and $hardwareText -match 'readonly property bool fanSpin: \(running && backend\.searchUsesGpu\) \|\| gpuDetecting \|\| gpuSelfTest' -and $hardwareText -match 'onPreviewGpuChanged:[\s\S]{0,500}gpuSelfTest = true' -and $hardwareText -match 'id: gpuSelfTestTimer[\s\S]{0,120}interval: 900' -and $hardwareText -match 'RotationAnimator \{[\s\S]{0,360}duration: \(panel\.running && backend\.searchUsesGpu\) \? 280 : 620' -and $hardwareText -match 'running: panel\.fanSpin' -and $hardwareText -match 'panel\.fanSpin \? 1\.0 : 0\.32') "hardware panel: idle fan is still/faint, GPU search spins via GPU-side RotationAnimator (no 60 fps Canvas repaint), switching to GPU does one short self-test spin"
Check ($hardwareText -match 'property color cpuColor: cpuRunning \? Theme\.amberBright : Theme\.brand500' -and $hardwareText -match 'Behavior on cpuColor \{ ColorAnimation \{ duration: 2200' -and $hardwareText -match 'panel\.heatPhase / 2\.6' -and $hardwareText -match 'panel\.heatPhase \* Math\.PI / 1\.8' -and $hardwareText -match 'panel\.cpuRunning \? \(0\.55 \+ 0\.45' -and $hardwareText -match 'interval: 1000') "hardware panel: CPU warms gold over 2.2 s with three rising/fading heat streams (reference heatRise/coreHeat timing)"
Check ($engineText -match 'config\.platform == Platform::Java' -and $engineText -match 'runJava263ExactSearch\(config, cancelRequested, onProgress\)' -and $engineText -notmatch 'runLowyExactSearch\(config, cancelRequested, onProgress\)' -and $engineText -notmatch 'lowyExactSupported') "runSearch dispatches every Java group to native search (no LowY/cubiomes low-Y search branch)"
Check ($mapText -match 'readonly property real plotX: 0\.0' -and $mapText -match 'readonly property real plotY: 0\.0' -and $mapText -match 'readonly property real plotW: Math\.max\(1, root\.width\)' -and $mapText -match 'readonly property real plotH: Math\.max\(1, root\.height\)' -and $mapText -notmatch 'root\.height - 8') "BUG-002: MapPanel plot fills the panel (plotX=0, plotY=0, plotW=width, plotH=height; no 4px vertical inset)"
Check ($mapText -match 'return root\.plotX \+ root\.plotW / 2 \+ \(wx - root\.curCX\) \* root\.pxPerBlock' -and $mapText -match 'return root\.plotY \+ root\.plotH / 2 \+ \(wz - root\.curCZ\) \* root\.pxPerBlock') "worldToX/worldToY map through the rectangular plot rect and pxPerBlock"
Check (($searchText -match '\u6a21\u62df\u8ddd\u79bb D') -and ($searchText -match 'text: "= " \+ backend\.bedrockSimDistance') -and ($searchText -notmatch '\u8303\u56f4 4\u201312|\u8303\u56f4 4-12')) "D row has one clean simulation-distance label (duplicate D / range 4-12 removed)"
Check ($searchText -match 'id: simSlider[\s\S]{0,500}from: 4[\s\S]{0,120}to: 12[\s\S]{0,120}stepSize: 1') "simulation distance Slider spans 4..12 integer steps"
Check ($searchText -match 'model: \[4, 5, 6, 7, 8, 9, 10, 11, 12\]' -and $searchText -match 'x: page\.simTickX\(modelData\) - implicitWidth / 2') "all nine D ticks (4..12) are placed by simTickX at the slider handle centres"
Check ($mechanicsHText -match 'kPre12050HorizontalRadius = 96' -and $mechanicsHText -match 'bedrockGroupUsesPre12050HorizontalLimit\(int bedrockIndex\)' -and $mechanicsHText -match 'chunkX\*16\+7, chunkZ\*16\+7') "Bedrock mechanics header documents the 96-block pre-1.20.50 limit (NW-centre x/z = floorDiv*16+7)"
Check ($mechanicsText -match 'm\.pre12050HorizontalLimit = pre12050HorizontalLimit && m\.simDistance >= 6' -and $mechanicsText -match 'bedrockIndex >= 7 && bedrockIndex <= 9') "96 flag applies only to groups 7..9 and D>=6; D<=5 / legacy keep prior models"
Check ($bridgeText -match 'chunk \u4e2d\u5fc3\(\+7\) \u8ddd\u73a9\u5bb6 \u226496 \u683c\u9650\u5236\u5df2\u5efa\u6a21' -and $bridgeText -match '1\.20\.50 \u524d D\u22656 \u7684 96 \u683c\u9650\u5236\u672a\u5efa\u6a21' -and $bridgeText -match 'idx >= 7 && idx <= 9 && m\.simDistance >= 6' -and $bridgeText -match 'idx == 10 && m\.simDistance >= 6') "bedrockSpawnHint states 96 modeled for idx 7..9 at D>=6 and still not-modeled for mixed idx 10 group"
Check ($bridgeText -match 'isPre12050Group' -and $bridgeText -match 'resolveBedrockSpawnModel\(' -and $engineText -match 'version->bedrockIndex >= 7 && version->bedrockIndex <= 9' -and $engineText -match 'bedrockSpawnModel\(version->legacySpawn, config\.bedrockSimDistance,') "both QmlBridge (hint/coverage map) and runSearch pass the pre-1.20.50 flag through the same idx 7..9 rule"


# 11. v0.3.2: absolute zoom, local reset/focus, tiled LRU cache, no in-map text -----
Check ($mapText -match 'property real viewScale: 1\.0' -and $mapText -match 'readonly property real minViewScale: 0\.5' -and $mapText -match 'readonly property real maxViewScale: 8\.0' -and $mapText -match 'readonly property real pxPerBlock: root\.viewScale') "MapPanel uses absolute viewScale 1.0 default and px/block limits 0.5..8.0 (pxPerBlock=viewScale)"
Check ($mapText -match 'readonly property real curSpanZ: root\.plotH / Math\.max\(0\.01, root\.viewScale\)' -and $mapText -match 'readonly property real curSpanX: root\.curSpanZ \* root\.aspect') "view span is derived from plotH/viewScale and aspect (no fit range dependency)"
Check ($mapText -notmatch 'atFit|fitSpan|minSpan|fitScale|viewSpan') "old atFit/fitSpan/minSpan/fitScale/viewSpan logic is gone"
Check ($mapText -match 'function resetView\(\)[\s\S]{0,700}root\.viewScale = 1\.0' -and $mapText -match 'function resetView\(\)[\s\S]{0,900}root\.coverage\.centerX' -and $mapText -match 'function resetView\(\)[\s\S]{0,1100}root\.searchCenterX') "resetView sets 1.0 and centres coverage AFK / selected-first hit / search centre"
Check ($mapText -match 'function focusHits\(\)[\s\S]{0,500}root\.viewScale = 1\.0' -and $mapText -match 'function focusHits\(\)[\s\S]{0,500}root\.viewCenterX = h\.x' -and $mapText -match 'function focusCoverage\(\)[\s\S]{0,500}root\.plotH / Math\.max\(outer \* 2 \* 1\.7, 420\)' -and $mapText -match 'function focusCoverage\(\)[\s\S]{0,700}root\.viewCenterX = c\.centerX') "focusHits centres the hit at 1.0; focusCoverage centres AFK at clamp(plotH/(outer*2*1.7),0.5,8)"
Check ($mapText -match 'function zoomBy\(factor\)[\s\S]{0,350}root\.clamp\(cur \* factor, root\.minViewScale, root\.maxViewScale\)' -and $mapText -match 'const step = wheel\.angleDelta\.y > 0 \? 1\.25 : \(1 / 1\.25\)') "zoomBy clamps to 0.5..8.0 and wheel uses 1.25 steps"
Check ($mapText -match 'readonly property bool atMinScale: root\.viewScale <= root\.minViewScale \* 1\.001' -and $mapText -match 'readonly property bool atMaxScale: root\.viewScale >= root\.maxViewScale \* 0\.999' -and $mapText -match 'onClicked: if \(!root\.atMaxScale\) root\.zoomBy\(1\.45\)' -and $mapText -match 'onClicked: if \(!root\.atMinScale\) root\.zoomBy\(1 / 1\.45\)' -and $mapText -match 'opacity: root\.atMaxScale \? 0\.62 : 1\.0' -and $mapText -match 'opacity: root\.atMinScale \? 0\.62 : 1\.0') "plus/minus buttons dim at 0.62 and are no-ops at max/min scale (both guards)"
Check ($mapText -match 'function panByPixels\(dx, dy\)' -and $mapText -notmatch 'if \(!root\.(?:atFit|atMinScale|atMaxScale)\)[^\n]*panByPixels' -and $mapText -match 'if \(dragging\) \{\s*root\.panByPixels\(') "panning is always available (no fit gating)"
Check ($mapText -match 'const limX = root\.worldEdge - hx' -and $mapText -match 'const limZ = root\.worldEdge - hz' -and $mapText -match 'root\.clamp\(root\.curCX, -limX, limX\)' -and $mapText -match 'root\.clamp\(root\.curCZ, -limZ, limZ\)') "view centre is clamped to the world border for both axes"
Check ($mapText -match 'function cellBlocksFor\(scale\)[\s\S]{0,220}const cells = \[1, 2, 4, 8\][\s\S]{0,200}cells\[i\] \* scale >= 3\.5') "cellBlocksFor maps 0.5->8, 1->4, 2->2, 4/8->1 via cells*scale>=3.5"
Check ($mapText -match 'readonly property int tileCells: 48' -and $mapText -match 'const tileBlocks = root\.tileCells \* cell' -and $mapText -match 'const bx0 = tx \* tileBlocks' -and $mapText -match 'const bz0 = tz \* tileBlocks') "tiles are 48 cells and world-aligned (tile origin = tx/tz * tileBlocks)"
Check ($mapText -match 'const prefix = \[root\.seed, root\.platform, root\.versionId, root\.worldType, cell\]\.join\("\|"\)' -and $mapText -match 'const key = prefix \+ "\|" \+ tx \+ "\|" \+ tz') "tile cache key includes seed|platform|version|worldType|cell|tx|tz"
Check ($mapText -match 'while \(root\.tileLru\.length > 64\)' -and $mapText -match 'const old = root\.tileLru\.shift\(\)' -and $mapText -match 'delete root\.tileCache\[old\]' -and $mapText -match 'property var tileLru: \[\]') "tile cache is a bounded LRU with max 64 entries (evicts oldest from tileCache)"
Check ($mapText -match 'property int biomeCacheCount: 0' -and $mapText -match 'property int biomeFetches: 0' -and $mapText -match 'root\.biomeFetches = root\.biomeFetches \+ 1' -and $mapText -match 'root\.biomeCacheHits = root\.biomeCacheHits \+ 1' -and $mapText -match 'root\.biomeCacheCount = Object\.keys\(root\.tileCache\)\.length') "biomeCacheCount/biomeFetches (and hit counter) are maintained; cache hits do not call backend.biomeGrid"
Check ($mapText -match 'onSeedChanged: \{\s*root\.resetBiome\(\)' -and $mapText -match 'onPlatformChanged: \{\s*root\.resetBiome\(\)' -and $mapText -match 'onVersionIdChanged: \{\s*root\.resetBiome\(\)' -and $mapText -match 'onWorldTypeChanged: \{\s*root\.resetBiome\(\)' -and $mapText -match 'function clearBiome\(\)[\s\S]{0,500}root\.tileCache = \(\{\}\)[\s\S]{0,120}root\.tileLru = \[\]') "seed/platform/version/worldType changes clear the tile cache and LRU"
Check ($mapText -match 'id: biomeTimer[\s\S]{0,80}interval: 120' -and $mapText -match 'function scheduleBiome\(\)[\s\S]{0,250}biomeTimer\.restart\(\)' -and $mapText -match 'function noteViewChanged\(\)[\s\S]{0,250}root\.scheduleBiome\(\)') "tile loads are debounced 120 ms and re-scheduled on view changes"
Check ($mapText -match 'for \(let j = 0; j < t\.legendAll\.length; \+\+j\)' -and $mapText -match 'root\.biomeLegend = all\.slice\(0, 8\)' -and $mapText -match 'root\.visibleTiles = ready') "visible tiles aggregate legendAll and keep the top 8 biomes for the legend"
Check ($biomeHeaderText -match 'legendAll' -and $bridgeText -match 'grid\.legendAll' -and $bridgeText -match 'out\.insert\(QStringLiteral\("legendAll"\), legendAll\)') "biome map + bridge expose legendAll alongside the legacy top-8 legend field"
Check ($searchText -match 'mapPanel\.biomeLegend' -and $searchText -match 'id: biomeLegendFlow' -and $searchText -match 'mapCard\.height >= 320') "SearchPage renders the biome legend below the map card from mapPanel.biomeLegend"
Check ($mapText -notmatch 'Text\s*\{' -and $mapText -notmatch 'fillText') "no Text elements and no fillText inside MapPanel (all in-map text removed)"
Check ($mapText -notmatch 'seedRow|noHitPill|infoLine|zoomLabel|\u8bf7\u5148\u586b\u5199\u4e16\u754c\u79cd\u5b50|\u5730\u56fe\u4f1a\u6309\u5f53\u524d\u7248\u672c\u7ed8\u5236|#%1|\u7f29\u653e ') "seed pill, empty-state text, no-hit pill, info pill, zoom readout and #N labels are removed from MapPanel"
Check ($mapText -match 'empty-seed state: icon only' -and $mapText -match 'visible: root\.seed\.length === 0' -and $mapText -match 'name: "map"' -and $mapText -notmatch 'focusMouse|\u805a\u7126\u547d\u4e2d|\u805a\u7126\u8986\u76d6\u65b9\u6848|name: "target"') "map focus/jump button is removed (row clicks auto-jump); empty state keeps only the central map icon"
Check ($searchText -match 'text: qsTranslate\("WitchFinder", "\u5c45\u4e2d"\)' -and $searchText -match 'onClicked: mapPanel\.resetView\(\)' -and $searchText -match '\u91cd\u7f6e\u89c6\u89d2\uff1a\u5c45\u4e2d\u663e\u793a\u547d\u4e2d / \u8986\u76d6\uff1b\u65e0\u7ed3\u679c\u65f6\u56de\u5230\u641c\u7d22\u4e2d\u5fc3') "the fit button is replaced by \u5c45\u4e2d (resetView) with the new reset tooltip"
Check ($mapText -match 'ToolTip\.text: qsTranslate\("WitchFinder", "\u653e\u5927"\)' -and $mapText -match 'ToolTip\.text: qsTranslate\("WitchFinder", "\u7f29\u5c0f"\)' -and $mapText -match 'name: "plus"' -and $mapText -match 'name: "minus"') "zoom +/- icon buttons and their tooltips remain in the map frame"
Check ($searchText -match 'onClicked: mapPanel\.resetView\(\)' -and $searchText -match 'mapPanel\.focusSelection\(\)' -and $mapText -match 'function focusSelection\(\)[\s\S]{0,1000}root\.focusHits\(\)' -and $mapText -match 'function focusSelection\(\)[\s\S]{0,1000}root\.focusCoverage\(\)') "SearchPage wires \u5c45\u4e2d to resetView; result-row activateRow calls mapPanel.focusSelection (hit or covered hut / coverage)"

# 12. GPU policy: on-demand detection, friendly names, only-warn exhaustive ----
$javaSearchText = Read-Text (Join-Path $RepoRoot "src\core\search\java263_search.cpp")
Check ($headerText -match 'Q_PROPERTY\(bool gpuSelectable READ gpuSelectable' -and $headerText -match 'Q_PROPERTY\(bool gpuActive READ gpuActive' -and $headerText -match 'Q_PROPERTY\(QString gpuProbeError READ gpuProbeError' -and $headerText -match 'Q_PROPERTY\(bool gpuChecked READ gpuChecked' -and $headerText -match 'Q_PROPERTY\(bool gpuToggleEnabled READ gpuToggleEnabled' -and $headerText -match 'Q_PROPERTY\(QString gpuArchitecture READ gpuArchitecture' -and $headerText -match 'Q_PROPERTY\(int threadSetting READ threadSetting WRITE setThreadSetting NOTIFY threadSettingChanged\)' -and $headerText -match 'Q_PROPERTY\(int autoThreadCount READ autoThreadCount') "QmlBridge exposes GPU probe/checked/architecture/toggle + thread-setting properties"
Check ($bridgeText -match 'void QmlBridge::startGpuDetection\(\)' -and $bridgeText -match 'gpuChecked_ = false;[\s\S]{0,220}gpuProbeThread_ = std::thread' -and $bridgeText -match 'gpuProbeError_ = available \? QString\(\) : error;' -and $bridgeText -match 'if \(!available\) gpuEnabled_ = false;' -and $bridgeText -match 'gpuChecked_ = true;' -and $bridgeText -match 'if \(gpuEnabled_ && gpuAvailable_\) return;' -and $bridgeText -match 'gpuEnabled_ = true;\s*startGpuDetection\(\);' -and $bridgeText -match 'if \(gpuProbing_ \|\| running_ \|\| cancelling_\) return;') "switching GPU on triggers full async detection; failure reverts gpuEnabled=false + keeps gpuProbeError and stays retryable"
Check ($bridgeText -match 'gpuUnavailable' -and $bridgeText -match 'gpuUnsupportedY' -and $bridgeText -match 'gpuProbing' -and $bridgeText -notmatch 'gpuUnsupportedMode|exhaustiveTooLarge|exhaustiveAckRequired' -and $bridgeText -match 'if \(gpuActive\(\) && ymax > 0 && regionCount\(\) > genericRegionCap\)') "startBlockReason exposes GPU probing/unavailable/unsupported-Y gates; exhaustive and GPU-mode refusal removed"
Check ($bridgeText -notmatch 'searchUsesGpu_ != outcome\.usedGpu' -and $bridgeText -match 'searchUsesGpu_ = config\.gpuAccel && !exhaustiveRun' -and $bridgeText -match 'gpuContractBroken' -and $bridgeText -match 'const bool gpuRun = outcome\.config\.gpuAccel && outcome\.config\.javaSearchMode == 0') "searchUsesGpu is fixed at start; exhaustive retained-GPU is CPU-only and not a GPU contract-run"
Check ($bridgeText -notmatch '\u5df2\u81ea\u52a8\u56de\u9000\u5230 CPU|\u81ea\u52a8\u56de\u9000 CPU' -and $bridgeText -match 'GPU \u641c\u7d22\u5931\u8d25\uff1a\u672c\u6b21\u672a\u56de\u9000\u5230 CPU') "bridge no longer logs automatic CPU fallback; GPU failure is reported explicitly"
Check ($javaSearchText -match 'SearchError::GpuFailure' -and $javaSearchText -match 'SearchError::GpuUnavailable' -and $javaSearchText -notmatch 'if \(!ranGpu\)' -and $javaSearchText -notmatch 'ranGpu = gpuOk') "core GPU path fails with GPU errors and has no CPU fallback branch"
Check ($javaSearchText -match 'pslFilterCandidates' -and $javaSearchText -match 'baseheightColumns' -and $javaSearchText -match 'gateCandidates' -and $javaSearchText -notmatch 'swampHutFootprintCenterPsl|swampHutFootprintCenterBaseY|predictSwampHutWithContext|swampHutFootprintCenterLowYQuick') "GPU search finishes via GPU PSL/baseheight/RTree APIs with no per-candidate CPU finishing"
Check ($javaSearchText -match 'const bool gpuEligible = config\.gpuAccel && config\.javaSearchMode == 0' -and $javaSearchText -match 'if \(gpuEligible && config\.lowYThreshold > 0') "core routes exhaustive to CPU and keeps the GPU Y>0 generic guard only for the fast GPU path"
Check ($qmlText -notmatch '\u81ea\u52a8\u56de\u9000 CPU' -and $qmlText -match 'backend\.gpuActive' -and $qmlText -match 'backend\.gpuToggleEnabled' -and $qmlText -match 'backend\.gpuChecked') "QML uses unified gpuActive/gpuToggleEnabled/gpuChecked and no longer claims automatic CPU fallback"
Check ($searchText -match 'gpuFailed' -and $searchText -match 'gpuUnavailable' -and $searchText -match 'gpuUnsupportedY' -and $searchText -match '\u672a\u56de\u9000\u5230 CPU' -and $searchText -notmatch 'gpuUnsupportedMode|exhaustiveAck|exhaustiveTooLarge') "SearchPage renders explicit GPU failure/blocked-Y copy and never reports a CPU fallback; exhaustive/GPU-mode blocks removed"
Check ($qmlText -match 'backend\.gpuProbing' -and $qmlText -match 'backend\.gpuChecked' -and $qmlText -match 'backend\.gpuArchitecture' -and $qmlText -match 'backend\.gpuToggleEnabled' -and $qmlText -match '\u91cd\u65b0\u68c0\u6d4b' -and $qmlText -match 'GPU \u68c0\u6d4b\u672a\u901a\u8fc7' -and $qmlText -notmatch '\u5f53\u524d\u6863\u4f4d\u4e0d\u652f\u6301 GPU') "GPU overlay/settings/sidebar expose on-demand detecting, failure/retry, available/off, and exhaustive-CPU-only states (no unsupported-mode block)"
Check ($bridgeText -match 'QString windowsAdapterNameFor' -and $bridgeText -match 'QString friendlyGpuName' -and $bridgeText -match 'QString gpuArchitectureLabel' -and $bridgeText -match '4d36e968-e325-11ce-bfc1-08002be10318' -and $bridgeText -match 'gfx1031[\s\S]{0,200}RX 6700/6750' -and $bridgeText -match 'gpuDeviceName_ = available \? name : QString\(\);[\s\S]{0,120}gpuArchitecture_ = available \? architecture : QString\(\);') "GPU friendly name: Windows display-adapter marketing name (registry) → gfx family fallback; architecture code kept as secondary"
Check ($headerText -match 'Q_PROPERTY\(int threadCount READ threadCount NOTIFY threadSettingChanged\)' -and $bridgeText -match 'int QmlBridge::autoThreadCount\(\) const' -and $bridgeText -match 'return std::max\(1, hw - std::min\(2, hw - 1\)\);' -and $bridgeText -match 'c\.threads = threadCount\(\);' -and $bridgeText -match 'search/threadSetting' -and $moreText -match 'backend\.threadSetting = root\.threadModel\[index\]\.value') "thread setting: auto leaves 2 logical cores for the UI; adjustable/persisted threadSetting wired into SearchConfig.threads; MoreOptions drives it"
Check ($bridgeText -match 'resourceThread_ = std::thread\(\[this\]\(\) \{[\s\S]{0,500}monitor_->sample\(\)' -and $bridgeText -match 'resourceBusy_\.exchange\(true\)' -and $bridgeText -match 'applyResourceUsage\(u\.cpuPercent, u\.gpuPercent, u\.ramPercent\)' -and $hardwareText -match 'RotationAnimator \{[\s\S]{0,320}target: fanCanvas' -and $hardwareText -match 'interval: 33' -and $searchText -match 'id: sheenTimer[\s\S]{0,100}interval: 33' -and $hardwareText -match 'panel\.fanSpin \? 1\.0 : 0\.32') "UI smoothness: resource sampling off the UI thread; fan uses GPU RotationAnimator; Canvas sheen/heat throttle to 30 fps; auto CPU threads reserve UI headroom"

# ===========================================================================
# 13. v0.5.14 regression sentinels (APP-01..19, CORE-01..06, W-01, selfcheck)
#     Sources: docs/bug-audit-v0.5.13*.md and _scratch/fix-v0514/{app,core,pack}.md
# ===========================================================================
function Get-CodeBody([string]$text, [string]$pattern) {
    $blocks = @(Get-BalancedBlocks -Text $text -Pattern $pattern)
    if ($blocks.Count -gt 0) { return $blocks[0] }
    return ""
}
$gpuOverlayText = Read-Text (Join-Path $qmlDir "components\GpuOverlay.qml")
$biomePaletteText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\biome_palette.cpp")
$predictorText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\java263_predictor.cpp")
$predictorHeaderText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\java263_predictor.h")
$zoomText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\java263_zoom.c")
$rngText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\rng.c")
$heightHeaderText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\height263.h")
$gateHeaderText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\gate263.h")
$testCoreText = Read-Text (Join-Path $RepoRoot "tests\test_core.cpp")
$javaProbeText = Read-Text (Join-Path $RepoRoot "tests\java263_probe.cpp")
$benchmarkText = Read-Text (Join-Path $RepoRoot "benchmarks\benchmark.ps1")
$packageText = Read-Text (Join-Path $RepoRoot "scripts\package.ps1")
$selfcheckText = Read-Text (Join-Path $RepoRoot "scripts\selfcheck.ps1")
$smokeText = Read-Text (Join-Path $RepoRoot "tests\test_ui_smoke.ps1")

$setPlatformBody = Get-CodeBody $bridgeText 'void QmlBridge::setPlatform\(int value\)'
$setJavaModeBody = Get-CodeBody $bridgeText 'void QmlBridge::setJavaSearchMode\(int value\)'
$setModeBody = Get-CodeBody $bridgeText 'void QmlBridge::setMode\(int value\)'
$resetSessionBody = Get-CodeBody $bridgeText 'void QmlBridge::resetSession\(\)'
$initLoggingBody = Get-CodeBody $bridgeText 'void QmlBridge::initLogging\(\)'
$setLocaleBody = Get-CodeBody $bridgeText 'bool QmlBridge::setLocale\(const QString& locale\)'
$validRadiusBody = Get-CodeBody $bridgeText 'bool validRadiusForPlatform\(const QString& text'
$clearFeedbackBody = Get-CodeBody $bridgeText 'void QmlBridge::clearFeedback\(\)'
$shutdownBody = Get-CodeBody $bridgeText 'bool QmlBridge::shutdown\(\)'
$dtorBody = Get-CodeBody $bridgeText 'QmlBridge::~QmlBridge\(\)'
$rangeIssueBody = Get-CodeBody $searchText 'function rangeIssueText\(\)'
$ensureDeviceBody = Get-CodeBody $openclText 'bool ensureDevice\(std::string\* err\)'
$ensureRuntimeBody = Get-CodeBody $openclText 'bool ensureRuntime\(std::string\* err\)'
$releaseRuntimeBody = Get-CodeBody $openclText 'void releaseRuntimeObjects\(Runtime& rt\)\s*\{'

# --- APP-01: gpuChanged is a central snapshot comparison -------------------
$gpuKeyBody = [regex]::Match($bridgeText, 'QString QmlBridge::gpuNotifyKey\(\) const \{[\s\S]*?\n\}').Value
$emitGpu = @([regex]::Matches($bridgeText, 'emit gpuChanged\(\)'))
Check (($gpuKeyBody.Length -gt 100) -and ($gpuKeyBody -match 'gpuEnabled_') -and ($gpuKeyBody -match 'gpuProbing_') -and ($gpuKeyBody -match 'gpuChecked_') -and ($gpuKeyBody -match 'gpuAvailable_') -and ($gpuKeyBody -match 'gpuSelectable\(\)') -and ($gpuKeyBody -match 'gpuActive\(\)') -and ($gpuKeyBody -match 'searchUsesGpu_') -and ($gpuKeyBody -match 'gpuProbeError_') -and ($gpuKeyBody -match 'gpuDeviceName_') -and ($gpuKeyBody -match 'gpuArchitecture_')) "APP-01: gpuNotifyKey() covers every gpuChanged property (enabled/probing/checked/available/selectable/active/searchUsesGpu/error/device/architecture)"
Check (($emitGpu.Count -eq 2) -and ($bridgeText -match 'void QmlBridge::refreshGpuChanged\(\)[\s\S]{0,1200}if \(key == lastGpuNotifyKey_\) return;[\s\S]{0,700}emit gpuChanged\(\);')) "APP-01: gpuChanged emits only from refreshGpuChanged() (key-compare early return) plus shutdown's direct emit (count=$($emitGpu.Count))"
Check (($setPlatformBody -match 'refreshGpuChanged\(\);') -and ($setJavaModeBody -match 'refreshGpuChanged\(\);') -and ($setModeBody -match 'refreshGpuChanged\(\);') -and ($resetSessionBody -match 'refreshGpuChanged\(\);')) "APP-01: setPlatform / setJavaSearchMode / setMode / resetSession all refresh gpuChanged through the central helper"
Check (($gpuOverlayText -match 'property bool gpuNext: backend\.gpuActive && backend\.platform === 0 &&\s*backend\.javaSearchMode === 0') -and ($hardwareText -match 'property bool previewGpu: backend\.gpuActive && backend\.platform === 0 &&\s*backend\.javaSearchMode === 0')) "APP-01: GpuOverlay.gpuNext and HardwareActivityPanel.previewGpu also depend on backend.platform / javaSearchMode (no stale GPU text before the signal arrives)"

# --- APP-02: real DEBUG events through guarded helpers ----------------------
Check (($bridgeText -match 'void debugLog\(F&& buildMessage\) \{\s*if \(LogBus::mode\(\) != LogMode::Detailed\) return;') -and ($bridgeText -match 'void logSettingChange\(const char\* name[\s\S]{0,240}if \(LogBus::mode\(\) != LogMode::Detailed\) return;')) "APP-02: debugLog()/logSettingChange() early-return before composing anything unless LogMode::Detailed"
$debugSites = @([regex]::Matches($bridgeText, 'debugLog\(\[')).Count
$settingSites = @([regex]::Matches($bridgeText, 'logSettingChange\("')).Count
$directDebugCalls = @([regex]::Matches($bridgeText, 'LogBus::debug\(')).Count
Check (($debugSites -ge 12) -and ($settingSites -ge 8) -and ($directDebugCalls -eq 2)) "APP-02: real DEBUG events are wired through the helpers (debugLog sites=$debugSites, logSettingChange sites=$settingSites, direct LogBus::debug calls=$directDebugCalls inside the helpers only)"
Check (($bridgeText -match 'GPU 检测：后台预检已提交') -and ($bridgeText -match 'GPU 状态更新：gpuActive') -and ($bridgeText -match '群系瓦片：请求') -and ($bridgeText -match '搜索调度：worker 线程') -and ($bridgeText -match '进度里程碑：') -and ($bridgeText -match '设置变更：%1 · %2 → %3') -and ($bridgeText -match '检查更新：请求 GitHub Releases 最新版')) "APP-02: real GPU / scheduling / milestone / setting-change / biome-tile / update-check DEBUG events exist"

# --- APP-03 / APP-19: locale + log hooks take effect before the startup log --
$envLocaleIdx = $bridgeText.IndexOf('const QString envLocale = qEnvironmentVariable("WITCHFINDER_LOCALE")')
$savedLocaleIdx = $bridgeText.IndexOf('const QString savedLocale = settings.value(QStringLiteral("ui/language")).toString()')
$initLogIdx = $bridgeText.IndexOf('initLogging();')
$startupLogIdx = $bridgeText.IndexOf('WitchFinder v%1 启动')
$firstProbeIdx = $bridgeText.IndexOf('if (gpuPreferred) startGpuDetection();')
$logModeIdx = $initLoggingBody.IndexOf('qEnvironmentVariableIsSet("WITCHFINDER_LOG_MODE")')
$logEnabledIdx = $initLoggingBody.IndexOf('qEnvironmentVariableIsSet("WITCHFINDER_LOG")')
$busInitIdx = $initLoggingBody.IndexOf('LogBus::init(')
Check (($envLocaleIdx -ge 0) -and ($savedLocaleIdx -ge 0) -and ($initLogIdx -gt $envLocaleIdx) -and ($initLogIdx -gt $savedLocaleIdx) -and ($startupLogIdx -gt $initLogIdx) -and ($firstProbeIdx -gt $initLogIdx) -and ($logModeIdx -ge 0) -and ($logEnabledIdx -ge 0) -and ($busInitIdx -gt $logModeIdx) -and ($busInitIdx -gt $logEnabledIdx)) "APP-03/19: env+saved locale resolve before initLogging(); initLogging() applies WITCHFINDER_LOG/_MODE before LogBus::init(); startup log + initial GPU probe come after (first lines are captured and localised)"
Check (($mainText -match 'if \(bridge\.locale\(\) != envLocale\) bridge\.setLocale\(envLocale\);') -and ($mainText -match 'if \(bridge\.logMode\(\) != want\) bridge\.setLogMode\(want\);') -and ($mainText -match 'if \(bridge\.logEnabled\(\) != want\) bridge\.setLogEnabled\(want\);') -and ($bridgeText -match 'settings\.setValue\(QStringLiteral\("ui/language"\), envLocale\);')) "APP-19: main.cpp only re-applies WITCHFINDER_LOCALE / LOG / LOG_MODE when the bridge did not adopt them (no duplicate log lines); the env locale is still persisted"

# --- APP-04: no bare Chinese LogBus string literals --------------------------
$rawLogBusCjk = @([regex]::Matches($bridgeText, 'LogBus::(?:info|warning|error|debug)\(\s*"([^"]*)"') | Where-Object { $_.Groups[1].Value -match '[\u4e00-\u9fff]' })
Check (($rawLogBusCjk.Count -eq 0) -and ($bridgeText -match 'I18n::t\("GPU 检测开始"\)') -and ($bridgeText -match 'I18n::t\("GPU 加速已关闭"\)') -and ($bridgeText -match 'I18n::t\("收到取消请求"\)') -and ($bridgeText -match 'I18n::t\("已恢复默认设置（主题/语言/搜索线程）"\)') -and ($bridgeText -match 'I18n::t\("恢复默认设置时界面语言加载失败，已保留当前语言"\)') -and ($bridgeText -match 'I18n::t\("GPU 已开启但完全穷举档仅使用 CPU"\)')) "APP-04: no LogBus::(info|warning|error|debug) call takes a bare Chinese string literal (found $($rawLogBusCjk.Count)); previously bare events are wrapped in I18n::t"

# --- APP-05 / APP-06 / APP-07: Help + LowY copy ---------------------------------
Check (($helpText -notmatch '0\.65 s|3\.4 s|0\.65 秒|3\.4 秒|final_get') -and ($lowYText -notmatch '0\.65 s|3\.4 s|final_get') -and ($qmlText -notmatch 'final_get|约 0\.65 s|3\.4 s 单线程') -and ($helpText -match '0\.08–0\.11 s') -and ($helpText -match '0\.336–0\.358 s') -and ($helpText -match 'erosion 部分和早退 gate') -and ($helpText -match 'release-notes-v0\.5\.12') -and ($lowYText -match '0\.08–0\.11 s') -and ($lowYText -match '0\.336–0\.358 s') -and ($lowYText -match 'erosion 部分和早退 gate')) "APP-05: stale 0.65 s / 3.4 s / final_get copy is gone from Help, LowY and all QML; both cite the v0.5.12 measurements (0.08–0.11 s / 0.336–0.358 s) and the erosion-gate mechanism"
Check (($helpText -match 'Java 快捷半径（局部 / 附近 / 较大 / 全图）已可用') -and ($helpText -match '自定义范围预设档位未实装') -and ($helpText -notmatch '范围预设档位目前仍是预览|不会产生结果')) "APP-06: Help says the Java quick radii are available and custom range presets are not implemented (old preview/planned copy gone)"
Check (($helpText -match '只保留精确 Y 落在 \[Y下限, Y上限\] 内的候选') -and ($helpText -match '默认 \[−64, −40\]') -and ($helpText -match '两栏均可修改') -and ($helpText -match '允许 −64\.\.320') -and ($helpText -notmatch '仅保留 Y ≤ −40') -and ($lowYText -match '只保留估算 Y 落入 \[Y下限, Y上限\] 的候选') -and ($lowYText -match '两栏均可修改')) "APP-07: Help/LowY describe the editable Y range [Y下限, Y上限] (default [−64, −40], −64..320); the old '仅保留 Y ≤ −40' claim is gone"
Check (($helpText -notmatch 'v0\.5\.13') -and ($lowYText -notmatch 'v0\.5\.13') -and ($aboutText -notmatch 'v0\.5\.13') -and ($helpText -match 'Qt\.application\.version') -and ($lowYText -match 'Qt\.application\.version') -and ($aboutText -match 'Qt\.application\.version')) "APP-05: Help/LowY/About version labels are dynamic via Qt.application.version (no stale v0.5.13 literal)"

# --- APP-08: update-check error messages are localised --------------------------
Check (($bridgeText -match 'I18n::t\("GitHub API 返回的 Release 信息缺少 tag_name。"\)') -and ($bridgeText -match 'I18n::t\("GitHub API 请求失败（HTTP %1）。"\)') -and ($bridgeText -match 'I18n::t\("GitHub API 请求失败（HTTP %1）：%2"\)') -and ($bridgeText -match 'I18n::t\("无法连接 GitHub，请检查网络或代理后重试。"\)') -and ($bridgeText -match 'I18n::t\("无法连接 GitHub，请检查网络或代理后重试。（%1）"\)')) "APP-08: update-check failures (missing tag_name / HTTP status / network) are localised through I18n::t and keep the raw errorString only as detail"

# --- APP-09: biome legend labels localised, canonical ids preserved -----------
$canonBiomes = @([regex]::Matches($biomePaletteText, '\{\d+,\s*"([a-z_]+)"') | ForEach-Object { $_.Groups[1].Value } | Sort-Object -Unique)
$missingBiomeCases = @($canonBiomes | Where-Object { $searchText -notmatch ('case "' + [regex]::Escape($_) + '":') })
Check (($searchText -match 'function biomeLabel\(name\)[\s\S]{0,400}backend\.locale') -and ($searchText -match 'text: page\.biomeLabel\(modelData\.name\)') -and ($searchText -match 'case "unknown":') -and ($searchText -match 'default: return String\(name \|\| ""\)') -and ($canonBiomes.Count -eq 102) -and ($missingBiomeCases.Count -eq 0)) "APP-09: biome legend uses locale-dependent biomeLabel(modelData.name) with unknown/default fallbacks; all $($canonBiomes.Count) canonical biome names from biome_palette.cpp have a localised case (missing: $($missingBiomeCases -join ', '))"

# --- APP-10: auto-follow is driven by contentY / atYEnd -------------------------
Check (($activityText -match 'function syncProgressFollow\(\)[\s\S]{0,200}ci\.contentY <= 1') -and ($activityText -match 'function syncLogFollow\(\)[\s\S]{0,220}ci\.atYEnd \|\| \(ci\.contentY \+ ci\.height >= ci\.contentHeight - 1\)') -and ($activityText -match 'target: progressScroll\.contentItem[\s\S]{0,140}onContentYChanged\(\) \{ root\.syncProgressFollow\(\) \}') -and ($activityText -match 'target: logScroll\.contentItem[\s\S]{0,140}onContentYChanged\(\) \{ root\.syncLogFollow\(\) \}') -and ($activityText -match 'function scrollLogToEnd\(\)[\s\S]{0,160}if \(!root\.logFollow\) return') -and ($activityText -match 'function scrollProgressToLatest\(\)[\s\S]{0,160}if \(!root\.progressFollow\) return') -and ($activityText -match 'onTabChanged:[\s\S]{0,180}scrollLogToEnd\(\)') -and ($activityText -match 'onExpandedChanged:[\s\S]{0,180}scrollLogToEnd\(\)') -and ($activityText -match 'function onLogTextChanged\(\) \{\s*if \(root\.tab === 2 && root\.logFollow\) root\.scrollLogToEnd\(\)')) "APP-10: log/progress follow derives from contentY / atYEnd (onContentYChanged); guarded auto-scroll and tab/expanded re-entry respect the follow state"

# --- APP-11: terminal welcome re-translates only while pristine ----------------
Check (($headerText -match 'bool terminalWelcomeActive_ = true;') -and ($bridgeText -match 'void QmlBridge::refreshTerminalWelcome\(\)[\s\S]{0,200}if \(!terminalWelcomeActive_\) return;') -and ($bridgeText -match 'terminalWelcomeActive_ = false;') -and ($setLocaleBody -match 'refreshTerminalWelcome\(\);') -and ($activityText -match 'property string welcomeText') -and ($activityText -match 'root\.transcript\.length === 0 \|\| root\.transcript === root\.welcomeText') -and ($activityText -match 'root\.welcomeText = backend\.terminalBuffer') -and ($activityText -match 'if \(backend\.terminalBuffer\.length === 0\) \{[\s\S]{0,180}root\.transcript = ""')) "APP-11: the C++ welcome is re-rendered on locale change only while pristine; ActivityDock swaps only the still-initial welcome and leaves user transcripts/clear untouched"

# --- APP-12: radius validation on platform switch -------------------------------
Check (($validRadiusBody.Length -gt 80) -and ($validRadiusBody -match 'parseHumanInt') -and ($validRadiusBody -match 'rad < 0') -and ($validRadiusBody -match 'radiusMaxForPlatform') -and ($setPlatformBody -match 'validRadiusForPlatform\(incomingRadius, value\)') -and ($setPlatformBody -match '切换平台：已保存的半径 %1 对目标平台无效，已回退默认 %2 格') -and ($setPlatformBody -match 'radius_ = QString::number\(kDefaultRadius\)') -and ($setPlatformBody -match 'persistScope\(\);')) "APP-12: validRadiusForPlatform() checks non-negative integer + platform cap; setPlatform() validates the incoming radius, repairs it to kDefaultRadius, logs the DEBUG repair and persists the repaired scope"

# --- APP-13: GPU probing is a wait state, not a red error -----------------------
Check (($searchText -match 'function startButtonText\(\)[\s\S]{0,360}backend\.startBlockReason === "gpuProbing"[\s\S]{0,120}正在检测 GPU，请稍候。') -and ($searchText -match 'text: page\.startButtonText\(\)') -and ($rangeIssueBody.Length -gt 200) -and ($rangeIssueBody -notmatch 'gpuProbing') -and ($rangeIssueBody -match 'gpuUnavailable') -and ($rangeIssueBody -match 'gpuUnsupportedY')) "APP-13: the start button shows the probing wait text via startButtonText(); rangeIssueText() excludes gpuProbing (no red range error while detecting) while keeping gpuUnavailable / gpuUnsupportedY"

# --- APP-14: feedback entries and copy-all text share one cap -------------------
Check (($headerText -match 'static constexpr int kFeedbackMaxEntries = 2000;') -and ($bridgeText -match 'while \(feedbackEntries_\.size\(\) > kFeedbackMaxEntries\)') -and ($bridgeText -match 'feedbackEntries_\.takeAt\(0\)') -and ($bridgeText -match 'feedbackLogLines_\.takeFirst\(\)') -and ($bridgeText -match 'if \(feedbackLog_\.startsWith\(dropped\)\)') -and $bridgeText.Contains('feedbackLog_ = feedbackLogLines_.join(QLatin1Char(''\n''))')) "APP-14: feedback entries + the copy-all line buffer share the 2000 cap and trim the oldest entry/line in lockstep (prefix removal + rebuild fallback)"
Check (($clearFeedbackBody -match 'feedbackEntries_\.clear\(\)') -and ($clearFeedbackBody -match 'feedbackLog_\.clear\(\)') -and ($clearFeedbackBody -match 'feedbackLogLines_\.clear\(\)') -and ($clearFeedbackBody -match 'feedbackWarningCount_ = 0') -and ($clearFeedbackBody -match 'feedbackErrorCount_ = 0')) "APP-14: clearFeedback() clears entries, the copied log text, the parallel line buffer and both counters"

# --- APP-15: terminal seed while running + blocked start errorKind --------------
Check (($bridgeText -match 'if \(cmd == QStringLiteral\("seed"\)\) \{\s*if \(running_ \|\| cancelling_\) return I18n::t\("搜索进行中，暂时不能修改种子。"\);') -and ($bridgeText -match 'if \(block == QStringLiteral\("emptySeed"\) \|\| block == QStringLiteral\("invalidSeed"\)\)\s*setErrorKind\(QStringLiteral\("invalidSeed"\)\);')) "APP-15: terminal 'seed' refuses while running with an explicit message (no fake success); blocked terminal 'start' sets errorKind=invalidSeed like start()"

# --- APP-16: GPU probe hand-off gate + bounded shutdown -------------------------
Check (($bridgeText -match 'struct GpuProbeGate \{\s*std::mutex mu;[\s\S]{0,120}QmlBridge\* bridge = nullptr;[\s\S]{0,80}bool abandoned = false;[\s\S]{0,80}std::atomic<bool> running') -and ($bridgeText -match 'std::lock_guard<std::mutex> lock\(gate->mu\)') -and ($bridgeText -match 'if \(!gate->abandoned && gate->bridge != nullptr\)') -and ($bridgeText -match 'gpuProbeThread_ = std::thread\(\[gate, generation\]\(\)') -and ($bridgeText -notmatch 'gpuProbeThread_ = std::thread\(\[this') -and ($bridgeText -match 'if \(bridge->gpuProbeGeneration_ != generation\) return;')) "APP-16: GpuProbeGate is a mutex-guarded shared hand-off (bridge + abandoned + running); the probe thread captures only gate+generation (no 'this') and a stale queued result is dropped by generation"
Check (($shutdownBody -match 'abandonGpuProbe\(\);') -and ($shutdownBody -match 'grace\.elapsed\(\) < 120') -and ($shutdownBody -match 'gpuProbeThread_\.detach\(\);') -and ($shutdownBody -match 'gpuProbeThread_\.join\(\);') -and ($shutdownBody -match 'GPU 检测：窗口关闭，放弃等待并分离后台预检线程') -and ($dtorBody -match 'grace\.elapsed\(\) < 60') -and ($dtorBody -match 'abandonGpuProbe\(\);')) "APP-16: shutdown()/destructor abandon the probe, wait a bounded grace (120 ms / 60 ms) and detach a still-running worker (completed probes still join); shutdown logs the abandon/detach DEBUG event"

# --- APP-17: package strict gates ------------------------------------------------
Check (($packageText -match 'release-notes-v\$version\.md') -and ($packageText -match 'Missing required release notes for v\$\{version\}') -and ($packageText -match 'if \(-not \(Test-Path -LiteralPath \$releaseNotesPath -PathType Leaf\)\)') -and ($packageText -match 'function Assert-ExeVersion') -and ($packageText -match 'Assert-ExeVersion -Path \$exe -ExpectedVersion \$version') -and ($packageText -match 'Assert-ExeVersion -Path \$stagedExe -ExpectedVersion \$version') -and ($packageText -match 'version mismatch: executable embeds kAppVersion') -and ($packageText -match 'Stale build output:') -and ($packageText -match 'With -SkipBuild this would package a stale artifact') -and ($packageText -match 'Assert-OutputFresh -OutputPath \$exe')) "APP-17: current-version release notes (dynamic release-notes-v<version>.md) are a hard packaging requirement; exe version is verified on build + staged copies and stale build outputs fail even with -SkipBuild"
Check (($packageText -match 'Removed Seeds page artifact\(s\) found under docs\\images') -and ($packageText -match 'Stale removed Seeds page file\(s\) in build\\WitchFinder') -and ($packageText -match 'Stale removed Seeds page reference in') -and ($packageText -match 'the removed screenshot') -and ($packageText -match 'Archive contains removed Seeds page artifact') -and ($packageText -match 'screenshot-seeds\|seedspage')) "APP-17: Seeds-page defense covers docs images, stale build QML metadata, README/USAGE embeds and archive entries"

# --- W-01: benchmark expectations for the native-exact tier ---------------------
Check (($benchmarkText -match 'default: hit is Y=-54 x=15008 z=-2784') -and ($benchmarkText -match 'same hit \(15008, -54, -2784\)') -and ($benchmarkText -match 'tiny: still finds the hit \(15008, -54, -2784\)') -and ($benchmarkText -notmatch 'approxY=-55|15008, -55|\(15008, -55, -2784\)') -and ($benchmarkText -match '"--max-results", "0", "--dump"') -and ($benchmarkText -match 'consistency threads=\$\{t\}: 33 hits')) "W-01: benchmark expectations match the native-exact hit (Y=-54) and consistency runs uncapped (--max-results 0, 33 hits); no stale -55 hit expectation remains"

# --- selfcheck: dynamic release-notes advisory + headless bridge stage ----------
Check (($selfcheckText -notmatch 'release-notes-v0\.5\.\d+\.md') -and $selfcheckText.Contains('release-notes-v\$[A-Za-z_][A-Za-z0-9_]*\.md') -and ($selfcheckText -match 'dynamicNotes')) "SELFCHECK: the release-notes advisory accepts package.ps1's dynamic release-notes-v<version>.md path (no hard-coded current-version literal and no always-on warning)"
Check ((Test-Path (Join-Path $RepoRoot "tests\bridge_probe\main.cpp")) -and (Test-Path (Join-Path $RepoRoot "tests\bridge_probe\CMakeLists.txt")) -and (Test-Path (Join-Path $RepoRoot "tests\test_bridge_probe.ps1")) -and ($selfcheckText -match 'function Invoke-BridgeProbeStage') -and ($selfcheckText -match 'tests\\test_bridge_probe\.ps1') -and ($selfcheckText -match 'SkipBridgeProbe')) "SELFCHECK: the headless QmlBridge probe (tests\bridge_probe + tests\test_bridge_probe.ps1) is wired as a standard/release stage with -SkipBridgeProbe / -SkipProbe opt-out"
Check (($smokeText -match 'smoke-73-settings-legacy-page2') -and ($smokeText -match 'WITCHFINDER_PAGE = "2"') -and ($smokeText -match 'WITCHFINDER_SETTINGS_CATEGORY = "1"') -and ($smokeText -match 'smoke-74-activity-log-detailed') -and ($smokeText -match 'WITCHFINDER_LOG_MODE = "detailed"')) "SMOKE: v0.5.14 scenarios cover the legacy PAGE=2 settings hook and the detailed-log autostart run (smoke-73 / smoke-74)"

# --- CORE-01: 6x6 zoom corner table + height regressions -------------------------
Check (($zoomText -match 'int qb\[6\]\[6\]\[2\];') -and ($zoomText -match 'for \(iz = 0; iz < 6; iz\+\+\)') -and ($zoomText -match 'for \(ix = 0; ix < 6; ix\+\+\)') -and ($zoomText -notmatch 'qb\[5\]\[5\]\[2\]|iz < 5|ix < 5') -and ($testCoreText -match 'void testCore01Zoom6x6\(\)') -and ($testCoreText -match 'void testCore01HeightRegression\(\)') -and ($testCoreText -match 'EXPECT_EQ\(sixthCells, 32175\)') -and ($testCoreText -match '0xbca49f70b85c4815ULL') -and ($javaProbeText -match 'zoom 6x6: chunk 908,-214 mask is 256/256 swamp')) "CORE-01: zoom corner table is 6x6 with <6 loops (old 5x5 gone); 81x81 mask / 4-chunk height regression + probe anchors are pinned"

# --- CORE-02: outpost frequency receives block coordinates ----------------------
Check (($predictorText -match 'pillagerOutpostFrequency\(seed, cx \* 16, cz \* 16\)') -and ($predictorText -notmatch 'pillagerOutpostFrequency\(seed, cx, cz\)') -and ($testCoreText -match 'void testCore02OutpostRisk\(\)') -and ($testCoreText -match 'EXPECT_EQ\(flagged, 5\)') -and ($testCoreText -match 'kRiskOtherBeardCoarse, 0x40u') -and ($javaProbeText -match 'outpost anchor candidate carries 0x40 coarse other-beard risk')) "CORE-02: the outpost frequency call passes block coords (cx*16, cz*16); 5/5 outpost-near candidates flagged 0x40/hposRisk=1 + clean-target oracle and probe anchor exist"

# --- CORE-03: failed GPU preflights are not cached ------------------------------
Check (($ensureDeviceBody -match 'auto fail = \[&\]\(std::string message\) \{[\s\S]{0,280}rt\.deviceTried = false;') -and ($ensureDeviceBody -match 'rt\.deviceTried = true;\s*rt\.deviceReady = true;\s*return true;') -and ($ensureRuntimeBody -match 'releaseRuntimeObjects\(rt\); // also clears tried/ready') -and ($ensureRuntimeBody -match 'if \(!ensureDevice\(&rt\.error\)\) \{\s*\*err = rt\.error;\s*releaseRuntimeObjects\(rt\);') -and ($releaseRuntimeBody -match 'rt\.deviceReady = false;\s*rt\.deviceTried = false;') -and ($testCoreText -match 'void testCore03GpuRetry\(\)') -and ($testCoreText -match 'WF_GPU_FAIL_RUNTIME_ONCE') -and ($openclText -match 'WF_GPU_FAIL_RUNTIME_ONCE') -and ($testCoreText.IndexOf('testCore03GpuRetry();') -ge 0) -and ($testCoreText.IndexOf('testCore03GpuRetry();') -lt $testCoreText.IndexOf('testGpuFastPath();'))) "CORE-03: GPU preflight failures no longer cache deviceTried/ready (fail paths clear it; runtime failures release all objects); success stays cached; testCore03GpuRetry runs before the first successful GPU test and uses the one-shot WF_GPU_FAIL_RUNTIME_ONCE injection"

# --- CORE-04: live hits flow into SearchProgress.hits ---------------------------
Check (($predictorHeaderText -match 'searchSwampHutExactVersion\([\s\S]{0,700}std::atomic<int>\* liveHits = nullptr') -and ($predictorText -match 'if \(liveHits\) liveHits->fetch_add\(1, std::memory_order_relaxed\);') -and ($java263SearchText -match 'std::atomic<int> liveHits\{0\};') -and ($java263SearchText -match 'const int live = liveHits\.load\(std::memory_order_relaxed\);') -and ($java263SearchText -match '&liveHits') -and ($testCoreText -match 'void testCore04LiveHits\(\)')) "CORE-04: live hit counting flows through an atomic shared by every Java path into SearchProgress.hits (optional liveHits out-param), so in-flight callbacks no longer read 0; testCore04LiveHits exists"

# --- CORE-05: stale comments corrected ------------------------------------------
Check (($predictorHeaderText -notmatch 'Not thread-safe with itself') -and ($predictorHeaderText -match 'thread-local \(wf_tls\.h\)') -and ($openclText -match '32768 columns = 48 MiB') -and ($openclText -notmatch '16384 ?= ?24 ?MiB|7 chunks|24 ?MiB') -and ($heightHeaderText -notmatch 'must be serialized|file-scope state') -and ($gateHeaderText -notmatch 'process-global \(single-threaded by design\)')) "CORE-05: stale thread-safety / baseheight-batch comments are corrected (TLS concurrency; 32768 columns = 48 MiB)"

# --- CORE-06: unsigned Java-wrap-equivalent nextInt rejection -------------------
# Strip C/C++ block comments first: the fix comments quote the old Java expression.
$rngCode = $rngText -replace '(?s)/\*.*?\*/', ''
$kernelCode = $openclKernelText -replace '(?s)/\*.*?\*/', ''
Check (($rngCode -match '\(uint32_t\)u - \(uint32_t\)v <=\s*UINT32_C\(0x7FFFFFFF\) - \(uint32_t\)\(bound - 1\)') -and ($rngCode -notmatch 'u - v \+ \(bound - 1\) >= 0') -and ($kernelCode -match '\(uint\)u - \(uint\)v <= \(uint\)0x7FFFFFFF - \(uint\)\(bound - 1\)') -and ($kernelCode -notmatch 'if \(u - v \+ \(bound - 1\) >= 0\) break;') -and ($testCoreText -match 'void testCore06NextIntOverflow\(\)') -and ($testCoreText -match 'lcgStateForNext31') -and ($javaProbeText -match 'nextInt\(24\) high-u')) "CORE-06: CPU rng.c + GPU next_int use the unsigned Java-wrap-equivalent rejection test; the signed-overflow expression is gone; high-u overflow + state-redraw regression and probe anchor exist"

# 14. v0.5.15 regression sentinels (B-001a world type UI/map, BUG-002 map frame, BUG-003 hover) ---
# --- B-001a: bridge worldType contract (Lane C) --------------------------------
Check (($headerText -match 'Q_PROPERTY\(int worldType READ worldType WRITE setWorldType NOTIFY worldTypeChanged\)') -and ($headerText -match 'void worldTypeChanged\(\);') -and ($headerText -match 'void setWorldType\(int value\);')) "B-001a: QmlBridge declares writable int worldType (0..3) with worldTypeChanged + setWorldType"
Check (($bridgeText -match 'void QmlBridge::setWorldType\(int value\) \{\s*if \(running_ \|\| cancelling_\) return;[\s\S]{0,600}std::clamp\(value, 0, 3\)[\s\S]{0,220}if \(worldType_ == value\) return;[\s\S]{0,300}worldType_ = value;[\s\S]{0,120}resetSession\(\);[\s\S]{0,80}persistScope\(\);[\s\S]{0,80}emit worldTypeChanged\(\);') -and ($bridgeText -match 'std::clamp\(settings\.value\(QStringLiteral\("search/worldType"\), 0\)\.toInt\(\), 0, 3\)') -and ($bridgeText -match 'settings\.setValue\(QStringLiteral\("search/worldType"\), worldType_\)')) "B-001a/B-001c: setWorldType clamps 0..3, ignores running/cancelling, no-ops same value, resetSession+persist+worldTypeChanged; load clamps 0..3; search/worldType QSettings round-trip"
Check (($bridgeText -match 'if \(c\.platform == Platform::Java\) \{[\s\S]{0,420}c\.javaSearchMode = javaSearchMode_;[\s\S]{0,300}c\.worldType = worldGenTypeFromInt\(worldType_\);[\s\S]{0,300}c\.gpuAccel = gpuEnabled_;') -and ($bridgeText -notmatch 'c\.worldType = worldGenTypeFromInt\(effectiveWorldType\)')) "B-001b: buildConfig sets SearchConfig.worldType from the Java worldType (c.worldType = worldGenTypeFromInt(worldType_)); Bedrock keeps the default (only set inside the Java branch)"
Check (($bridgeText -notmatch 'worldTypeUnsupported') -and ($bridgeText -match 'if \(javaSearchMode_ != 0 && javaSearchMode_ != 1\)\s*return QStringLiteral\("invalidSearchMode"\);[\s\S]{0,480}if \(worldType_ == 2 && javaSearchMode_ != 0\)\s*return QStringLiteral\("singleSwampFastOnly"\);[\s\S]{0,160}if \(worldType_ == 2 && !gpuEnabled_\)\s*return QStringLiteral\("singleSwampNeedsGpu"\);[\s\S]{0,160}if \(gpuProbing_ && gpuEnabled_\) return QStringLiteral\("gpuProbing"\);[\s\S]{0,140}if \(gpuEnabled_ && !gpuAvailable_\) return QStringLiteral\("gpuUnavailable"\);[\s\S]{0,620}if \(gpuActive\(\) && ymax > 0 && regionCount\(\) > genericRegionCap\)\s*return QStringLiteral\("gpuUnsupportedY"\);') -and ($bridgeText -notmatch 'if \(worldType_ != 0\)')) "B-001b: startBlockReason order invalidSearchMode → singleSwampFastOnly → singleSwampNeedsGpu → gpuProbing → gpuUnavailable → gpuUnsupportedY; LargeBiomes is not blocked; old worldTypeUnsupported branch is gone"
Check (($bridgeText -match 'if \(block == QStringLiteral\("singleSwampFastOnly"\)\)\s*return I18n::t\("单群系·沼泽搜索请使用原生精准档（GPU）；完全穷举档不支持。"\);') -and ($bridgeText -match 'if \(block == QStringLiteral\("singleSwampNeedsGpu"\)\)\s*return I18n::t\("单群系·沼泽搜索需开启 GPU 加速（候选极多，CPU 不适用）。"\);') -and ($bridgeText -notmatch '世界类型搜索尚未支持')) "B-001b: startBlockMessage maps singleSwampFastOnly/singleSwampNeedsGpu to the exact new I18n keys; old worldTypeUnsupported message is removed"
Check (($bridgeText -match 'bool QmlBridge::gpuActive\(\) const \{\s*return gpuEnabled_ && gpuAvailable_ && !gpuProbing_ && platform_ == 0 &&\s*mode_ == 0 && javaSearchMode_ == 0;\s*\}') -and ($bridgeText -match 'bool QmlBridge::gpuSelectable\(\) const \{\s*if \(gpuProbing_ \|\| !gpuAvailable_\) return false;\s*if \(platform_ != 0 \|\| mode_ != 0\) return false;[\s\S]{0,140}return javaSearchMode_ == 0;') -and ($bridgeText -match 'const bool exhaustiveRun = config\.platform == Platform::Java && config\.javaSearchMode == 1;\s*searchUsesGpu_ = config\.gpuAccel && !exhaustiveRun;')) "B-001b: GPU helpers stay world-type independent (gpuActive/gpuSelectable unchanged; single-fast + GPU is active); searchUsesGpu_ logic unchanged (gpuAccel && !exhaustiveRun)"
Check (($mainText -match 'WITCHFINDER_WORLD_TYPE[\s\S]{0,260}bridge\.setWorldType\(qEnvironmentVariableIntValue\("WITCHFINDER_WORLD_TYPE"\)\)') -and ($mainText.IndexOf('WITCHFINDER_WORLD_TYPE') -lt $mainText.IndexOf('engine.loadFromModule'))) "B-001a: main.cpp applies WITCHFINDER_WORLD_TYPE once before loading QML"
Check (($bridgeText -match 'const int effectiveWorldType = platform_ == 0 \? worldType_ : 0;') -and ($bridgeText -match 'settings\.worldType = worldGenTypeFromInt\(effectiveWorldType\);')) "B-001a: biomeGrid passes the Java worldType to sampling and forces Bedrock to the default world (0)"

# --- B-001a: SearchPage selector / banner / blocked-start UI --------------------
Check (($searchText -match 'readonly property var worldTypeChoices: \[\s*\{ label: qsTranslate\("WitchFinder", "默认"\), value: 0 \},\s*\{ label: qsTranslate\("WitchFinder", "巨大化"\), value: 3 \},\s*\{ label: qsTranslate\("WitchFinder", "群系巨大化"\), value: 1 \},\s*\{ label: qsTranslate\("WitchFinder", "单群系 · 沼泽"\), value: 2 \}\s*\]') -and ($searchText -match 'id: worldTypeCombo[\s\S]{0,500}currentIndex: page\.worldTypeIndex\(backend\.worldType\)[\s\S]{0,180}enabled: !page\.worldTypeLocked') -and ($searchText -match 'readonly property bool worldTypeLocked: backend\.running \|\| backend\.cancelling \|\| backend\.gpuProbing') -and ($searchText -match 'onActivated: function\(index\) \{[\s\S]{0,400}backend\.worldType = arr\[index\]\.value') -and ($searchText -match 'function worldTypeIndex\(v\)[\s\S]{0,180}worldTypeChoices\[i\]\.value === v') -and ($searchText -match '// world type \(Java only; Bedrock is fixed to the default world\)\s*RowLayout \{\s*Layout\.fillWidth: true\s*visible: !page\.isBedrock')) "B-001c UI: 世界类型 selector offers 默认/巨大化/群系巨大化/单群系 · 沼泽 (values 0/3/1/2), Java-only, currentIndex maps worldType value→index, onActivated writes arr[index].value, disabled while running/cancelling/gpuProbing"
Check (($searchText -notmatch 'worldTypeUnsupported|仅群系地图预览|仅用于群系地图预览|worldTypeBanner|搜索尚未支持|世界类型影响群系地图采样') -and ($searchText -match 'qsTranslate\("WitchFinder", "世界类型作用于 Java 的群系地图与搜索：巨大化只改变地形高度，群系巨大化改变群系与气候布局；单群系仅支持沼泽，搜索需开启 GPU 加速。"\)') -and ($searchText -match 'if \(v === 3\) return qsTranslate\("WitchFinder", "巨大化"\)') -and ($searchText -match 'readonly property bool worldTypeActive: !page\.isBedrock && backend\.worldType !== 0') -and ($searchText -match 'StatusPill \{\s*visible: page\.worldTypeActive\s*text: page\.worldTypeLabel\(backend\.worldType\)\s*tone: "brand"') -and ($searchText -notmatch 'visible: page\.worldTypeUnsupported')) "B-001c UI: preview-only amber banner/copy stays gone; the selector is followed by the terrain-vs-biome description; worldTypeLabel handles Amplified (3); map header pill labels any active non-default Java world type"
Check (($searchText -match 'if \(r === "singleSwampFastOnly"\)\s*return qsTranslate\("WitchFinder", "单群系·沼泽搜索请使用原生精准档（GPU）；完全穷举档不支持。"\)') -and ($searchText -match 'if \(r === "singleSwampNeedsGpu"\)\s*return qsTranslate\("WitchFinder", "单群系·沼泽搜索需开启 GPU 加速（候选极多，CPU 不适用）。"\)') -and ($searchText -match 'if \(r === "singleSwampFastOnly" \|\| r === "singleSwampNeedsGpu"\) return Theme\.amber') -and ($searchText -notmatch '仅群系地图预览 · 请切回|worldTypeUnsupported|世界类型搜索尚未支持') -and ($searchText -match 'function startButtonText\(\) \{\s*const _localeTag = backend\.locale\s*if \(backend\.canStart\) return qsTranslate\("WitchFinder", "开始搜索"\)\s*if \(backend\.startBlockReason === "gpuProbing"\)\s*return qsTranslate\("WitchFinder", "正在检测 GPU，请稍候。"\)\s*return qsTranslate\("WitchFinder", "缺少必要信息"\)\s*\}') -and ($searchText -match 'onEditingFinished:\s*if \(backend\.canStart\) backend\.start\(\)') -and ($searchText -match 'else if \(backend\.canStart\) \{\s*backend\.start\(\)')) "B-001b UI: single-swamp restrictions surface via actionHint using the bridge's new block message keys (amber); the start button is back to its normal canStart/gpuProbing/missing text; Enter and action-bar starts remain guarded by backend.canStart"

# --- B-001a: MapPanel worldType + cache signature/reset ---------------------------
Check (($mapText -match 'property int worldType: 0') -and ($searchText -match 'versionLabel: backend\.versionLabel\s*worldType: backend\.worldType') -and ($mapText -match 'onWorldTypeChanged: \{\s*root\.resetBiome\(\)\s*root\.scheduleBiome\(\)') -and ($mapText -match 'const prefix = \[root\.seed, root\.platform, root\.versionId, root\.worldType, cell\]\.join\("\|"\)')) "B-001a map: MapPanel.worldType is passed from backend.worldType; worldType is part of the tile cache key and onWorldTypeChanged resets + reloads biome tiles"

# --- BUG-002: single plot geometry source, clipping, stable legend slot ----------
Check (($mapText -match 'Item \{\s*id: root\s*clip: true') -and ($mapText -match 'readonly property real frameRadius: Theme\.radius') -and ($mapText -match 'Canvas \{\s*id: biomeCanvas\s*x: root\.plotX\s*y: root\.plotY\s*width: root\.plotW\s*height: root\.plotH') -and ($mapText -match 'Canvas \{\s*id: canvas\s*x: root\.plotX\s*y: root\.plotY\s*width: root\.plotW\s*height: root\.plotH') -and ($mapText -match 'MouseArea \{\s*id: mapMouse\s*x: root\.plotX\s*y: root\.plotY\s*width: root\.plotW\s*height: root\.plotH') -and ($mapText -notmatch 'anchors\.fill: parent\s*\n\s*visible: root\.biomeOk')) "BUG-002: MapPanel root clip:true; both Canvas and the map MouseArea are aligned to the same plot rect (x/y/width/height = plotX/Y/W/H) so paint, pan, zoom and hit-test share one geometry"
Check (($searchText -match 'id: mapCard[\s\S]{0,360}radius: Theme\.radius[\s\S]{0,80}clip: true') -and ($searchText -match 'Layout\.bottomMargin: 12\s*\n\s*Layout\.topMargin: 0') -and ($searchText -match 'id: biomeLegendSlot\s*visible: mapCard\.height >= 320') -and ($searchText -match 'Layout\.preferredHeight: visible \? 44 : 0') -and ($searchText -notmatch 'biomeLegend\.length > 0 && mapCard\.height >= 320\) \? 6 : 12') -and ($searchText -match 'id: biomeLegendFlow[\s\S]{0,400}visible: mapPanel\.biomeOk && mapPanel\.biomeLegend\.length > 0')) "BUG-002: mapCard is clipped at Theme.radius and the legend slot has a fixed height/constant MapPanel bottom margin (map frame no longer jumps 6/12px when tiles/legend load); biomeLegendFlow keeps its id"
$frameClipCount = ([regex]::Matches($mapText, 'root\.roundedRect\(ctx, 0\.5, 0\.5, (?:w|pw) - 1, (?:h|ph) - 1, root\.frameRadius\)')).Count
Check (($frameClipCount -ge 4) -and ($mapText -notmatch 'roundedRect\(ctx[^\n]*, 12\)') -and ($mapText -notmatch 'const bl = 13') -and ($mapText -match 'function paintBiome\(ctx\) \{\s*const w = root\.plotW\s*const h = root\.plotH') -and ($mapText -match 'function paintMap\(ctx\) \{\s*const w = root\.plotW\s*const h = root\.plotH')) "BUG-002: biome/map/plot painting uses the same plot width/height and the rounded silhouette reuses frameRadius=Theme.radius (no hard-coded 12 or inset corner brackets); no 4px unpainted band"
Check (($mapText -match 'root\.viewCenterX = root\.curCX - dx \/ root\.plotW \* root\.curSpanX') -and ($mapText -match 'root\.viewCenterZ = root\.curCZ - dy \/ root\.plotH \* root\.curSpanZ') -and ($mapText -match 'const dx = root\.worldToX\(h\.x\) - mx') -and ($mapText -match 'const dy = root\.worldToY\(h\.z\) - my') -and ($mapText -match 'root\.plotX \+ root\.plotW \/ 2 \+ \(wx - root\.curCX\) \* root\.pxPerBlock')) "BUG-002: pan deltas, hit-testing and worldToX/worldToY use the same plot rect + pxPerBlock (no pointer/world offset)"

# --- BUG-003: no transparent/black hover start in SearchPage/MapPanel ------------
Check (($searchText -notmatch '"transparent"') -and ($searchText -notmatch '#00000000') -and ($mapText -notmatch '"transparent"') -and ($mapText -notmatch '#00000000') -and ($mapText -notmatch 'ColorAnimation|Behavior on color') -and ($searchText -notmatch 'ColorAnimation[^\n]*transparent')) "BUG-003: SearchPage/MapPanel contain no literal transparent/#00000000 hover start and MapPanel has no color animation (no transparent+ColorAnimation pair)"
Check (($searchText -match 'color: Theme\.alpha\(Theme\.surface, 0\)') -and ($searchText -match 'hovered \? Theme\.surfaceHover : Theme\.surface2') -and ($searchText -match 'rowMouse\.containsMouse \? Theme\.surface2 : Theme\.surface') -and ($searchText -match 'brMouse\.containsMouse \? Theme\.surface2 : Theme\.surface') -and ($searchText -match 'copyMouse\.containsMouse \? Theme\.brand100 : Theme\.surface2') -and ($searchText -match 'brCopyMouse\.containsMouse \? Theme\.brand100 : Theme\.surface2') -and ($searchText -match 'actionMouse\.containsMouse \? Theme\.brand800 : Theme\.brand700')) "BUG-003: remaining SearchPage hover ColorAnimations start from the opaque goal-family surface tokens (surface/surface2/brand50/brand100/brand700 -> hover), never transparent black; legend swatches use Theme.alpha(Theme.surface,0)"

# --- i18n: all new world-type strings have en + zh_TW ----------------------------
$transText = Read-Text (Join-Path $RepoRoot "scripts\i18n\translations.json")
$transObj = $transText | ConvertFrom-Json
$v0515Keys = @(
    "世界类型", "默认", "巨大化", "群系巨大化", "单群系 · 沼泽",
    "单群系·沼泽搜索需开启 GPU 加速（候选极多，CPU 不适用）。",
    "单群系·沼泽搜索请使用原生精准档（GPU）；完全穷举档不支持。",
    "世界类型作用于 Java 的群系地图与搜索：巨大化只改变地形高度，群系巨大化改变群系与气候布局；单群系仅支持沼泽，搜索需开启 GPU 加速。",
    "巨大化地形整体抬升：低 Y 上限（如 -40）通常没有命中，可调高 Y 上限。巨大化 + Y 上限>0 的 GPU 结果在 63/64 边界可能 ±1；需要精确请用 CPU 完全穷举档。"
)
$trBad = @()
foreach ($k in $v0515Keys) {
    $p = $transObj.PSObject.Properties[$k]
    if ($null -eq $p) { $trBad += "$k (missing)"; continue }
    $enProp = $p.Value.PSObject.Properties["en"]
    $twProp = $p.Value.PSObject.Properties["zh_TW"]
    $en = if ($null -ne $enProp) { [string]$enProp.Value } else { "" }
    $tw = if ($null -ne $twProp) { [string]$twProp.Value } else { "" }
    if ([string]::IsNullOrWhiteSpace($en) -or [string]::IsNullOrWhiteSpace($tw)) { $trBad += "$k (blank)"; continue }
    if ($k.Contains("%1") -and ($en -notmatch "%1" -or $tw -notmatch "%1")) { $trBad += "$k (%1)" }
}
Check ($trBad.Count -eq 0) ("i18n: all $($v0515Keys.Count) v0.5.15 world-type strings have non-empty en + zh_TW and matching %1 placeholders" + $(if ($trBad.Count -gt 0) { "; bad: " + ($trBad -join ", ") } else { "" }))

# --- B-001b: old preview-only strings are gone from the authoring file ------------
$oldPreviewKeys = @(
    "世界类型：%1 · 当前仅用于群系地图预览；搜索请切回「默认」。",
    "仅群系地图预览 · 请切回「默认」搜索",
    "世界类型搜索尚未支持：巨大化/单群系目前仅用于群系地图预览；请切回「默认」后再搜索。",
    "世界类型影响群系地图采样；搜索目前只支持「默认」。"
)
$oldPreviewLeft = @()
foreach ($k in $oldPreviewKeys) {
    if ($null -ne $transObj.PSObject.Properties[$k]) { $oldPreviewLeft += $k }
}
Check ($oldPreviewLeft.Count -eq 0) ("B-001b i18n: the 4 old preview-only world-type strings are removed from translations.json and replaced by the 3 new keys" + $(if ($oldPreviewLeft.Count -gt 0) { "; left: " + ($oldPreviewLeft -join " | ") } else { "" }))

# --- SMOKE: v0.5.15 world-type preview scenarios ---------------------------------
$wt75 = [regex]::Match($smokeText, 'Name = "smoke-75-worldtype-large"; Delay = 3800; Timeout = 30000; Env = @\{ WITCHFINDER_WORLD_TYPE = "1"; WITCHFINDER_SEED = \$knownSeed; WITCHFINDER_RADIUS = "30000" \}')
$wt76 = [regex]::Match($smokeText, 'Name = "smoke-76-worldtype-single"; Delay = 3800; Timeout = 30000; Env = @\{ WITCHFINDER_WORLD_TYPE = "2"; WITCHFINDER_SEED = \$knownSeed; WITCHFINDER_RADIUS = "30000" \}')
Check ($wt75.Success -and $wt76.Success -and ($wt75.Value -notmatch 'AUTOSTART') -and ($wt76.Value -notmatch 'AUTOSTART') -and ($smokeText -match 'WITCHFINDER_JAVA_MODE", "WITCHFINDER_FRAME_LOG", "WITCHFINDER_LOG", "WITCHFINDER_LOG_MODE",\s*"WITCHFINDER_WORLD_TYPE"')) "SMOKE: v0.5.15 adds delayed smoke-75-worldtype-large (WORLD_TYPE=1 + seed + radius, no autostart/search) and smoke-76-worldtype-single (WORLD_TYPE=2, same seed/range); WITCHFINDER_WORLD_TYPE is in the smoke hook cleanup list"
$wt77 = [regex]::Match($smokeText, 'Name = "smoke-77-worldtype-large-done"; Delay = 8000; Timeout = 45000; Slow = \$true; Env = @\{ WITCHFINDER_WORLD_TYPE = "1"; WITCHFINDER_SEED = \$knownSeed; WITCHFINDER_RADIUS = "10000000"; WITCHFINDER_AUTOSTART = "1" \}')
$wt78 = [regex]::Match($smokeText, 'Name = "smoke-78-worldtype-single-done"; Delay = 8000; Timeout = 45000; Slow = \$true; Env = @\{ WITCHFINDER_WORLD_TYPE = "2"; WITCHFINDER_SEED = \$knownSeed; WITCHFINDER_RADIUS = "262144"; WITCHFINDER_AUTOSTART = "1" \}')
Check ($wt77.Success -and $wt78.Success -and ($wt77.Value -notmatch 'WF_GPU_DISABLE') -and ($wt78.Value -notmatch 'WF_GPU_DISABLE')) "SMOKE: B-001b adds autostart GPU search scenarios smoke-77-worldtype-large-done (r10M) and smoke-78-worldtype-single-done (r262144), no WF_GPU_DISABLE"
$wt79 = [regex]::Match($smokeText, 'Name = "smoke-79-worldtype-amplified"; Delay = 3800; Timeout = 30000; Env = @\{ WITCHFINDER_WORLD_TYPE = "3"; WITCHFINDER_SEED = \$knownSeed; WITCHFINDER_RADIUS = "30000" \}')
Check ($wt79.Success -and ($wt79.Value -notmatch 'AUTOSTART')) "SMOKE: B-001c adds delayed smoke-79-worldtype-amplified (WORLD_TYPE=3 + seed + small range, no autostart/search)"
$wt80 = [regex]::Match($smokeText, 'Name = "smoke-80-worldtype-amplified-done"; Delay = 8000; Timeout = 45000; Slow = \$true; Env = @\{ WITCHFINDER_WORLD_TYPE = "3"; WITCHFINDER_SEED = \$knownSeed; WITCHFINDER_RADIUS = "262144"; WITCHFINDER_AUTOSTART = "1" \}')
Check ($wt80.Success -and ($wt80.Value -notmatch 'WF_GPU_DISABLE')) "SMOKE: B-001c adds autostart smoke-80-worldtype-amplified-done (WORLD_TYPE=3, r262144, GPU fast; may be zero hits)"
$wt81 = [regex]::Match($smokeText, 'Name = "smoke-81-worldtype-amplified-hit"; Delay = 8000; Timeout = 45000; Slow = \$true; Env = @\{ WITCHFINDER_WORLD_TYPE = "3"; WITCHFINDER_SEED = \$knownSeed; WITCHFINDER_CENTER_X = "-131056"; WITCHFINDER_CENTER_Z = "-26624"; WITCHFINDER_RADIUS = "4096"; WITCHFINDER_LOWY_MAX = "70"; WITCHFINDER_AUTOSTART = "1" \}')
Check ($wt81.Success -and ($wt81.Value -notmatch 'WF_GPU_DISABLE')) "SMOKE: B-001c adds autostart smoke-81-worldtype-amplified-hit (real 26.3 hit at -131056,-26624; Ymax=70; GPU generic small range)"
$typesCppText = Read-Text (Join-Path $RepoRoot "src\core\model\types.cpp")
Check (($typesText -match 'Amplified = 3,') -and ($typesText -match 'case static_cast<int>\(WorldGenType::Amplified\):\s*return WorldGenType::Amplified;') -and ($typesText -match '0 = default, 1 = LargeBiomes, 2 = SingleSwamp, 3 = Amplified') -and ($typesCppText -match 'config\.worldType\) < 0 \|\| static_cast<int>\(config\.worldType\) > 3') -and ($typesCppText -match 'worldType must be 0, 1, 2, or 3')) "B-001c: WorldGenType::Amplified=3; worldGenTypeFromInt maps 3; validateSearchConfig allows Java 0..3 (Bedrock still Default only)"
Check (($typesText -match 'kGpuGenericMaxRegionsAmplified = 2000000') -and ($bridgeText -match 'const std::int64_t genericRegionCap =\s*worldType_ == 3 \? kGpuGenericMaxRegionsAmplified : kGpuGenericMaxRegions;') -and ($searchText -match '巨大化地形整体抬升：低 Y 上限（如 -40）通常没有命中，可调高 Y 上限。巨大化 \+ Y 上限>0 的 GPU 结果在 63/64 边界可能 ±1；需要精确请用 CPU 完全穷举档。')) "B-001c: amplified GPU generic region cap is 2,000,000 (default radius allowed; larger rejected); bridge uses it for worldType 3; Amplified UI warns about raised terrain / empty low-Y and the pre-existing GPU 63/64 ±1 boundary"

# --- v0.5.15 BUG-001 / BUG-003 / BUG-004 sentinels ---------------------------
$fieldText = Read-Text (Join-Path $qmlDir "components\Field.qml")
Check ($fieldText -match 'objectName:\s*"wfFieldInput"' -and $fieldText -match 'anchors\.fill:\s*parent' -and $fieldText -match 'leftPadding:\s*9' -and $fieldText -match 'activeFocusOnPress:\s*true' -and $fieldText -match 'selectByMouse:\s*true' -and $fieldText -match 'onAccepted:\s*root\.editingFinished\(\)' -and $fieldText -notmatch 'anchors\.verticalCenter:\s*parent\.verticalCenter\s*\n\s*anchors\.leftMargin' ) "BUG-001: Field TextInput fills the whole field rect (leftPadding 9, activeFocusOnPress, selectByMouse, Enter-only kept) so lower-half/padding clicks focus"
$updateText = Read-Text (Join-Path $qmlDir "components\UpdateOverlay.qml")
Check ($updateText -match 'stateIconWrap' -and $updateText -match 'RotationAnimator on rotation' -and $updateText -match 'running:\s*root\.checking' -and $updateText -match 'SequentialAnimation\s*\{[\s\S]{0,120}running:\s*root\.checking') "BUG-004: UpdateOverlay checking state has a real animated spinner (RotationAnimator) + pulse, both gated on root.checking and reset when stopped"
$hoverBad = @()
foreach ($f in $qmlFiles) {
    $t = Read-Text $f.FullName
    foreach ($m in [regex]::Matches($t, '(?:containsMouse|hovered)[^\n]{0,140}\?\s*[^\n]{0,100}:\s*"transparent"')) {
        $hoverBad += ($f.Name + ": " + $m.Value.Trim())
    }
}
Check ($hoverBad.Count -eq 0) ("BUG-003: no hover (containsMouse/hovered) color falls back to transparent/black across all QML" + $(if ($hoverBad.Count -gt 0) { "; bad: " + ($hoverBad -join " | ") } else { "" }))
Check ($fieldText -match 'Theme\.alpha\(Theme\.surfaceHover,\s*0\)' -and (Read-Text (Join-Path $qmlDir "components\AppButton.qml")) -match 'Theme\.alpha\([^\n]+,\s*0\)' -and (Read-Text (Join-Path $qmlDir "Main.qml")) -match 'Theme\.alpha\(Theme\.sidebarHover,\s*0\)') "BUG-003: hover transitions start from Theme.alpha(target,0) (same RGB, alpha 0) instead of transparent black (Field/AppButton/Main verified)"

# --- B-003: 1.18–1.20.6 Java version support (unreleased) -------------------
$vrText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\version_registry.cpp")
$gateText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\gate263.c")
$gateHText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\gate263.h")
$predText = Read-Text (Join-Path $RepoRoot "src\core\worldgen\java263\java263_predictor.cpp")
$gpuText = Read-Text (Join-Path $RepoRoot "src\core\gpu\java263_opencl.cpp")
Check (($vrText -match '\{7, Platform::Java, "1\.20–1\.20\.6"') -and ($vrText -match '\{8, Platform::Java, "1\.19\.3–1\.19\.4"') -and ($vrText -match '\{9, Platform::Java, "1\.19–1\.19\.2"') -and ($vrText -match '\{10, Platform::Java, "1\.18–1\.18\.2"') -and ($bridgeText -match 'return versionId >= 0 && versionId <= 10;')) "B-003: version registry adds old Java groups 7=1.20–1.20.6, 8=1.19.3–1.19.4, 9=1.19–1.19.2, 10=1.18–1.18.2; bridge accepts ids 0..10 (11 native Java groups)"
Check (($gateHText -match 'GATE263_TREE_18 6' -and $gateHText -match 'GATE263_TREE_192 7' -and $gateHText -match 'GATE263_TREE_194 8' -and $gateHText -match 'GATE263_TREE_120 9') -and ($gateText -match 'biome18_lookup' -and $gateText -match 'biome192_lookup' -and $gateText -match 'biome194_lookup' -and $gateText -match 'biome120_lookup') -and ($predText -match 'case 7: return GATE263_TREE_120' -and $predText -match 'case 10: return GATE263_TREE_18') -and ($gpuText -match 'TreeBuffers trees\[10\]' -and $gpuText -match 'tree >= 10')) "B-003: old RTree dispatch wired CPU+GPU (trees 6..9 = 18/192/194/120; predictor ids 7..10; GPU tree cache 10 slots)"
Check (($predText -match 'versionId >= 0 && versionId <= 6\) \{[\s\S]{0,800}34, 12, 94251327') -and ($predText -match 'versionId >= 0 && versionId <= 7\) \{[\s\S]{0,400}34, 8, 83469867') -and ($predText -match 'versionId >= 0 && versionId <= 9\) \{[\s\S]{0,400}24, 8, 20083232')) "B-003: early-risk structure existence gates: trial_chambers only ids 0..6, trail_ruins ids 0..7, ancient_city ids 0..9 (no false old-version risk flags)"
Check ((Read-Text (Join-Path $RepoRoot "src\ui\qml\components\HelpOverlay.qml")) -match '全部 11 个版本组' -and (Read-Text (Join-Path $RepoRoot "src\ui\qml\components\HelpOverlay.qml")) -match '1\.18–1\.18\.2' -and $bridgeText -match '1\.18–1\.18\.2') "B-003: UI/help/exact-tier hint updated from 7 to 11 Java groups including 1.18–1.20.6"
Check (($vrText -match '"26\.4–26\.4\.1"') -and ($bridgeText -match '26\.4–26\.4\.1') -and ((Read-Text (Join-Path $RepoRoot "src\ui\qml\components\HelpOverlay.qml")) -match '26\.4–26\.4\.1') -and ((Read-Text (Join-Path $RepoRoot "docs\USAGE.md")) -match '1\.18–26\.4\.1')) "B-004: official Java 26.4.1 merged into id6 group label 26.4–26.4.1 (help/bridge/registry/USAGE), all 34 official releases ≥1.18 covered by 11 groups"

if ($script:failures -eq 0) {
    Write-Host "`nUI STATIC CHECKS PASSED ($($script:checks) checks)" -ForegroundColor Green
    exit 0
}
Write-Host "`n$($script:failures) UI static check(s) FAILED ($($script:checks) checks)" -ForegroundColor Red
exit 1
