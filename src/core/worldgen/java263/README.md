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
| terrain generation heightmap | **225/225 chunks × 256 columns, 0 diff** vs tick-frozen oracle; carver-on and carver-off | `batch_validate225_zoom.txt` |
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
hits with `hpos <= maxY` sorted by `(hpos, x, z)`. CLI:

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

## Important limits

* **No features/structures/Beardifier in the heightmap.** The port is exact
  for generation-time terrain (no features; structures off). Early structures
  (`trial_chambers`, `mineshaft`, `abandoned_camp_swamp`, `ruined_portal_swamp`,
  `stronghold`) and the Beardifier (`terrain_adaptation != NONE`, 24-block
  kernel) can raise HPos on a candidate. Use the early-structure risk gate
  (`_scratch/java263/early263/risk_gate.py`) to flag those before treating a
  candidate as certified low-Y. The 6 HPos oracle cases happened to be
  unaffected in the integer average.
* **Fluid ticks after generation are not included.** Oracle heightmaps must
  come from a tick-frozen world (`/tick freeze` before force-loading) or be
  saved immediately after generation; ordinary ticking worlds change 29+
  columns of the target chunk through later water flow. HPos is computed at
  FEATURES, before those ticks.
* **Not yet wired into the default search dispatcher.** `predictSwampHut` is a
  native evaluator/verifier API and CLI; the existing `runLowyExactSearch`
  still serves all Java groups through the old LowYSwampHut 2.0.3 core.
  Search-path integration and early-structure/Beardifier modelling are the
  remaining steps.
* **Single-threaded.** The C port modules use file-scope state (density
  buffers, carver marks, spread region). Calls must be serialized; do not call
  `predictSwampHut` concurrently from multiple threads without adding
  per-thread contexts.
* `height263` is for the fixed range/minY of the overworld (−64, 384). It is
  not a custom-world height port.
