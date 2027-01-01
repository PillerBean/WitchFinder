# Changelog

All notable changes to this project are documented in this file.
Format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/).

## [Unreleased] - 2027-01-01 (B-005 residual fix)

### Fixed — Java terrain residuals (commit only, not released)

- Re-audited residual counts with a **clean 3×3-interior** oracle scope (144 chunks/version): most previously reported
  "legacy 8 / default 70 columns" were 5×5 forceload outer-ring/boundary artifacts, not model errors.
- **Legacy double boundary density**: new `src/core/worldgen/java_legacy/` (archived legacy-double density sources +
  amplified tables/slide, `lgl_` symbol prefix) is used for old era only when |d263 float final_density| ≤ 1e-4. Fixes
  far default (2010,-1993#43: 68→69), amplified -784239,854357#250 (65→64), 908437,-1128692#121 (241→182).
- **spread263 source conversion**: call to `FlowingFluid.getNewLiquid` was missing the vanilla below check. A spread
  target becomes source only with >=2 source neighbours AND (solid below OR same-fluid source below); previously a
  filled hole over air was wrongly promoted to source, causing the 2 residual default columns (1824390,-784961#216,
  1824391,-784959#186: 63→62; 938,-174 control unchanged). Both local and 3×3-region paths fixed; applies to 26.3 too
  (its real default values are also 62).
- Evidence after fix: old 1.19.4/1.20.6 default interior144 = 0; old 1.19.4/1.20.6/1.21.5 amp interior144 = 0;
  1.21.5 amp401 = 0/102,656; 1.21.5 default five regions = 0/288,000; 1.19.2 real (features-on, retried successfully)
  strict-clean85 = 0/21,760; 1.18.2 feature-on default16 = 0 (tree-only diffs); 26.4 amp401 unchanged 0. One new 5×5 edge
  column remains (`-853420,-1369461#186`, old/26.3 real 25 vs model 63; boundary-context suspicion, not root-caused).
- Tests: `testB003LegacyResidualFix` (9 oracle full-chunk hashes + 938 spread control); core 3785 PASS; flow PASS.
  No version bump,
  no package/tag/release. Details: docs/BACKLOG.md round 7, docs/research/java-old-versions-support.md.

## [Unreleased] - 2027-01-01

### Added — B-004 Java 26.4.1 coverage (commit only, not released)

- 26.4.1 was released 2026-12-17 (official latest); previous docs wrongly kept saying "RC only". Registry now labels
  the id6 group **`26.4–26.4.1`** (MC_26_4 / btree264; default id6 unchanged; `WITCHFINDER_VERSION=26.4` still resolves).
- Verified 26.4.1 client/server: `data/minecraft/worldgen/**` 1195 files **byte-identical** to 26.4, dimension_type/tags
  identical; only new `ClearLevelChunkHeightmapsFix` datafix + unrelated fixes, no Climate/Noise/RTree/ChunkGenerator
  class changes → same algorithm group. No separate real 26.4.1 server oracle was run.
- Coverage audit: current Mojang release list has 34 official releases ≥1.18 (1.18…26.4.1); all 34 map to 11 groups
  (snapshots/RC not in scope). Verification is tiered: 26.3/26.4(+26.4.1 data)/26.2/26.1.2/1.21.3–1.21.5/1.19.4/1.20.6 have
  real amplified or default/amp oracles; 1.18.2 is feature-on partial; **1.19–1.19.2 has no completed real server oracle**
  (shared 1.19.4 data assumption); old RTrees are structural+known-hit validated, not full NBT-biome validated; old real
  hut/HPos and old Large/Single real worlds were not run.
- UI version lists/About/Help/LowY/exact-tier hint/i18n/README/USAGE/docs updated to `26.4–26.4.1`; static sentinels added.
  Details: docs/research/java-old-versions-support.md, docs/BACKLOG.md round 6.

## [Unreleased] - 2026-12-31

### Added — B-003 remaining Java versions 1.18–1.20.6 (commit only, not released)

- Java now supports **11 groups** (was 7): appended ids 7..10 = `1.20–1.20.6`, `1.19.3–1.19.4`,
  `1.19–1.19.2`, `1.18–1.18.2` (MC_1_20_6/1_19_4/1_19_2/1_18_2). Existing ids/default unchanged;
  default remains 26.4. UI/help/About/LowY/exact-tier hint/i18n updated to 11 groups.
- New real RTrees from cubiomes tables: `biome_lookup_{18,192,194,120}` (10-ary 8421/8438; 6-ary 9112);
  gate tree ids 6..9, GPU export + `trees[10]` (order-10 path exercised); predictor 7..10; cubiomes map/biome;
  `mc_for_version_id` + early-existence gates fixed (trial_chambers only ids 0..6, trail_ruins 0..7,
  ancient_city 0..9; previously old hits could get false trial flags).
- Real server oracles (seed -143551518615525778): 1.19.4/1.20.6 **default & amplified 16/16 sample chunks 0 diff**
  (hashes 0x0862f8bfda266577 / 0x951cc8bd72fc849c); 1.19.4 amplified 150-chunk sample 0 diff; 1.20.6 amplified
  200-chunk sample 1 legacy −7 col. 1.20.6 default 1345 chunks: 70 cols/24 chunks legacy residual (0.020%, mostly
  ±1, a few cave/fluid −43/−38/−15; same columns on 1.19.4); 1.19.4 200-chunk sample 1 col −1. 1.18.2 default
  (inline worldgen, features on): 8 clean sample chunks 0 diff; 120 land chunks only 2 oracle<model cols (same
  −38 legacy cave column; −1) vs 879 feature-added cols → no structural 1.18 divergence observed; shared engine
  retained, residual documented. LargeBiomes normal vs large splines numerically equal (verified; no table change).
- Known default hit (15008,−54,−2784) found by CPU fast/exhaustive and GPU fast in all four old groups; early
  flags clean. Core `testB003OldJavaVersions` (+61 checks) → **3757 checks PASS**; `testB002VersionAdaptation`
  amplified hash loop extended to 11 groups.
- Not done/limits: old real hut/HPos server validation (terrain-only + known-hit search only); full NBT biome
  validation for old RTrees (structural + known-hit gate only); 1.19.2 real world (inline, assumed equal to 1.19.4);
  1.18/1.18.1 not separately oracled; old Large/Single real oracle; no version bump/package/tag/release.
  Details: docs/research/java-old-versions-support.md.

## [Unreleased] - 2026-12-28

### Added — B-002 other Java version groups' world-type/terrain oracle adaptation (commit only, not released)

- Audited/reverse-checked `26.4 / 26.2 / 1.21.6–26.1.2 / 1.21.5 / 1.21.4 / 1.21–1.21.3` against 26.3 for
  Default/LargeBiomes/SingleSwamp/Amplified generation code & data. Amplified spline values, slide
  constants and offsetToDepth are identical in every version; 26.4 adds only the UpscaleFunction
  wrapper (existing `upscale264` reproduces it). Legacy 26.2 differs only by `0.64` placement & flat_cache
  (26.2 oracle == 1.21.5); 1.21.9 PSL form is equivalent and not a gate/HPos input; large splines ==
  default + large climate; single preset = overworld terrain. **No new tables/engine/production profile.**
- Real amplified terrain oracles (seed -143551518615525778, frozen terrain-only): all six groups 0 diff on
  the 16 sampled chunks (4096 cols). 26.4 C v6 vs real 401 chunks = 0/102,656 (three ±1 cols reproduced
  by upscale264); legacy = 2/102,656 common + full 1.21.5 world 8/344,320 cols (legacy double/order ULP
  branch flips; documented residual, no legacy engine).
- Real amplified worlds (structures on): 1.21.3/1.21.4/1.21.5 each 21 real swamp huts (13 in the 16 sampled
  5×5 regions + 8 predicted candidate hits, HPos 63..137); CPU exhaustive (v5/v4/v3) matches all 21/21
  HPos+BB origins. 26.1.2/26.2/26.4 real worlds each have 32 real swamp-hut hits (28 common with 26.3 real +
  4 un-loaded candidate centres; 8/8 predicted candidates exact); CPU exhaustive (v2/v1/v6) matches all
  32/32, including the 26.4 upscaled path (HPos/BB identical across versions). All seven versions predict
  the same 8 candidates around (-131048,-26616), and 26.4's 32 hits are validated against 26.3's 28.
- Real LargeBiomes terrain-only oracles (1.21.5/26.2/26.4, frozen): 16 sampled chunks 0 diff in all three;
  1.21.5 (433 chunks) & 26.2 (400) 13 cols/5 chunks ±1, 26.4 (400) 11 cols/3 chunks ±1 (the known 26.4
  default residual chunks); no large-specific formula change. Large real hit/HPos for other versions not
  sampled (gate = per-version RTree + large climate; 26.3 real large 5/5 & 26.4 cubiomes gate retained).
- New tools: `tests/version_terrain_probe.cpp` (+ `--gpu-columns`), `tests/version_search_probe.cpp`,
  CMake targets; core `testB002VersionAdaptation()` (+55 checks): 7-version 16-chunk amplified oracle hash
  `0x951cc8bd72fc849c`, 26.4 upscale-sensitive columns, real hit (-12547840,63,13669712) in all 7 groups,
  7-version LargeBiomes oracle hash (v6 0x35233e72129030ff, legacy 0x0dcc5188d8b40650).
  **Core tests 3562 checks PASS (39s)**; no full smoke/benchmark/frame run; no version bump/package/tag.
  Details: [docs/research/java-versions-worldtype-adaptation.md](docs/research/java-versions-worldtype-adaptation.md).

## [0.5.15] - 2026-12-27

### Added — world types (LargeBiomes / SingleSwamp / Amplified) + GPU world-type search; Fixed — BUG-001..004

Full release notes: [docs/release-notes-v0.5.15.md](docs/release-notes-v0.5.15.md). 1.0.0 前仍按快速自检（未跑全量 72 smoke / 全量 benchmark / 帧探针）。

- **BUG-001**: `Field.qml` TextInput now fills the whole field rect (`anchors.fill`, `leftPadding: 9`,
  dynamic rightPadding, `activeFocusOnPress`), so clicks/drags anywhere in the field (including the
  lower half and padding) focus it; clear button still sits above (`wfFieldClear`), Enter-only and
  `selectByMouse` preserved. Offscreen qmltestrunner probe: 15 passed (center/lower/left/right/corner
  focus, typing after lower click, clear keeps focus, drag select, Enter once, disabled, invalid).
- **BUG-002**: `MapPanel` plot is the single geometry source (`plotX/Y=0`, full width/height), both
  Canvases and MouseArea align to it, root + `mapCard` clip, rounded silhouette uses `Theme.radius`
  (removed old 4px bands/corner marks), fixed 44px legend slot stabilizes map height so async biome
  legend no longer jumps. Offscreen checked at 1280×860 and 1000×650.
- **BUG-003**: hover/focus color animations no longer start from transparent black: all hover
  `"transparent"` starts replaced by `Theme.alpha(target,0)` (Field clear, AppButton ghost, Main nav
  + sidebar, SettingsPage categories, ActivityDock tabs, AppComboBox selected); SearchPage/MapPanel
  had no transparent+ColorAnimation (static swatches now `Theme.alpha(Theme.surface,0)`); static
  sentinel forbids hover→transparent across QML.
- **BUG-004**: `UpdateOverlay` checking indicator is now animated: state icon wrapper with
  `RotationAnimator` (0→360, 900 ms ∞, `running: root.checking`, reset on stop) + opacity pulse
  (1.0↔0.6, 2×600 ms); no new strings.
- **B-001a (world-type state + biome map)**: `WorldGenType` Default / LargeBiomes (cubiomes
  `LARGE_BIOMES`; biomeAt + isViableSwampHut share the large `bn`) / SingleSwamp (biome id 6).
  `QmlBridge.worldType` persisted `search/worldType`, resets session on change, not reset by
  resetPreferences, kept across platform switch, Bedrock map uses default. SearchPage adds a
  Java-only world-type selector (默认/群系巨大化/单群系·沼泽; disabled while running/cancelling/GPU
  probing) + map header pill; `MapPanel.worldType` in tile cache key and resets biome on change;
  `WITCHFINDER_WORLD_TYPE` QA hook. (The earlier preview-only banner/block was removed in B-001b.)
- **B-001b (world-type search + GPU)**: `SearchConfig.worldType` flows through `runSearch` to CPU
  fast/exhaustive and GPU fast. **LargeBiomes**: `*_large` climate noises (temperature / vegetation /
  continentalness / erosion; offset+ridge unchanged) in CPU staged/volume climate and GPU fast/strict
  climate packs; GPU density pack switches the 4 climate ids; `estimateFrameY` uses `LARGE_BIOMES`
  terrain noise; erosion-gate upper 1.30 is removed for large (tree only needs erosion>0.54995) on
  CPU/GPU. **SingleSwamp**: biome gate always passes (gate/precheck/bool=1, biome=6; CPU fast skips
  climate prechecks); GPU `swamp_indices` bypasses climate and writes every placement candidate,
  then the existing entrance/PSL/probe/baseheight pipeline runs on all of them; `gateCandidates`
  single returns all 1; `pairCap=min(totalGrid,64M)` (overflow errors, never truncates); terrain/PSL/
  HPos use default climate. **UI**: single-swamp search is GPU-fast only (`singleSwampFastOnly` for
  exhaustive, `singleSwampNeedsGpu` when GPU is off; LargeBiomes is never blocked; old
  `worldTypeUnsupported` removed); new description + single-block hints; i18n 733.
- **Verification (B-001b)**: core **3182** (+94: large climate/gate vs cubiomes 26.4 oracle default
  180 + Large 180 samples, 0 mismatches; single bypass; config validation; search API restore);
  headless `witchfinder_worldtype_probe` **19/19 PASS**: LargeBiomes knownSeed r10M GPU fast 1 hit
  (-8,525,104, 3,189,856, Y=-47) 1.29 s, GPU fast == CPU fast (r4096/r1M neighbourhood), CPU
  exhaustive contains fast hits; SingleSwamp canonical r262144 GPU fast 2 hits (15008,-2784,Y=-54;
  -256720,86384,Y=-41) 0.28 s, GPU fast == CPU fast on the whole range (2==2) and both
  neighbourhoods, exhaustive contains; default r262144 unchanged (swamp 13976 / entrance 58 / base 1
  / hit 1); r1M 4 hits 0.47 s, r3M 42 hits 1.56 s, r10M 379 hits 15.2 s. Offscreen smoke adds
  smoke-77-worldtype-large-done (r10M, 1 hit) and smoke-78-worldtype-single-done (r262144, 2 hits).
- Tests: core **3182**, UI static **207**, i18n **733** (sources 733), benchmark 60/60, bridge probe
  11 scenarios/125 checks, worldtype probe 19 checks, offscreen smoke 8 scenes/59 checks (01, 05, 60,
  75, 76, 77, 78, 12), quick 236 checks. `flow.ps1` builds before quick (i18n qm freshness), accepts
  `-AllowOtherGui` for offscreen smoke when the user's app is open, and runs the worldtype probe when
  world-type/search/GPU/bridge/QML-search files change. Evidence `_scratch/flow/20261227-225930/`.
- **B-001c — Amplified (巨大化) real implementation, strictly from 26.3 game reverse engineering**
  (user 2026-12-27: Amplified changes terrain only; LargeBiomes mostly biomes + slight terrain change;
  base on game RE):
  - `overworld_amplified/{offset,factor,jaggedness}.json` (26.3 client data) flattened to 120
    nodes/498 floats/249 children (roots 0/74/108; generator reproduces default table bit-exact);
    `slideOverworld(amplified=true)`: top gradient 304→320, bottomTarget 0.4 (default 240→256 /
    0.1171875); PSL/upperBound/findTopSurface/final density/aquifer/baseheight/HPos all follow.
    Climate/biome remains default; **depth uses amplified offset** (`overworld_amplified/depth`) so
    `gate263_climate np[4]` and GPU RTree gate use amplified depth (52 RTree flip points verified).
    GPU density + strict PSL kernels get amplified tables/slides; amplified uses default seed packs;
    `kGpuGenericMaxRegionsAmplified=2,000,000` (covers default r262144, r400000/full map rejected)
    and a 100,000 generic swamp-candidate cap; CPU fast/exhaustive and GPU fast accept worldType 3.
  - **26.3 real server oracle** (headless, seed -143551518615525778, preset proof amplified /
    large_biomes / overworld in `world_gen_settings.dat`): amplified terrain **401/401 chunks
    bit-exact**, 13/13 real swamp-hut HPos+BB exact, 15/15 lowest candidates (HPos=63) real huts,
    8/8 gate-failed negative controls have no hut; 28 real amplified hits HPos 63..137, **no ≤-40**
    (raise Y max; UI warns). Real hit (-131056,-26624,Hpos=63): r4096 Ymax70 GPU 8 == CPU fast 8 ==
    CPU exhaustive 8. LargeBiomes re-checked: `overworld_large_biomes` canonical == default trees;
    real large 5/5 HPos/BB/gate exact, 397/400 heightmap chunks (3 in default-hit clusters).
    Default frozen terrain 16/16 samples exact and 13/13 real HPos/gate exact; 358/401 full with
    residual 43 only in default-hit Chebyshev≤2 clusters (154 surface-fluid chunks; carver/aquifer/
    fluid effect, not a formula regression). Earlier 9/16 default mismatch was post-tick fluid flow
    in the oracle world, fixed with `/tick freeze` (HPos semantics = Java int total/count truncation).
  - UI: four choices 默认/巨大化(3)/群系巨大化(1)/单群系·沼泽(2), value→index mapping, label, map
    pill, amplified warning (low-Y usually empty; GPU Y>0 63/64 ±1 caveat; prefer CPU exhaustive);
    i18n 735; static 212; new smoke-79 (map), smoke-80 (r262144 low-Y → 0 hits), smoke-81 (real hit
    neighbourhood → 8 hits at Y63).
  - **Final gate** (once, headless, no window; `scripts/flow.ps1`): build → quick **241** (static
    **212**, i18n 24/**735**) → core **3507** → java/coverage probes → benchmark 60/60 → bridge
    11/125 → worldtype probe **27/27** → offscreen smoke **10 scenes/73 checks**
    (01,60,75,76,77,78,79,80,81,12). Evidence `_scratch/flow/20261227-234116/`,
    `_scratch/java263/oracle_amp/oracle.json`, `_scratch/runs/20261227-amplified/`.
  - Not done/limits: real oracle is 26.3 only (26.4 same-tree CPU small-range parity 8==8, no 26.4
    real server; older version groups not re-oracle'd for amplified); amplified low-Y ruled out only
    for this seed ±131072 + 28 real hits (full-map/other seeds not exhaustive); GPU generic Y>0
    remains the pre-existing lossy HPos proxy (±1 at 63/64 sea-level boundary; r262144 Ymax70 GPU
    7173 vs CPU fast 7183) and is capped at 2M regions; CPU fast also lossy (Ymax80: 36 vs exhaustive
    37) — CPU exhaustive is the exact tier; amplified map uses default biome layout (amplified depth
    can rarely flip a surface biome boundary; search gate is exact); full 72-scene smoke/full
    benchmark/frame probe not run; no version bump/package/tag/release. Dist portable exe is synced
    separately by the delivery step (not a release).

## [0.5.14] - 2026-12-23

### Fixed — all v0.5.13 audit findings (CORE-01~06, APP-01~19) + W-01

- **CORE**: CORE-01 zoom corner table 5×5→6×6 (stack OOB + swamp mask; 81×81 diff=0 vs 6×6 ref; only
  4 chunks / 5 columns height ±1 corrected; target oracle heights unchanged); CORE-02 outpost frequency
  block coords (`flags 0→0x40`, hposRisk 0→1 on 5/5 probes); CORE-03 GPU probe failure no longer cached
  (`deviceTried/tried` cleanup + full retry; QA `WF_GPU_FAIL_RUNTIME_ONCE=1`; probe→success→cached→GPU
  search usedGpu=1 hits=1); CORE-04 live hits via atomic across CPU parallel/single/GPU host (mid-event
  hits 0→1; 33-hit run 9→31→33; maxResults semantics kept); CORE-05 stale comments; CORE-06 `nextInt`
  signed-overflow UB → non-overflow Java-equivalent compare (CPU unchanged; GPU old UB "first draw
  accepted" fixed → full-map raw swamp 183,945,393→183,945,392, downstream counts/hits identical).
  Hits identical on CPU default/r1M/r10M (1/1/12) and GPU default/r10M/full −10/−40 (1/12/68/11).
- **APP**: APP-01 central `gpuChanged` snapshot (`gpuNotifyKey/refreshGpuChanged`, 7 transitions each
  exactly +1 emit); APP-02 real DEBUG events via `debugLog/logSettingChange` (Brief hides, Detailed/All
  include; 164 DEBUG lines in real log); APP-03/19 env `WITCHFINDER_LOCALE/LOG/LOG_MODE` and saved locale
  applied before initLogging/startup log/first probe (English startup line + GPU detection started);
  APP-04 all LogBus strings i18n; APP-05/06/07 Help/LowY updated performance (0.082–0.107 s 12T, 0.336–0.358
  s 1T), quick radius available/custom presets not, editable Y range −64..320, dynamic version; APP-08
  update errors i18n; APP-09 102+unknown biome labels localized while keeping canonical ids; APP-10
  progress/log follow semantics; APP-11 terminal welcome refresh on locale change; APP-12 radius validation
  on platform switch; APP-13 gpuProbing no longer red range error + button text; APP-14 feedbackLog capped
  at 2000 in sync; APP-15 running `seed` command message; APP-16 GpuProbeGate bounded shutdown (≤130 ms)
  + detach (cold probe 8.3 s → close wall 0.78–2.8 s; no UAF); APP-17 package strict required docs/release
  notes, exe kAppVersion/freshness in -SkipBuild, Seeds artifact guards (27/27 fixture); APP-18 test gaps:
  core 2797 (+180), static 181 (+37), headless `tests/bridge_probe` 11 scenarios/125 checks (independent
  CMake, restores QSettings/env/OpenCL cache), smoke +2 (`smoke-73-settings-legacy-page2`,
  `smoke-74-activity-log-detailed`); W-01 benchmark expectations fixed (−55→−54; consistency restored
  `--max-results 0` → full 33 hits; -Quick 60/60, full 60/60, FullScaling 63/63; `-WithBenchmark` usable).
- **i18n/tests**: 594→**726** strings (+139/−7: 7 rewritten Help/LowY/About, 29 debug/error/terminal, 103
  biome labels); i18n 25/726; static **181**; headless bridge **125**; offscreen full smoke **72 scenarios /
  508 checks** (no window, QT_QPA_PLATFORM=offscreen + QT_QUICK_BACKEND=software; 1280×860, pairwise
  distinct, stderr empty); selfcheck quick **210 checks/5.2 s**, standard **3267 checks/1m07s** incl. bridge
  stage; benchmark 60/60; package 27/27 fixtures + zip verify. New QA env `WF_GPU_FAIL_RUNTIME_ONCE=1`.
  New docs `bug-audit-v0.5.14-fixes.md`, release notes.
- **Known limits**: CORE-01 4 chunks height changes outside old 675-chunk oracle; CPU full-map not rerun
  (r10M tested, hits same); APP-10 no real wheel injection; APP-16 detach relies on process exit to stop
  an in-flight OpenCL build (no driver cleanup guarantee); APP-08 no real network failure injection.

## [0.5.13] - 2026-12-23

### Removed — standalone seed-list / batch-screening page (permanent, not developed further)

- Deleted `src/ui/qml/pages/SeedsPage.qml` and its build/dist/qmldir copies; no batch filtering,
  TXT import or CSV export planning remains; single-seed search is the only search entry.
- `Main.qml`: only `searchComp` (SearchPage) + `settingsComp` (SettingsPage); sidebar 2 items,
  no preview tag; `pageTitle` 2 entries; `switchPage` clamps 0..1; `WITCHFINDER_PAGE=1` is Settings
  and legacy `=2` clamps to Settings (screenshot-verified for both). Help says the seed list was
  removed and will not be developed further.
- i18n 648→594 messages (54 Seeds strings removed, 1 new Help string; automatic prune); QML
  preview/planned markers 29→5; `docs/images/screenshot-seeds.png` removed; docs/README/USAGE/
  architecture updated to 2-page UI. Historical notes/archive kept as history.
- Tests: UI static **144** (3 Seeds preview assertions replaced by 3 removal/two-page assertions;
  marker threshold 28→4); smoke removes `smoke-08-seeds-page`, Settings scenarios PAGE 2→1 (expected
  494 checks / 70 scenarios; **full 70-scene rerun was skipped to stop popping windows on the user's
  desktop** — targeted 5 scenes/38 checks on build + workflow 4 scenes/31 checks PASS; v0.5.12 full
  71/501 PASS); core **2617** unchanged.

### Added — read-only bug audit (not fixed) + self-check/packaging workflow

- `docs/bug-audit-v0.5.13.md` (+ `-core.md`, `-app.md`): two independent read-only audits, **25
  findings (P1×1, P2×5, P3×19), none fixed in this release**. Highlights: CORE-01 P1 zoom 5×5→6×6
  corner table OOB + swamp mask/height ±1 (fast & exhaustive share it); CORE-02 outpost frequency
  chunk-vs-block coords; CORE-03 GPU probe `tried` never resets on failure (retry returns old error);
  CORE-04 Java live hits always 0 during search; APP-01 platform/search-mode switch doesn't emit
  `gpuChanged`; APP-02 Detailed log / All filter have no real DEBUG events; APP-03/04 saved-locale
  ordering and bare-Chinese LogBus strings; APP-05~07 stale Help numbers/range-preset/Y≤−40 claims;
  APP-17 packaging gaps; APP-18/19 test blind spots. Evidence/repros: `_scratch/bug-audit-v0513/`.
  Workflow testing added **W-01**: official `benchmarks/benchmark.ps1` expectations are stale
  (−55 vs actual −54; 33 vs actual 10 hits → 8/60 FAIL, pre-existing); not fixed, so
  `-WithBenchmark` stays disabled until updated; use CLI/`_scratch/opt-harness` for algorithm rounds.
- `scripts/selfcheck.ps1` (PS 5.1, ~1,790 lines, self-contained) + `docs/dev-workflow.md`:
  layered self-check/packaging workflow. `quick` (~4.6–5 s, 173 checks: version/worktree/static/
  i18n; no build/GUI) → `standard` (build + i18n + core 2617 + coverage 134 + Java probe + targeted
  smoke; ~3–4 min) → `release` (full smoke + package + zip/SHA/doc/byte hashes + extracted i18n +
  extracted 5-scene smoke; 10–14 min). Opt-in `-WithFrameProbe`/`-WithBenchmark`, quiet window/lock,
  fail-fast exit codes, logs/summary/selfcheck.json, no hard-coded counts/pages/version. Docs cover
  change→tier routing, what replaces manual checks, remaining blind spots, future CI/golden work.

## [0.5.12] - 2026-12-23

### Performance — CPU/GPU Java search algorithms, no result changes

- **CPU fast tier (5 kept changes)**:
  - provable erosion partial-sum early-exit gate (`nz263_get_xz_gate_h` / `d263_climate_erosion_gate`,
    B=1.10f, universal perlin bound 1.0364 + margin; 8→4.09 erosion Perlins per candidate; fast tier
    only, exhaustive untouched; 16.3M-candidate calibration mismatch=0);
  - Perlin micro-opts: 256→512 mirrored perm table (no mask), equivalent pair-by-pair lerp tree
    (perlin 15.4→13.5 ns, climate_begin 232→177 ns); inline exact floor for |x|<2^31;
  - `d263_final_chunk`/`d263_final_col` per-(bx,bz) corner cache for spline/jagged reused across all
    49 y samples (`final_chunk` 5.39→2.62 ms, target finalize 44.6→33.4 ms); bit-identical 6.7MB dump;
  - dynamic band scheduling: `workers×8` contiguous gx bands claimed atomically, merged + sorted
    deterministically; cancel/progress/tests preserved; `WF_CPU_BANDS=1..32` override.
  - clean best/median: default −10 0.091/0.108 s (was 0.124/0.125), −40 0.082/0.107 (was 0.124/0.127),
    r1M 0.721/0.758 (was 0.874/0.963), r3M 6.321/6.766 (~1.26×), r10M 71.49 s (was 86.1; 12 hits same).
- **GPU fast tier (4 kept changes; default chunk policy unchanged)**:
  - dead double-Perlin wrap selects removed (coords <1e6 ≪ halfWrap inside ±30M world) + `entrance_at`
    `ce2<=thr` early return;
  - stronger free low-Y probe `dg_final_probe_pass`: checks all y≥probeY samples in the same 8-cell
    plus y0+8, same `value += step` order; probePass −10 14,123→13,496, −40 10,339→5,972;
    footBH −10 0.21→0.19 s, −40 0.16→0.11 s; probe time unchanged;
  - `kBaseheightBatch` 16384→32768: 27,090-column foot63 2→1 launch, finalBH 0.64→0.57 s;
  - entrance candidates appended across chunks into one device buffer (global atomic, pairCap
    min(grid,16.7M), kernel guard + host overflow error), removing 3364 per-chunk pair blocking
    reads (rawScreen 11.83→11.09 s); in-order queue/determinism kept.
  - same-window A/B: full −10 12.718→11.900 s (−6.4%), full −40 12.327→11.551 s (−6.3%),
    r10M 1.645→1.548 s (−5.9%), r3M 0.328→0.324, default 0.154→0.153; clean best full −10 11.933,
    −40 11.572, r10M 1.540, r3M 0.332, default 0.157. Counts unchanged on 5 workloads
    (full−10 183,945,393/658,082/106,324/859/430/68; full−40 +129/81/11; etc.), hits 68/11/12/1/1 equal.
  - frame probe default 2048: avg 8.34–8.35 ms, p95 25, p99 25, >33 ms 1, >50 ms 0 (one idle run had
    1 frame 58 ms), hover-cancel p95 25 / >50 ms 0, fps 119.8, search 11.97–12.06 s (v0.5.11 12.86–12.90);
    chunk 8192 override full −10 11.244 s (attribution only).
- **Not kept (negative)**: GPU y0/z0 table specializations (1 ulp fixed, r3M bit-identical, no speedup);
  per-Perlins erosion early exit (no credible gain, unproven bound).
- **Verification**: core 2617 PASS, Java probe PASS, UI static **144** (+3 CPU/GPU algorithm guard
  checks), i18n 25 (648; version 0.5.12), final-dist smoke 501 checks / 71 scenarios; clean benchmark log
  `_scratch/v0512-clean/`, CPU report `_scratch/cpu-opt-v0512/report.md`, GPU report
  `_scratch/gpu-opt-v0512/report.md`. Search results unchanged.

## [0.5.11] - 2026-12-23

### Added — real activity dock feedback/log, Java quick radius, GPU frame pacing

- **Activity dock feedback (real)**: flat chronological error/warning/info events from search
  lifecycle, GPU detection, blocked starts, locale/reset failures and command errors; no
  success-level noise; warning+error badge on the tab; copy all / clear; 2000-entry cap.
  Replaces the 「反馈面板规划中」 placeholder.
- **Activity dock log (real, opt-in)**: new `src/app/log_bus.{h,cpp}` (C++20, thread-safe):
  default Off (no allocation/disk), Brief=INFO+, Detailed=DEBUG+, 10000-entry ring + dropped
  count, daily UTF-8 `performance-YYYY-MM-DD.log` under the local app-data `logs/` folder,
  7-day cleanup, per-entry flush, explicit errors when the folder/file cannot be opened.
  Log tab: enable switch, Brief/Detailed, level filter (all/INFO+/WARN+/ERROR), copy filtered
  text, clear memory buffer (file untouched), open log folder, tail follow, status line
  (mode · count · dropped · file), empty/error states; 500 ms throttled refresh. Settings are
  `logging/enabled` (default false) and `logging/mode`; controls live in the log tab (no
  placeholder added back to Settings). QA hooks `WITCHFINDER_LOG`, `WITCHFINDER_LOG_MODE`.
- **Java quick-radius pills** (SlimeFinder placement, directly under the radius field):
  局部=10,000 · 附近=100,000 · 较大=2,000,000 · 全图=30,000,000 blocks. Active highlight,
  value tooltip, disabled while running, Java-only (hidden on Bedrock), immediate
  `backend.radius` set. Click tests: local→10000, full→30000000; Bedrock shows no row.
- **GPU frame pacing (adaptive chunk)**: long ranges default 8192→2048 (blocking dispatch
  ~44→~3 ms); ranges with ≤250M grid cells (r≤3M/default) keep 8192 for short-run speed;
  `WF_GPU_CHUNK` override kept. Measured 1280×860 full-map −10 (window topmost,
  `WITCHFINDER_FRAME_LOG`): avg 27.7→8.37 ms, p95 100→25 ms, >33 ms 137→2, >50 ms 119→0;
  hover over Cancel with amber animation: avg 8.37 / p95 25 / >50 ms 0. CPU unchanged
  (avg 8.34 / p95 24 / >33 ms 0). Cost: full −10 11.47→13.32 s, −40 11.08→12.95 s,
  r10M 1.51→2.27 s; r3M 0.336 s and default best 0.155 s unchanged; hits 68/11 match.
  `WF_GPU_CHUNK=8192` restores ~11.7 s max throughput but ~36 fps/janky buttons.
- **Tests/docs**: core **2617** (+28 LogBus assertions: default Off, explicit directory failure,
  Brief/Detailed filter, daily file, clear, 10000-ring + dropped), Java probe PASS,
  UI static **141** (+ real activity feedback/log bindings, bridge/LogBus wiring, event sources,
  quick-radius mapping/position/Java-only, adaptive chunk; marker count 29, threshold 28),
  i18n **25 (648 messages; +43)**, final-dist smoke **501 checks / 71 scenarios** (+2 activity
  screenshots; 71 distinct, stderr empty). New release notes v0.5.11; README/USAGE/architecture/
  verification/research updated. Search algorithms/results unchanged.

## [0.5.10] - 2026-12-22

### Removed — real-generation validation placeholder cancelled

- **Decision**: the official-oracle approach requires launching the official Mojang
  server/game and script-reading generated structure starts; after a PoC we cancelled the
  feature rather than keep a planned entry or disguise native checks as official validation.
  No oracle backend/entry ships; scratch experiments stay out of the product.
- Deleted `src/ui/qml/components/ValidateCandidateOverlay.qml`; removed the Java
  「验证候选」 button from the selected-row strip, `openValidate()`, `validateOverlay`, and
  `openOverlay("validate")` / `Main.openOverlay("validate")`. Removed the corresponding
  `WITCHFINDER_OVERLAY=validate` smoke scenarios (`smoke-16`, `smoke-32`).
- Search result column renamed **验证 → 精度**: `精确`/`估算` pills remain prediction-tier
  indicators only; selected summary no longer says 「真实生成：未验证（规划中）」; empty-select
  hint is now 「选择一行以查看候选详情」.
- Help step ④ no longer points to 「验证候选」; Help and LowYConditionOverlay now state
  「本工具不做真实生成验证（官方 oracle），也不自动进入游戏验证」 and carry no planned
  validation copy. Removed the unreachable approx-tier 「规划中（当前不参与筛选）」 note
  (it only described real-generation validation); Bedrock 「不包含什么」 and farm-score
  boundary remain, with validation explicitly "not provided".

### Fixed

- ActivityDock log placeholder no longer points at the removed 「设置 → 日志」 category;
  it now says 「日志未启用。当前版本不写入日志文件，日志落盘功能仍在规划中。」
  (Feedback/log real implementations and the rest of the activity-dock plan remain future work.)

### Tests / docs

- core **2589** (unchanged), Java probe PASS, UI static **137** (removed the planned-validation
  assertion; added removal/no-entry/Help-LowY-boundary/ActivityDock-copy assertions; remaining
  preview/planned marker count 31, threshold 30), i18n **25 (605 messages)**, final-dist
  UI smoke **487 checks / 69 scenarios** (two validate scenarios removed). No search/result/
  performance changes; v0.5.8 timings and v0.5.9 settings behaviour stand.
- New release notes `docs/release-notes-v0.5.10.md`; README/USAGE/architecture/verification
  updated. Historical release notes, ADRs and QA reports retain their original "planned"
  wording as history; since v0.5.10 this feature is cancelled, not a roadmap item.

## [0.5.9] - 2026-12-22

### Changed — settings-page redesign (3 categories / 4 real cards) and app-level reset

- **Settings page rebuilt** per the approved plan: categories are now 通用 / 搜索与 GPU / 高级;
  four cards: 外观与语言 (theme + language, with a load-failure toast keeping the old locale),
  GPU 加速 (switch + status + native error summary + 重试 GPU 检测 + 查看 GPU 详情), 搜索线程与工作台
  (thread summary + 在更多选项中调整… + 打开搜索工作台; thread control still only in MoreOptions),
  恢复默认设置.
- **Removed old status/placeholder UI**: 关于本版本, 当前搜索设置, 日志与反馈, 更新与版本 cards;
  启用日志 disabled switch, 日志目录 「—」, 反馈面板, 世界类型, 精度模式 (future fallback),
  范围预设, 默认线程数/最大结果数 stale read-only rows, 更新通道 GitHub-only pill, header
  save pill/version and the 日志 category. About/update remain in the sidebar; activity log
  and terminal remain in ActivityDock; GPU details remain in GpuOverlay. No fake controls or
  「规划中」 entries remain in settings.
- **GPU card**: switch is gated by `gpuToggleEnabled`; enables through the real
  `backend.gpuEnabled=true` detection path; failure reverts to off/CPU and shows a danger block
  with error summary + retry + details. Status covers probing/on/off/not-checked/failed/
  exhaustive CPU-only/Bedrock CPU-only. Device, architecture, resources and full errors are
  only in GpuOverlay (settings links via `Window.window.openOverlay("gpu")`).
- **Thread/workbench card**: read-only summary + `openOverlay("more")` (opens workbench and
  MoreOptions; disabled while running/cancelling); workbench button uses `switchPage(0)`;
  settings never writes platform/version/seed/centre/radius/Y/maxResults/tier/D/threadSetting.
- **`resetPreferences()` is now `Q_INVOKABLE bool` and app-level only**: light theme, system
  language, automatic threads (`search/threadSetting=0`), and on Java a fresh full GPU
  detection (pass → enabled, fail → off + error); Bedrock leaves the GPU preference untouched.
  It no longer calls `resetSession()`/`persistScope()` or changes platform/version/seed/centre/
  radius/Y/maxResults/tier/D; current results, logs and terminal stay. Guarded on running/
  cancelling/gpuProbing (false + disabled button with visible reason). Language load failure
  keeps the old locale, applies the other defaults and returns false (partial-restore toast);
  success toast only claims theme/language/threads, never that GPU turned on.
- **Navigation + QA**: `WITCHFINDER_SETTINGS_CATEGORY=0/1/2` (context `initialSettingsCategory`)
  added for screenshots; static & smoke hook lists updated. Version strings in current-version
  QML updated to v0.5.9; no algorithm/result/GPU-contract changes (v0.5.8 numbers stand).
- **Tests**: core **2589** (unchanged), UI static **134** (old planned-settings assertion
  replaced by 11 settings/reset assertions: 3 categories/4 cards, no old cards/fake switch,
  no workbench writes, reset guard/body semantics, navigation, hook), i18n **25 (626 messages;
  42 new settings strings, old placeholders pruned)**, final-dist UI smoke **501 checks /
  71 scenarios** (8 new settings screenshots incl. failure, exhaustive, Bedrock, running locks,
  English 1000×650), probe PASS. Manual click/QSettings checks: Java reset (dark/en/thread=8/
  GPU off → light/system/auto/GPU re-detected on; centre 15008/-2784, radius 30000, lowYMax -40,
  seed and 1 result preserved), Bedrock reset (GPU false + platform 1 preserved; theme/language/
  thread reset), GPU/more/workbench navigation, running disabled reasons.

## [0.5.8] - 2026-12-22

### Changed — CPU/GPU fast-path algorithm speedups (results unchanged)

- **CPU staged climate gate**: `fastSwampClimatePass` called four `d263_*_get` wrappers that
  each recomputed the full climate (offset ×2, temp, veg, continentalness, erosion, ridge;
  ~208 Perlin/candidate). Added `d263_climate_pos` / `d263_climate_begin()` + lazy, memoised
  `erosion/temperature/ridge/continent/vegetation` getters: offset is computed once and each
  field only after earlier thresholds pass (~20 Perlin/candidate; values/thresholds/order
  bit-identical). `climate263(MODE_GET)` uses the same path; `MODE_VOL` untouched.
- **CPU noise263 hot path**: TLS hash lookup cache for `get_nz` (cleared on seed rebuild);
  `nz263_handle` / `nz263_generation` + `nz263_get_xz_h` (y=0) and `nz263_get_xy_h` (z=0)
  Perlin specialisations (offset's second shift is transposed `(bz*0.25, bx*0.25, 0)` — z=0,
  not y=0; first attempt caught by tests); float GRAD table; `__forceinline` on hot helpers.
  Bit-identical probes: 20k coords ×5 fields; xz 1.2M / wide 140k / z0 50k samples, 0 mismatch.
- **CPU `maxY ≤ 0` unified with the GPU entrance+PSL proxy**: previously only `≤−40` used
  entrance(y40..60)+PSL≥56; `−10` used a ~12 µs 8-corner `d263_final_get(fbx, maxY+8, fbz)`
  probe for 1,469 climate-pass candidates. Now all `maxY≤0` use the GPU's same proxy (58
  entrance candidates at default range); `maxY>0` keeps the old generic probe. This is the
  lossy fast proxy only; exhaustive still uses the lossless precheck. Recalls: 68/68 full-map
  GPU −10 hits found in ±8192 CPU windows; 10/10 representative windows fast==exhaustive;
  target ±10239 at −10/−30/−40 fast=exhaustive=1; r10M CPU vs GPU hits 12/12 (one existing
  HPos-mean Y difference of 1); 11/11 refs kept.
- **CPU timings (Ryzen 5 5600 12T)**: default −10 0.569→**0.126 s** (4.5×), −40
  0.296→**0.125 s** (2.4×), r1M −10 7.59–7.83→**0.878 s** (8.6×), r1M −40 **0.851 s**,
  default 1T 1.834→**0.400 s** (4.6×), r10M −10 **86.1 s**; **full-map 30M −10 t12 measured
  801.98 s (13 min 22 s, 17.12M regions/s)** with 68 hits whose coordinate set equals the GPU
  68 hits exactly (0 missing / 0 extra; 5 known mean-HPos Y differences).
- **GPU float4 gradient table**: `__constant int GRAD[16][3]` → `__constant float4 GRAD4[16]`
  with the same dot-product expression; `screenSwamp` 12.11→**9.68 s** (−20%), r10M swamp
  1.33→1.06–1.07 s. (Arithmetic select-gradient variant was slower and reverted; local size
  4×8 stayed best; atomics removal showed no gain.)
- **GPU chunk/host cleanup**: `kChunk` 4096→**8192** (`WF_GPU_CHUNK` QA override), buffers
  sized to actual range, and fixed quadratic `candidates.reserve(size+nEnt)` growth (≈2 GB
  copied on full map): readPairs 0.766→0.121 s, rawScreen 14.26→10.60 s, entrance 1.13→0.88 s.
- **GPU sound final-density probe**: new `density_final_probe` kernel + `finalDensityProbe()`
  samples the exact single-y `dg_final_col_y()` value at footprint centre, `probeY=maxY+17`.
  Since low-Y keeps `base≤maxY+17` and base is highest non-air y+1, every passer must have
  density≤0 at that y (density>0 ⇒ SOLID), so the pass set is a strict superset — no epsilon,
  no change to base/gate/hits. 106,324→**14,123** (−10) / **10,339** (−40) candidates survive;
  `footBH` 1.32→**0.20 s** (probe 0.018 s), base=859/129 and gate=430/81 unchanged.
- **GPU timings**: full −10 16.213→**11.466 s** (−29.3%), full −40 16.19→**11.083 s**
  (−31.5%); r10M 1.875→**1.507 s**; r3M 0.333 s flat; default best 0.18→**0.154 s**.
  Full-map counts and 68/11 hit lines diff-empty against the v0.5.7 baseline dump.
- Tests: core **2589** checks (added 54 bit-identical staged-climate assertions), Java probe
  PASS, UI static 124 / i18n 25 (664) / dist smoke 445 checks · 63 scenarios (UI unchanged).
  Version **0.5.8**; no UI, settings, policy, or result-definition changes.

## [0.5.7] - 2026-12-22

### Fixed / Changed — UI fixes, on-demand GPU detection, exhaustive warns only

- **Progress rounded-corner leak at tiny fills**: the v0.5.6 Canvas still used a width-based
  pill branch (`w <= 2r`); at 0.27% (~1 px) its square middle leaked outside the rounded button.
  `progressCanvas` now double-clips: (1) the complete rounded button shape, (2) a flat horizontal
  cut at the real progress edge. Fill + sheen share the clip. All fractions (≤2r, mid, 100%) use
  the same path; pixel-verified at the first visible 0.61% fill (outside corner = page background).
- **Click a result → map auto-jumps**: Java focuses the selected hit at 1.0 px/block; Bedrock
  focuses the selected covered hut (fallback to coverage fit). Both row clicks and copy chips call
  `activateRow()` → `MapPanel.focusSelection()`. The old in-map focus/target button is removed;
  zoom, 居中 and `resetView()` remain.
- **Friendly GPU names**: read the Windows display adapter `DriverDesc` (skip Microsoft Basic /
  GameViewer / virtual adapters), matching by vendor; fall back to gfx-family labels. On the dev
  machine `gfx1031` now shows **AMD Radeon RX 6750 GRE 10GB**; `gpuArchitecture` shows
  `gfx1031 · RDNA 2 · RX 6700/6750` as secondary text.
- **GPU switch runs real on-demand detection**: turning GPU on launches the complete probe
  (device + context/queue + fast/strict/density kernels). Pass → enabled + persisted; fail → the
  switch reverts to off, stays on CPU, keeps `gpuProbeError` and shows an error banner + 重新检测
  (and the switch remains retryable — no permanent "unavailable ⇒ disabled" dead end). Startup
  auto-probes only when the saved preference is on; otherwise it shows 尚未检测/待检测. New:
  `gpuChecked`, `gpuToggleEnabled`, `gpuArchitecture`.
- **Exhaustive tier only warns**: removed core `gpuAccel + exhaustive = InvalidConfiguration`,
  the `>6,000,000` region refusal, `exhaustiveAck(Required)` / `exhaustiveNeedsAck` gating and
  `gpuUnsupportedMode` refusal. UI keeps the ETA warning and states CPU-only / GPU not
  participating. A retained GPU preference stays in config, but exhaustive runs on CPU with
  `searchUsesGpu=false`; no GPU-failure/fallback interpretation. Log: 加速后端：CPU 多线程（完全
  穷举档；GPU 不参与）. The fast GPU Y>0 large-range guard remains.
- **Java result-kind toggle / farm preview removed**: Java is low-Y search, Bedrock is coverage /
  farm planning. Removed the 低 Y 查找 / 农场规划 segmented control, the Java farm preview card,
  the 农场 result column / 农场评分 text; `WITCHFINDER_MODE` and `smoke-07-farm-mode` removed.
  `WITCHFINDER_JAVA_MODE` QA hook added. Search tier card now precedes search range.
- **More options = only real knobs**: removed the read-only 游戏版本 / 平台 / 搜索范围 / 世界类型 /
  精度模式 / 最大结果数 rows and planned/preview pills. Only **搜索线程** remains: auto (leaves
  2 logical cores for the UI; 10/12 on dev) or manual 1–12, persisted as
  `search/threadSetting` and passed to `SearchConfig.threads`. New: `threadSetting`,
  `autoThreadCount`; `threadCount` is no longer CONSTANT.
- **UI smoothness while searching**: fan uses a static Canvas + scene-graph `RotationAnimator`
  instead of a 60 fps Canvas repaint; progress sheen is driven at 30 fps (1.35 s InQuad loop
  unchanged); CPU heat timer 16→33 ms; `ResourceMonitor::sample()` (PDH GPU query) moved off the
  UI thread with queued results; auto threads reserve 2 logical cores. New QA hook
  `WITCHFINDER_FRAME_LOG=<path>` records frameSwapped gaps only while running. Measured:
  GPU full map — 841 frames / 11.97 s, avg 14.23 ms, p95 33 ms, p99 37 ms, max 42 ms, >50 ms: 0;
  CPU r=8M auto 10 threads — 956 frames / 7.96 s, avg 8.33 ms, p95 24 ms, max 26 ms, >33 ms: 0;
  manual 12 threads — avg 8.35 ms, p95 25 ms, max 31 ms, >33 ms: 0.
- **Settings page redesign is proposal-only**: `docs/plans/settings-page-redesign-v0.5.7.md`
  (3 categories, real writable settings only, app-level reset semantics, deferred items).
  SettingsPage structure was not rewritten this release; only required GPU / thread copy synced.
- Version **0.5.7**; tests: core **2535**, UI static **124**, i18n **25 (664 messages)**,
  final-dist UI smoke **445 checks / 63 scenarios**, probe PASS; no search-algorithm /
  result-set changes.

## [0.5.6] - 2026-12-22

### Fixed — running progress fill covered the button's left rounded corners

- v0.5.5's progress fill + sheen used `clip: true` on a child Item; Qt Quick clips only to the
  rectangular bounds, not `Rectangle.radius`, so during a search the button's left corners looked
  square (idle/hover/cancel/empty layers were rounded). Replaced the determinate progress layer
  with `progressCanvas`: a Canvas rounded clip path that is rounded on the left, flat-cut at the
  real progress edge, pill-shaped for fills ≤2r and fully rounded at 100%. Fill gradient and the
  70%-wide 13-stop sheen (1.35 s accelerating loop) share the same rounded clip so the sheen cannot
  leak out of the left corners.
- Added one static regression check (UI static **119 PASS**): the Canvas path must contain the
  rounded-left / pill / 100%-rounded branches and `ctx.clip()`, not a rectangular clip.
  Pixel checks: at 33.05% the corner outside the radius is page background (was fill before);
  at 100.00% all four corners are rounded. No QML/Canvas stderr warnings.
- Tests unchanged otherwise: animation smoke 53 checks / 7 scenarios PASS; i18n 25 PASS (683);
  core 2533 PASS; probe PASS. No search/algorithms or result changes.

## [0.5.5] - 2026-12-22

### Changed — animated hardware panel + search button (real progress retained)

- Adapted the SlimeFinder `hardware-activity-preview.html` / `search-button-proposal.html` animations
  to WitchFinder's purple/gold theme and **kept WitchFinder's real CPU/GPU progress**: the action bar
  stays determinate with `processed/total` fill and two-decimal percentage (no indeterminate/elapsed-only
  copy, because unlike SlimeFinder's GPU phase, WitchFinder reports real progress in GPU mode too).
- **Search button** (`SearchPage.qml`): full-width horizontal progress fill clipped to the real progress
  edge; 70%-wide trailing sheen with a hard leading edge (1.35 s accelerating loop, clipped by
  `progressClip` so its speed does not shrink with progress); hover shows a whole-bar amber Cancel layer
  with a 2 s sweep; cancelling layer has a spinner + 1.6 s sweep; completed-with-zero-rows enters a red
  severe "没有找到结果" state (0.48 s red fade, 0.78 s radial glow, warning icon pop/return, 0.42 s label
  slide). Cancel/failure never enter it; parameter edits reset the phase (and the state) in QmlBridge;
  clicking the red state restarts search. Running hint now includes elapsed time.
- **Hardware panel** (`HardwareActivityPanel.qml`): idle GPU fan is still/faint, GPU search spins it at
  ~32°/frame, switching into GPU idle does a 0.9 s self-test spin (CPU does not); CPU warms from purple
  to gold over 2.2 s, core pulses at 1.8 s, three staggered heat streams rise/fade on a 2.6 s loop
  (1 s delay, 1.2 s fade-in) and cool back after finish; switch is locked while running with
  「搜索中 · 模式已锁定」. GPU hard-policy states are unchanged.
- Tests: UI static **118 PASS** (6 new animation/data checks); targeted animation smoke **53 checks /
  7 scenarios PASS** (`smoke-02-running` now full-map 3.5 s, new `smoke-02b-cpu-running`); i18n 25 PASS
  (683 messages); core 2533 PASS unchanged. Version **0.5.5**.

## [0.5.4] - 2026-12-22

### Changed — GPU fast prefilter about 2.1× faster (same hit set)

- **Float32 fast prefilter** for `erosion → temperature → ridge → continentalness → swamp`:
  new `perlin3_get`/`nz3_get`/float `erosion_gate_lazy`/`swamp_conditions_eval` in the fast kernel.
  The 3-D offset call for `szf` (`y = bx*0.25`) is preserved; getting that wrong changed 5.3% of
  candidates and lost the known target. strict PSL/RTree/density finalizers remain bit-exact
  double/strict programs and were not touched.
- **Host-preconverted float32 climate tables**: climate `off` is uploaded as float32 and `freq`
  is packed as `(f, f2)` float pairs (`f2 = f * (float)NZ_INPUT_FACTOR`). This removes per-Perlin
  double loads/conversions and per-layer f2 math; r3M swamp 0.158 → 0.121 s (−23.4%), bit-identical
  to the double-table f32 screen (same counts/hashes).
- **Removed the obsolete 32-band split**: it existed only to overlap GPU scanning with CPU
  post-processing; pure-GPU runs now use one screen call by default (`WF_GPU_BANDS` remains).
- **Gate before the 63 footprint columns**: compute chunk-centre baseheight → RTree gate → only for
  gate passers compute the 63 footprint baseheight columns (final baseheight 0.966 → 0.615 s on
  the full map). Counter zero-writes are non-blocking; debug timing now reports `screenSwamp` /
  `screenEntrance`.
- **Tiny ridge upper slack (+20, i.e. 4000→4020)** compensates float32 phase flips at the boundary:
  the only full-map hit lost by the f32 screen (`(-17653456,-21,29836368)`, ridge 3988) is restored.
  Default range keeps the exact 58 entrance candidates of the double screen; 11/11 refs kept;
  oracle 320 still 33/33.
- Full-map Y≤−10: 35.45 s → **16.21 s** pipeline (benchmark 36.05 → 16.90 s), hits **68** with the
  exact same coordinates/Y as v0.5.3; screenSwamp 31.51 → 12.18 s. Y≤−40: 36.49 → **16.19 s**, hits 11.
  Counts: swamp 183,945,393 → entrance 658,082 → PSL 106,324 → base 859 → gate 430 → hits 68
  (Y≤−40: base 129 → gate 81 → hits 11). Default range 0.18 s, oracle 0.11 s.
- Tests: core **2533 checks PASS**, UI static **112**, i18n **25**, smoke **32 checks / 4 scenarios**,
  probe selftest PASS; full-map 68-hit dump vs v0.5.3 = 0 diff; all 11 refs and target retained.

## [0.5.3] - 2026-12-22

### Changed — hard GPU contract + pure-GPU finishing

- **GPU is now a hard commitment, not a prefilter with CPU fallback**:
  - Removed the `!ranGpu -> searchNativeParallel` fallback. GPU preflight/screen/PSL/baseheight/
    gate/finalize failures set `SearchError::GpuFailure` (or `GpuUnavailable` for a direct API call
    without a usable device) and fail the run; the CPU search path is entered only when
    `gpuAccel=false`.
  - Added a full asynchronous startup preflight in `QmlBridge` (device + context/queue + fast
    prefilter + strict PSL/RTree + density kernels). While probing, a saved GPU preference blocks
    start (`gpuProbing`); a failed preflight disables the GPU switch and forces the effective choice
    off (saved preference is kept for a later launch). `gpuSelectable` / `gpuActive` /
    `gpuProbeError` drive all switches/status; `setGpuEnabled(true)` is rejected when not selectable.
  - `searchUsesGpu` is fixed at start and never flipped by `outcome.usedGpu`; GPU contract mismatch
    fails. Bridge logs「OpenCL GPU 全程搜索（预筛 + 收尾）」on success and an explicit
    「GPU 搜索失败：本次未回退到 CPU」on failure — no auto-CPU-fallback copy remains.
  - GPU + exhaustive is rejected up-front (`gpuUnsupportedMode`; core `validateSearchConfig`
    rejects it too) instead of silently clearing `gpuAccel`. GPU + large `Y max > 0` ranges are
    blocked up-front (`gpuUnsupportedY`); `Y max > 0` small ranges (≤20,000 regions, including
    the 320-oracle 1,600-region case) use the generic GPU path. Bedrock remains CPU-only and is
    not blocked (GPU simply inactive there).
- **Pure GPU finishing for Java native fast**:
  - `searchNativeGpu` no longer has `CpuBatch`/PSL/baseheight/gate/HPos CPU post-processing.
    It orchestrates: GPU prefilter → `pslFilterCandidates` (exact PSL≥56, strict OpenCL) →
    `baseheightColumns` (exact `gate263_baseheight`: density final_col + aquifer263) →
    `gateCandidates` (exact version RTree gate, strict climate incl. real depth) →
    63-column footprint baseheight mean as the final Y ≈ HPos → hits.
  - Added production strict kernel source (PSL spline evaluator + RTree gate; bitwise vs CPU:
    PSL 657,169/657,169; spline roots 0/74/103 ×1,000,735 points; 6-tree gate random 0 mismatch)
    and exact density/baseheight kernel (final_get 600 points, final_col 1,712 columns,
    baseheight 1,712 columns all 0 mismatch; 850 foot candidates → 850 base / 435 gate, 0 mismatch).
  - `nz263_export_blended` added for the 3 BlendedNoise stacks (40 layers).
  - GPU fast tier's Y is the mean of 63 `gate263_baseheight` columns, not post-carver exact HPos:
    full-map 435 gate passers → 370 exact, 68 hits → 63 exact / 5 differ by 1–3, hit coordinate set
    68/68 identical with 0 FP; target + 11 refs exact. CPU-only early-risk flags are not computed
    in GPU fast mode (0/false); exact HPos/flags require GPU off (CPU native precise tier).
  - Full-map Y≤−40 / Y≤−10, default range, Y≤0 and small Y>0 oracle all run through this pipeline.
- Tests updated: forced GPU failure (`WF_GPU_FORCE_FAIL`) must fail without CPU fallback; no-GPU
  request returns `GpuUnavailable`; explicit CPU paths still pass; GPU+exhaustive rejected;
  `testGpuFastPath` compares Y/x/z only for GPU fast (no risk flags).
- Fixed `noise263.c` BlendedNoise cache invalidation on seed change (`g_blended_ready` now resets
  in `nz263_init`); same-thread multi-seed CPU/GPU blended/baseheight now bit-identical.

## [0.5.2] - 2026-12-21

### Fixed / Changed

- **GPU full low-Y prefilter now covers Y max ≤ 0**, fixing the `Y max = -10` case where GPU ran
  briefly and then handed huge CPU `final_get/baseheight` work to CPU:
  - `useEntranceFilter = (maxY <= 0)` in `searchNativeGpu`; GPU runs erosion → climate → swamp tree →
    entrance(y=40..60) → compaction, CPU only does PSL≥56/baseheight/exact.
  - Evidence: 11 public refs (HPos −43..−55) + target −54 all pass; full map r=30,000,000 with
    Y max −10 now measures **35.08 s / 68 hits** (HPos −54..−10; entrance 657,173 → PSL 105,552 →
    base 850 → gatePasses 435), so the GPU entrance pipeline also retains intermediate-height hits.
    r=3,000,000 Y max −10 runs 2.41 s with target only; oracle r=10239 −10 = 0 hits. Y max > 0
    (320 oracle with surface hits 63..80) keeps generic GPU prefilter + CPU final_get; 33/33 preserved.
- **Removed remaining red-box content on SearchPage**: precision-hint box and effective-scope
  summary box (plus its duplicated radius-definition line). Range info stays in inputs and the
  single「上限 ±30,000,000 格」line.
- **Simplified the yellow low-Y card**: renamed to「搜索档」, only the two-mode SegmentedControl
  (native fast / exhaustive) remains; removed big threshold display block and the 条件说明/
  清空结果 buttons. Exhaustive ETA/ack/guard remain conditional.
- Tests: core **2525 PASS** (added default-range threshold −10 full-GPU path; high-Y threshold
  −30 and 320 oracle checks pass); UI static 102 PASS; i18n 25 PASS; smoke PASS.

## [0.5.1] - 2026-12-21

### Fixed / Changed

- **GPU mode now actually runs GPU for every Java fast-tier Y threshold**: removed the
  `lowYThreshold <= -40` gate in `QmlBridge::buildConfig()` and `runJava263ExactSearch()`.
  For Y max ≤ −40 the validated entrance+PSL low-Y proxy is unchanged; for Y max > −40 the
  OpenCL kernel now skips the entrance filter (`applyEntrance=0`) and compacts all qy14 swamp
  candidates, while CPU applies the existing `final_get(probeY)` + baseheight low-Y proxy.
  Verified threshold −30/−10 default range (hits=1, GPU used) and High-Y oracle (0,0) r=10239
  threshold 320 → 33/33 hits. Bedrock / exhaustive remain CPU-only.
- **Sidebar GPU fan only spins while a GPU-backed search is running**: timer condition changed
  from pre-search `previewGpu` to `running`; pre-search/finished states are static. Status copy now
  says「GPU 预筛已开启 · 搜索时调用 OpenCL」; GPU overlay/settings show next-search GPU standby
  instead of implying CPU while enabled.
- **Main UI simplified on top of the original QML**: removed the long range definition, mode
  description paragraph, four static status pills, idle threshold chip, header disclaimer and
  duplicate missing-info hint; shortened the precision hint, empty state and sidebar/GPU/settings
  copy. Detailed explanations remain in「条件说明」and help overlays. Core functions unchanged.
- i18n now 668 messages (removed obsolete verbose strings, added 34 translations).
- Validation: core **2523 PASS** (incl. high-Y GPU + 320-oracle GPU match); UI static 102 PASS;
  i18n 25 PASS; UI smoke initial/GPU overlay PASS; dist v0.5.1 repacked with `.sha256` sidecar.

## [0.5.0] - 2026-12-21

### Release summary (2026-12-21)

- **OpenCL GPU fast prefilter integrated** into Java native precise mode (Y ≤ −40): dynamic
  `OpenCL.dll` loader, embedded kernels (candidate → erosion → climate → 9-leaf swamp decision
  tree → high-y entrance probes → compaction), 32-band GPU/CPU overlap, CPU post-filter
  (PSL≥56 / baseheight / exact gate+HPos), automatic CPU fallback, real GPU status/switch in UI.
  Target RX 6750 GRE 10GB: **full map 13,733,027,344 regions = 33.82 s** (hits=10), default range
  GPU cached 0.058 s / CPU 0.314 s; 15.27M regions CPU 3.80 s. OpenCL binary disk cache cuts a new
  process's first search from 1.71 s to 0.647 s.
- **All 7 Java version groups native exact** (26.3, 26.2, 1.21.6–26.1.2, 1.21.5, 1.21.4,
  1.21–1.21.3, 26.4); exact 26.4 RTree/height (288,000/288,000), versioned early-risk flags.
- **CPU fast tier** now uses the same union-tree conditions + entrance(y=40..60)+PSL low-Y proxy:
  default 0.614→0.314 s (12T), single-thread 3.39→1.36 s; CPU full-map extrapolation ~57 min.
- UI/i18n: real GPU status (`gpuAvailable`/`gpuProbing`/`searchUsesGpu`/`gpuDeviceName`),
  default-on GPU toggle for fresh profiles (`search/gpuEnabled`), updated GPU overlay/settings/
  sidebar/help copy, 37 new en/zh_TW strings (681 total); version bumped to **0.5.0**.
- Validation: core **2521 PASS**; probe selftest PASS; UI static 102 PASS; i18n 25 PASS;
  GPU/CPU hits match on 7 Java groups' default range and `-40` oracle ranges; 11/11 public
  references exact; full-map counts unchanged; dist repacked with `.sha256` sidecar.

### Added / Changed (Java remaining versions work, 2026-12-20)

- **26.2 exact RTree + gate tree profile** (`src/core/worldgen/java263/`):
  real 26.2 6-ary `Climate.RTree` dump (9113 nodes / 7594 leaves / 143 params) replacing
  the stale cubiomes `btree262.h` (7557 leaves); `biome_lookup_262.c/.h` +
  `biome_tree_262_exact.h`; `gate263_set_tree_version(GATE263_TREE_262)` / `gate263_tree_version()`;
  probe selftest now validates both trees, the dappled↔plains tree difference and 26.2
  target gate/HPos/BB.  On 1125 sampled chunk centres, 26.3 climate + 26.2 tree matched
  26.2 and 1.21.5 NBT biomes 1125/1125 (26.3 tree: 78 mismatches).
- **Oracle reuse evidence** (`docs/research/java-versions-oracle-reuse.md`): tick-freeze
  terrain-only worlds for 26.2 / 1.21.5 / 26.4 show 26.3 native terrain heights differ in
  only 1 / 1 / 7 of 288,000 columns → shared terrain engine + per-version RTree/gate/early
  profiles, not a legacy noise/density rewrite.
- **CPU micro-optimisation**: `nz263_init` reuses the NormalNoise cache for repeated
  same-seed init (per-candidate context/chunk init); exact-search 17-candidate probe
  ~0.542→0.534 s single / 567→532 ms 5-run average (~6%), oracle heights unchanged.
- **26.4 exact RTree + gate profile** (`GATE263_TREE_264`): real 26.4 19-ary tree dump
  (8019 nodes / 7595 leaves / 107 params; ice_caves=189), MC-262252 `+1` distance,
  `biome_lookup_264.c/.h`; 1125 sampled gates match real 26.4 Java GateProbe
  **1125/1125** (170 pos); 26.4 target gate/start_y/HPos/BB selftest added.
  (26.4 terrain/HPos profile still pending: 7/288,000 height columns differ.)
- **1.21.x legacy RTree/gate profiles**: `GATE263_TREE_215` (1.21.5 + 1.21.6–26.1.2),
  `GATE263_TREE_21WD` (1.21.4), `GATE263_TREE_20` (1.21–1.21.3) using cubiomes
  6-ary tables (9112 nodes / 7593 leaves / 139 params).  Validated against tick-freeze
  NBT biomes: 1.21.5 1125/1125, 1.21.4 225/225, 1.21.3 225/225, 26.1.2 225/225;
  target gate/start_y/HPos/BB passes for all.  Target heights 57600/57600 equal to
  26.3 C for 1.21.4 / 1.21.3 / 26.1.2.  Search wiring/early risk still pending.
- **Version-aware predictor/search API**: `versionProfileSupported`,
  `predictSwampHutVersion`, `searchSwampHutExactVersion` map Java version ids 0..6 to
  their exact RTree + shared terrain.  Non-26.3 early profiles are not validated yet:
  predictions carry `kRiskEarlyUnvalidated` (1<<8, included in `hposRisk`), and
  `certifiedOnly` returns no non-26.3 hits.  Selftest covers all 7 target predictions
  and versioned exact search (1/4/6).  `runSearch`/UI routing not yet changed.
- **Version-aware early risk + 26.2 full-world Oracle**: `java263_mineshaft_pieces_version/mc`;
  early flags: camp only 26.3/26.4, old-era ruined portal 3×3 envelope, mineshaft by
  version MC_* branch.  26.2 actual full-world mineshaft at 944,−173 has 145 pieces;
  native prediction matches **145/145 BBs**; actual 26.2 swamp_hut BB `[15008,−54,−2784,15016,−48,−2778]`
  / HPos −54 matches.  Non-26.3 still marked `kRiskEarlyUnvalidated` until
  trial/ruined/other early validation completes.
- **26.2 + 1.21.5 early risk validated**: 26.2 full-world actual starts include trial
  chambers ×2, ruined_portal_ocean, snowy village, mineshaft ×4, swamp_hut; 1.21.5
  has the same starts/coords.  Each actual start is flagged at its own chunk by the
  versioned early profile (trial / ruined / other-beard / mineshaft bits); 26.2 and
  1.21.5 targets have flags 0 and `certifiedOnly` keeps them.  Old-era trial envelope
  widened to ±8; camp remains 26.3/26.4-only.  `kRiskEarlyUnvalidated` now applies
  only to 1.21.6–26.1.2, 1.21.4, 1.21–1.21.3, 26.4.
- **All 7 Java early profiles validated (round 6)**: 1.21.4 / 1.21.3 / 26.1.2
  full-world Oracles show the same actual early starts as 1.21.5; flags cover them.
  26.4 full-world adds an actual `abandoned_camp_forest` at −457,504 (camp flag fires);
  actual 26.4 target BB/HPos and 145/145 mineshaft BBs match native.  No version sets
  `kRiskEarlyUnvalidated` now; `certifiedOnly` keeps the clean target for all 7 groups.

- **Search routing for 26.2 / 1.21.x (ids 0..3)**: small squares (`regionCount<=256`)
  now use native versioned exact enumeration; large ranges use old LowY phase-1 candidate
  discovery + native versioned `refineJava263LowyHits` (exact HPos/risk, old false
  positives dropped).  11/11 26.2 refs exact; default-range ids 0..3 hit (15008,−54,−2784).
  26.4 / 1.21.4 / 1.21–1.21.3 still use the cubiomes fallback until routing/UI switches.
- **Search routing for 1.21.4 / 1.21–1.21.3 (ids 4/5)**: small squares now use
  versioned native exact enumeration; larger squares use cubiomes candidate discovery +
  versioned native refinement (exact gate/HPos/risk).  Target HPos becomes −54 for ids
  0..5 (26.4 id 6 still −55 approximate).  tests updated; only 26.4 remains on the
  cubiomes fallback while its 7 residual terrain columns are investigated.

- **CPU micro-optimisation (round 9)**: terrain context allocated only after gate success,
  shared across exact-search candidates; redundant candidate check skipped.  Exact-search
  17-candidate probe ~0.542→0.509 s single / 567→523.5 ms 5-run avg (~7.6% vs original;
  combined with round-1 NormalNoise cache).  Oracle heights/selftests unchanged.

- **26.4 upscale experiment (negative, reverted)**: implementing the 26.4 linear
  UpscaleFunction interpolation order (x→z, c1/c2, y multiply) for final_density did not
  change the 7 residual 26.4 height columns (still 287,993/288,000; target −54 correct) →
  those diffs come from 26.4 ChunkTerrainBuilder/carver/aquifer/material, not upscale.
  README now has an unreleased-main status section describing 6/7 native routing and residuals.

- **CPU: 4-chunk footprint height evaluation (round 11)**: predictor/search evaluate only
  centre+N+W+NW chunks (E/S/SW/SE after centre only touch local x/z 15; footprints are
  local 0..8).  Full-vs-footprint **0 diffs** on 26.4 1125 chunks + 26.2 900 chunks;
  11/11 refs/selftest.  17-candidate exact search 0.509→0.229 s (5-run 523.5→262.1 ms,
  ~2.2×), default-range ids 0..3 ~0.188→0.130 s.

- **26.4 (id 6) native search routing (round 12)**: small squares use versioned exact
  enumeration; large squares use cubiomes candidate discovery + native refine.  All 7
  Java groups now report target HPos −54; 26.4 native matches the 11 public reference
  points at their trueY 11/11; default range `(15008,-54,-2784)`; 33-hit ordering test
  and other default golden assertions updated.  Residual: 26.4 7 height columns, old-era
  1 column; UI copy/i18n still stale.

- **26.4 UpscaleFunction validated bit-exact (round 13)**: re-implemented 26.4 linear upscale
  (x→z, c1/c2, y multiply); final_density chunk at 938,−174 matches the 26.4 reference
  **98,304/98,304 bits** after layout permutation.  The variant is kept; 7 residual height
  columns are confirmed to come from ChunkTerrainBuilder/carver/aquifer/material, not upscale.

- **UI precision copy / i18n unified to native exact tier (round 14)**: all 7 Java
  groups now show `原生精确档`; `javaExact`/versionOptions use a native-support helper
  (ids 0..6), precision hints and search log say WitchFinder native engine, and
  Settings/Help/LowY/About/MoreOptions/ValidateCandidate texts list all 7 groups and
  treat the old 26.4 approximation as superseded history.  zh_TW/en translations and
  .ts rebuilt; UI static 95 PASS, i18n 25 PASS, core 2481 PASS.

- **26.4 upscale cross-region validation + residual diagnostic (round 15)**: pair3 chunk
  −3326,−2235 also matches the 26.4 reference 98,304/98,304 bits (target + pair3 =
  196,608/196,608).  7 residual height columns: 4 land where the 26.3 C carver mask is 0
  (26.4 lower by 1) and 3 where mask=1 (26.4 higher by 1); overworld biome carver lists
  are unchanged (cave, cave_extra_underground, canyon), so the cause is the 26.4
  ChunkTerrainBuilder.fillColumn carve/aquifer/material interaction.  Old-era column
  remains 68 even with 26.4 upscale (not interpolation).

- **Cross-version HPos/BB Oracle evidence (round 16)**: all 7 Java groups match the 11
  public reference points at trueY **11/11** each (77/77 total; 26.4 native fixes its old
  8/11 approximation).  All six full-world Oracles (1.21.3/1.21.4/1.21.5/26.1.2/26.2/26.4)
  show the identical target swamp_hut BB `[15008,−54,−2784,15016,−48,−2778]` / HPos −54.

- **Residual 26.4 columns localised to carver-mask run boundaries (round 17)**: each of the 7
  height diffs sits exactly at a C carver-mask run start/end or a 1-voxel hole; 26.4 carves
  one voxel more/less at those boundaries.  Carver/Aquifer source is semantically unchanged
  (context type/sentinel only); upscale is bit-exact; so the next check is the C carver mask
  port vs actual 26.4 mask at those boundary voxels.

- **26.4 aquifer ruled out for the 7 residual columns (round 18)**: Java 26.4 `Aquifer.computeSubstance(...,0.0)`
  at all 7 points returns AIR; C `aq263_compute_substance(...,0.0)` also AIR at all 7.  Yet 3 points are solid
  in 26.4 → 26.4 mask must be 0 there (C mask=1), and 4 C-mask=0 points must be carved in 26.4 → mask=1.
  So the residual is confirmed to be a carving-mask boundary difference (carver mask generation/port), not
  upscale/aquifer/material.

- **26.4 density verified at 939,−172 too; 26.3 block check (round 19)**: third 26.4 density reference chunk
  matches 98,304/98,304 bits (294,912 total).  26.3 oracle blocks at 939,−172/170 equal C heights
  (grass@63 / water top62) while 26.4 differs → not a C-vs-26.3 port error; carver JSON hashes, carver
  source, RNG and biome carver lists are identical.  Next: dump the actual 26.4 carving mask.

- **Direct 26.4 mask probe matches the residual pattern (round 20)**: rebuilding the 26.4 carver mask
  from the real carver JSONs (cave/extra/canyon, context −64/384/63) gives 7-bit mask 1001101 = exact
  complement of C mask 0110010 at the residual points; only carver order 012 works.  Full mask compare:
  target 938,−174 C=1610/Java=1610 bits, 0 diffs; chunk 939,−172 C=254 vs Java=255 bits, the single
  differing bit is local (15,63,3) — exactly the first residual height column.

- **Residual mask bit traced to source 939,−174 cave carver (round 21)**: Java MaskTrace264 shows the
  only differing bit (15,63,3) in chunk 939,−172 is set by cave carver (ci=0) from source chunk
  939,−174.  C RNG gives the same start decision (f=0.09787 <= 0.15), so the difference is inside the
  cave carve boundary at that voxel (ellipsoid/float), not start selection.

- **26.4 terrain exact: Mth.sin/cos +0.5 rounding fix (round 22)**: 26.4 changed `Mth.sin/cos`
  table-index rounding (`trunc(a*10430.378350470453 + 0.5)`, negative via -sin/even cos); C carver now
  uses it for the 26.4 tree profile.  This flips the 7 boundary mask bits and brings 26.4 five-region
  heightmap to **288,000 / 288,000 columns 0 diff**.  Only residual terrain column now: old era
  1 / 288,000.  selftest + core 2481 PASS.

- **Old-era residual column localised to pre-carve density/aquifer (round 23)**: corrected local coord is
  (x=11,z=2) (earlier mask probe used z=10); C carver mask is 0 for y64..71, and C pre-carve state is
  solid y64..67 / air y68..70 → height 68, while 26.2 Oracle has grass@68 (height 69).  26.4 Mth on old
  tree still gives 68.  So the lone old-era column is a pre-carve density/aquifer boundary difference,
  not carver/Mth/upscale.  (26.4 is fully exact 288,000/288,000.)

- **Search core groundwork for Java two-tier / Y range / max results (in progress)**: SearchConfig adds
  `javaSearchMode` (0 fast, 1 exhaustive), `lowYMin`, `maxResults`; exhaustive mode enumerates all
  placement candidates using only the lossless SwampHutStructure precheck (`gate263_precheck`),
  applies inclusive Y range, and caps displayed hits after sorting (progress.hits keeps total).
  Core tests extend to 2506 checks; UI/native fast discovery/removal of LowY+cubiomes pending.

- **UI wiring for Java tiers/Y range/max results (goal round 1)**: SearchPage adds native-fast / full-exhaustive
  SegmentedControl, Y-min field (`-64` default, inclusive), max-results field (`500`, `0=unlimited`, applied
  after sorting); QmlBridge properties/settings persistence/validation (`invalidLowYMin`, `lowYRange`,
  `invalidMaxResults`, `invalidSearchMode`); en/zh_TW translations + .ts rebuilt. UI static 95, i18n 25,
  core 2506, selftest PASS. Native fast discovery / removal of LowY+cubiomes still pending.

- **Exact enumeration progress/cancel + native fast prefilter experiments (goal round 2)**: searchSwampHutExactVersion now accepts a cancel flag and progress callback; runJava263ExactSearch forwards throttled progress and handles cancellation/partial hits (needed for large exhaustive scans).  Native fast prefilter benchmark: qy14 climate sniff alone passes ~14k/1.05M; qy14+chunk-center baseheight rejects most but loses 2/11 public refs; a footprint-center baseheight proxy (actual orientation/BB) keeps 11/11 refs and passes only 1/1.05M candidate (target); default scan ~26s single-thread.  Wiring of that fast filter is next; current fast tier remains on legacy routing for now.

- **All Java low-Y search now native; native fast prefilter activated (goal round 3)**: every Java group/range
  goes through `runJava263ExactSearch` with prefilterMode 1 (exhaustive: lossless `gate263_precheck` only)
  or 2 (fast: qy14 climate swamp sniff + actual-orientation footprint-centre baseheight <= maxY+16; lossy,
  documented non-exhaustive).  No LowY/cubiomes candidate discovery remains in the Java low-Y search path.
  Validation: 11/11 public refs, default range 1,056,625 regions → 1 hit (15008,−54,−2784) in ~17.6 s
  single-thread (was ~0.13 s with LowY); cancellation sawProgress=1, cancel latency 0.000 s; core tests
  **2706 PASS** (135 s), selftest PASS.  UI static updated for the native-only dispatch.

- **LowYSwampHut engine fully removed (goal round 5)**: deleted `third_party/lowyswamphut/` (vendored C),
  `cmake/LowYSwampHut.cmake`, `src/core/search/lowyswamphut_engine.{h,cpp}`, `refineJava263LowyHits`,
  `WitchFinderLowYSwampHut` target and LowY-specific mapping tests; removed includes/comments/notices
  claiming a current dependency.  cubiomes remains for the biome map and RTree data tables only.  Fast tier
  prefilter validated 11/11 public refs on all 6 trees (263/262/264/215/21wd/20).  Result UI now shows
  `显示 N / 共 M`; start log includes tier, Y range and max-results; en/zh_TW i18n rebuilt.
  core tests **2684 PASS**, UI static 95, i18n 25, selftest PASS.

- **Exhaustive tier ETA / guard / confirmation + fast-vs-exhaustive oracle (goal round 6)**: QmlBridge exposes
  `exhaustiveEtaSeconds` (0.9 ms/candidate estimate), `exhaustiveNeedsAck` (>60 s) and `exhaustiveAck`;
  SearchPage shows the ETA and an AppSwitch confirmation; exhaustive start is blocked by
  `exhaustiveAckRequired` until confirmed and by `exhaustiveTooLarge` above 2,000,000 regions (~30 min).
  Help/LowY info sections updated for two tiers, inclusive Y range, maxResults display-only truncation,
  LowY removal and performance.  Oracle comparison fast vs exhaustive: ranges (289→1/1, 1600→33/33,
  1681→1/1) identical incl. risk flags; exhaustive 0.61/2.43/2.16 s.  core tests **2699 PASS**;
  UI static 97, i18n 25, selftest PASS.

- **UX fixes (user feedback round)**: made Y range fully editable (Y-min and Y-max fields; upper bound now
  drives `lowYThreshold`/threshold display, defaults −64/−40), max results default **10** (0=unlimited),
  clicking a result row now only selects/views it (no implicit /tp copy; only copy buttons / copy-selected
  write clipboard), world/input limit raised to **30,000,000** (was 29,999,984) with copy updated, result-row
  hover ColorAnimation now starts from the card surface colour, and the start/cancel controls are unified
  into one SlimeFinder-style action bar (idle Start → large percent progress → hover cross-fade to amber
  Cancel → cancelling spinner).  Tests/UI static/i18n updated.

- **CPU parallel + algorithmic speedup (round 7)**: java263 mutable globals are now thread-local
  (`wf_tls.h`); `searchNativeParallel` splits gx bands across workers, keeps progress serial on the caller
  thread and cancellation polled.  Fast tier adds erosion-only early gate (1 of 6 climate fields) and a
  final_get(maxY+8)<=0 low-Y proxy before footprint-centre baseheight.  Measured default range:
  **3.389 s (1 thread) → 0.648 s (12 threads)** vs 20.9–22.4 s before; radius 1,000,000 (15.27M regions)
  9.25 s → 1.65M regions/s → **full map ~2.3 h** projected on 12 threads (was ~80 h single-thread).
  Thread consistency 33 hits (1/4/12), parallel exhaustive oracle, mid-run cancel (0.000 s wait) pass;
  core tests **2516 PASS** in ~23 s.  ETA/guard updated (default exhaustive ~4–5 min on 12 threads,
  6M-region hard guard); 11/11 public refs pass new filters on all 6 trees.

- **OpenCL GPU prototype (2026-12-21, goal round 1)**: added `nz263_export_layers()` to export
  precomputed NormalNoise layers for GPU; scratch OpenCL.dll loader + erosion/full-climate kernels
  reproduce CPU erosion/climate to ~1e-6. On RX 6750 GRE 10GB: erosion gate **559M candidates/s**
  (full map ~24.6s), staged erosion+full climate **277M/s** (fast-math 313M/s → ~44s full map).
  Coarse climate skipping rejected (only 63% swamp coverage at 1/4 sampling). GPU RTree + low-Y/final_get
  screening and app integration remain; full-map <1min not yet reached. Details:
  docs/research/opencl-gpu-feasibility.md.

- **OpenCL RTree (GPU goal round 1)**: `biome263_export_tree` exports all six RTree tables
  (nodes/params/steps/order/26.4 +1 distance); OpenCL iterative explicit-stack traversal matches
  CPU depth0 swamp labels on 128x128 sample for all 6 trees (228/228, lost=0, gained=0).
  Throughput 44.9M cand/s (tree263) / 40.0M (tree264) at 16.78M candidates → full-map RTree
  ~4.3–4.6 min, total screening ~5.4 min before low-Y.  Full-map <1min still open: need faster
  RTree (kd-tree/leaf-box classifier) + GPU low-Y/final_get; coarse climate skipping rejected.

- **GPU fast swamp classifier + low-Y proxy search (goal round 2)**: replaced exact GPU RTree with a
  9-leaf (17-node) decision tree trained on 500k random candidates (6-tree swamp union). Independent
  300k validation: recall 100% on all 6 trees (4013–4018/4013–4018), FP 2–7/300k; origin/target grids
  match CPU RTree counts exactly. GPU swamp_tree_gate = 276.1M cand/s → full-map swamp screen ~49.7s
  (fast-math ~44s), eliminating RTree bottleneck (was ~5.4min). Low-Y proxy research: high-y entrances
  (40..60) thresholds keep all 11 refs+target and reduce 13,888 swamp candidates to 58; plus PSL>=56 → 8
  (ent9 → 7); final_get(-32) on entrance passers → 7. Full-map <1min now plausible budget-wise
  (~44s GPU + few s entrances + ~15s CPU baseheight for ~105k passers), but entrances GPU port and
  streaming/app integration are still pending — not yet reached/claimed.

- **OpenCL GPU prefilter integrated + full-map <60s (2026-12-21)**: new `src/core/gpu/java263_opencl.*`
  (dynamic OpenCL.dll loader; production kernels: swamp decision tree + compacted dense entrance
  probes), `SearchConfig::gpuAccel`, `SearchOutcome::usedGpu`, GPU fast path with CPU post-filter
  overlap (16 bands), automatic CPU fallback for unavailable GPU / Bedrock / exhaustive / Y>-40.
  Measured RX 6750 GRE 10GB: default range (1,050,625) 0.060s cached (CPU 0.614s, ~10x; first
  1.73s incl. kernel compile); **full map 13,733,027,344 regions 56.814s** (hits=10, gatePasses=81;
  CPU estimate ~2.3h). Correctness: core 2529 PASS incl. GPU/CPU oracle+default range match and
  fallback; 11/11 public refs GPU exact Y; 7 Java version groups default-range hits match CPU.
  UI: real gpuAvailable/gpuProbing/searchUsesGpu/gpuDeviceName, GPU enabled by default for fresh
  profiles (persisted under search/gpuEnabled), updated GpuOverlay/Settings/sidebar/Help text and
  37 en/zh_TW translations; UI static 102 PASS, i18n 25 PASS, UI smoke 32 checks PASS; dist repacked.

- **CPU/GPU further optimization (2026-12-21 evening)**: GPU full map **56.8 s → 33.82 s** and CPU
  default range **0.614 s → 0.314 s** (single-thread 3.39→1.36 s; 15.27M regions 9.25→3.80 s).
  GPU: algebraic reorder of the 9-leaf swamp tree to cheapest-field-first (temp→ridge→continent,
  bit-identical swamp count 183,643,907), erosion layered-bound early reject/accept (B=0.95 from 20M
  samples; counts unchanged), entrance y-probe early exit, 4×8 workgroups, 32 bands with CPU
  post-thread cap 8, and an OpenCL binary disk cache (subsequent process first-search 1.71→0.647 s).
  CPU fast tier now uses the same union-tree conditions and entrance(y=40..60)+PSL≥56 low-Y proxy
  (11/11 refs + oracle preserved). Core 2521 PASS; full-map timing and counts verified.

## [0.4.0] - 2026-12-20

> **Java 26.3 原生 exact 引擎 + early-structure risk gate**（预览版）。本版把 26.3 的字节码级逆向
> 从 `_scratch` 研究原型接入产品：精确 terrain / start gate / HPos / BB / spawn box + 可选的 early risk
> 认证。**不是所有 26.3 搜索都变成 blind exact**：小范围走完整 exact 枚举；默认大范围走旧 phase1
> 候选发现 + native exact HPos/risk 重算（hybrid）；camp/trial/ruined 与其它 Beardifier 仍是保守
> risk flag，不是逐列 HPos 修正。完整边界见 [docs/research/v0.3.3-java-26.3-reverse-engineering.md](docs/research/v0.3.3-java-26.3-reverse-engineering.md) §10–§12。

### Added

- **Java 26.3 native exact 模块** `src/core/worldgen/java263/`（CMake target `witchfinder_java263`）：
  - 18 个 NormalNoise + BlendedNoise 逐位一致；22 个 density 函数；26.3 `final_density` 两个
    16×384×16 体积各 0/98304 bits diff；column/chunk Aquifer；两阶段 carver（`uncarvable`、canyon
    1.0/0.0、`hasGrass → topMaterial`）；swamp `MaterialRule`（BiomeManager fuzzy zoom）与
    marked-water one-tick spread（含 3×3 跨 chunk）；`MOTION_BLOCKING_NO_LEAVES` 生成期高度图。
  - `height263` / `java263_zoom`（内建 `BiomeManager.obfuscateSeed` SHA-256 + 8 角 zoom，不依赖 NBT）。
  - `java263_predictor`: `predictSwampHut`、`searchSwampHutExact`（可 `certifiedOnly`）、
    `evaluateEarlyRisk`；placement 公式、朝向、start_y（getBaseHeight−1）、HPos、BB、spawn box。
  - `early/java263_early.c` + `early/mineshaft263.c`（MIT cubiomes 26.3 生成器 + `moveBelowSeaLevel`
    重放）：29/29 oracle mineshaft piece BB 一致。
  - probe `tests/java263_probe.cpp` / `witchfinder_java263_probe`：`--selftest`、`--chunk`、`--search`、
    `--risk`、`--mineshaft`、`--zoom-mask`；注册 ctest。
- **early-structure risk flags**：`kRiskCamp` / `TrialChambers` / `RuinedPortal` / `MineshaftChunk` /
  `MineshaftFootprint` / `MineshaftAboveHp` / `OtherBeardCoarse` / `MineshaftReachesTop(逐列)`；
  `hposRisk()` 供认证/排除。225 chunk flags 与 early263 全量一致（camp 0、trial 0、ruined 0、
  ms_chunk 59、ms_fp 47、other_beard 84）。
- **搜索路径**：`runJava263ExactSearch` + `runSearch` 的 id0 小范围（`regionCount<=256`）完整 exact 路由；
  id0 大范围 = 旧 LowY tier 候选发现 + `refineJava263LowyHits` native exact HPos/risk 重算并剔除旧
  tier 假阳性；`SearchHit.earlyRiskFlags`/`hposRisk`（QML bridge 同名键）。
- 研究文档：验收矩阵（§10）、CPU 全图实测（§11: 13.73B regions / 234.74s / 11 hits / 58.5M regions/s）、
  1 分钟目标的 CPU 下限实验（§12）；`src/core/worldgen/java263/README.md`。

### Changed

- 版本 `0.3.2` → **`0.4.0`**：CMake project、`kAppVersion`、tests 版本断言、UI 版本字符串与 i18n `.ts`；
  `scripts/package.ps1` 改为从 `CMakeLists.txt` 解析版本（zip 名 `WitchFinder-v0.4.0-win64.zip`）。
- `lowyswamphut_engine.cpp`: `kMaxScanBands` 256 → 64；新增 `WITCHFINDER_LOWY_PROFILE=1` 计时输出
  （r=10M: 27.23s→26.04s；全图 234.87→234.74s，全图主因仍是 phase1 erosion）。
- `src/core/search/search_engine.h`、模块 README：更新 26.3 小范围 exact / 大范围 hybrid 口径。

### Verification

- 地形生成期高度图：**675/675 chunk × 256 列 0 diff**（三个 tick-freeze 区域：target 938,−174 /
  pair3 −3326,−2235 / pair2 −5307,5079；carver-on；target 区 carver-off 也 0）。
- start gate 353/353；getBaseHeight 343/343；HPos/BB 6/6；mineshaft 29/29；225-chunk flags 全量一致；
  全图 11 hits 中 4 个 `hposRisk()==false`。
- `witchfinder_java263_probe --selftest` PASS（target 256 列 FNV、4 个 HPos case、负 gate、search）；
  `witchfinder_tests.exe`: **ALL TESTS PASSED (2481 checks)**；默认 0.225s；全图 hybrid 234.74s。

### Notes / known limitations

- 默认 `runSearch` 的 26.3 大范围仍是 hybrid（旧 phase1 候选发现有假阴性；未做 blind exact 全图）；
  小范围（regionCount≤256）才是无 phase1 的完整 exact。
- camp / trial_chambers / ruined_portal 仍是包络/placement 级 risk；other Beardifier 是粗半径 flag；
  stronghold 未 gate；Beardifier 与早写块未逐列写回 HPos；不把 flagged 候选称为 certified。
- C 端口仍单线程全局状态；GPU 加速未实现（§12 评估：CPU 1 分钟目标受旧 phase1 Perlin 延迟限制；
  若继续冲 1 分钟需 GPU 预筛或接受召回损失）。

## [0.3.2] - 2026-12-20

> 预览版（preview）；**仅地图交互 / 采样缓存修复**，搜索算法、精度档、96 模型、版本组与结果均不变。
> 已合并到 `main`、打 `v0.3.2` 标签、未上传 GitHub Release 资产；QA 只做静态 / 定向地图验证 / 打包复核（§54），
> **不重跑** v0.3.1 的全量 52 场景 UI smoke / probe / benchmark；core 由 Lead 在 0.3.2 上复跑一次 **2479 PASS（4.2 s）**（QA 未重复）。
> QA 结果：UI 静态 **95 checks PASS**；定向 env 预检 **8 场景 59 checks 全 PASS**；i18n **633**（打包后 25/25）；13 张截图同名重拍（新局部视图、框内无文字）。

### Added

- **固定绝对缩放 + 默认局部视图**：`0.5–8.0 px/block` 为固定绝对限（不再随搜索范围 fit）；默认 **1.0 px/block**，只看周围群系；
  `+` / `−` / 滚轮 / 聚焦共用限，到 0.5 或 8 时按钮变暗 / 禁用；窗口 resize 保留比例（世界视角按像素/格保持，不跳回全局）。
  平移始终可用（适配时禁拖的 `atFit` 逻辑移除），仍钳制在世界边境 ±29,999,984 内。
- **「居中」视角**：顶部「适配」→ **「居中」**；重置到 **1.0 px/block** 并居中选中 / 首个命中（Bedrock 为 AFK 中心），
  无结果时居中搜索中心（仍 1.0）；`focusHits` 居中命中 @1.0；`focusCoverage` 居中 AFK 并把约 128 格球壳放进视野（0.5–8 内）。
  不再假定完整搜索范围可见；搜索框 / 原点 / 球壳 / 标记只在落入局部视野时绘制；聚焦 / 平移均不越界。
- **世界对齐瓦片 + 有界 LRU 缓存**：群系采样改为世界对齐瓦片（每 tile **48 个采样格**；cell 大小随 scale：0.5→8、1→4、2→2、4/8→1 格），
  同 scale 平移不再重采样同一世界格 → 群系边界稳定；LRU 上限 **64 tiles**（约 **14.7 万**采样格）；移回已加载区域直接命中缓存；
  seed / 平台 / 版本变化清空；图例改由可见瓦片 `legendAll` 聚合 top8（仍在 MapPanel 下方保留）；平移去抖 **120 ms**，旧图保留到新图就绪。
  `QmlBridge::biomeGrid` 新增 `legendAll`（全量群系计数）；`MapPanel` 增加 `tileCells` / `tileCache` / `tileLru` / `biomeCacheCount` 等。
- **i18n**：新增 2 个 key（`居中`；tooltip「重置视角：居中显示命中 / 覆盖；无结果时回到搜索中心」）；移除框内文字 / 旧地图提示等失效 key；
 最终 **633 条**（v0.3.1 为 642 条；`i18n/*.ts` / `translations.json` 一致；见 QA §54）。`README` / `USAGE` / 13 图注同步局部视图与无框内文字。

### Changed

- 版本 `0.3.1` → **`0.3.2`**（CMake、`kAppVersion`、`package.ps1`、tests 仅版本断言）；zip `WitchFinder-v0.3.2-win64.zip`。
- **地图框内所有文字删除**：种子条、空态提示文字（空态仅余中央图标）、无命中 pill、底部信息条、缩放读数、X/Z 坐标刻度、`AFK` 文字、`#N` 标签；
  保留图标按钮（缩放 / 聚焦 + Tooltip）、图例（框外下方）、地图卡顶栏（标题 / 版本 / 色点 / 居中）、搜索框 / 网格 / 原点 / 球壳 / 标记 / 扫描线 / 四角括号。
- 地图卡高度不足时图例规则、图例英文 canonical 名、y=63 采样 / 近似口径均不变；地图仍是矩形铺满、世界比例不拉伸（圆仍正圆），仅**视角模型**改变。
- 文档：`README` 顶部速览 / 地图说明 / 操作 / 已知限制 / FAQ / 架构 / 验证摘要；`USAGE` 地图章节与快捷键 / 排错 / 速查；`requirements`、`architecture`、
  `verification`、ADR 0009、research 短注；13 图 alt / 图注（去掉刻度 / 读数 / 种子条 / 完整范围）。

### Fixed

- **平移时群系边界闪烁 / 重采样**：世界对齐 tile + 同 scale 缓存键 → 不因平移起点不同而改变采样格；相邻 tile 接缝一致。
- **地图记忆无界增长**：窗口可视范围采样 → 48-cell 世界对齐 tile + **64-tile LRU**；移回已加载区域复用；seed / 平台 / 版本变清空；失败 tile 记录，错误回退底图。
- **`适配` 在超大范围下只剩缩略图 / 小范围缩放受限**：改为固定 `0.5–8 px/block` + 默认 1.0 局部视图 + `居中` / 聚焦；不再需要「读数相对 fit」「最小跨度」。
- **地图框内文字拥挤 / 遮挡群系**：所有框内文字删除，仅留标记、几何与图标按钮（Tooltip 提供名称 / 提示）；图例仍在框外下方。
- 继承 v0.3.1 修复（精确档 / 96 / D 行 / 矩形地图等）；搜索 / 结果 / 精度未改。

### Notes / known limitations

- 仅地图交互 + 采样缓存；**不改变** Java 精确档 / 近似档（默认 26.4 仍近似、26.3 btree262 近似）、Bedrock 96 模型（3 组 D≥6；混合组 1.20–1.20.41 子集未建模）、
  版本组、范围 / 区域数、覆盖求解、`/tp`、QSettings、终端、精确档 11/11、96 对拍与性能数字。
- 地图不再显示完整搜索范围；要看全局需手动缩到 0.5 px/block 并平移（不保证全覆盖范围）；无框内坐标 / 缩放读数，位置以结果表 / 地图顶栏版本 / Tooltip 为准。
- 新 tile 采样在主线程 / QML（同步 `biomeGrid`）分块加载，120 ms 去抖、旧图保留；首次到新区域 / 缩放需计算，LRU 淘汰后重访会重算；64 tiles 约 14.7 万采样格是采样格上限、不是精确内存字节。
- 图例由**可见瓦片**聚合 top8（不是整幅世界 / 整个搜索范围）；瓦片边缘计数与整范围统计不可直接比较；y=63 与 Bedrock gate y≈316 仍可不同；0.14–0.16 等组内近似照旧。
- QA（v0.3.2）：静态 **95** / 定向 env 预检 **8 场景 59 checks** / i18n **633**（打包后 25/25）/ zip 复核见 `docs/qa-report.md` §54；core **2479 PASS**（Lead 复跑一次，4.2 s）；**未重跑** probe / benchmark / 全量 52 场景；v0.3.1 的 134 / 60 checks 与性能数字保留为历史基线，
  不作为 v0.3.2 重测结果。CUA 真实输入级验证仍未做；无框内文字后，空态 / 无命中仅图标，旧「无结果」文字 `pill` 移除；`docs/images` 13 张同名重拍。
- 残余：tile 采样数 / 内存仅静态 + 定向；大 scale 0.5 下单 tile 覆盖 384 格、缓存淘汰后移动可能重算；窗口 resize 保持比例在极端尺寸未做自动化验证；
  截图文案 / 图例按可见瓦片变化；无 BDS / 官方 oracle；原 v0.3.1 限制（26.4 近似、96 混合组子集、D=5、大簇启发式等）继续适用。

## [0.3.1] - 2026-12-17

> 预览版（preview）；已合并到 `main`、打 `v0.3.1` 标签；未上传 GitHub Release 资产，不含自动更新下载。
> **默认 Java 26.4 仍是近似档**；**26.3 虽走精确引擎但沿用上游 26.2–26.3 btree262 参数树，仍属近似**；精确档只覆盖 26.3 / 26.2 / 1.21.6–26.1.2 / 1.21.5（仅普通世界）。
> Bedrock 96 格限制仅 `1.16–1.17.41` / `1.18` / `1.19` 且 D≥6 已精确建模；`1.20–1.21.44` 混合组的 1.20–1.20.41 子集仍未建模。
> QA 第四部分（§39–§53）与最终截图 / zip 结果见 [docs/qa-report.md](docs/qa-report.md)；本文 v0.3.0 记录保留为历史。

### Added

- **Java 第三方精确档（LowYSwampHutFinderBase 2.0.3，MIT）**：
  - 原样 vendored `third_party/lowyswamphut/`（44 文件：17 `.c` + 24 `.h`/数据表 + README / LICENSE / `VENDORED.md`；上游 `M33Galaxy/LowYSwampHutFinderBase` @ `89df28b501c5adc7e9d62cbb2d593acee7caf427`；Copyright (c) 2026 M33Galaxy, SunnySlopes）；`licenses/lowyswamphut-MIT.txt`；`.gitattributes` `third_party/lowyswamphut/** -text linguist-vendored`。
  - `cmake/LowYSwampHut.cmake` → 静态 C11 **`WitchFinderLowYSwampHut`**（17 TUs；`/fp:precise /source-charset:utf-8`；非 MSVC `-ffp-contract=off`）；只链入 `witchfinder_core`，不进 Bedrock DLL。
  - `lowyswamphut_engine.{h,cpp}` + `runSearch()` 自动路由：Java versionIds 0–3（26.3 / 26.2 / 1.21.6–26.1.2 / 1.21.5）→ 精确档；其余（26.4 默认、1.21.4、1.21–1.21.3、全部 Bedrock）保持 cubiomes 近似。26.3 无上游独立分支（`V26_2_26_3` / `biome_tree_262.h`）→ 仍标近似；26.4 上游不支持。
  - 精确档语义：阶段 1 完整检查（气候门 / 洞穴梯子 / 大陆性 / 含水层 floodedness）+ 阶段 2 精确 footprint 平均高度（63 列、7×9 / 9×7、`MOTION_BLOCKING_NO_LEAVES`、整数截断）+ 雕刻层（Cave + Canyon）+ 灌水判定 + 真实 swamp 群系门（按版本 tree）；`SearchHit::approxY` 在精确档下承载精确 `avg_y`。仅普通世界（Normal）；不是官方游戏内实测 / 真实结构生成。
  - 验证：**11 个参考点 11/11**（26.2；Y 表见 README / research）；4 个支持组默认范围均 1 hit `(15008, −54, −2784)`、**Y −54**；26.4 fallback 仍 `(15008, −55, −2784)`；1/4/12 线程一致；取消 / 回调抛异常 / 非法配置；默认范围 best **0.144 s** / median **0.155 s** vs 近似 median **1.574 s**（约 **10×**；QA benchmark 60 checks）。
  - UI：`QmlBridge` 增 `javaExact` / `javaPrecisionHint` / `versionOptions[].exact`；开始日志「精确档 LowYSwampHut · 精确 Y ≤」；SearchPage「第三方精确档」/「近似估算」徽标与精度提示、低 Y 卡「精确 Y 门槛 / 精确 footprint 高度 + 含水层/雕刻」、结果表「小屋精确坐标 (X / 精确 Y / Z)」「精确」徽标、详情 / 空态 / 地图提示条件化；Help / 低 Y 条件 / 更多选项 / 设置加入「Java 精度档（v0.3.1）」与 26.3 例外。
- **Bedrock pre-1.20.50 96 格水平限制（v0.3.1，MCPE-102197）**：
  - 规则：对 `1.16–1.17.41`（idx 7）/ `1.18`（8）/ `1.19`（9）整组且 **D≥6**，在 24–128 球壳 + chunk taxicab ≤ D−1 之外，要求小屋 chunk NW 中心 block `(floorDiv(x,16)*16+7, floorDiv(z,16)*16+7)` 到 AFK 整数中心欧氏距离 ≤ **96**（含端点）。D=4/5、legacy、现代 26.x 不受影响；`1.20–1.21.44` 混合组保持现代模型（1.20–1.20.41 子集未建模）。
  - 求解器：96 进入 cover predicate；单小屋 x 扫描 / 精确列扫描域（环 ∪ 96 圆盘）/ 候选生成（96 环、交点、方边、taxicab 吸附）/ 聚类与 upper-bound cell **208**（origin 对最大轴距 207）/ covered 重算 / tie；`exactScanWorkBudget` **128,000,000**（原 64M）；大簇仍为启发式。
  - 验证：probe **134 checks**（原 72 + 62）：19 定向 96 case；随机 pre12050 **615** cases（含 240 固定 D=8）+ chunk-edge 120 cases 对独立穷举 **0 mismatch**；heuristic-only 0 mismatch；单调性 120 / 0 violations / 9 strictly reduced；默认 26.60 / D=4 结果不变。受影响组覆盖可能下降（更准、不再高估）。
  - Hint：受影响组 D≥6「chunk 中心(+7) 距玩家 ≤96 格限制已建模」；混合组 D≥6 仍「1.20.50 前 D≥6 的 96 格限制未建模」；1.16 组保留「1.16.100 前为近似」；legacy「旧版忽略 D」保留。Help / LowY 规则 / 设置同步。
- **地图矩形铺满 + fit 感知缩放（v0.3.1）**：plot 填满地图卡内容矩形（SearchPage 左右 12 px；plotY=4、plotH=height−8）；`aspect=plotW/plotH`、`pxPerBlock=plotH/curSpanZ`、`spanX=spanZ×aspect` → 世界比例不拉伸、圆仍正圆；适配 `fitSpanZ=max(searchSpanZ, searchSpanX/aspect)` 保证完整范围可见；搜索框 / 网格 / 球壳 / 标记 / biomeGrid（**48–128** 网格）/ 刻度 / 浮层矩形化。
  - 缩放参考 SlimeFinder `MapPreviewWidget` 的 **0.5–8.0 px/block**：`fitScale=plotH/fitSpanZ`、`minScale=min(0.5,fitScale)`、`maxScale=max(8.0,fitScale)`；大范围最远=适配，小范围可到 0.5 px/block；最多放大 8 px/block；滚轮 ×1.25 / 按钮与聚焦 ×1.45 共用限；`−` 最小缩放变暗禁用；读数相对 fit（<1× 更远）；`atFit` 禁拖；平移 / 聚焦受世界边境钳制；刻度移入图内胶囊（种子条居中、读数右上）。
- **模拟距离 D 行 / 刻度**：去掉重复「D」与截断「范围 4–12」；左「模拟距离 D」/ 右「= N」；4..12 九刻度按滑块柄心显式对齐（4 左端、8 居中、12 右端），当前值高亮加粗；legacy「旧版忽略 D」保留。
- **测试 / 文档 / 许可**：`witchfinder_tests` **2479 checks**（+736；原 1743 全保留）；probe **134**；CTest 2/2；UI 静态 **73 checks**；UI env smoke **52 场景 / 368 checks 全 PASS**；benchmark **60 checks**；v0.3.1 13 张截图（11 同名重拍 + `screenshot-java-exact.png` + `screenshot-bedrock-96.png`）；i18n 新增精确档 / 96 等文案（642 条 × 3；以最终 `.ts` / QA §39–§53 为准）；新增 [ADR 0008](docs/adr/0008-v031-exact-tier-and-pre12050-limit.md)、[research v0.3.1](docs/research/v0.3.1-precision-and-map-fixes.md)，ADR 0005/0006/0007 补 v0.3.1 修订；`THIRD_PARTY_NOTICES.md` / `licenses/README.md` 加 LowYSwampHut；`docs/qa-report.md` 追加第四部分 §39–§53（QA 写）。

### Changed

- 版本 `0.3.0` → **`0.3.1`**（CMake、`kAppVersion`、`package.ps1`、tests）；zip `WitchFinder-v0.3.1-win64.zip`。
- Java 默认 **26.4 明确为近似档**（Y −55；`javaPrecisionHint` 提示「当前版本 26.4 暂无第三方精确引擎」）；26.2 / 26.3 默认种子 Y 由近似 −55 → 精确 **−54**；**26.3 仍标近似**（btree262）。
- Bedrock 1.16–1.17.41 / 1.18 / 1.19（D≥6）覆盖按 96 条件重算（可能下降；更准）；`1.20–1.21.44` 仍按现代模型；默认 26.60 / D=4 不变。
- 地图由卡片中央方形 → 矩形铺满；缩放由相对 fitSpan / 最小跨度 256 → 绝对 0.5–8 px/block + fit 感知；缩放读数相对 fit；网格 48–96 → 48–128；种子条 / 刻度 / 浮层布局随之调整；D 行 / 刻度重排。
- `exactScanWorkBudget` 64,000,000 → **128,000,000**；96 模式聚类 cell 208；probe 72 → 134 checks；core 1743 → 2479 checks。
- 帮助 / 低 Y 条件 / MoreOptions / Settings 的精度文案：`javaExact` 区分「第三方精确档」/「近似估算」；结果表「验证」列为「精确」（第三方，不代表进游戏验证）或「估算」；设置新增「Java 精确档（部分版本） · 可用」。

### Fixed

- **地图不铺满 / 空白边**：plot 填满地图卡内容矩形；世界比例不拉伸；适配可见完整范围；刻度 / 浮层不再按方形 plot 布局。
- **缩放无绝对上下限 / 减号行为**：改为 fit 感知 0.5–8 px/block；`−` 在最小缩放变暗禁用；聚焦不超出 fit；`atFit` 阻止拖动。
- **模拟距离行重复「D」与截断「范围 4–12」**：改为「模拟距离 D」+「= N」；4..12 刻度对齐滑块柄心（4 左端 / 8 居中 / 12 右端）。
- **Bedrock 96 格高估**：1.16–1.17.41 / 1.18 / 1.19 在 D≥6 的覆盖不再忽略 MCPE-102197（精确 96 圆盘；测试锁定 96 含 / 97 不含、+7 vs +8、taxicab 允许但 96 排除等）。
- **Java 精度不足**：4 个版本组接入第三方精确档（11/11、Y −54）；仍保留近似档与 26.3 例外；26.4 默认继续近似。
- 继承 v0.3.0 / v0.2 修复：负 chunk floorDiv、版本 / 校验一致性、AMD 退出规避、Field Enter-only、`retranslate` 等。

### Notes / known limitations

- **默认 Java 26.4 仍是近似档**；26.3 走精确引擎但沿用 26.2–26.3 btree262 参数树，属近似；精确档只支持 4 组 + 普通世界；不是官方游戏内实测 / 真实结构生成，不保证生成 / 找全；无官方 oracle；上游 1.18.2 / 1.19.2 carver 配置未本地验证。
- **96 格**：仅 1.16–1.17.41 / 1.18 / 1.19 D≥6 已精确建模；`1.20–1.21.44` 的 1.20–1.20.41 子集仍未建模；D=5 口径冲突、legacy 24–54 近似、1.16.100 前近似、大簇启发式、忽略 Y / 洞穴 / 地表名额 / 真实刷怪 / 农场产出、+8 锚点、±1 格边界照旧；无 BDS oracle。
- 地图缩放 / 浮层为视觉实现；不改变搜索 / 覆盖结果；y=63 地图与 Bedrock gate y≈316 仍可不同；0.14–0.16 / 26.60–26.65 / 26.40 等组内近似。
- 仍为占位：批量种子列表、Java 农场规划、真实生成验证（「精确」徽标≠进游戏验证）、更多世界类型 / 线程 / 最大结果数 / 范围预设 / 耗时预测、反馈 / 日志、GPU/OpenCL；`恢复默认设置` 文案仍滞后（实际清结果 / 重置平台 / 版本 / 范围 / D；运行中忽略但可能弹 toast）；取消后 `totalHuts` 不保留；更新检查无显式超时 / 仅实测 404；终端 `seed` 运行中提示旧值；exe 无 VERSIONINFO；AMD 规避非根治；无 CUA 真实输入级回归；English 1000×650 / 高 DPI / 干净 VM / 代码签名未完整验证；CI 未启用；版本状态时间敏感。
- **v0.3.1 QA**（`docs/qa-report.md` 第四部分 §39–§53）：core **2479 checks PASS（4.24 s）**；probe **134 checks PASS（5.73 s）**；CTest **2/2（core 4.19 s + probe 5.73 s = 9.93 s）**；exact 11/11；96 615+120 对拍 0 mismatch；约 10×；benchmark **60 checks PASS（14.9 s）**；UI 静态 **73**；UI smoke **52/52 场景、368 checks、344.1 s**；i18n **642 条**（dist 重打包前 24/25，重打包后解压版 25/25）；无阻断缺陷、**建议发布 v0.3.1**。zip 大小 / SHA-256 只在 QA §39–§53 与发布附件；不写「精确 / 官方实测一致 / 所有机器 100% 稳定」。

## [0.3.0] - 2026-12-17

> 预览版（preview）；已合并到 `main`、打 `v0.3.0` 标签；未上传 GitHub Release 资产，不含自动更新下载。
> **Java 估算 Y 仍是近似值**（精度与 v0.2 相同）；**Bedrock 覆盖是水平球壳几何模型**（非 BDS oracle、非农场产出预测）；
> 新增的版本分组 / 范围 / 群系地图 / 早退优化见下方与 [docs/qa-report.md](docs/qa-report.md) 第三部分（§23–§38）。

### Added

- **真实多版本选择**：
  - **Java 1.21+ 全部正式版 → 7 组**（新→旧）：`26.4`（**默认**；ice caves / btree264 / MC-262252 距离修复）、`26.3`（dappled forest）、`26.2`（sulfur caves）、`1.21.6–26.1.2`、`1.21.5`、`1.21.4`（pale garden）、`1.21–1.21.3`；版本表 `version_registry.*` 为唯一来源；默认 id 6 = 26.4。
  - **Bedrock 0.14.0–26.71 → 17 组**（新→旧）：`26.60–26.71`（**默认**；26.71 最新正式版）、`26.40–26.52`、`26.30–26.35`、`26.20–26.23`、`1.21.60–26.13`、`1.21.50–1.21.51`、`1.20–1.21.44`、`1.19`、`1.18`、`1.16–1.17.41`、`1.14`、`1.7–1.13`、`1.4–1.6`、`1.2`、`1.1`、`1.0`、`0.14–0.16`（`approximate`，1.0 群系 proxy）；默认 id 100。
  - 修正旧标签：**26.3 不再是默认 / 最新**；**26.66 不存在**（最新 `26.60–26.71`）；移除 1.3 / 1.15；`1.16–1.17.41`、`1.21.60–26.13`、`26.20–26.23`、`26.30–26.35`、`26.40–26.52` 等边界已按 2026-12-17 官方 manifest / Wiki 版本史修正；26.4.1 未正式发布，不列入。
- **可调搜索范围（中心 X/Z + 正方形半边长半径 R）**：含边界 `|x−cx| ≤ R && |z−cz| ≤ R`；Java 输入上限 30,000,000、Bedrock 2,097,152；裁剪到世界边境 ±29,999,984；候选原点只在有效方块范围内查询；默认中心 (0,0)、R=262,144 → 方块 [−262,144, 262,144]（边长 524,289）、区域 −512…512、**1,050,625 个区域**；范围卡实时摘要 / 方块范围 / 区域范围 / 区域数、越界裁剪提示、无效 / 超限错误、按平台记住半径；`QSettings` 持久化平台 / 版本 / 中心 / 半径 / D。
- **Bedrock 刷怪球壳覆盖搜索（真实可用）**：cubiomes-bedrock 结构位置（`getStructurePos` = **chunk 中心 +8**；salt 14357617、region 32 chunk、chunkRange 24）与群系门（仅 `swamp` / `swamp_hills`，排除 `mangrove_swamp`）；按版本组 + D 求**单方案**：覆盖数、建议 AFK 中心、覆盖小屋列表（按 `(x,z)` 升序；界面显示距 AFK）、`totalHuts`、球壳参数；默认 **D=4**（范围 4–12）；legacy 仅 1.14 及更早（24–54 近似）；1.16–1.17.41 起现代 D 模型（D=4 → 24–44；D>4 → 24–128 + chunk taxicab ≤ D−1）；Bedrock 结果表（覆盖小屋坐标 / 距 AFK / `/tp`）、AFK 复制、`/tp x ~ z`（`~` 保持当前高度）；关闭时 `coverage` 转换、`coveragePhase` 进度阶段。
- **Bedrock 独立 DLL / cubiomes-bedrock 端口**：38 个上游 C 文件原样 vendored 到 `src/core/worldgen/cubiomes_bedrock_port/`（来源 FragrantResult186/cubiomes-bedrock，经 SlimeFinder 快照；`VENDORED.md` / `TEST_VECTORS.md`）；`cmake/Bedrock.cmake` 以 C11 构建 **`WitchFinderBedrock.dll`**，仅导出 8 个 `wf_bedrock_*`（`cubiomes_bedrock_api.*`）；`WitchFinderBedrock` 目标、测试 / exe 旁复制、打包脚本复制；缺失 DLL 时 Bedrock 搜索失败、Java 不受影响。
- **真实群系上色地图 + 图例**：`biome_map.*` / `biome_palette.*`；按当前种子 / 平台 / 版本 / **可视范围**以 **y=63** 采样真实群系（48–96 × 48–96 网格，去抖 + 签名缓存），叠加搜索框 / 网格 / 命中点 / 覆盖球壳 / 覆盖小屋 / AFK 中心；图例取出现最多的前 8 种群系；调色板来自同作者 SlimeFinder；无种子 / 群系不可用时保留紫色底图；Bedrock「聚焦覆盖方案」、Java「聚焦命中」；0.14–0.16 近似标注。
- **Java 热路径优化**：`estimateFrameY` 仅采样 footprint 所需 4×4 噪声单元 + `earlyStopAbove` 早退（命中仍精确；非命中以 −64 下界剪枝）；与旧实现逐位一致（测试 0 mismatch）；默认范围 12 线程中位 **1.499 s**（v0.2 4.834 s，约 **3.2×**）、no-hit 中位 1.550 s。
- **i18n 扩展**：源文案 468 → **597 条**（三语各 597）；版本 / 范围 / 覆盖 / 地图 / 规则文案；管线、外部 `.qm`、`QQmlEngine::retranslate()` 不变。
- **帮助 / 关于 / 条件与规则 / 更多选项 / 设置更新**：v0.3 快速开始（副题「三步」、列出 4 步）；About 版本与地图 / 架构说明；`LowYConditionOverlay` 在 Bedrock 时切为「Bedrock 覆盖规则」；`MoreOptionsOverlay` 改为「平台、版本与搜索范围已开放；其余规划中」；设置页「关于本版本」与当前平台 / 版本 / 范围 / 模型；`versionOptions`、模拟距离 D 滑块（4–12）、球壳提示。
- **测试 / QA**：`witchfinder_tests` 重写（1743 checks）；新增 `tests/bedrock_coverage_probe.cpp`（72 checks；CTest 第 2 个测试）；`benchmark.ps1` 45 checks（Java 26.4 / Bedrock D4·D8 / 缩放 / tiny）；UI 静态 51 checks；UI env smoke 42 场景；23 个 `WITCHFINDER_*` QA 钩子（新增 `RESET_SETTINGS`、`VERSION`、`CENTER_X/Z`、`RADIUS`、`SIM_DISTANCE`）；`docs/qa-report.md` 追加第三部分 §23–§38。
- **文档 / 决策**：README、USAGE、requirements、architecture、verification 全面更新；ADR 0001–0004 标注 v0.3 延续 / 修订；新增 **ADR 0005**（多版本 / 范围 / 群系地图 / 早退）、**ADR 0006**（Bedrock 版本组 / 覆盖 / DLL 隔离）、**ADR 0007**（C++ 为主 / Java 端口 `.cpp` / 语言统计）；`docs/research/` 保留研究记录并标 `v0.3-contract-draft.md` 为过期内部草稿；`THIRD_PARTY_NOTICES.md` 增加 cubiomes-bedrock / SlimeFinder 调色板；新增 `licenses/README.md`、`licenses/cubiomes-bedrock-MIT.txt`。

### Changed

- 版本号 `0.2.0` → **`0.3.0`**；`kAppVersion = "0.3.0"`、CMake `WitchFinder 0.3.0`；默认 Java 版本 `26.3` → **`26.4`**；默认 Bedrock 版本 `26.60–26.71`（此前无 Bedrock 搜索）。
- **默认范围语义**：由固定区域 −512…511 / 1,048,576 区域 → 中心 (0,0) + R=262,144 的**含边界**正方形（区域 −512…512、**1,050,625** 区域；方块 ±262,144）。`SearchConfig` 移除 `regionMinX/MaxX/MinZ/MaxZ`，改为 `platform/versionId/centerX/centerZ/radius/bedrockSimDistance`；区域范围由 `effectiveSearchBounds` + `computeRegionBounds` 推导。
- **搜索引擎**：改为按行分段任务（`kRegionsPerTask=1024`）、跳过有效范围外的候选原点；Java 早退；Bedrock 扫描阶段收集 huts → 覆盖求解阶段（`phase="coverage"`，进度 100%）、单方案输出；取消丢弃部分覆盖；结果排序语义保持 `(approxY,x,z)`。
- **平台模型**：Bedrock 不再只是预览占位——有独立的版本 / 结构 / 群系门 / 球壳 / 覆盖 UI；Java 的 `低 Y 查找 / 农场规划` 分段在 Bedrock 隐藏；Bedrock 下无 Java 的 Y / 验证 / 农场列；`/tp` 的 Y 用 `~`；`bedrockSimDistance` 默认 **4**（早期契约草稿的 8 已废弃）。
- **语言 / 构建**：Java cubiomes 端口由 `.c` 改 `.cpp` 按 **C++20** 编译；新增核心全 C++20；Bedrock 上游 C 保持 C11 并隔离为 DLL；`.gitattributes` 标 `reference/**` 与 `cubiomes_bedrock_port/**` 为 `linguist-vendored`（GitHub 语言预计转为 C++ 为主，发布后核对）；`witchfinder_core` 链接 `WitchFinderBedrock`。
- **恢复默认设置**：现在重置浅色 + GPU 预览关闭 + 系统语言，并重置平台 / 版本 / 模式 / 中心 0/0 / 半径 262,144 / D=4，且清空当前会话（运行中不可用）。设置页文案仍写「不影响当前搜索结果」——已知滞后，以实际行为为准。
- **文档事实**：`26.3` 不再是「最新 / 默认」；全仓用户可见标签清除 `26.66` 等旧标签（研究文档中作为「不存在 / 已修正」说明保留）；AMD 规避 / B8 / 更新检查 / GPU 预览 / 终端等 v0.2 机制延续。

### Fixed

- **负 chunk 边界 `floorDiv` 误编译**（coverage-dev）：MSVC `/O2` 下 `-112 % 16` 被算成 −16 → floorDiv 得 −8（应 −7），导致 x / z = −112 等负 16 倍数边界小屋漏计；改为无 `%` 的 `q*b > a ? q−1 : q`；回归锁定 x=−112/z=−112 有效、−128 无效、taxicab 边界、tie-break (−112,0)。
- **默认版本 / 校验一致性**：`WorldGenSettings.versionId` 0 → 6、`makeCubiomesWorldGen` `MC_26_3` → `MC_26_4`；`validateSearchConfig` 增加 versionId 存在且属于平台校验（未知 / 跨平台拒绝）。
- **Bedrock 版本事实 / 标签**：Java 默认 26.4；Bedrock 最新 `26.60–26.71`；`26.66` 移除；1.16–1.17.41 / 1.21.60–26.13 / 1.20–1.21.44 / 26.40–26.52 等修正；legacy 仅 1.14 及更早；默认 D=4。
- 继承 v0.2 修复：AMD `amdihk64.dll` 退出规避（仍为非根因修复）、`Field.qml` 仅 `onAccepted`（B8）、`QQmlEngine::retranslate()`、非法种子 / 范围错误、i18n 回滚、`regionCount` / `threads` 校验等。

### Notes / known limitations

- **预览版**：真实可用 = Java 7 组单种子低 Y 搜索 + Bedrock 17 组单种子覆盖搜索 + 可调中心 / 半径 + 真实群系上色地图 + 主题 / 语言 / 持久化 / 终端 / 更新检查；**批量种子列表、Java 农场规划、真实生成验证、更多世界类型 / 线程 / 最大结果数 / 范围预设 / 耗时预测、反馈 / 日志、GPU/OpenCL 仍为占位 / 规划中**。
- **Java 仍近似**：无 26.4 oracle；11 点 exact 8/11、#11 −9；不含 carver / 含水层 / 真实生成；不保证生成；精度与 v0.2 相同，仅性能约 3.2× 提升。
- **Bedrock 模型近似**：结构 / 群系门来自 cubiomes-bedrock（非 BDS oracle）；覆盖是水平投影（忽略 Y、地形、洞穴、真实刷怪、农场效率）；+8 锚点；整数 ±1 格；**大簇启发式不保证全局最优**（exact 预算 64M）；legacy 24–54 仅 1.14 及更早的粗近似；1.16–1.17.41 现代 D 模型但旧群系门、含 1.16.100 前近似；pre-1.20.50 96 格未建模；D=5 规则存疑；0.14–0.16 / 26.60–26.65 / 26.40 / 1.7–1.13 等组内近似；无 BDS / 真实 AFK 实测。
- **地图 y=63 vs Bedrock gate y≈316**：地图颜色不保证群系门通过 / 真实生成；0.14–0.16 上色为 1.0 proxy。
- **已知小项 / 未覆盖**：恢复默认设置 UI 文案滞后；Bedrock 取消后 `coverage.totalHuts` 不保留；`bedrock_mechanics.h` 旧注释；`cubiomes_bedrock_api.h` enum 旧标签；更新检查无显式超时 / 仅实测 404；终端 `seed` 运行中提示旧值；exe 无 VERSIONINFO；CUA 不可用 → 无真实鼠标键盘输入级回归；AMD 驱动退出期规避非根治；PS7 / 4K 高 DPI / 干净 VM / 代码签名未测；CI 仍未启用；版本状态时间敏感（26.4 / 26.71 刚发布）。超上限半径已实拍核对正确（smoke-41，无并存告警）。
- **v0.3 QA**：`docs/qa-report.md` 第三部分 §23–§38；核心 **1743 checks**、CTest **2/2**、benchmark **45 checks**、i18n **597×3**（`test_i18n.ps1` 25 checks）、UI 静态 **51 checks**、UI env smoke **42 场景 / 298 checks 全 PASS**；最终 zip 独立解压验证见 §34（zip 大小 / SHA-256 以 QA §34 与发布附件为准）。QA 结论：覆盖范围内未发现应用逻辑级阻断缺陷，**建议发布 v0.3.0**；不写「精确 / BDS 实测一致 / 所有机器 100% 稳定」。

## [0.2.0] - 2026-12-17

> 预览版（preview），已合并 `main`；未上传 GitHub Release 资产，不含自动更新下载。
> **仍是近似模式**：搜索算法 / 估算口径与 v0.1.0 相同，没有精度或性能提升的声明。

### Added

- **改名 WitchFinder**：LowYWitchHutFinder → WitchFinder；`WitchFinder.exe`；仓库 <https://github.com/PillerBean/WitchFinder>；许可证 Required Notice 同步更新；版本号 `0.2.0`。
- **Qt 6 QML 紫色女巫界面**（照搬同作者 SlimeFinder 当前 QML 布局骨架，改编为深紫侧栏 + 紫色强调 + 琥珀 Y 徽标；**浅色默认**，可切**深色**）：
  - 深紫侧栏：搜索工作台 / 种子列表（预览）/ 设置；硬件面板（CPU / GPU 动画与开关）；帮助 / GPU 状态 / 关于 / 检查更新 / 主题切换 / 版本号；
  - 顶栏：面包屑 + 运行状态 + 终端（活动栏）/ 全屏按钮 + 细进度线；
  - 搜索工作台：搜索设置卡（平台、版本、种子、低 Y 查找 / 农场规划、更多选项）、低 Y 筛选卡、搜索范围卡、地图、结果表、候选详情条、开始/取消/进度；
  - 世界分布地图（Canvas）：搜索范围、命中点、选中高亮、缩放 / 拖动 / 适配 / 聚焦命中、点击命中选中结果；
  - 活动栏（`Ctrl+\`` / 顶栏终端图标 / 右下 pill）：进度 / 反馈 / 日志 / 命令终端；
  - 弹层：帮助与快速开始、关于 WitchFinder、检查更新、GPU 与硬件加速、低 Y 条件说明、更多选项、验证候选；`ChatToast` 轻提示。
- **真实可用的单种子搜索**（Java 26.3 · 普通世界 · 区域 −512…511 · 估算 Y ≤ −40 · 自动线程）：点击结果行或「复制 /tp」复制 `/tp <X> <估算 Y> <Z>`；选中行联动地图与详情条；结果排序 `(估算 Y, X, Z)`；无命中 / 停止 / 失败状态；清空结果。
- **QSettings 持久化**：主题（`ui/theme`）、界面语言（`ui/language`）、GPU 预览开关（`preview/gpuEnabled`）；「恢复默认设置」恢复浅色 + GPU 预览关 + 系统语言，不清结果、不中断搜索。
- **命令终端（基础命令真实可用）**：`help` / `status` / `version` / `seed` / `start` / `cancel` / `clear` / `theme` / `language`；`Tab` 补全、`↑↓` 历史、`Enter` 执行；其余终端功能仍为预览。
- **检查更新（GitHub-only）**：仅用户点击时请求 GitHub Releases API（`api.github.com`）；状态 checking / upToDate / available / noRelease / error；「打开发布页」「查看新版本」走系统浏览器；不自动下载 / 安装 / 后台轮询。已实测：当前仓库尚无 Release → 404 → 显示「GitHub 上暂无 Release」。
- **硬件与资源**：Windows CPU / GPU（PDH GPU Engine 聚合）/ RAM 采样（1 s）；侧栏硬件动画与读数（不可用显示 `—`）；**GPU 预览开关仅保存预览状态，搜索始终使用 CPU**。
- **诚实占位 / 预览**（界面可见、未接后端、不生成结果或假数据）：基岩版切换、更多版本 / 世界类型 / 精度 / 线程 / 最大结果数 / 范围预设 / 自定义范围 / 耗时预测、种子列表批量筛选（本地计数与编辑预览，无导入/导出/结果）、农场规划（可建农场评分 / 覆盖率 / AFK 挂机点说明）、真实生成验证 / 验证候选、反馈面板、日志文件、GPU/OpenCL 加速。
- **i18n 外部化升级**：中文源文案直接作为 key（`qsTranslate("WitchFinder", "…")` / `I18n::t("…")`），**三语各 468 条**；`scripts/i18n_extract.py` + `scripts/i18n/translations.json`（全量 en / zh_TW）生成 `i18n/{zh_CN,zh_TW,en}.ts` → `lrelease` → 外部 `.qm`；不嵌入 exe；英文 / 繁體中文界面与运行时切换已实机验证。
- **构建 / 测试 / 打包更新**：`WitchFinderApp` → `WitchFinder.exe`；`WITCHFINDER_BUILD_GUI/TESTS`；`cmake/QmlUi.cmake`（Qt Quick / QuickControls2 / QuickLayouts / Svg / Network）；`witchfinder_tests` / CTest `witchfinder_core_tests`；`scripts/build.ps1`、`scripts/package.ps1`（`windeployqt --qmldir`、复制 `WitchFinder\` 元数据、`i18n\*.qm`、许可/文档）→ `dist/WitchFinder/` + `dist/WitchFinder-v0.2.0-win64.zip`。
- **文档与决策记录**：README、`docs/USAGE.md`、`docs/requirements.md`、`docs/architecture.md`、`docs/verification.md` 全面重写；ADR 0001–0003 校正；新增 [ADR 0004](docs/adr/0004-qml-purple-ui-and-placeholders.md)；9 张新截图文件名（`screenshot-main/progress/no-hits/invalid-seed/seeds/settings/dark/english/activity.png`）。

### Changed

- 核心命名空间 `lywh` → `witchfinder`；`kAppVersion = "0.2.0"`；搜索算法 / 估算口径 / 线程模型行为不变。
- 构建目标与选项：`lywh_*` → `witchfinder_*`；`LYWH_BUILD_GUI/TESTS` → `WITCHFINDER_BUILD_GUI/TESTS`；GUI 目标 `WitchFinderApp`（输出 `WitchFinder.exe`）；测试目标 `witchfinder_tests`；CTest `witchfinder_core_tests`；脚本 / benchmark / i18n 探针同步改名。
- 资源：移除 Qt Widgets 的 `resources/resources.qrc`、`resources/styles.qss` 与 `src/ui/main_window.*`；新增 `src/ui/qml/**`、`src/ui/qml_bridge.*`、`src/ui/resource_monitor.*`、`cmake/QmlUi.cmake`；图标迁到 `src/ui/qml/assets/icons*/` 并以 Qt 资源编入 exe；`resources/app.ico`、`app.png` 更新为紫色女巫品牌。
- 打包输出：`dist/LowYWitchHutFinder/` + `LowYWitchHutFinder-v0.1.0-win64.zip` → `dist/WitchFinder/` + `WitchFinder-v0.2.0-win64.zip`；新增 `WitchFinder\`（QML 模块元数据）与 Qt QML 部署。
- 许可 / 第三方声明：`LICENSE` Required Notice 改为 WitchFinder；`THIRD_PARTY_NOTICES.md` 新增 SlimeFinder UI 适配说明（同作者；仅 UI 布局/视觉组件/图标；不含其搜索/缓存/GPU/基岩版逻辑）；Qt 许可说明更新到 Quick / QuickControls2 / QuickLayouts / Svg / Network 等模块。
- v0.2 QA 已完成并写入 `docs/qa-report.md` 第二部分（§12–§22；保留 v0.1 历史）；打包验证见 §18。

### Fixed

- 继承 v0.1 发布前修整（核心/应用层，v0.2 保留）：非法种子清空旧结果并回 Idle；协调循环 `condition_variable` 即时唤醒（去掉固定 100 ms 等待，保留 100 ms 进度节流）；线程创建 / 进度回调异常安全；`regionCount` 先转 `int64_t` 再计算并拒绝 `threads < 0`；i18n 加载失败回滚选择。
- v0.2 QML 会话状态：修改种子（与上次搜索不同）、切换平台/模式或清空结果会重置结果 / 进度 / 选择，避免旧种子 `/tp` 残留；非法种子实时错误提示并禁用开始；错误提示可关闭。
- 语言加载失败时保留当前语言并提示「界面语言加载失败：已保留当前语言。」；QML 语言分段随 `backend.locale` 回滚。
- **运行时语言切换**：Qt 6.11 下 QML 不会自行重算 `qsTranslate()` 绑定 → `main.cpp` 连接 `localeChanged → QQmlEngine::retranslate()`；修复切换后仅部分界面重译（中英混合）及英文 `Low-Y filter` / `Fixed condition` 标签重叠（AppCard 布局）。`zh_CN → en`（初始页、搜索运行中）与 `zh_TW` 整窗重译已验证。
- **Windows 退出期 AMD 驱动崩溃规避**：`app.exec()` 正常返回后（搜索已 shutdown、QSettings 已同步），若 `GetModuleHandleW(L"amdihk64.dll")` 非空则 `fflush` + `TerminateProcess(rc)` 跳过第三方 AMD 驱动 DLL 的卸载——针对 WER `amdihk64.dll_unloaded` 的退出时 `0xC0000005`（修复前共 3 次该模块 WER：强制结束截图轮 2 次 + QA 的 settings 场景 1 次/28 场景；截图已完成、stderr 空；该场景重跑 3/3 正常）；Lead 30 次混合页面 / 深色 / settings 运行全部 exit 0；QA 在规避后 build 上 **33/33 场景 exit 0、235 checks 全 PASS**，13:25:30 后无新 amdihk WER；非 AMD 环境正常 return rc。**这是针对性规避（非根因修复），不保证完全消除其它第三方钩子 / 驱动导致的退出异常，不宣称 100% 稳定。**
- **B8 种子失焦误触发开始（QA 验收后修复）**：`Field.qml` 的 TextInput 由 `onEditingFinished`（失焦也触发）改为 `onAccepted`（仅 Enter / Return）→ 有效种子失焦不再自动开始搜索；最终 build 13:34:25；「输入框内按 Enter 开始」现准确。

### Notes / known limitations

- **预览版**：真正可用的只有单种子 Java 26.3 普通世界搜索；基岩版、批量、农场、验证、日志/反馈、GPU/OpenCL、更多版本/预设/精度/线程/范围、耗时预测、最大结果数均为占位/只读预览。
- 估算仍是近似值（11 点：8/11 精确、10/11 ±1、11/11 ±10；#11 −9；`(15008,-2784)` 估算 −55 vs 参考约 −54）；无官方 26.3 oracle、无真实生成对拍、无精度/性能提升声明。
- 检查更新仅 GitHub Releases 且仅用户点击；无 Release → `noRelease`；不自动下载/安装；离线/API 失败显示检查失败。
- GPU 预览开关不启用 GPU 计算；搜索始终 CPU；GPU 占用为系统级采样。
- 不写日志文件、不收集遥测；不保存结果/历史；`QSettings` 仅主题 / 语言 / GPU 预览开关。
- 仅 Windows 10/11 x64；MSVC + Qt 6.11.2 `msvc2022_64`；构建/打包脚本以 Windows PowerShell 5.1 验证，PS7 未实测。
- CI 工作流示例（`scripts/github-actions-ci.yml.example`）因 token 缺 `workflow` scope 尚未启用；覆盖 core + tests，不含 QML UI。
- **v0.2 QA 摘要（详见 `docs/qa-report.md` 第二部分 §12–§22）**：核心回归两次通过（392–400 项断言，随条件断言浮动；CTest 1/1）；默认范围 12 线程中位约 4.83 s、无命中中位 4.36 s（§15）；三语 468 条 i18n 全量通过（25 checks；QML 532 处 + C++ 32 处 literal 覆盖、占位符 / 10 处 `.arg()`、probe 三语 468 keys 0 mismatch、外部 `.qm` 与新鲜编译字节一致、exe 不内嵌、运行时整窗切换）；**UI 33 场景 / 235 checks 全 PASS**（AMD 规避后 build；最终 zip 独立解压复跑 6 场景 45 checks 全 PASS）、静态审阅 **45 checks** 通过；最终 build 13:34:25（含 AMD 规避 + B8 修复）；打包验证见 §18。
- **残余风险 / 未覆盖**：B1 AMD 驱动退出期偶发崩溃（修复前 3 次 WER；已加上述规避，30 次混合复测 + QA 33/33 场景 exit 0、13:25:30 后无新 WER；非根因修复，仍不保证其它第三方驱动/钩子）；B2 English 1000×650 省略号截断（控件不丢）；B3 更新检查无显式超时（本次仅实测 404 → noRelease）；B4 运行中终端 `seed` 提示不准确；B5 exe 无 Windows VERSIONINFO；B6 无 CUA 真实鼠标键盘输入级回归；B8 已修。详见 QA 报告 §19–§20，不宣称「全 UI / 所有机器 100% 稳定」。

## [0.1.0] - 2026-12-16

> 已合并 `main` 的首个最小闭环版本；核心估算与搜索逻辑被 v0.2 沿用。

### Added

- 最小 Qt 6 Widgets 界面：种子输入、开始 / 停止、进度条、状态行、结果表（`#` / 估算 Y / X / Z / `/tp 命令`）、无命中 / 停止 / 失败空状态、非法种子内联错误。
- 固定 v0.1 配置：Minecraft Java 26.3、普通世界、区域 X/Z −512…511（1,048,576 个区域，约 ±262,144 格）、估算 Y ≤ −40；按 `(估算 Y, X, Z)` 升序，搜索结束后一次性填充结果。
- 估算 Y（近似）：按实际朝向 footprint（7×9 / 9×7，63 列）在 cubiomes 等效 26.3 地形噪声下的平均地表高度，`sum / 63` 向零取整；结构位置 / 朝向 / 群系门由 `WorldGenAdapter` / `CubiomesWorldGen` 提供。
- 分层：`ui → app → core`（core/app 无 Qt）；`WorldGenAdapter`、`SearchJob`、`runSearch` 多线程 / 进度 / 取消 / 确定性排序。
- cubiomes 算法子集移植 `src/core/worldgen/cubiomes_port/`（C11，MIT；`reference/cubiomes` 固定 commit 只读 submodule，不参与构建）。
- 三语外部翻译（39 条 UI 状态 key）：`i18n/zh_CN.ts`、`zh_TW.ts`、`en.ts`；`lrelease` 生成 `.qm` 走外部文件；不嵌入 exe；首选语言缺失回退 English。
- 构建 / 打包：`scripts/build.ps1`、`scripts/package.ps1`（`windeployqt`、`.qm`、VC 运行库、许可/文档 → `dist/LowYWitchHutFinder/` + `LowYWitchHutFinder-v0.1.0-win64.zip`）。
- 测试 / QA：`tests/test_core.cpp`（`lywh_tests` / `lywh_core_tests`）、`tests/test_i18n.ps1` + `i18n_probe/`、`benchmarks/benchmark.ps1`、`docs/qa-report.md`。
- 文档与许可：README、USAGE、requirements、architecture、verification、ADR 0001–0003、`docs/images/` 5 张截图；PN 1.0.0 + 第三方声明；`licenses/`（cubiomes MIT、Qt LGPLv3、GPLv3）。

### Fixed

- 发布前修整 QA 发现：F1 非法种子清空旧结果 / 进度 / 表格并回到就绪；F2 协调循环改用 `condition_variable::wait_for` 即时唤醒；F3 线程创建 / 进度回调异常安全；F4 `regionCount` 先转 `int64_t` 并拒绝 `threads < 0`；F5 语言加载失败回滚语言下拉框。
- 更正初始变更记录中固定参考 submodule 的路径笔误（`eference/cubiomes` → `reference/cubiomes`）。

### Notes / known limitations

- 近似模式：无官方 26.3 oracle / 真实生成对拍；不含雕刻层、含水层与真实结构生成；不保证进游戏生成；11 点 8/10/11（#11 −9）；`(15008,-2784)` 估算 −55 vs 参考约 −54。
- 仅 26.3 普通世界；范围 / 阈值固定；无批量、验证、地图、导出、一键复制、暂停、历史记录、设置持久化。
- 无 GitHub Release 资产；CI 工作流示例未启用（缺 `workflow` scope）；构建脚本以 Windows PowerShell 5.1 验证，PS7 未实测。
