# Java 26.3 exact terrain / start-gate / HPos port

This directory is the tracked, buildable home of the Java 26.3 exact port. It
started as the `_scratch/java263/port` research prototype and was integrated
into `witchfinder_java263` (static C11+C++ library) once it reached exact
agreement with the 26.3 oracle. The reverse-engineering record is
[`docs/research/v0.3.3-java-26.3-reverse-engineering.md`](../../../../docs/research/v0.3.3-java-26.3-reverse-engineering.md).

## What is exact

Rules are taken from the 26.3 bytecode (deobfuscated client/server jars) and
checked against real 26.3 Oracle worlds. The oracle is a regression reference,
not the source of the rules.

| Layer | Result | Evidence |
|---|---|---|
| NormalNoise / BlendedNoise | 18 noises get/addToVolume + blended, bit-exact | `_scratch/java263/port/out/noise_test` |
| Density functions | 22 functions get; final_density volumes 0/98304 bits | `density_test_round4.txt` |
| start gate | 353/353 real candidates: climate target, RTree winner, gate, precheck | `gate_selftest.log` |
| getBaseHeight (column aquifer) | 343/343 | `baseheight_targets.tsv` |
| terrain generation heightmap | **675/675 chunks × 256 columns, 0 diff** across three tick-frozen regions (target 938,−174; pair3 −3326,−2235; pair2 −5307,5079); carver-on all three, carver-off on the target region | `batch_validate225_zoom.txt`, native region checks |
| HPos / BB / orientation | 6/6 full-hut oracle cases; integrated probe self-test | `witchfinder_java263_probe --selftest` |

The native module reproduces the whole generation-time terrain chain:
float32 `NoiseStack`/`PerlinNoise` → 26.3 `final_density` → chunk-volume
`Aquifer` doFill → swamp `MaterialRule` (with `BiomeManager.getBiome` fuzzy
zoom, not the raw NBT biome) → two-stage carvers (`uncarvable`, canyon
1.0/0.0, `hasGrass` → `topMaterial`) → `LevelChunk.postProcessGeneration`
one-tick marked-water spread over a 3×3 chunk region (cross-chunk flow) →
first non-air column (`MOTION_BLOCKING_NO_LEAVES` terrain-only form).

`java263_predictor.h` adds: swamp-hut placement-candidate test
(spacing 32, separation 8, salt 14357620), exact start gate
(`getBaseHeight` − 1, quart-Y climate, 19-ary RTree), horizontal orientation,
63-column truncated-mean `HPos`, piece BB, and the structural spawn box
(`swamp_hut` monster→witch / creature→cat use `structureHasPieceAt` on the
piece bbox, closed interval).

`early/mineshaft263.c` is the MIT-licensed cubiomes 26.3 mineshaft generator
copy from the early263 research line (patched with trailing RNG replay); it
includes `reference/cubiomes` headers and is used only for the early-risk
mineshaft piece geometry.  `early/java263_early.c` adds the Y replay.

## API

```cpp
#include "java263_predictor.h"

auto p = witchfinder::java263::predictSwampHut(seed, chunkX, chunkZ);
// p.placement_candidate, p.gate_ok, p.start_y, p.orientation_index, p.wide_x,
// p.x0/z0/x1/z1, p.hpos, p.bb_min_y/bb_max_y, p.spawn_x0..spawn_z1
```

Or run the console probe in `build/bin/Release/witchfinder_java263_probe`:

```powershell
witchfinder_java263_probe --selftest
witchfinder_java263_probe --seed -143551518615525778 --chunk 938 -174
witchfinder_java263_probe --seed -143551518615525778 --chunk 938 -174 --heights h.txt
```

`height263.h` exposes `java263_ctx_create` / `java263_eval_chunk` for raw
256-column heightmaps. Evaluation of a chunk computes the 3×3 region, so it
costs about 0.1 s on this machine; placement-candidate rejection is instant
and gate failures skip the heightmap.

