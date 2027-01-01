# 其他 Java 版本的世界类型/地形生成适配（B-002，2026-12-28）

> **2027-01-01 更正（B-005）**：本文旧“legacy 8 列残差（344,320列）”统计含 5×5 forceload 外圈/边界 chunk 口径污染。按
> 3×3 完全邻域 interior（144 chunk/版）重比，真残差仅 old default 2列 / old amp 1列 / far 1列 / amp 边缘1列，且已由
> legacy-double final_density 边界 fallback + spread263 source 条件修复；clean 验证全部 0 残差。详见
> `docs/BACKLOG.md` round 7 与 `java-old-versions-support.md` 的 B-005 更正节。

承接 v0.5.15 的 B-001c：Amplified 地形先前只按 **26.3** 逆向与真机对拍。本轮逐版本核对
**26.4 / 26.2 / 1.21.6–26.1.2（代表 26.1.2）/ 1.21.5 / 1.21.4 / 1.21–1.21.3（代表 1.21.3）**
的生成代码/数据，并用各版本真实 server（`server.jar`，seed -143551518615525778）生成 amplified
terrain-only / real 世界对拍。证据与脚本在 `_scratch/runs/20261228-version-adapt/`，
逐项逆向证据在 `re-audit/AUDIT.md`。Bedrock 不在本轮范围。

## 结论：共享 26.3 引擎已适配全部 6 组；无需新增地形表/引擎

1. **数据/公式逐版本一致**：
   - `overworld_amplified/{offset,factor,jaggedness}` 样条数值在 1.21.3…26.4 **完全相同**（忽略旧/新 JSON
     包装；数值树逐点相等）；`slideOverworld(true)`（top 304→320、−0.078125；bottom −64→−40→0.4）与
     `offsetToDepth`（−64→320, 1.5→−1.5 + offset）在所有版本一致（反编译/内联 `noise_settings` 证据）。
   - **26.4** 的 amplified 数据只多一层 `UpscaleFunction` 包装；现有 `versionId=6 → upscale264` 路径
     已复现全部真机结果（`d263_final_chunk`；`gate263_baseheight` 的 26.4 Java 参考 343/343 也吻合）。
   - **26.2** 相对 1.21.x 的 amplified 数值差异只有 `0.64` 位置（inside/outside interp）与 `flat_cache`；
     实测 26.2 与 1.21.5 oracle 在 401 个公共 chunk **逐列完全相同**；当前 26.3 引擎的 0.64 inside 放置
     对 26.2 正确，对 1.21–26.1.2 的 outside 变体实测 **0 列**差异（4096 列样本 + 8 个残差列均不变）。
   - 1.21.9 的 PSL 改为 `find_top_surface`；此前是 `initial_density_without_jaggedness > 0.390625`。
     两者数学等价（0/4096 差异）；PSL 不进入 gate/HPos（HPos 用 final_density 生成期高度图）。
   - **LargeBiomes**：所有版本的 large 样条数值 == default，只有 climate 换 `*_large`；**SingleSwamp**
     preset 用 `settings=minecraft:overworld` → default 地形。现有 `worldType=1/2` 映射正确（本轮未新增
     large/single 真机世界；此前 26.3 large 与 26.4 cubiomes gate 证据保留）。
   - **Gate/HPos**：per-version RTree/`distance +1`（26.4）本就已接线；amplified gate 的 depth 用
     amplified offset；PSL 不是 gate/HPos 输入。27 号树/early 风险无需 amplified 专属改动。
2. **26.4 amplified 真机完全一致**：401 chunk / 102,656 列 **0 差异**；26.4 与 26.3 的 3 个 ±1 列差全部
   由 `versionId=6` + upscale264 复现（非 upscale 版本在这 3 列会错）。
3. **legacy 组（1.21.3/4/5、26.1.2、26.2）**：amplified 真机 16 样本 chunk（4096 列）**0 差异**；401
   公共 chunk 有 **2 列**残差；1.21.5 整个 1345-chunk 世界（344,320 列）有 **8 列**残差（6×±1、+7、
   +59；worst `908437,-1128692` local (9,7)，旧版 182 vs 26.3/模型 241 的悬浮草方块边缘）。三组旧版
   oracle 彼此逐列相等，26.1.2/26.2 亦等于 1.21.5 → 残差是 legacy-double/插值顺序的 ULP 级分支翻转，
   不是表/公式差异。`0.64` 变体、旧 PSL 变体均不能修复；独立 legacy double 引擎需 5–10+ 人日只为
   ≈0.002% 列，本轮不建（作为已知残差记录）。
