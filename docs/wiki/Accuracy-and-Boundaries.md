# Accuracy and Boundaries

**先读这一页再相信任何 "精确" 字样。** v0.4.0 最重要的变化是 Java 26.3 的 native exact 引擎，
但"exact"有明确范围；默认版本 26.4 仍是近似档。

## 各版本组精度

| 版本组 | 精度 | 说明 |
|---|---|---|
| Java 26.3 | **native 26.3 exact** | 小范围（`regionCount≤256`）完整 exact；默认大范围是 hybrid（旧 phase1 候选 + native exact HPos/risk 重算） |
| Java 26.2、1.21.6–26.1.2、1.21.5 | 第三方 LowYSwampHut 2.0.3 精确档 | 精确 footprint 平均高度 + 含水层 / 雕刻层 + 真实群系门；11 参考点 11/11；26.2 沿用 26.2–26.3 参数树口径按该档 |
| Java 26.4、1.21.4、1.21–1.21.3 | cubiomes 近似档 | 26.4 默认种子 Y −55；11 点 8/11；不要当精确 |
| Bedrock 17 组 | 几何模型 | 24–128 球壳 + taxicab；96 格限制仅 1.16–1.17.41 / 1.18 / 1.19 且 D≥6 已建模；1.20–1.20.41 子集未建模；不估算 Y |

## 26.3 的 "exact" 具体指什么

- **exact（已验证）**：26.3 地形生成期高度图（675 chunk×256 列 0 diff）、start gate（353/353）、
  getBaseHeight（343/343）、HPos/BB（6/6）、mineshaft piece 几何（29/29）。
- **不是 blind exact 全图**：无 phase1 直接枚举全图外推约 1.5–2.5 core-year/种子；默认大范围用旧 phase1
  找候选，它有自己的启发式假阴性（不会补回）。小范围（regionCount≤256）才是无 phase1 的完整 exact。
- **early/Beardifier**：camp / trial_chambers / ruined_portal 用 proven 2×2 或经验包络；mineshaft 用 exact
  piece 几何；village/outpost/trail/ancient_city 仅粗半径 placement flag；stronghold 未 gate。
  **没有把 Beardifier / early blocks 逐列写回高度图**；被 `hposRisk()` 标记的候选只能算"未认证 / 可能变"，
  不能称为精确低 Y。6 个完整 HPos 样本（含 camp/village 近邻）实测没有翻整数边界。
- **风险 flag 是保守近似**：`camp/trial/ruined/other_beard_coarse` 会过近似（flag 多、实际不变）；mineshaft 有逐列
  `maxY>=height[col]` reach 测试；`certifiedOnly=true` / `--certified-only` 只保留 `hposRisk()==false` 候选。
- **C 端口单线程全局状态**；GPU 未实现。全图 234.74 s 是 12 逻辑核上 hybrid 实测；CPU 1 分钟目标见研究文档 §12。

## Oracle 方法与重要修正

- 用 tick-freeze oracle（`/tick freeze` 后 forceload，再保存）核对生成期高度图；普通世界跑过 ticks 后的 NBT 高度图
  有 35+ 列被流体流动改变，不能用来反推生成期。
- `getBaseHeight` 在低 Y 坑 `(15012,−2781)` = −54，**start_y = −55**（不是旧 ≈63）。
- swamp MaterialRule / topMaterial 的 `isBiome` 用 `BiomeManager.getBiome` fuzzy zoom（8 quart 角 + fiddle；
  `obfuscateSeed(seed)=62398863931286282`），不是 NBT 当前 quart。
- 26.3 carver canyon 垂直半径常量 = 1.0/0.0（旧归档写反）；`*0.64f` 必须在 interpolated 角点之前；
  marked-water one-tick spread 需 3×3 跨 chunk。

## 不能承诺的

- 不保证进游戏一定生成（结构生成还有其它游戏内条件；本项目是离线筛选 / 预测工具）。
- Bedrock 覆盖是几何球壳模型，不是 BDS 实测；96 混合组子集、D=5、legacy 覆盖有已知近似。
- 26.3 大范围 flagged 候选的 HPos 可能被 early 结构/Beardifier 改变；只输出 baseline HPos 与 risk bits。
- 无官方 Mojang 支持；`/tp` 仅生成文本命令，不修改存档 / 不注入游戏。

完整逐项证据与实验：[docs/research/v0.3.3-java-26.3-reverse-engineering.md](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3.3-java-26.3-reverse-engineering.md) §10–§12；
[src/core/worldgen/java263/README.md](https://github.com/PillerBean/WitchFinder/blob/main/src/core/worldgen/java263/README.md)。
