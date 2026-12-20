# 26.3 native terrain 跨版本复用证据（2026-12-20）

重要转折：原先计划假设 1.21–26.2 需要单独 legacy-double 引擎、26.4 需要全新 terrain 引擎。
实测 tick-freeze Oracle 显示：**26.3 native terrain 高度图对 1.21.5 / 26.2 / 26.4 几乎完全一致**，
版本差异主要集中在 **RTree/gate/群系**（以及极少数高度列、early risk）。因此不再需要重写 legacy noise/density 引擎；
应做 **一套共享 terrain 引擎 + 版本 profile（RTree/gate/HPos/early）**，并逐列修正罕见差异。

## Oracle 资产（tick freeze, terrain-only datapack, features removed）

| 版本 | server jar | 世界路径 | 备注 |
|---|---|---|---|
| 26.2 | `_scratch/java_versions/26.2/server.jar` | `_scratch/java_versions/26.2/oracle/world_terrain262_frozen` | 6-ary RTree; old SurfaceRules |
| 1.21.5 | `.../1.21.5/server.jar` | `.../1.21.5/oracle/world_terrain_frozen` | pack_format 71 |
| 26.4 | `.../26.4/server.jar` | `.../26.4/oracle/world_terrain_frozen` | pack 129 (min_format/max_format) |
| 26.3 | `_scratch/java263/oracle/world_terrain_frozen` | — | 既有 |

每个版本抽取 5 个 225-chunk 区域（15×15 chunks；tick freeze 后 forceload + save）：
`target`（931..945,−181..−167 / 低 Y 沼泽 target 区）、`pair3`（−215..−201,−147..−133）、
`pair2`（−339..−325,310..324）、`far`（2000..2014,−2000..−1986，山地/平原）、
`dappled`（−1520..−1506,875..889；26.3 的 dappled_forest 带）。

高度图从 region NBT `Heightmaps.MOTION_BLOCKING_NO_LEAVES` 解码（raw 0..384 → Y = raw − 64）；
与 `witchfinder_java263_probe --heights` 的 26.3 C 引擎输出逐列比较。

## 结果（26.3 C terrain vs Oracle）

| Oracle | chunk | 列 | 完全一致列 | 不一致 | max|diff| |
|---|---|---|---|---|---|
| **26.2** | 1125 | 288,000 | **287,999** | 1（far: world 32171,−31886，oracle 69 / 26.3 C 68） | 1 |
| **1.21.5** | 1125 | 288,000 | **287,999** | 1（同一列） | 1 |
| **26.4** | 1125 | 288,000 | **287,993** | 7（target 2、pair3 1、pair2 1、far 3；max diff 5 at pair2 −325,318） | 5 |

且 26.2 与 1.21.5 这 5 个区域的 FNV16 完全一致（target `db702826c94fa62f`、pair3 `9c22279b54df6216`、
pair2 `8fb7351e2a7b3bf2`、far `5b42e6ecc2556083`、dappled `886548c98a8593f5`），1.21.5→26.2 高度图无差；
26.4 在 dappled 区一致、其余 4 区仅 7 列偏差 → 26.4 并非"terrain 完全不同"，只是 `UpscaleFunction` /
`ChunkTerrainBuilder` 的罕见边界差异（26.4 agent 的 25% density bits 差只造成 0.0024% 高度列差）。

## RTree / gate 证据

- 26.2 真实 RTree dump：6-ary、**9113 nodes / 7594 leaves**；cubiomes `btree262.h` 只有 7557 leaves → 已用
  dump 生成 `biome_tree_262_exact.h`（143 params，9113 nodes，DFS 回读 0 mismatch）。
- `pred_gate_np.csv`：26.3 C `gate263_climate` 对 1125 个 chunk 中心（start_y 取 C 的 `gate263_start_y`）算 np；
  分别用 26.3 19-ary 树、26.2 6-ary 树查找，与 26.2 / 1.21.5 Oracle NBT 的实际 biome 比较：

| 实际 NBT | 26.3 树 | 26.2 树 |
|---|---|---|
| 26.2 | 78/1125 mismatch（dappled ↔ plains） | **0/1125** |
| 1.21.5 | 78/1125 mismatch（同上） | **0/1125** |

