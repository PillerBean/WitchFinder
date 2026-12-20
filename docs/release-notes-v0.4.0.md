# WitchFinder v0.4.0 — Java 26.3 原生 exact 引擎

发布日期：2026-12-20（预览版）

本版把 **Java 26.3 低 Y 女巫小屋**从 `_scratch` 研究原型推进为 tracked 的原生精确引擎，并接入搜索与 UI；
同时保持 v0.3.2 的界面 / 地图 / Bedrock 模型不变。

## 下载

- `WitchFinder-v0.4.0-win64.zip`（Windows 10/11 x64 便携包，解压后双击 `WitchFinder.exe`）
- `WitchFinder-v0.4.0-win64.zip.sha256`

> v0.3.2 的 `README` / `USAGE` 仍可作为地图、Bedrock 覆盖与界面操作参考；版本号与 26.3 精度口径以本页和
> `CHANGELOG.md` 为准。**默认 Java 26.4 仍是 cubiomes 近似档**。

## 重点

### Java 26.3 native exact 引擎（`src/core/worldgen/java263/`）

- 26.3 字节码级的 float32 `NoiseStack`/`PerlinNoise`、`BlendedNoise`、22 个 density 函数、`final_density`
  16×384×16 体积、column/chunk Aquifer、两阶段 carver（`uncarvable`、canyon 1.0/0.0、`hasGrass → topMaterial`）、
  swamp `MaterialRule`（`BiomeManager` fuzzy zoom）、marked-water one-tick spread（3×3 跨 chunk）→ 生成期
  `MOTION_BLOCKING_NO_LEAVES` 高度图。
- `gate263` + 精确 19 叉 RTree + `getBaseHeight`；`predictSwampHut` / `searchSwampHutExact` /
  `evaluateEarlyRisk` / `height263`；probe `witchfinder_java263_probe`（`--selftest` 等）。
- **Oracle 对拍**：三个 tick-freeze 区域共 **675 chunk × 256 列 0 diff**（carver-on；target 区 carver-off 也 0）；
  start gate **353/353**；`getBaseHeight` **343/343**；HPos/BB **6/6**；mineshaft piece **29/29**。
- **搜索接入**：`runSearch` 对 26.3 小范围（regionCount≤256）走完整 exact 枚举；默认大范围 =
  旧 phase1 候选发现 + native exact HPos/risk 重算并剔除旧 tier 假阳性（hybrid）。
- **early-structure risk gate**：camp / trial / ruined-portal 包络、mineshaft 精确 piece 几何与逐列 reach、
  other-Beardifier 粗半径、`hposRisk()` / `--certified-only`；`SearchHit` 与 QML bridge 输出
  `earlyRiskFlags` / `hposRisk`。

### 性能

- 全图 hybrid（world border，13,733,027,344 regions，12 逻辑核）：**234.74 s（3.91 min），11 hits**，
  58.50M regions/s；`kMaxScanBands` 256→64；`WITCHFINDER_LOWY_PROFILE=1` 可输出阶段计时。
- 默认半径 `262144`：0.225 s。
- CPU 1 分钟目标的实验与下限见研究文档 §12：当前旧 phase1 的 Perlin 求值瓶颈（平均 2.58 次/candidate）
  使 1 分钟在 CPU-only + 保召回前提下不可达；GPU tiered-erosion 预筛是后续候选方向（尚未实现）。

## 验证（本版）

- `witchfinder_java263_probe --selftest`：**PASS**（target 938,−174 的 256 列 FNV、4 个 HPos case、负 gate、exact search）。
- `witchfinder_tests.exe`：**ALL TESTS PASSED（2481 checks）**。
- 地形 / gate / baseheight / mineshaft / 225-chunk flags 对拍数字见 `CHANGELOG.md` 与
  `docs/research/v0.3.3-java-26.3-reverse-engineering.md` §10–§12、`src/core/worldgen/java263/README.md`。

## 已知边界（请先读）

- **26.3 大范围不是 blind exact**：默认 `runSearch` 依赖旧 phase1 候选发现，旧 phase1 有已知启发式假阴性；
  无 phase1 的直接 exact 全图外推约 1.5–2.5 core-year/种子。
- **Beardifier / camp / trial 等未逐列写回 HPos**：它们只作为 conservative risk flag；stronghold 未 gate；
  flagged 候选不应称为 certified exact。6 个完整 HPos 样本（含 camp/village 近邻）实测未翻整数边界。
- **默认 Java 26.4 / 1.21.4 / 1.21–1.21.3 仍是 cubiomes 近似档**；26.2 / 1.21.6–26.1.2 / 1.21.5 仍为第三方
  LowYSwampHut 2.0.3 精确档；Bedrock 96 模型与 v0.3.2 相同。
- C 端口目前为单线程全局状态；GPU 加速未实现。

## 许可

原创代码 PolyForm Noncommercial 1.0.0；cubiomes / cubiomes-bedrock / LowYSwampHutFinderBase 2.0.3 / Qt 6
等许可见包内 `THIRD_PARTY_NOTICES.md`、`licenses/`。`early/mineshaft263.c` 为 MIT cubiomes 26.3 mineshaft
生成器副本（带 moveBelowSeaLevel 重放）。