`searchSwampHutExact(seed, minX, maxX, minZ, maxZ, maxY)` in the same header is
the direct exact search path: enumerate every swamp-hut placement candidate in
the block rectangle, evaluate the exact start gate and exact HPos, and return
hits with `hpos <= maxY` sorted by `(hpos, x, z)`.  Pass `certifiedOnly=true`
(CLI `--certified-only`) to drop hits whose terrain HPos could be changed by
early structures/Beardifier (`HutPrediction::hposRisk()`).  CLI:

```powershell
witchfinder_java263_probe --seed -143551518615525778 --search 15008 -2784 1000 -40
# search center=15008,-2784 radius=1000 maxY=-40 candidates=17 gates=6 hits=1
# hit x=15008 y=-54 z=-2784 orient=1 bb=[15008,-54,-2784,15016,-48,-2778]
```

It is a candidate-enumeration path with no phase-1 climate approximation
(placement formula only). Cost per placement candidate is roughly 10–15 ms
(process-startup included in the probe), and each gate survivor costs a
3×3-chunk heightmap (~0.1 s); a 2000-block square (~17 candidates) takes
~0.5 s. The default 262144-block search square has ~1.05M placement
candidates, so it is not yet used as the default `runSearch` dispatch.

### Early-structure / Beardifier risk flags

`HutPrediction::earlyRiskFlags` (also `evaluateEarlyRisk(seed, cx, cz, hp,
haveHp)` / probe `--risk cx cz [--hp H]`) is the native conservative risk gate:

| bit | meaning |
|---|---|
| `1` | abandoned_camp_swamp start in one of the 4 chunks whose 2x2 NW block can touch the hut (proven 336/336 chunk reach; bbox envelope) |
| `2` | trial_chambers placement within the 4-sample chunk envelope rel x[-4,4], z[-5,5] (not an exact piece test) |
| `4` | ruined_portal_swamp start in one of the same 4 chunks (2x2 NW template reach) |
| `8` | mineshaft `mineshaft_chunk`: an **exact** piece bbox touches the hut chunk |
| `16` | mineshaft `mineshaft_footprint`: an exact piece bbox intersects the 63-column footprint |
| `32` | mineshaft `mineshaft_above_hp`: a footprint piece has maxY >= terrain HPos |
| `64` | coarse other-Beardifier placement (`village`/`trail_ruins`/`pillager_outposts` ±6 chunks, `ancient_cities` ±8; geometry not modelled) |
| `128` | mineshaft piece reaches a footprint column top (`piece.maxY >= baseline height[col]` for some column in the piece∩footprint rectangle; sound per-column test) |

`hposRisk()` = `camp | trial | ruined_portal | mineshaft_reaches_top |
other_beard_coarse`; a mineshaft piece that only touches the chunk or stays
below every footprint column top cannot change HPos.  The native mineshaft path now includes
the exact 26.3 cubiomes piece generator (`early/mineshaft263.c`, normal
mineshaft only) plus `moveBelowSeaLevel(63, -64, random, 10)` replay:
**29/29 oracle mineshaft starts match the full piece BB multiset**, and the
225-chunk box gives `mineshaft_chunk 59` / `mineshaft_footprint 47`, exactly
the early263 numbers.  A full 225-chunk flag-by-flag comparison against
`early263/risk_gate.py` also matched every non-HP bit (camp 0, trial 0, ruined
0, mineshaft chunk 59, mineshaft footprint 47, other_beard_coarse 84).
Known samples also reproduce early263 flags exactly:
target `(938,-174)` 0x0, pair3 0x1 (camp), pair2 0x58 (mineshaft chunk+
footprint + coarse village), third pair / partial 0x0.
With the per-column height test, pair2's pieces stay below every footprint
column top (`kRiskMineshaftReachesTop` clear) while its footprint+coarse-village
bits remain; the `above_hp` heuristic (32) is also clear, matching early263.

On the small-range `runSearch` path, `SearchHit.earlyRiskFlags` and
`SearchHit.hposRisk` are filled from the native predictor (the QML bridge also
exposes `earlyRiskFlags`/`hposRisk` per hit); old LowY/cubiomes hits carry 0.

Limits: trial_chambers and camp/ruined-portal geometry remain envelopes rather
than exact jigsaw piece tests; other-Beardifier flags are coarse placement
radii; strongholds are not gated.  These flags are **not** an exact HPos
correction — they let the exact evaluator certify clean candidates and exclude
uncertain ones.