⇒ **26.3 C 的 climate np 在这些样本上逐值等于 26.2/1.21.5 的量化 target**（至少 1125 点），gate 只差 RTree 表；
使用 26.2 精确树 `biome262_lookup` 后 0 mismatch。1.21.5 在样本上也可用 26.2 树（sulfur 差异未覆盖，仍需自己的
RTree；cubiomes `btree215` 待验证）。26.3 的 19-ary 树会把 dappled 判给 1.21.5/26.2 的 plains → 必须按版本换树。

## 对实现的影响

1. **不再写 legacy noise/density/carver/SurfaceRules 引擎**；`java263` terrain 直接作为共享引擎。
2. 新增版本 profile：`{RTree header/order/steps, climate quantize/distance fix, biome names, gate}`；
   - 26.2: 6-ary exact tree（已有 `biome_tree_262_exact.h`），无 MC-262252 +1；
   - 1.21.x: 各组 6-ary real tree（b2xx；1.21.5/4/3 混淆 jar 需 remap dump 或用经验证的 cubiomes 表）；
   - 26.4: `btree264.h`（agent 50k+20k 0 mismatch）+ **distance `+1`（MC-262252）** + ice_caves(189)；
3. HPos/BB/spawn 逻辑共享；已证 target 26.2/1.21.5/26.4 的 63 列 target HPos 均 = −54（高度图逐列一致，除 26.4 两列
   不在 target footprint？需再核）；继续用完整小屋 Oracle 验证。
4. early risk 按版本 profile（abandoned_camp 仅 26.3；trial/mineshaft 等需版本核实）。
5. 仅剩的高度差异列：26.2/1.21.5 1 列、26.4 7 列；逐列定位（noise ULP / dappled surface / 26.4 upscale）后加
   profile 修正或确认边界；这是 exact 的最后关口。
6. 搜索接入可大幅简化：同引擎按 versionId 切树/gate/profile；不必为每版再复制 C 模块。

## 复现脚本（scratch）

- `_scratch/java_versions/26.2/{setup_oracle262.py,oracle_run262.py,extract_heights262.py,extract_more262.py,compare_extra262.py}`
- `_scratch/java_versions/{setup_oracle_old.py,oracle_run_old.py}`（1.21.5 / 26.4）
- `_scratch/java_versions/1.21.5/{extract_heights1215.py,extract_more.py,compare_extra.py}`
- `_scratch/java_versions/26.4/{extract_heights264.py,extract_more264.py,compare_extra264.py}`
- `_scratch/java_versions/compare_surface_biomes.py`、`compare_trees_to_actual.py`、`pred_gate_np.csv`
- `_scratch/java_versions/26.2/biome262/{make_exact_tree262.py,biome_tree_262_exact.h}`
- scratch C：`biome_lookup_262.c/.h`、`gate_np_scan.cpp`（与 tracked 版同逻辑，临时代码）


## Tracked implementation (round 1)

- `src/core/worldgen/java263/biome_tree_262_exact.h`、`biome_lookup_262.c/.h` 已入库；
  `gate263_set_tree_version(GATE263_TREE_262)` 切换 gate/precheck/biome lookup，默认仍 26.3。
- `tests/java263_probe.cpp --selftest` 新增：26.2 RTree shape/validate、26.2/26.3 的 dappled↔plains 差异、
  26.2 树下的 target gate/start_y/HPos/BB。全量 core tests 2481 PASS。
- CPU：`nz263_init` 同 seed 复用 NormalNoise 缓存；17-candidate exact search 约 0.542→0.534 s（5 次平均
  567→532 ms，~6%）；target 256 列 oracle hash 不变。
- 待办：26.2 early-risk profile、far 1 列高度差、runSearch/UI 接入；然后 1.21.6–26.1.2 → 1.21.5 →
  1.21.4 → 1.21–1.21.3 → 26.4 的 RTree/gate 与 Oracle；1.21.x 混淆 jar 的 RTree dump/remap 工具。


## 26.4 gate/RTree（round 2）

- 从 26.4 实时 dump 生成 `biome_tree_264_exact.h`：19-ary、**8019 nodes / 7595 leaves / 107 params**；
  57 个 overworld 群系含 `ice_caves=189`。
- 26.4 Java `Climate.Parameter.distance`：`above = target - max + 1L`（MC-262252；26.3 无 +1）。
  `biome264_lookup` 按此实现。
