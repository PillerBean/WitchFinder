# Java 26.3 Exact Engine

v0.4.0 在 `src/core/worldgen/java263/` 加入 Java 26.3 的 native C/C++ 精确实现
（CMake target `witchfinder_java263`，链接进 `witchfinder_core`）。规则来自 26.3 反编译字节码，
Oracle 世界只用于回归对拍，不作为规则来源。

## 链路

```
26.3 float32 NoiseStack / NormalNoise / BlendedNoise
→ density functions (22) → final_density 16×384×16
→ chunk-volume Aquifer doFill
→ MaterialRule（BiomeManager fuzzy zoom 的 y=62 swamp mask）
→ 两阶段 carver（uncarvable、canyon 1.0/0.0、hasGrass → topMaterial）
→ LevelChunk.postProcessGeneration：marked-water one-tick spread（3×3 跨 chunk）
→ first non-air（生成期 MOTION_BLOCKING_NO_LEAVES 高度图）
```

- **start gate**：`gate263`（`d263_*` climate getters + 精确 19 叉 RTree + column-volume Aquifer
  `getBaseHeight`）；`start_y = baseHeight − 1`。
- **HPos / BB / spawn box**：SwampHut placement（spacing 32 / separation 8 / salt 14357620）→
  `setLargeFeatureSeed` 朝向 → 63 列截断平均 `HPos`；piece BB `y=[HPos, HPos+6]`；
  swamp_hut 的 monster→witch / creature→cat spawn box 等于 piece bbox（`structureHasPieceAt` 闭区间，
  结构刷怪规则）。
- **early-structure risk flag**（`earlyRiskFlags`）：
  - `1` abandoned_camp（2×2 NW、336/336）
  - `2` trial_chambers（4 样本 chunk 包络）
  - `4` ruined_portal_swamp（2×2 NW）
  - `8/16/32` mineshaft：exact piece 触 chunk / 触 footprint / piece.maxY ≥ HPos
  - `64` other_beard_coarse（village / trail / outpost ±6、ancient_city ±8）
  - `128` mineshaft piece 够到任一 footprint 列顶（逐列 sound reach）
  - `hposRisk()` = `1|2|4|128|64`；`searchSwampHutExact(..., certifiedOnly=true)` 只留 clean 候选。

## API / 工具

```cpp
#include "java263_predictor.h"
auto p = witchfinder::java263::predictSwampHut(seed, chunkX, chunkZ);
// p.placement_candidate, p.gate_ok, p.start_y, p.orientation_index, p.wide_x,
// p.x0/z0/x1/z1, p.hpos, p.bb_min_y/bb_max_y, p.spawn_*, p.earlyRiskFlags
```

- `searchSwampHutExact(seed, minX, maxX, minZ, maxZ, maxY, certifiedOnly=false)`
- `height263.h`: `java263_ctx_create` / `java263_eval_chunk`（256 列高度图）
- `evaluateEarlyRisk(seed, cx, cz, hp, haveHp)`
- `witchfinder_java263_probe.exe`：`--selftest`、`--chunk CX CZ`、`--search CX CZ R MAX_Y`、
  `--risk CX CZ [--hp H]`、`--mineshaft CX CZ`、`--zoom-mask CX CZ FILE`

## Oracle 对拍（tracked 构建）

| 层 | 结果 |
|---|---|
| Noise / BlendedNoise | 18 个噪声 get/addToVolume + blended 逐位一致 |
| Density | 22 函数；final_density 两个 chunk 各 0/98304 bits |
| getBaseHeight | 343/343 |
| start gate | 353/353（target 6 元组、lookup、gate、precheck） |
| terrain heightmap | **675/675 chunk × 256 列 0 diff**（target / pair3 / pair2 三区，tick-freeze；carver-on；target 区 carver-off 也 0） |
| HPos / BB | 6/6（含 camp/village 近邻、partial、lowY） |
| mineshaft | **29/29** oracle piece BB 多重集 |
| risk flags | 225 chunk 与 early263 全量一致；target 0x0，pair3 0x1，pair2 0x58 |

> Oracle 必须 `/tick freeze` 或生成后立即保存：普通 ticking 世界的流体 tick 会改变 35 列水高位，不是生成期结果；
> HPos 在 FEATURES 时计算，早于这些 tick。

## 搜索接入

- **小范围**（`versionId=0 && regionCount≤256`）：`runJava263ExactSearch` → `searchSwampHutExact`，无 phase1 近似。
- **大范围（含默认 262144 半径）**：旧 LowY phase1 候选发现 → 每个候选都用 native `predictSwampHut` 重算
  exact placement/gate/HPos + early risk，填 `SearchHit.earlyRiskFlags`/`hposRisk`，旧 tier 假阳性被丢弃。
  **候选发现仍依赖旧 phase1**（它自身有启发式假阴性），因此大范围不是完整 exact 枚举。
- 性能：全图 hybrid 234.74 s / 11 hits（12 逻辑核）；`kMaxScanBands=64`；`WITCHFINDER_LOWY_PROFILE=1` 可看阶段计时。
  CPU 1 分钟下限与 GPU 评估见 [研究文档 §12](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3.3-java-26.3-reverse-engineering.md)。

## 源码与完整证据

- [src/core/worldgen/java263/README.md](https://github.com/PillerBean/WitchFinder/blob/main/src/core/worldgen/java263/README.md)
- [docs/research/v0.3.3-java-26.3-reverse-engineering.md](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3.3-java-26.3-reverse-engineering.md)（§10 验收矩阵、§11–§12 性能）
- `docs/archive/README-full-2026-12-20.md`（v0.3.2 时代完整长版 README）