4. **真实 amplified hut/HPos（structures+features on；旧版 real 世界 frozen，26.x 沿用 26.3 real 方法不 freeze，
   HPos 在结构 start 创建时已固定）**：
   - 1.21.3 / 1.21.4 / 1.21.5：16 个 5×5 采样区各 **13 个真实 swamp_hut**（HPos 63..137、BB 全等）；
     CPU exhaustive（versionId 5/4/3）在 16 个区的 hit 集合与真实 **13/13 完全一致**（HPos+BB origin）。
     三版真实 hit 集合/HPos 相同；7 个版本的 CPU exhaustive 在采样区均预测同一 13 hits。
   - **候选区验证（center -131048,-26616, r4096, ymax70；version 3/4/5 及全部 7 版本预测同一 8 hits）**：
     旧三版对新候选单 chunk forceload（5×5）均 **8/8 真实命中、8/8 HPos 精确、missing 0、unpredicted 0**；
     4 个 old-only 新验证候选：(-134304,63,-27296)、(-130944,64,-26768)、(-128496,64,-23216)、(-128672,69,-23376)。
     因此每版 1.21.3/4/5 共 **21 个真实 amplified huts**（1545 full chunks）；与 26.3 real 共同 17 chunks 的
     HPos+BB **17/17 全等**；26.3 的 28 hits 中另 11 个在其它区域/未加载，不矛盾。
   - **26.1.2 / 26.2 / 26.4**：每版 **32 个真实 amplified huts**（与 26.3 real 的 28 个公共 hits HPos+BB **28/28
     全等**；另 8 个候选区 hits 与预测 **8/8 全等**；其中 4 个 26.3 未加载的候选区 hits 为
     (-134304,63,-27296)、(-130944,64,-26768)、(-128496,64,-23216)、(-128672,69,-23376)；
     这些不是 26.3 缺失，而是 26.3 real 未 forceload 这些中心，26.3 CPU 预测同样有这 8 个）。
     Lead 用 `version_search_probe` 逐 hit 复核：CPU exhaustive versionId 2/1/6 各 **32/32** 命中（x0,z0,HPos 全等）。
     26.4（upscale264）32 hits HPos/BB 与 26.1.2/26.2/26.3 完全相同；13 个 terrain 样本 HPos == floor(BB63 mean) 13/13。
     26.1.2/26.2/26.4 真实世界各 1076 full chunks（39 个 pass-1 中心 + 8 个候选中心）；报告
     `_scratch/runs/20261228-version-adapt/oracle-new/REPORT.md`。
5. **LargeBiomes 真机（1.21.5 / 26.2 / 26.4，terrain-only，frozen，seed 同上）**：
   - preset `minecraft:large_biomes` 已实证（level/world_gen_settings + terrainonly + freeze-before-forceload）；
     1.21.5 433 full chunks（400+33 spawn），26.2/26.4 各 400；与同版本 amplified 明显不同（全部 chunk 约 72% 列不同）。
   - 16 个采样 chunk：三版对当前模型均 **0 列差**（1.21.5/26.2 的 large 16-chunk hash = `0x0dcc5188d8b40650`；
     26.4（upscale）`0x35233e72129030ff`；v0..5 为 legacy hash、v6 为 26.4 hash，core test 已锁）。
   - 全量：1.21.5 与 26.2 **13 列 / 5 chunk** 差异（全 ±1）；26.4 **11 列 / 3 chunk**（全 ±1），
     正是既有 26.4 default 的 3 个残差 chunk（(-1695825,1270250)、(107,262)、(108,262)）；26.4 其余
     2 个 legacy 残差 chunk 由 upscale 修正。无 large 专属公式/表差异；26.4 upscale264 同样作用于 large。
   - 本轮未做其他版本的 **LargeBiomes real hit/HPos** 真机（terrain/表/预设已证；gate 用各版本 RTree + large climate）；
     26.3 real large 5/5 与 26.4 cubiomes large gate 既有证据保留。
6. **实现**：除测试/探针外**无需改生产算法**（共享 26.3 float32 引擎 + 各版本 RTree + 26.4 upscale 已足够）。
   本轮新增：
   - `tests/version_terrain_probe.cpp`（`--version/--world-type/--chunks`，输出 16×16 生成期高度图；
     可选 `--gpu-columns` 对拍 GPU baseheight）与 `tests/version_search_probe.cpp`（逐版本搜索）；
   - core tests `testB002VersionAdaptation()`：7 组 16-chunk amplified oracle FNV `0x951cc8bd72fc849c`
     全等；26.4 upscale 敏感 3 列（96/101/74 vs 26.3 97/102/73）；真实 amplified hit
     `(-12547840,63,13669712)` 在全部 7 组 CPU exhaustive 精确命中；7 组 LargeBiomes 16-chunk oracle hash
     （v6=26.4，其它=legacy）。**core tests 3562 checks PASS**（39s）；`quick` 的 static/i18n 不变。

## 验证边界（必须明说）

- 本轮真机只验证 **amplified**（terrain-only 全量 + real hit/HPos）：一个 seed、16 个采样区（1345/401
  chunk）；不是全图、不是所有 seed。legacy 残差 8/344,320 列仍存在；某 63 列 footprint 命中残差列时 HPos
  可能差 1（约 0.15% 概率），59 翻转最坏 1 格。
- **LargeBiomes** 已新增 3 版真机 terrain-only（above），但未跑其他版本 large real hit/HPos；**SingleSwamp**
  未新增真机世界（仅数据/预设等价 + default 真机证据）。26.4 default 的历史 7/288,000 残差在 large 的
  3 个 chunk/11 列重现（±1）——优先查 `SurfaceExtensions`/ChunkTerrainBuilder（badlands/frozen_ocean），
  不是表/PSL；amplified 401 chunks 未重现。
- 26.4 GPU baseheight/PSL 与 CPU 共享 26.3 插值（无 upscale），但 26.4 Java 的 `getBaseHeight` 参考
  343/343 与 `gate263_baseheight` 一致；GPU generic 的 HPos 本就为既有 lossy 代理（±1），CPU
  exhaustive 是精确档。
- 不重跑全量 72 smoke/全量 benchmark/帧探针；本轮不 bump 版本/不打包/不发布（commit+push only）。