- **Gate 对拍**：用 26.4 真 `GateProbe` 对 1125 个 chunk 中心求真实 target/pre/valid；26.4 target 与
  26.3 C np 1125/1125 相同；C 26.4 tree +1 的 swamp 预测与 Java valid **1125/1125 一致**
  （170 pos / 955 neg）。已加入 `gate263_set_tree_version(GATE263_TREE_264)` 与 selftest。
- **NBT 注意**：26.4 chunk NBT 的 biome 容器变成 **16³ per-block**（3 色 = 2 bit ×4096 → 128 longs；
  26.2/1.21.5 是 4³ quart =64 entries）。用旧 yzx quart 解码 26.4 NBT 会得到 36~161 个假 mismatch；
  不能用 NBT 解码判 gate。26.4 的 `getNoiseBiome`/GateProbe 才是 gate 真值；HPos 要按 26.4 block 高度图另行对拍。
- 待办：26.4 terrain/HPos profile（当前 7/288,000 列差）、early risk、search 接入。


## 1.21.4 / 1.21.3 / 26.1.2 Oracle + legacy RTree（round 2）

- 生成 1.21.4 / 1.21.3 / 26.1.2 的 target 225-chunk terrain-only tick-freeze Oracle；
  与 26.3 C 对拍：三版均 **57,600/57,600 列 0 diff**，FNV16 同为 `db702826c94fa62f`（与 26.2/1.21.5 相同）。
- NBT quart 群系对照（target 225 chunk 中心，26.3 C np）：
  * 1.21.4 + `btree21wd` 225/225；1.21.3 + `btree20` 225/225；26.1.2 + `btree215` 225/225；
  * 1.21.5 + `btree215` 之前已 1125/1125。
- 注意 cubiomes legacy 头实际是 **6-ary / 9112 nodes / 7593 high-byte leaves / 139 params**
  （`parse_tree.walk` 只数到 7568，是遍历计数问题；直接数 high byte=0xFF 得 7593；
   `validate_tree` 用 7593 后通过）。btree20/21wd/215 均通过已测 Oracle；`btree262` 不行（旧表）。
- 已落地：`GATE263_TREE_215`、`GATE263_TREE_21WD`、`GATE263_TREE_20`、对应 lookup/selftest；
  至此 **7 个 Java 组都有精确 RTree/gate profile**（26.3 默认；26.2/26.4/215/21wd/20）。
- 待办：1.21.4/3/26.1.2 的 pair3/far/dappled 扩展 Oracle；early-risk 版本 profile；
  26.2/26.4 的 1/7 列高度差；`runSearch`/UI 接入；1.21.x 混淆 jar 的 RTree 独立 dump（目前用
  cubiomes legacy 表 + Oracle 验证，未直接 dump 混淆 jar）。


## Round 3: 1.21.x 扩展 Oracle（1125 chunk / 5 区）

- 为 1.21.4 / 1.21.3 / 26.1.2 追加 pair3 / pair2 / far / dappled 四区（target 已有）：
  每版 **230,399/230,400 列一致**（唯一差异仍是 far 2010,−1993 列 43：旧 era 69 / 26.3 C 68），
  五区 FNV16 与 26.2/1.21.5 完全相同（pair3 `9c22279b...`、pair2 `8fb7351e...`、far `5b42e6ec...`、
  dappled `886548c9...`）。
- ⇒ **1.21.3–26.2 全部 6 个旧版本组在 5 区 1125 chunk / 288,000 列高度图完全一致**，仅 1 列与 26.3 C 不同；
  26.3/26.4 在该列采用较新值（26.4 的 7 列差在别处）。
- 扩展区 btree 验证（1125 点，26.3 C np vs 实际 NBT quart 群系）：
  1.21.4 `btree21wd` **1125/1125**、1.21.3 `btree20` **1125/1125**、26.1.2 `btree215` **1125/1125**；
  1.21.5 `btree215` 1125/1125（前轮）。cubiomes legacy 表已在大样本上验证（不再是仅 target 225）。
- 待办：旧 era 那 1 列高度差（单一旧地形 profile 可覆盖 6 组）、26.4 的 7 列、early risk、search/UI 接入。


## Round 4: 26.2 full-world Oracle + version-aware early risk