## Important limits

* **No features/structures/Beardifier in the heightmap.** The port is exact
  for generation-time terrain (no features; structures off). Early structures
  and the Beardifier (`terrain_adaptation != NONE`, 24-block kernel) can raise
  HPos on a candidate. Native `earlyRiskFlags` covers camp/trial/ruined-portal
  envelopes, exact mineshaft pieces, and coarse other-Beardifier placement;
  use `hposRisk()`/`--certified-only` to exclude uncertain candidates, or the
  scratch `risk_gate.py` for the research-level report. The 6 HPos oracle
  cases happened to be unaffected in the integer average.
* **Fluid ticks after generation are not included.** Oracle heightmaps must
  come from a tick-frozen world (`/tick freeze` before force-loading) or be
  saved immediately after generation; ordinary ticking worlds change 29+
  columns of the target chunk through later water flow. HPos is computed at
  FEATURES, before those ticks.


> **Goal round 3 update — Java search is native-only now.**  `runSearch` routes every Java group/range to
> `runJava263ExactSearch`; no LowY/cubiomes candidate discovery is used for Java low-Y search.
> `javaSearchMode=0` (native fast): lossy native qy14 climate swamp sniff + actual footprint-centre
> baseheight ≤ maxY+16, then exact predictor. `javaSearchMode=1` (full exhaustive): every placement
> candidate, only lossless `gate263_precheck` pruning.  Measured: 11/11 public refs fast; default range
> (1,050,625 regions) → 1 hit in ~17.6 s single-thread; progress/cancel callbacks active.  Old LowY/cubiomes
> code/tests remain in-tree but are no longer on the Java low-Y search path; cleanup is pending.

* **Search routing (round 7):** `runSearch` now sends **all LowY-exact groups**
  (version ids 0..3 = 26.3 / 26.2 / 1.21.6–26.1.2 / 1.21.5) with a **small**
  effective search square (`regionCount <= 256`, e.g. radius 1000 blocks has
  25 regions) to `runJava263ExactSearch`, which calls the versioned
  `searchSwampHutExactVersion` (version RTree + shared terrain + early flags).
  Larger ranges -- including the default 262144-block square (1,050,625
  regions) -- still use the old LowYSwampHut 2.0.3 phase-1 for candidate
  discovery, then `refineJava263LowyHits` re-evaluates **every** hit with the
  versioned native predictor (exact HPos + risk flags; old-tier false positives
  dropped).  Candidate discovery remains the old phase-1 enumeration, so its
  false negatives are not recovered; this is not a blind exact enumeration.
  Default-range benchmark: 1,050,625 regions, ~0.19 s, 1 hit `(15008,−54,−2784)`.
  **Round 8 / Round 12 update — all 7 groups routed:** 1.21.4 (id 4),
  1.21–1.21.3 (id 5) and 26.4 (id 6) are now routed too: small squares use
  `runJava263ExactSearch`; larger squares use the cubiomes candidate discovery
  then the same versioned `refineJava263LowyHits` (exact gate/HPos/risk, old
  false positives dropped).  All ids 0..6 now report target HPos −54 and the
  26.4 native predictor matches the 11 public reference points' **trueY**
  11/11 (8 approx values were -55/-52 while trueY is -54/-43).  26.4 still has
  7 residual height columns vs its Oracle (old era 1); routing is enabled
  with that boundary documented.  UI precision copy/i18n was unified to
  "native exact tier" for all 7 groups in round 14.
  Exact Beardifier correction also remains future work.
  Full-map benchmark (world border, 13.73B regions, 12 logical cores, current
  hybrid with `kMaxScanBands=64`): **234.74 s (3.91 min), 11 hits**,
  58.50M regions/s.  Most of the time is the old LowY phase-1 erosion gate;
  phase-2 + native exact refinement are only a few seconds.
* **Single-threaded.** The C port modules use file-scope state (density
  buffers, carver marks, spread region). Calls must be serialized; do not call
  `predictSwampHut` concurrently from multiple threads without adding
  per-thread contexts.
