# 剩余 Java 版本 native exact 逆向：流程与清单

目标：按 **26.3 已验证工作流**，把 Java 其余 6 个版本组从第三方 / cubiomes 近似升级为
本仓库自研 native exact（terrain / start gate / HPos / BB / spawn box + early risk），并经 Oracle 回归验证、
接入 `runSearch`。顺序按「改动最小、价值最高」优先，逐项闭环；过程中顺带优化 CPU 效率。

> 26.3 的完整记录与验收矩阵：[v0.3.3-java-26.3-reverse-engineering.md](v0.3.3-java-26.3-reverse-engineering.md) §10–§12；
> 模块：[src/core/worldgen/java263/README.md](../../src/core/worldgen/java263/README.md)。

## 版本清单与顺序

| 顺序 | versionId | 版本组 | 现有 cubiomes 线索 | 初查（jar 对照 26.3） | 状态 |
|---|---|---|---|---|
| 1 | 1 | **26.2** | `btree262` | 66 biomes（无 dappled_forest / ice_caves）；**旧版 SurfaceRules，无 MaterialSystem**；旧式 noise_settings JSON；NoiseColumn 类 hash 与 26.3 相同；缺少 26.3 的 DensityFunctionCompiler 等新类 | 进行中 |
| 2 | 2 | **1.21.6–26.1.2** | `btree215` | 待查（代表 26.1.2 / 1.21.6；预计旧 SurfaceRules era） | pending |
| 3 | 3 | **1.21.5** | `btree215` | 待查 | pending |
| 4 | 4 | **1.21.4** | `btree21wd`、pale garden | 待查 | pending |
| 5 | 5 | **1.21–1.21.3** | `btree20`（待核） | 待查 | pending |
| 6 | 6 | **26.4**（默认） | `btree264`、`ice_caves`、MC-262252 `+1` | **大改版**：新增 `DensityFunctionCompiler` / `ChunkTerrainBuilder` / `UpscaleFunction`，`NoiseColumn`/`NoiseGeneratorSettings`/`NoiseRouterData`/`CaveWorldCarver` 均重写，`BelowZeroRetrogen` 移除；68 biomes。工作量最大 → 放最后 | pending |

> 组内多个正式版：先选**边界最高版本**做代表（如 26.1.2、1.21.10、1.21.3），再用每个 bot/版本 jar 的
> class/数据 hash 差异确认组内一致；若不一致，在 versionId 下拆子版本或扩展映射（需同步 version_registry/tests/UI）。

## 统一工作流（每个版本走一遍）

### S0. 资产与基线
- 从 Mojang `version_manifest_v2.json` 取该版本 `version.json` 的 `downloads.client/server` URL，下载 client + server jar
  到 `_scratch/java_versions/<id>/`；记录 `sha1/sha256`、`version.json`（world_version、pack_version、java_version）。
- 保留 26.3 jar 作为基线；**不把 jar 提交到仓库**（许可/体积）。
- 复制 `_scratch/java263/port_harness` 的 Java 探针框架为 `<id>/port_harness`，classpath 指向该版本 jar + libraries。
- 用 `javap` / Vineflower / class 哈希 diff 列出与 26.3（或相邻版本）的差异：
  `NoiseRouterData`、`NoiseGeneratorSettings`、`OverworldBiomeBuilder`/`MultiNoiseBiomeSourceParameterList`、
  `DensityFunctions`、`Aquifer`、`WorldCarver`/`CaveWorldCarver`/`CanyonWorldCarver`、`SurfaceRules`/`MaterialSystem`、
  `Heightmap`、`CaveSurface`、`SwampHutStructure`、`StructureStart`、`ChunkStatusTasks`、数据包 JSON。
- 保存 diff 清单（新增/删除/改名/常量变化/新噪声/新群系）为 `_scratch/java_versions/<id>/DIFF.md`。

### S1. 数据表
- 群系：从该版本 `MultiNoiseBiomeSourceParameterList` 的 live 对象 dump 参数 + RTree（不要抄旧表）；
  核对 `btree*.h` 是否与 jar 相符（19 叉、order/steps/chid 指针、dappled/ice 等）。
- 噪声参数：从 jar 的 `NormalNoise` JSON / `NoiseRouterData` 提取每个噪声的 octave/amp/归一化，生成该版本 `noise_table_<id>.h`。
- 密度/PSL：按字节码重建 `final_density` 表达式（含 interpolated/beardifier 项、`*0.64f` 顺序）；生成/记录常量表。
- 地形：carver 常量（canyon VR 等）、aquifer 配置、surface/material 规则、heightmap 类型。

### S2. Java 参考探针（真实类，fake bootstrap）
- 复用 `port_harness/java/{NoiseProbe,DensityProbe,BaseHeightProbe,GateProbe}.java`：
  - 每个噪声 get + addToVolume（384 列 + 16×64×16 slab）float raw bits；
  - 22+ density 函数 get + 列 + chunk 体积；PSL；
  - `getBaseHeight(WORLD_SURFACE_WG)`；真实 `MultiNoiseBiomeSource`/`Climate.Sampler` 的 6 元组 /
    RTree 结果 / start gate。
- 产出 `<id>/refs/*.json`；所有参考由**真实该版本 jar 类**产生，不拿 Oracle 当规则。