- 生成 26.2 **完整世界**（structures+features on，tick-freeze target 225 chunks）：
  `_scratch/java_versions/26.2/oracle/world_full262_frozen`。
  实际结构 starts 只有 2 个：`swamp_hut` @ 938,−174（BB `[15008,−54,−2784,15016,−48,−2778]`，
  HPos −54）与 `mineshaft` @ 944,−173（**145 pieces**）。
- 对拍：26.2 native target gate/HPos/BB 与 actual hut BB 完全一致；`java263_mineshaft_pieces_version(
  seed,944,−173,1,...)` 的 **145 个 BB 多重集与实际 NBT 145/145 完全相同**（旧 era mineshaft MC_26_2 分支工作）。
- 反编译证据：26.2 `MineshaftPieces.java` 在归一化 `StructurePieceAccessor→StructurePiecesBuilder` 重构与空白后
  与 26.3 **逐字符相同**（33,163 chars）；`MineshaftStructure` 0 diff。→ 26.3 的 mineshaft 几何算法可共享给旧 era；
  class hash 差来自重构。
- 已实现：`java263_mineshaft_pieces_mc/version`；`evaluateEarlyRiskVersion`；camp 仅 26.3/26.4（旧版禁用）；
  旧 era ruined portal 包络 2×2→3×3；mineshaft 按 version MC 分支；trial/other 暂沿用 26.3 包络。
  非 26.3 仍带 `kRiskEarlyUnvalidated`；certifiedOnly 仍不返回非 26.3。selftest 新增 26.2 camp 禁用、
  actual mineshaft chunk/footprint 标志、target 无实际 early 标志、26.2 145/145 离线 BB 对拍记录。
- 待办：trial/ruined/other 的 26.2/1.21.x/26.4 full-world 大样本验证（完成后清 unvalidated）；26.4 旧全
  7 列高度、旧 era 1 列；runSearch/UI。


## Round 5: 26.2 + 1.21.5 full-world early 验证

- 26.2 full-world 追加 trial/village 区域（935,−157 等 4 个 225-chunk 区），实际 starts：
  `trial_chambers` ×2（935,−157 / 286,−84）、`ruined_portal_ocean`（−460,491）、
  `ocean_ruin_cold`（−460,491）、`igloo`（277,−88）、`village_snowy`（281,−90）、
  `mineshaft` ×4（944,−173 / −205,−134 / −467,501 / −467,504）、`swamp_hut`（938,−174）。
- 以 `evaluateEarlyRiskVersion(version=1)` 在每个 actual start chunk 自测：
  trial 0x142（bit2）、ruined_portal_ocean 0x144（bit4；非 swamp 也覆盖，保守）、
  village_snowy 0x140（bit64）、mineshaft 0x1d8/0x198（bit8/16/128）、swamp_hut target 0x0；
  camp bit 始终 0；无 unvalidated。
- **1.21.5 full-world** 同样生成 target + 同 4 区；实际 starts 集合与坐标与 26.2 **完全相同**；
  version=3 的标志位一致（trial 0x142 / ruined 0x144 / village 0x140 / mineshaft 0x1d8/0x198 /
  target 0x0）。→ 1.21.5 early profile 也验证通过。
- 代码：旧 era trial 包络 ±4/5 → **±8**（保守）；`kRiskEarlyUnvalidated` 现只用于
  version 2/4/5/6（1.21.6–26.1.2、1.21.4、1.21–1.21.3、26.4）。26.2 与 1.21.5 的 target 在
  `certifiedOnly` 下保留，HPos −54 / risk 0。
- 待办：1.21.6–26.1.2 / 1.21.4 / 1.21–1.21.3 的 full-world early 验证（再清 3 个 id）；
  26.4 early（camp 存在、mineshaft 新、trial/ruined 改版）需单独 full-world 验证；旧 era 1 列/26.4 7 列；
  runSearch/UI。


## Round 6: 1.21.4 / 1.21.3 / 26.1.2 / 26.4 full-world early 验证（全 7 组完成）

- 生成 1.21.4、1.21.3、26.1.2 的 full-world Oracle（target + trial/pair3/third/4468 区域）：
  三者实际 starts 与 1.21.5/26.2 相同：`swamp_hut`(938,−174)、`mineshaft`×4、
  `trial_chambers`×2(935,−157 / 286,−84)、`ruined_portal_ocean`(−460,491)、
  `ocean_ruin_cold`(−460,491)、`igloo`(277,−88)、`village_snowy`(281,−90)。
  用 v=4/5/2 flags 在各 start chunk 自测：trial 0x142、ruined 0x146、village 0x142、
  mineshaft 0x1d8/0x198；target 清空。三者 full-world early 验证通过。