* `height263` is for the fixed range/minY of the overworld (−64, 384). It is
  not a custom-world height port.

## Remaining Java versions: shared terrain + per-version RTree profile

Oracle work (2026-12-20, `docs/research/java-versions-oracle-reuse.md`) shows
the 26.3 native terrain heightmap is almost version-invariant across
1.21.5 / 26.2 / 26.4 (1 / 1 / 7 differing columns out of 288,000 tested in
tick-freeze terrain-only worlds).  Version differences are mainly the
**RTree/gate** and early-structure profiles, so we reuse this terrain engine
instead of rewriting legacy noise/density stacks.

Implemented in this module for **26.2**:

- `biome_tree_262_exact.h` / `biome_lookup_262.c`: real 26.2 6-ary RTree
  dumped from `client-26.2.jar` (9113 nodes / 7594 leaves / 143 params).
  cubiomes `btree262.h` is stale (7557 leaves) and is **not** used.
- `gate263_set_tree_version(GATE263_TREE_262)` selects the 26.2 tree for
  gate/precheck/biome lookups; `gate263_init(seed)` keeps the selection.
  Default is `GATE263_TREE_263` (19-ary 26.3 tree, unchanged).
- On 1125 sampled chunk centres the 26.3 climate sampler + the 26.2 tree
  matched both 26.2 and 1.21.5 NBT biomes 1125/1125; the 26.3 tree gives 78
  dappled↔plains mismatches.  With the 26.2 tree the target (938,−174)
  gate/start_y/HPos/BB still match the 26.2 tick-freeze Oracle.
- Still pending for 26.2: early-risk profile (abandoned_camp is 26.3-only,
mineshaft/trial etc. need per-version validation), the one far-region height
column difference, and `runSearch`/UI routing.  Until those are closed,
treat `gate263_set_tree_version(GATE263_TREE_262)` as a validated **gate/HPos
building block**, not as a released 26.2 exact tier.

Implemented for **26.4**:

- `biome_tree_264_exact.h` + `biome_lookup_264.c/.h`: real 26.4 19-ary RTree from
  `client-26.4.jar` dump (**8019 nodes / 7595 leaves / 107 params**; 57 overworld
  biomes incl. `ice_caves=189`).  `biome264_lookup` implements **MC-262252**:
  `above = target - max + 1` (26.4 only; no +1 for older trees).
- `gate263_set_tree_version(GATE263_TREE_264)` selects this tree; default
  remains 26.3.  On 1125 sampled chunk centres (same 5 Oracle regions) the
  C climate sampler + 26.4 tree matched the **real 26.4 Java GateProbe**
  `valid` flag **1125/1125** (170 positive / 955 negative); 26.3 climate
  targets equal 26.4 Java targets on all 1125 points.
- 26.4 terrain heightmap vs 26.3 C: 287,993/288,000 columns equal (7 diff,
  max 5) → still needs its own terrain profile for exact HPos/height; the
  gate/RTree is ready.  **N.B. 26.4 chunk NBT biomes are per-block 16³
  PalettedContainers (128 longs for 2-bit palette), not quart 4³**; dump
  readers must use the block container when comparing NBT biomes.  Gate
  validation above uses real Java `MultiNoiseBiomeSource`, not NBT decoding.

Implemented for **1.21.x groups** (cubiomes legacy 6-ary trees):

- `biome_lookup_215.*` (`GATE263_TREE_215`): 1.21.5 and 1.21.6–26.1.2;
  `biome_lookup_21wd.*` (`GATE263_TREE_21WD`): 1.21.4;
  `biome_lookup_20.*` (`GATE263_TREE_20`): 1.21–1.21.3.
  Tables are the existing cubiomes `btree215/21wd/20.h` (6-ary, 9112 nodes,
  7593 high-byte leaves, 139 params); lookup distance has **no** MC-262252 +1.
- Validation (5 regions = 1125 chunks): 1.21.5 `btree215` 1125/1125; extended 1.21.4
  `btree21wd` 1125/1125, 1.21.3 `btree20` 1125/1125, 26.1.2 `btree215` 1125/1125.  Target 938,−174 placement/gate/
  start_y −55/HPos −54/BB passes under all three trees (selftest).
