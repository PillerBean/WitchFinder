# Research records (v0.3)

This folder keeps the v0.3 research / evidence behind the version tables, Bedrock
worldgen checks and the coverage model. It is **not** the user manual; the
normative product docs are the repository README, [`../USAGE.md`](../USAGE.md),
[`../architecture.md`](../architecture.md), [`../verification.md`](../verification.md)
and the QA report.

| File | Status | What it is |
|---|---|---|
| [`v0.3.3-java-26.3-reverse-engineering.md`](v0.3.3-java-26.3-reverse-engineering.md) | **Stage 1–3 research + implementation record** (2026-12-20) | Java **26.3** 完整精确链：start 放置/群系门（C 端到端 353/353）、float32 噪声/密度/两阶段 carver/chunk+column Aquifer/Material+swamp 地表水/跨 chunk spread（225 chunk×256 列 0 diff）、HPos/BB/spawn 框（6/6）、native early-structure risk gate + 精确 mineshaft piece（29/29）、`src/core/worldgen/java263/` 模块与 probe/exact search、`runSearch` 小范围 exact 路由；Beardifier 未逐列写回（风险门控/认证）、默认大范围仍走旧 LowY tier。 |
| [`java-versions-oracle-reuse.md`](java-versions-oracle-reuse.md) | **Oracle reuse evidence** (2026-12-20) | 26.2/1.21.5/26.4 tick-freeze terrain-only Oracle 与 26.3 C 逐列对拍：26.2/1.21.5 仅 1/288,000 列差，26.4 7 列；26.2 真实 6 叉 RTree；26.3 climate np + 26.2 精确树对 26.2/1.21.5 NBT 群系 0/1125 mismatch（26.3 树 78 mismatch）。据此改为共享 terrain 引擎 + per-version RTree/gate profile。 |
| [`java-remaining-versions-plan.md`](java-remaining-versions-plan.md) | **Work plan** (2026-12-20, v0.4.0 之后) | 剩余 Java 版本（26.4 / 26.2 / 1.21.6–26.1.2 / 1.21.5 / 1.21.4 / 1.21–1.21.3）native exact 的统一流程（资产→字节码 DIFF→Java 参考→C profile→oracle→接入→CPU 优化）、DoD、顺序（先易后难，26.4 大重写放最后）与状态表。 |
| [`v0.3.2-map-zoom-tiles.md`](v0.3.2-map-zoom-tiles.md) | **v0.3.2 map note** (2026-12-20) | 地图局部视图 / 固定 0.5–8 px/block / 居中 / 世界对齐 48 格瓦片 + 64-tile LRU / 框内无文字 的来源、取舍与验证口径。仅地图；不改搜索 / 精度 / 96。 | 
| [`v0.3.1-precision-and-map-fixes.md`](v0.3.1-precision-and-map-fixes.md) | **v0.3.1 research note** (2026-12-17 late) | Java LowYSwampHutFinderBase 2.0.3 exact tier (provenance, MIT, 4-group mapping, 26.3 btree262 caveat, 11/11 reference table, limits) + Bedrock pre-1.20.50 96-block limit (MCPE-102197 formula, affected groups, mixed 1.20–1.21.44 caveat, solver cell 208 / budget 128M, probe 134 evidence) + v0.3.1 map/zoom/D-row fixes. **Current authority for 96-block and the v0.3.1 exact-tier facts; for Java 26.3 accuracy see v0.3.3 reverse-engineering note (not yet implemented).** |
| [`v0.3-versions-and-bedrock-mechanics.md`](v0.3-versions-and-bedrock-mechanics.md) | **Final research record** (2026-12-17 19:20; updated with final decisions) | Java 1.21+ 7 biome groups; Bedrock 0.14.0–26.71 17 groups; official release lists (2026-12-17); Bedrock `Swamp_Hut` positions / biome-gate probe (234 vectors, gate flips, window counts); spawn-shell geometry and coverage definition; README-ready facts; open risks. §0.1–§0.3 correct the earlier stale labels (Java latest **26.4**, not 26.3; Bedrock latest **26.71**, 26.66 does not exist). |
| [`v0.3-contract-draft.md`](v0.3-contract-draft.md) | **Internal draft — superseded / historical** | Early v0.3 design contract. Its labels (26.3 default, 26.60–26.66, 1.16–1.17.30, 1.20–1.21 …) and default D=8 are obsolete; see the banner at the top of that file. Kept only to record the design history and because old source comments still mention it. |