- **26.4** full-world Oracle 同样生成：实际 starts 与上面相同，另多一个
  **`abandoned_camp_forest` @ −457,504**；v=6 flags 在该 chunk = `0x141`（camp bit1 命中），
  trial/ruined/village/mineshaft 也命中；target flags 0。
  - 26.4 实际 swamp_hut BB `[15008,−54,−2784,15016,−48,−2778]` / HPos −54 与 native 一致；
  - 26.4 实际 mineshaft @ 944,−173 **145 pieces**，与 `java263_mineshaft_pieces_version(v=6)` 145/145 BB 一致。
- 代码：移除 unvalidated 设置；`kRiskEarlyUnvalidated` 留给未来未验证版本（当前无版本设置）。
  `certifiedOnly` 现在对全部 7 组都保留 clean target（HPos −54）；selftest 覆盖
  1.21.x/26.4 实际 trial/village/camp/mineshaft 标志与 all-version certified target。
- 边界不变：early 风险是保守**风险门控**，不是精确 HPos 修正；camp/trial/ruined/other 用包络/粗半径，
  stronghold 未 gate，Beardifier 未逐列写回。旧 era 1 列 / 26.4 7 列高度差仍未解。


## Round 10: 26.4 upscale 试验（负结果，已回退）

- 实现 26.4 `UpscaleFunction` 线性插值变体（x 先 z 后、`(1−a)v0+a·v1`、y 用乘法而非增量；应用于
  `final_density` chunk 的 main 与 noodle 五组 corner fill），只在 26.4 tree profile 下启用。
- 对 26.4 五区 1125 chunk 高度：**287,993/288,000 不变，7 个差异列完全相同**（target HPos −54 仍正确）。
- 结论：这 7 列不是 `UpscaleFunction` 插值舍入造成的；更可能来自 26.4 `ChunkTerrainBuilder`
  逐列 material/carve/aquifer 或 26.4 表面规则。单改 upscale 无收益，代码已回退，保留 26.3 插值行为。
- 下一步若继续 26.4 exact：按 agent DIFF §2.2/§3 完整移植 `ChunkTerrainBuilder.fillColumn`
  （solidAboveDepth/nextCeilingY/carvedTopBlock、表面扩展、carve 当场应用）并逐列对拍；工作量较大。


## Round 13: 26.4 UpscaleFunction 实现逐位验证通过（保留）

- 重新实现 26.4 linear upscale（x→z、c1/c2、y 乘法），导出 target chunk 938,−174 的
  `d263_final_chunk` 浮点 bits，按 26.4 DensityVolume 布局置换后与
  `refs/density_ref_264.json` 的 `final_density.chunk_bits` 比较：
  **98,304 / 98,304 位完全相同**（diff 0）。
- 因此 26.4 7 个残余高度列**不是** upscale 舍入；确认来自 `ChunkTerrainBuilder` / carver /
  aquifer / material。该 upscale 变体现已保留在 26.4 tree profile 下（26.3 默认路径不变）。
- selftest PASS；core 2481 PASS；26.4 target HPos −54 不变。


## Round 15: 26.4 upscale 跨区（pair3）逐位验证 + 7 列差诊断

- 第二块 26.4 密度参考（pair3，chunk −3326,−2235，`chunk_pair3_bits`）：
  我们的 26.4 upscale variant **98,304/98,304 bits 完全一致**（与 target 合计 196,608 bits 0 diff）
  → 26.4 `UpscaleFunction` 在跨区 chunk 也逐位正确。
- 7 个高度差列的 26.3 C carver mask 位（`mask_probe`，seed 同上）：
  - mask=0（C 不 carve，C 为 solid，26.4 为 air / 低 1）：939,−172 y63；−325,318 y55；
    2008,−1988 y69；2013,−1992 y63。
  - mask=1（C carve，C 为 air，26.4 为 solid / 高 1）：939,−170 y63；−202,−134 y68；2008,−1988 y65。
  - 4 个 mask=0 都是 26.4 更低；3 个 mask=1 都是 26.4 更高。