- Terrain heights across all 5 regions (1125 chunks) match 1.21.3–26.2 exactly; each has the
  same one far-column difference vs 26.3 C (230,399/230,400 per extra batch).
- Still pending: broader oracle regions for 1.21.4/3/26.1.2, early-risk
  profiles, the 1/7 rare height columns, and `runSearch` wiring.  RTree/gate
  selector is ready for all 7 Java groups now.

## Version-aware predictor API (round 3)

- `versionProfileSupported(versionId)` maps product Java ids 0..6 → RTree:
  0→26.3, 1→26.2, 2→1.21.6–26.1.2 (215), 3→1.21.5 (215), 4→1.21.4 (21wd),
  5→1.21–1.21.3 (20), 6→26.4 (264).
- `predictSwampHutVersion(seed, cx, cz, versionId)` and
  `searchSwampHutExactVersion(..., versionId, certifiedOnly)` select the tree,
  compute placement/gate/orientation/HPos/BB/spawn from the shared terrain
  engine, and restore the previous tree afterwards.  `predictSwampHut` /
  `searchSwampHutExact` remain 26.3 defaults.
- Early-risk is now validated for 26.2 and 1.21.5 (see next section); the
  remaining groups 1.21.6–26.1.2, 1.21.4, 1.21–1.21.3 and 26.4 still carry
  `kRiskEarlyUnvalidated` (1<<8, included in `hposRisk()`), so `certifiedOnly`
  returns no hit for those groups until their early profiles are validated.
- `runSearch`/UI wiring is still pending; no user-visible routing changed.

## Version-aware early risk (round 4)

- `java263_mineshaft_pieces_mc(...)` / `java263_mineshaft_pieces_version(...)`
  pass the version's cubiomes MC_* enum to the shared mineshaft generator.
  Static decompile comparison: **26.2 `MineshaftPieces` is logically identical to
  26.3's** after normalising the `StructurePieceAccessor` →
  `StructurePiecesBuilder` refactor (stripped source equal, 33,163 chars);
  `MineshaftStructure` is byte-identical 26.2 vs 26.3.  All 1.21+ versions take
  the same `mc > MC_1_18_2` branch in cubiomes.
- Full-world 26.2 Oracle (structures+features on, tick-freeze target 225 chunks):
  - actual `swamp_hut` start at 938,−174: BB `[15008,−54,−2784,15016,−48,−2778]`,
    HPos −54 → matches native prediction exactly (first non-terrain-only hut
    BB/HPos confirmation for 26.2);
  - actual `mineshaft` start at 944,−173: **145 pieces; predicted 145 BBs equal
    the NBT BB multiset exactly**; early flags at that chunk include
    mineshaft-chunk / footprint / per-column reach bits.
- `evaluateEarlyRiskVersion` / `predictSwampHutVersion` now compute versioned
  flags: camp only for 26.3/26.4; old-era ruined-portal origin envelope widened
  from 2×2 to 3×3 chunks; mineshaft uses the versioned MC branch; trial/other
  envelopes unchanged for 26.3 (non-26.3 trial envelope widened to ±8).
- **26.2 and 1.21.5 early profiles are now validated and no longer carry
  `kRiskEarlyUnvalidated`:**
  - 26.2 full-world target (225 chunks) + trial/village regions: actual starts
    `trial_chambers` ×2 (935,−157 / 286,−84), `ruined_portal_ocean` (−460,491),
    `village_snowy` (281,−90), `mineshaft` ×4, `swamp_hut` (938,−174).  Each
    actual start is flagged at its own chunk with the expected bit; target
    early flags are 0; camp stays clear.
  - 1.21.5 full-world Oracle has the same actual starts at the same coordinates;
    version 3 flags match the same bits and target is 0.
  - `certifiedOnly` now keeps the 26.2 / 1.21.5 target (HPos −54, risk clean).