## Final adopted facts (short)

- **Java 7 groups** (new→old): `26.4` (**default**), `26.3`, `26.2`, `1.21.6–26.1.2`, `1.21.5`, `1.21.4`, `1.21–1.21.3`.
  26.4.1 was RC/snapshot only on 2026-12-17 and is not included.
- **Bedrock 17 groups** (new→old): `26.60–26.71` (**default**), `26.40–26.52`, `26.30–26.35`, `26.20–26.23`,
  `1.21.60–26.13`, `1.21.50–1.21.51`, `1.20–1.21.44`, `1.19`, `1.18`, `1.16–1.17.41`, `1.14`, `1.7–1.13`,
  `1.4–1.6`, `1.2`, `1.1`, `1.0`, `0.14–0.16` (approximate; `MC_1_0` proxy). No 1.3, no 1.15, no 26.66.
- **Final spawn model (v0.3.1)**: inner 24; legacy **only 1.14 and older** → 24–54 (approximate, D ignored);
  modern **1.16–1.17.41 and newer** → D=4: 24–44; D>4: 24–128 with chunk taxicab ≤ D−1; **default D=4** (range 4–12);
  1.16–1.17.41 includes a pre-1.16.100 approximation; D=5 ambiguity is not modelled. **v0.3.1 96-block**: for the whole groups
  1.16–1.17.41 / 1.18 / 1.19 at D≥6 the hut chunk NW-centre block (+7,+7) must be within Euclidean 96 of the AFK integer center
  (boundary inclusive); the mixed 1.20–1.21.44 group stays modern and its 1.20–1.20.41 subset remains unmodelled. See the v0.3.1 note.
- **Coverage**: single plan — max covered hut origins; AFK center inside the effective square; `24 ≤ d ≤ Rout`;
  chunk taxicab when D>4; `totalHuts`; deterministic tie-break; small/medium clusters exact, large clusters heuristic
  (not proven globally optimal; exact-scan work budget **128M**; v0.3.1 96-block mode uses 96-disks and cluster cell 208).
- **Structure origin**: `getStructurePos` → chunk centre **+8**; gate only `swamp` / `swamp_hills`, excluding
  `mangrove_swamp`; ≥1.18 gate samples 1:4 y=79 (≈ block y=316) 3D biome, while the map samples y=63 — these can differ.
- **Sources**: Mojang `version_manifest_v2.json`, Minecraft Wiki Java/Bedrock version history, Simulation distance /
  Mob spawning / Swamp Hut pages, Mojira MCPE-79359 / MCPE-95568 / MCPE-102197 (all captured 2026-12-17); local
  `reference/cubiomes`, SlimeFinder's `third_party/cubiomes-bedrock`, and probe artifacts under `build-research/`.
- **v0.3.1 Java exact tier**: MIT **LowYSwampHutFinderBase 2.0.3** (M33Galaxy / SunnySlopes; commit `89df28b5…`) vendored in
  `third_party/lowyswamphut/`; exact for 26.3 / 26.2 / 1.21.6–26.1.2 / 1.21.5 (26.3 reuses the 26.2–26.3 btree262 tree → approximate caveat);
  26.4 (default), 1.21.4, 1.21–1.21.3 and all Bedrock groups stay approximate. 11/11 references exact; default seed Y −54 exact vs −55 approx.
  See the v0.3.1 note and ADR 0008.
- **Final decisions / consequences**: [ADR 0005–0007](../adr/), [`../architecture.md`](../architecture.md),
  [`../verification.md`](../verification.md); QA numbers: `docs/qa-report.md` §23–§38.

> Version facts are time-sensitive (Java 26.4 released 2026-12-08; Bedrock 26.71 released 2026-12-15; Java 26.4.1 and
> Bedrock 27.0 were not release versions on 2026-12-17). Re-check the official manifest / Wiki before a later release.