- 26.4 全 overworld biome 的 carver 集合仍为 `(cave, cave_extra_underground, canyon)`（57 个）；
  不是 biome carver 列表差异。结合 upscale 已逐位吻合，剩余原因进一步锁定在
  26.4 `ChunkTerrainBuilder.fillColumn` 的 carve/aquifer/material 交互（carved 时
  `aquifer.computeSubstance(...,0.0)` 的结果、material rule、solidAboveDepth 状态机）。
- 旧 era 唯一列（far 2010,−1993 col43）用 26.4 upscale 仍为 68，排除插值原因。


## Round 16: 7 组 × 11 公开参考点 HPos 全匹配 + 全版本 target BB/spawn

- `predictSwampHutVersion` 对公开 11 点（种子 −143551518615525778）逐版本核对 **trueY**：
  - 26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、26.4 **全部 11/11**（合计 **77/77**）。
  - 26.4 旧 cubiomes 近似档只 8/11（−55/−52 误差），native 后为 trueY 11/11。
- 6 个 full-world Oracle（1.21.3/1.21.4/1.21.5/26.1.2/26.2/26.4）的 target chunk 938,−174
  实际 `swamp_hut` 均只有 1 个 children，BB 全为
  `[15008,−54,−2784,15016,−48,−2778]`，HPos 全为 **−54**（26.3 target oracle 早前已验证同值）；
  spawn box = piece bbox（26.3 研究结论）。
- 即 7 组的 gate / HPos（公开参考 + target）/ BB / spawn 均有实际 Oracle 或公开真值交叉验证；
  残余仅在少数高度列（旧 era 1/288k、26.4 7/288k）。


## Round 17: 7 列均落在 carver mask run 边界 —— 26.4 差异进一步定位

- 对 7 个差异点检查 C carver mask 的 y−1 / y / y+1：
  - 939,−172 y63：C mask 0,0,1 → 26.4 多 carve 了 y63（run 向下多 1）
  - 939,−170 y63：C mask 1,1,0 → 26.4 少 carve y63（run 向上短 1）
  - −202,−134 y68：C mask 0,1,1 → 26.4 少 carve y68
  - −325,318 y55：C mask 1,**0**,1（y55 是 run 中的洞）→ 26.4 carve 了 y55（洞被填）
  - 2008,−1988 y69：C mask 0,0,1 → 26.4 多 carve y69
  - 2008,−1988 y65：C mask 0,1,1 → 26.4 少 carve y65
  - 2013,−1992 y63：C mask 0,0,1 → 26.4 多 carve y63
- 7/7 差异点都恰好是 **carver mask run 的端点或洞**；26.4 的竖直 carve 覆盖范围与 C mask 边界不一致 →
  7 列高度差可由「mask 边界多/少 1 格」完全解释，不再是 material/aquifer 的独立问题。
- 但源码对比：26.3 vs 26.4 `CaveWorldCarver/CanyonWorldCarver/WorldCarver` 归一化后仅
  `WorldGenerationContext→VerticalAnchor.Context` 类型替换；`Aquifer` 仅 `null→SOLID` sentinel、
  `rewrite`、`Math.clamp`、x/z 循环交换（语义等价）；`generateCarvingMask` 循环/参数一致；
  overworld biome carver 列表一致（cave, extra, canyon）；upscale 已在 target+pair3 逐位一致。
  ⇒ 需进一步用 26.4 Java 探针对比实际 mask（或检查 C carver mask 端口在 26.3 oracle 远区是否原本就与 26.4 差），
  当前不能仅凭源码等价断言 mask 完全一致；C carver 端口在 run 边界/hole 的 ellipsoid 判定是下一步重点。


## Round 18: 26.4 Aquifer 探针排除 aquifer —— 差异确认在 carving mask 生成

- 修正/编译 26.4 Java `AqDiff` 探针（沿用 AqProbe 的 26.4 API：`new RandomState(..., VerticalAnchor.Context(-64,384,63))`），
  对 7 个残余点为各自 chunk 重建 `DensityVolume(16,384,16,minX,-64,minZ)` + overworld aquifer，调用
  `computeSubstance(x,y,z,0.0)`（26.4 fillColumn 在 carved solid 上使用的正是 d=0.0）：
  **7/7 全部返回 AIR**。