- **Round 6 follow-up: all remaining groups validated.**
  - 1.21.4, 1.21.3, 26.1.2 full-world Oracles have the same actual starts
    (trial ×2, ruined_portal_ocean, village_snowy, mineshaft ×4, swamp_hut) at
    the same coordinates; flags at v=4/2/5 cover them; targets are clean.
  - 26.4 full-world Oracle has the same starts plus `abandoned_camp_forest`
    (−457,504): camp flag fires there (`0x141`).  Actual 26.4 swamp_hut BB
    `[15008,−54,−2784,15016,−48,−2778]` / HPos −54 matches, and the actual
    26.4 mineshaft at 944,−173 has 145 pieces matching native 145/145 BBs.
  - `kRiskEarlyUnvalidated` is therefore **not set by any version** now;
    `certifiedOnly` keeps the clean target for all 7 groups (HPos −54).
  - Early risk is still a conservative **risk gate**, not an exact HPos
    correction (camp/trial/ruined/other are envelopes; strongholds not gated;
    no per-column Beardifier write-back).

CPU micro-optimisations (rounds 1 + 9):
- `nz263_init` keeps the NormalNoise/Perlin cache when re-initialised with the
  same seed (search used to rebuild all permutation tables repeatedly).
- `predictSwampHut` now allocates the ~3 MB terrain context only **after** the
  start gate passes (gate-failing candidates no longer allocate/zero it), and
  `searchSwampHutExactVersion` shares one context across candidates, skips the
  redundant placement-candidate check, and no longer re-allocates per hit.
- **Round 11 footprint evaluation:** `predictSwampHut` now calls
  `java263_eval_chunk_footprint` — only the centre + N + W + NW chunks are
  built, because E/S/SW/SE neighbours are processed after the centre and can
  only reach local x=15 / z=15, while every swamp-hut footprint is local
  x/z 0..8.  Validated full-vs-footprint **0 diffs across 26.4's 1125 chunks
  and 26.2's 900 chunks (local x/z 0..8)**, 11/11 26.2 HPos refs, selftest.
- Exact-search 17-candidate probe: **~0.542 → ~0.509 → 0.229 s** single runs
  and **567 → 523.5 → 262.1 ms** five-run average (2.2× vs round 9; 2.37× vs
  the original); default-range ids 0..3 ~0.188 → 0.130 s.  The NormalNoise
  cache is keyed by seed; different seeds rebuild.

- **26.4 UpscaleFunction port (round 13):** `fill_chunk_corners264` / the
  `d263_set_upscale_264` variant implement 26.4's linear upscale (x→z,
  `(1−a)v0+a v1`, y multiplication).  Against the real 26.4 density reference
  at chunk 938,−174 AND pair3 chunk −3326,−2235 after the 26.4 layout
  permutation: **98,304/98,304 bits identical each** (196,608/196,608 total).  The variant is kept for the 26.4 tree profile; the 7 residual
  height columns are therefore not upscale rounding — they come from 26.4
  ChunkTerrainBuilder/carver/aquifer/material.


## Round 22: 26.4 Mth.sin/cos rounding fix → 26.4 heightmap 288,000/288,000 exact

- Discovered via `javap` that 26.4 `Mth.sin(double)` / `Mth.cos(double)` changed table-index
  rounding: **`trunc(a*10430.378350470453 + 0.5)`** for a>=0, with negative angles mirrored via
  `-sin(|a|)` (cos even).  26.3 (and C's old `crv_mc_sin/cos`) used plain `trunc(a*C)`.
- C now has `crv263_set_mth_264(1)` for the 26.4 tree profile (enabled in
  `java263_eval_chunk`/`eval_chunk_footprint` via `gate263_tree_version()==GATE263_TREE_264`);
  26.3/26.2/1.21.x keep the 26.3 formula.
- This was the sole cause of the 7 residual 26.4 height columns: the +0.5 rounding flips a
  handful of carver-mask boundary voxels (939,−172 local (15,63,3) was set by source 939,−174
  cave; Java MaskProbe confirmed the mask bit difference).
- Result: 26.4 five-region heightmap **288,000 / 288,000 columns 0 diff** (previously 287,993).
  selftest PASS; core tests 2481 PASS; 26.3/old-era paths unchanged.
  Residual height difference now only old era: 1 / 288,000 (far 2010,−1993 col43).