### S3. C 移植 / 参数化
- 不复制整个 `java263/`：将其参数化成 **profile**（建议 `src/core/worldgen/java_native/` 或 `java263` 内 `version_profile`）：
  - profile：biome tree/表格、noise 表、density 表达式参数、carver/aquifer/material 配置、structure/placement 常量；
  - 默认 profile = 26.3，保持现有 26.3 行为 bit-exact 不变（回归测试护住）。
- 仅实现差异；逐层对拍并修正到：
  - 噪声 get/addToVolume 0 diff → density get/col/chunk 0 diff → PSL/baseheight 0 diff。
- 若是新机制（如 26.4 ice caves、1.21.4 pale garden）单独加代码路径并注释出处。

### S4. Oracle 世界与回归
- 用该版本 server jar 建 **tick-freeze** 的 terrain-only / full 世界（`generate-structures=false` 对照；需要时
  用 `--nogui` + `/tick freeze` + forceload + save；方法见 26.3 记录），至少包含：
  - 已知低 Y 小屋所在区域（每版本一组，`/locate structure` 或 placement 搜索找 candidate）；
  - 特殊群系区域（如 26.4 ice_caves、1.21.4 pale_garden、1.21.6+ 新群系）；
  - 随机 225-chunk 区域 2–3 个做泛化。
- 验收门槛（与 26.3 同口径）：至少 **225 chunk × 256 列×2–3 区 0 diff**（carver-on；至少一区 carver-off）、
  gate corpus 全部一致（正向 + 负向；用该版本真实 gate 参考）、baseheight 对拍、HPos/BB 6+ 样本、
  HPos 整数截断/朝向/BB/spawn box、early risk flags（版本结构差异单独列）。
- 每个版本把关键数字与边界写入 `docs/research/v0.4-java-<ver>-reverse-engineering.md` 与 `FINDINGS`。

### S5. 接入与发布
- `java263_predictor` 泛化为 version-aware predictor；`runSearch` 该 versionId：
  小范围完整 exact；大范围旧 tier 候选 + native exact HPos/risk 精修（同 26.3 hybrid）。
- `SearchHit.earlyRiskFlags/hposRisk`、UI 精度标签、版本映射与 tests；更新 CHANGELOG/README/Wiki。
- 每个版本单独 commit；26.3 回归测试持续绿灯后才标记完成。

### S6. CPU 效率（伴随）
- 每轮至少记录一条可测收益（耗时/内存/speedup）；不为此牺牲 correctness。
- 候选项：精确搜索线程化（先让 26.3 C 端口 thread-local 化 / 并行 candidate gate+height）；
  band/线程/负载均衡；gate 重复计算消除；candidate gate 预筛；高度图邻域裁剪；旧 phase1 热点；
  `collect`/profile 工具（`WITCHFINDER_LOWY_PROFILE=1` 已有）。收益以 r10M / full-map benchmark 复测。

## 每版本完成的 Definition of Done

- [ ] 资产、版本元数据与 DIFF 清单（字节码/数据表）
- [ ] Java 参考：noise/density/PSL/baseheight/gate 全对齐（0 diff）
- [ ] native terrain：tick-freeze oracle 至少 2 区×225 chunk×256 列 0 diff（carver-on；一区 carver-off）
- [ ] HPos/BB/朝向/spawn：≥6 个完整屋 + 低 Y 目标，0 diff
- [ ] early risk：mineshaft piece 等版本差异已核（若结构/geode 等版本变化则记录并 gate）
- [ ] `runSearch` 接入 + selftest/回归 vectors；全量 tests 绿；26.3 不回退
- [ ] 文档/CHANGELOG/README/Wiki 更新，commit

## 资产与工具（可复用）

- 26.3 资产：`_scratch/java263/`（jars、decomp、port_harness、oracle、early263、biome263）。
- 26.3 参考数字：噪声/密度 get/vol、gate 353、baseheight 343、地形 675、mineshaft 29。
- 版本事实（2026-12-17 时点）：`docs/research/v0.3-versions-and-bedrock-mechanics.md`；
  注意 Mojang manifest 之后出现 26.4.1（当前 latest release）；本任务先按现有 7 组（26.4 id6）补齐，
  26.4.1 另开评估，不混入。
- cubiomes tables：`src/core/worldgen/cubiomes_port/tables/btree{18,19,192,20,215,21wd,262,263,264}.h`；
  旧研究提到的 btree 差异见 `biome263/REPORT.md`。

## 记录

- 2026-12-20：计划创建；开始 **26.4** 资产/差异分析。
- 2026-12-20 15:xx：下载 26.4 / 26.2 / 1.21.6 的 client+server jar（SHA1 校验，`_scratch/java_versions/`）。
  jar 初查显示 **26.4 是大型 worldgen 重写**（不是小 delta），26.2/1.21.x 仍是旧 `SurfaceRules` era；
  因此把顺序调整为 **先易后难**：26.2 → 1.21.6–26.1.2 → 1.21.5 → 1.21.4 → 1.21–1.21.3 → 26.4。
  26.2 与 26.3 的差异初查：biome 66 vs 67（26.3 多 dappled_forest）；旧 SurfaceRules / MaterialSystem 不存在；
  旧 noise_settings 内联 JSON；`NoiseColumn` 类 hash 同 26.3；新类 DensityFunctionCompiler 等不存在。