- C 的 `aq263_compute_substance(x,y,z,0.0)`（`aq_c` 工具）在同样 7 点也 **7/7 = AIR (0)** → 两边一致。
- 但实际 26.4 方块在 3 个 mask=1 点是**实心**（939,−170 y63、−202,−134 y68、2008,−1988 y65）；
  若 26.4 mask=1 且 d=0 → AIR，应被 carve 掉 → 与实心矛盾。**因此 26.4 在这 3 点的 mask 必为 0（C mask=1）**；
  反之 4 个 C mask=0 而 26.4 为 air 的点，26.4 mask 必为 1（d=0 也 AIR，吻合）。
- 结论：7 列差异 = **26.4 carving mask 在 run 边界/洞处与 C mask 不同**（各点刚好是 C mask run 端点/洞），
  已排除 upscale（196,608 bits 逐位一致）、aquifer（7/7 AIR 一致）、material。
- 源码/RNG 对比仍显示 carver 数学与 `setLargeFeatureSeed` 仅 context 类型变化；下一步需直接 dump 26.4 实际 mask
  （或核对 C carver mask 在该 7 点是否与真实 26.4 mask 一致），重点查 carver 端口 ellipsoid 边界 / 源 chunk 起始判定。


## Round 19: density 在 939,−172 也逐位一致；C 与 26.3 实际方块一致 → 26.4 mask 生成仍有未解释差异

- 用 `DensityProbe939`（把 DensityProbe 的 chunk volume 改为 15024,−64,−2752）导出 26.4 真实
  chunk 939,−172 的 final_density：与我们的 26.4 upscale variant 比较
  **98,304 / 98,304 bits 完全一致**（第 3 个 chunk；累计 294,912 bits 0 diff）。
  → 939,−172/170（target 邻区）两列差不是 density/upscale 问题。
- 直接解码 26.3 oracle `world_terrain_frozen` 的方块（非 heightmap）：
  - 939,−172 col63：**26.3 = grass@63（top solid 63，height 64）** = C；
  - 939,−170 col185：**26.3 = water 60..62（top non-air 62，height 63）** = C；
  - 而 26.4 Oracle 分别是 top solid 62（低 1）与 grass@63（高 1）→ 26.4 确实与 26.3 不同，
    不是 C 对 26.3 的端口错误。
- `carver/cave.json`、`canyon.json`、`cave_extra_underground.json` 26.3 vs 26.4 **SHA256 完全相同**；
  carver 源代码（去 import 后）、`setLargeFeatureSeed`、generateCarvingMask 循环、overworld biome
  carver 列表（57 个均 cave,extra,canyon）全部一致。
- 现状：density（3 chunk 逐位）与 aquifer(d=0.0，7/7 AIR) 已排除；26.4 实际方块与 26.3 不同 → 必须
  直接 dump 26.4 实际 carving mask（或核对其 source-biome/carver 调用）才能解释；下一步做 Java mask 探针。


## Round 20: 26.4 mask 直接对拍成功 —— 939,−172 仅差 1 bit（正是差异点）

- 写 `MaskProbe264`：直接用 26.4 client jar 的 `cave/cave_extra_underground/canyon` JSON
  经 `MAP_CODEC` 构造 `CaveWorldCarver`/`CanyonWorldCarver`，`CarvingMask(-63,312)`，
  `VerticalAnchor.Context(-64,384,63)`，对 289 个 source chunk（dx,dz −8..8）按 index 0,1,2 +
  `setLargeFeatureSeed(seed+ci, sx, sz)` + `isStartChunk` + `carve` 重建 mask。
- 7 个差异点的 Java 26.4 mask = **1001101**；C mask = **0110010**（7/7 恰好互补）。
  6 种 carver 顺序里只有 `012`（cave, extra, canyon）能产生该 7 位串。
- 进一步导出完整 chunk mask 对拍：
  - chunk **938,−174（target）**：C 1610 bits，Java 1610 bits，**diff 0**。
  - chunk **939,−172**：C 254 bits，Java 255 bits，**diff 恰为 1 bit：local (15,63,3)** — 正是
    我们 7 个高度差列中的第一个（C mask=0，Java/26.4 mask=1）。
- 这证明 26.4 的 mask 与 C/26.3 的 mask 只在个别边界 bit 上不同，且直接解释了 26.4 的 ±1 高度差
  （mask=1 即 carve 掉该 top solid → 26.4 更低；7 点同理）。
- 由于 carver 源码/JSON/Context/RNG 目前看均相同，下一步应定位这 1 bit 来自哪个 source chunk/carver
  （逐 source 累加 mask 或比较 C 的 starting-chunk 判定），确认 26.3→26.4 的细微行为差异后即可修正 C。


## Round 21: 差异 bit (15,63,3) 由 source 939,−174 的 cave carver 设置；C 的 start 判定相同

- Java `MaskTrace264` 逐 source/carver 追踪 chunk 939,−172 的差异 bit `(15,63,3)`：
  **`ci=0`（cave）source chunk 939,−174（dx=0,dz=−2）** 的 `carve` 把它从 0 置 1（之前无其他 source 触及）。
- C RNG 复算同一 source 的 cave start：`f = 0.0978688002 <= 0.15` → **C 也判定 start**（ci=1/2 false）。
  → 不是起始概率/RNG 差异；C 的 cave carver 对该 source 执行了，但 ellipsoid 没有置此 bit；
  Java 26.4 的同一 source/carver 置了（且 26.4 Oracle 该列确实被 carve，top63→62）。
- 结合之前：chunk 938 target C/Java mask 完全一致（1610 bits）；939,−172 只差这 1 bit。
  ⇒ 下一步应对比 **C cave carver 对 source 939,−174 的逐 voxel 判定** vs Java（特别是 (15,63,3) 的
  ellipsoid/float 边界），确认是 C 端口边界误差还是 26.3→26.4 的输入/舍入差异。
- 另：`aq_c` 工具直接调用 d=0 时未先建 density volume，C 26.3 aq0 值仅供参考；26.4 Java AqDiff 的 AIR 结论仍成立。


## Round 22: 26.4 Mth.sin/cos rounding — 7 列全部修复，26.4 高度 288,000/288,000 exact

- `javap` 发现 26.4 `Mth.sin(double)`/`Mth.cos(double)` 改成：
  - a>=0：`SIN[(long)(a*10430.378350470453 + 0.5) & 65535]`
  - a<0：sin 返回 `-SIN[trunc((-a)*C + 0.5)]`；cos 返回 `SIN[trunc((-a)*C + 16384 + 0.5)]`
  - 26.3（旧 C `crv_mc_sin/cos`）是直接 `trunc(a*C)`，没有 +0.5。
- C 新增 `crv263_set_mth_264(1)`，在 `java263_eval_chunk` / footprint eval 中按
  `gate263_tree_version()==GATE263_TREE_264` 启用；26.3/26.2/1.21.x 保持 26.3 公式。
- 该 +0.5 正是 7 个残余高度列的根因：它使 carver mask 少数边界 voxel 翻转
  （例：939,−172 local(15,63,3) 由 source 939,−174 cave 设置；Java MaskProbe 直接验证）。
- **26.4 五区 1125 chunk 高度：288,000 / 288,000 列 0 diff**（修复前 287,993/288,000）。
  selftest PASS、core 2481 PASS；26.3 与旧 era 路径不变。残余高度差仅剩旧 era 1/288,000。


## Round 23: 旧 era 唯一列 = pre-carve density/aquifer，不是 carver/Mth（修正此前 local z 笔误）

- 修正：far 2010,−1993 col43 的 local 坐标是 **x=11, z=2**（col index 43 = x + z*16），
  此前 Round 15/17 的 mask 探针误用了 z=10（那是另一列）。重新在 (11,*,2) 检查：
  - C carver mask 在 y64..71 **全 0** → 该列不经过 carving；
  - C 26.2 tree 的 pre-carve 状态（d263_final_chunk + aq263_compute_substance）：y64..67 solid、**y68..70 air**
    → C top solid 67（height 68）；
  - 26.2 oracle 实际：y68 grass、y69 air（height 69）→ old 比 C 多 1 个 solid（y68）。
  - 26.4 Mth.sin/cos 用在 old tree 仍得 68（不改变）；旧 era 不是 Mth 舍入。
- ⇒ 旧 era 1 列差来自 **26.2 的 pre-carve density / aquifer 边界**（26.3 在此点算出 air，26.2 solid），
  与 carver/Mth/upscale 无关；范围仅此 1 / 288,000 列。
