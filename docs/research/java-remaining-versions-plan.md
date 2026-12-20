# 剩余 Java 版本 native exact 逆向：流程与清单

目标：按 **26.3 已验证工作流**，把 Java 其余 6 个版本组从第三方 / cubiomes 近似升级为
本仓库自研 native exact（terrain / start gate / HPos / BB / spawn box + early risk），并经 Oracle 回归验证、
接入 `runSearch`。顺序按「改动最小、价值最高」优先，逐项闭环；过程中顺带优化 CPU 效率。

> 26.3 的完整记录与验收矩阵：[v0.3.3-java-26.3-reverse-engineering.md](v0.3.3-java-26.3-reverse-engineering.md) §10–§12；
> 模块：[src/core/worldgen/java263/README.md](../../src/core/worldgen/java263/README.md)。

> **2026-12-20 18:xx 重大修正（以最新 Oracle 实测为准）**：不再需要单独重写 legacy-double / 26.4 terrain 引擎。
> tick-freeze Oracle 证明 **26.3 native terrain 高度图对 1.21.5 / 26.2 / 26.4 几乎逐列一致**：
> 1.21.5、26.2 各 1125 chunk/288,000 列仅 1 列差 1；26.4 仅 7 列差（最大 5）。
> 真正的版本差异在 **RTree/gate/群系**：26.3 C 的 climate np 对 26.2/1.21.5 1125 个 chunk 实测与 NBT 群系在
> 26.2 精确 6 叉树上 **0/1125 mismatch**，而 26.3 19 叉树有 78 个 dappled↔plains mismatch。
> 因此改为：**一套 `java263` terrain 共享引擎 + 版本 profile（RTree/gate/HPos/early）**；26.4 的 7 列高度差
> 逐列定位修正即可。详细证据：`_scratch/java_versions/ORACLE_REUSE.md`。下文早期 "legacy 引擎" 规划已被本条取代。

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
- 2026-12-20 17:xx：**26.2 旧噪声栈实测**（`_scratch/java_versions/26.2/port_harness/java/NoiseProbe262.java`）：
  - 26.2 `NormalNoise.getValue` 是旧 double 实现（内部 `PerlinNoise`）；26.3 `NormalNoise` 已重写为
    `Parameters(baseAmplitude/octaveCount/normalize...) + OctaveInfo + normalizationFactor`、`get` 返回 float。
    两者噪声 JSON 参数等价，但同一 seed/坐标的 18 个噪声在全部 8 个采样点均不位等（double→float 后仍差几 ULP，
    max ≈ 1e-6）。
  - 结论：**不能复用 26.3 的 `noise263` 算 26.2**；需要单独的 legacy noise 栈（旧 NormalNoise/PerlinNoise），
    并把旧 era（26.2 与 1.21.x）做成一套 `legacy` profile 引擎（共享旧 SurfaceRules/密度/计算顺序，按版本换
    biome tree、参数与 carve/surface 差异）；26.3/26.4 则属新引擎（26.4 还要 ChunkTerrainBuilder/Upscale 重写）。
  - 26.2 当前 cubiomes `btree262` 是 6 叉近似（且旧 LowY 2.0.3 的 26.2 参数表来自 cubiomes、采样链 oracle 用的是
    26.1.2，其 README §176–187 自述）——所以 26.2 需要真实 26.2 RTree dump + 独立 gate/terrain 对拍，不能直接
    把旧 LowY 26.2 当作 native exact 的验证替代。
- 2026-12-20 17:2x：**26.2 RTree 实证**（`_scratch/java_versions/26.2/biome262/`）：
  - 真实 26.2 `Climate.RTree` 是 **6 叉**（`CHILDREN_PER_NODE=6`）；dump：**9113 nodes / 7594 leaves /
    1519 subtrees / depth 5**，child counts `{6:1518, 4:1}`，entries **7594**、55 biomes（无 dappled_forest）。
  - **cubiomes `btree262.h` 不是这棵树**：同为 9113 nodes 但只有 **7557 leaves**、child counts 有 0/2/3/5 异常。
    已从实时 dump 生成并回读校验 26.2 精确 6 叉表 `biome_tree_262_exact.h`（216,591 chars，143 param pairs；
    节点放置/DFS 回读 0 mismatch）。26.3 则是 19 叉、8018 nodes/7594 leaves；两版不能共享同一 RTree 布局。
- 2026-12-20 17:3x：两个并行分析完成（完整报告在 scratch）：
  - **26.4**：`_scratch/java_versions/26.4/DIFF.md` + `refs/`。新增/重写的是
    **密度上采样与逐列地形**：`interpolated` → `UpscaleFunction`（逐轴 cell/`valueStep`，x 后 z；`DensityVolume`
    layout y+(z+x*sizeZ)*sizeY）、`NoiseChunk` 整块 16×384×16 block 密度体积 → `ChunkTerrainBuilder.fillColumn`
    （material + 当场 carve + aquifer 一步成型）；`NOISE_BIOMES` 新阶段；BelowZeroRetrogen→RetroGen。
    **可复用**：18 噪声 `get` 144/144、`addToVolume` 1×384×1 6912/6912 位相同（16×64×16 slab 仅 x↔z 置换）；
    RTree 用 `btree264.h` 已精确（50k uniform + 20k boundary 0 mismatch）；gate/baseHeight 343/343 未变、
    353 个 26.3 候选 gate 预测 353/353 一致；swamp hut/placement/structure_set/carver/noise JSON 几乎未变。
    **风险**：`final_density` chunk 25,538/98,304 位不同（max 1.79e-7），26.3 terrain/HPos 精确性在 26.4 不成立；
    需先量 HPos 63 列高度图，再按 DensityVolume/Upscale → ChunkTerrainBuilder → carver/aquifer → Oracle 实施。
    粗估 8–15 人日（26.3 内核的 1.5–2×）。
  - **1.21.x / 26.1.x**：`_scratch/java_versions/DIFF-121x.md`。划分：**legacy-double = 1.21–26.2**
    （g2–g5 + 26.2 共用一套参数化 native 引擎；g2–g5 无独立新机制，只换表/开关）；**new era = 26.3+**。
    26.2 是 legacy 时代最后/最复杂成员（旧 SurfaceRules/内联 router/double；final_density 插值顺序、sulfur、
    7 noise_settings/5 DF 改动）。g2–g5：1.21–1.21.11 是混淆 jar（需 remap 探针；26.1 起未混淆），
    1.21.9 起 preliminary surface 表达变化（必须用 1.21.8/1.21.9 探针对拍，必要时拆子 profile）；
    1.21.5→1.21.6 世界生成几乎相同；1.21.4 只换 btree21wd+pale garden；1.21–1.21.3 用 btree20；
    swamp hut/placement 1.21–26.4 恒定（abandoned_camp 是 26.3 独有）。旧 LowY 可作 legacy 基座/对照，
    但不作为 native exact 的验证替代。
  - 更新后的实施顺序：**26.2 legacy 引擎（主投资）→ 1.21.6–26.1.2 → 1.21.5 → 1.21.4 → 1.21–1.21.3
    → 26.4 另线**。CPU 优化在各阶段顺手做并记录基线。
- 2026-12-20 18:1x：**跨版本 Oracle 复用实证**（详见 `_scratch/java_versions/ORACLE_REUSE.md`）：
  - 建立 26.2 / 1.21.5 / 26.4 的 **tick-freeze terrain-only Oracle**（target / pair3 / pair2 / far / dappled 五区，
    各 225 chunk×256 列）。26.3 C `--heights` 对拍：
    * 26.2: 287,999/288,000 列一致（仅 far 1 列 69→68）；
    * 1.21.5: 287,999/288,000（同一列）；
    * 26.4: 287,993/288,000（7 列差，max 5 at pair2 −325,318；target 2 列）。
  - 26.2 与 1.21.5 五区高度 FNV16 完全一致（target `db702826c94fa62f` 等）；26.2 RTree 真实为 6 叉
    9113 nodes/7594 leaves，已生成 exact 表；
  - **gate**：26.3 C 的 climate np（1125 chunk 中心）用 26.2 精确 6 叉树查找，对 26.2 与 1.21.5 的 NBT 实际
    biome 均 **0/1125 mismatch**；用 26.3 19 叉树则两种版本都 78 mismatch（dappled↔plains）。26.2/1.21.5 的
    quantized target 与 26.3 C 相同；差异主要是 RTree。
  - **架构修正**：不做 legacy noise/density 重写；`java263` terrain 作为共享引擎；新增 per-version
    RTree/gate（6-ary/19-ary、MC-262252 +1 for 26.4）、HPos/early 版本 profile；逐列修 1/7 个高度差异。
    下一轮从 26.2 profile 代码化开始（`biome_tree_262_exact.h` -> tracked、`biome262_lookup`/gate 参数化）。
- 2026-12-20 18:2x：**26.4 gate/RTree 已落地并验证**：真实 26.4 19-ary 树（8019/7595/107）+ MC-262252
  `+1`；C 26.4 树对 1125 个 Java GateProbe valid **1125/1125** 一致（26.4 target 与 26.3 C np 也 1125/1125 相同）；
  `GATE263_TREE_264` + selftest 已入库。26.4 NBT biome 容器是 16³ per-block（不是 quart 4³），不能拿旧 quart
  解码判 gate。下一步：26.4 7 列高度差/HPos profile + early；1.21.6–26.1.2 / 1.21.5 / 1.21.4 / 1.21–1.21.3 树与 oracle。
- 2026-12-20 18:3x：**1.21.4 / 1.21.3 / 26.1.2 Oracle + legacy RTree 已落地**：三版 target 225 chunk 高度
  57,600/57,600 列 0 diff；`btree215`(1.21.5 1125/1125; 26.1.2 225/225)、`btree21wd`(1.21.4 225/225)、
  `btree20`(1.21.3 225/225) 与 NBT 群系匹配。cubiomes legacy 表实际 6-ary/9112 nodes/**7593** leaves/139 params
  （先前 7568 是 walk 计数错误）。新增 `GATE263_TREE_215/21WD/20` + lookup + selftest；**7 组 gate 树现已齐**。
  下一步：扩展 Oracle 区域、early-risk 版本 profile、1/7 列高度差、runSearch/UI 接入。
- 2026-12-20 18:4x：**1.21.4/1.21.3/26.1.2 扩展 Oracle + legacy 树大样本验证**：五区 1125 chunk 高度
  1.21.3–26.2 全部相同（287,999/288,000，唯一差异 far 2010,−1993 col43: 旧 era69 vs 26.3C68）；legacy 表
  btree21wd/btree20/btree215 在 1125 点 NBT 群系均 0 mismatch。旧 era 6 组高度可共享一个 legacy 地形修正；
  early risk/搜索接入/旧 era 1 列+26.4 7 列仍待做。
- 2026-12-20 18:5x：**版本化 predictor/search API 已落地**：`versionProfileSupported(0..6)`、`predictSwampHutVersion`、
  `searchSwampHutExactVersion`；按 versionId 切 7 组 RTree + 共享 terrain；非 26.3 early profile 未验证 → 新
  `kRiskEarlyUnvalidated`(1<<8) 计入 `hposRisk()`，`certifiedOnly` 暂不返回非 26.3（避免误认证）。selftest 覆盖
  7 组 target 预测与 1/4/6 versioned exact search；core 2481 PASS。仍待：`runSearch`/UI 路由、版本化 early 风险。
- 2026-12-20 18:5x：**版本化 early risk + 26.2 full-world Oracle**：实际 26.2 mineshaft 145 piece BB 与
  native version MC_26_2 预测 145/145 相同；actual 26.2 swamp_hut target BB/HPos 与 native 一致；
  26.2 MineshaftPieces 归一化重构后与 26.3 源相同 → 可共享 mineshaft 几何。camp 仅 26.3/26.4；旧 era ruined 3×3
  包络；非 26.3 仍带 unvalidated。下一步：trial/ruined/other 全结构 full-world 大样本验证后清标志；search/UI。
- 2026-12-20 18:4x：**26.2 + 1.21.5 full-world early 验证通过**：实际 trial×2/ruined_portal_ocean/
  village_snowy/mineshaft×4/swamp_hut 在其 start chunk 均被版本化 early flags 命中；两个版本实际 starts
  集合与坐标相同；camp 禁用；旧 era trial 包络扩至 ±8；清除 26.2(id1)/1.21.5(id3) 的 unvalidated；其余
  id2/4/5/6 保留。selftest 覆盖 actual trial/ruined/village/mineshaft 标志与 certifiedOnly target。
  下一步：id2/4/5 full-world early 验证，26.4 early，旧 era 1 列/26.4 7 列，search/UI 接入。
- 2026-12-20 18:5x：**全 7 组 early profile 验证完成**：1.21.4/1.21.3/26.1.2 full-world starts 同 1.21.5；
  26.4 full-world 加 actual `abandoned_camp_forest`(−457,504)，camp flag 命中；26.4 actual hut BB/HPos 与
  mineshaft 145/145 BB 与 native 一致。移除 unvalidated 设置；certifiedOnly 对全部 7 组保留 clean target；
  selftest 全绿。仍待：旧 era 1 列/26.4 7 列高度差、runSearch/UI 接入、更多 HPos 样本、CPU。
- 2026-12-20 19:0x：**搜索路由接入 26.2/1.21.x（ids 0..3）**：`regionCount<=256` 全部走版本化 exact
  (`runJava263ExactSearch` → `searchSwampHutExactVersion`)；大范围走旧 LowY phase-1 候选发现 + 版本化
  native `refineJava263LowyHits`。id1 11 参考点 11/11 exact；default-range 0..3 全部 hits=1 / HPos −54；
  core 2481 PASS。26.4/1.21.4/1.21–1.21.3 仍走 cubiomes 近似路径（native predictor 已备，下一轮切 UI/路由）。
- 2026-12-20 19:1x：**搜索路由接入 1.21.4 / 1.21–1.21.3（ids 4/5）**：小范围走 native exact，大范围走
  cubiomes 候选发现 + 版本化 native refine；target HPos 变为 −54（ids 0..5），id6(26.4) 仍 −55 近似。
  core tests 更新后 2481 PASS。仅 26.4 仍走 cubiomes 近似（7 列残余地形未解）；UI 旧精度文案仍待统一切换。
- 2026-12-20 19:2x：**CPU 优化（round 9）**：ctx 延迟到 gate 通过后分配（3.3MB）、exact search 复用单一
  ctx、跳过重复 candidate 判定；17-candidate exact search 0.542→0.509 s / 567→523.5 ms 5-run（相对原始 ~7.6%，
  叠加 round1 noise cache）。core 2481 PASS；selftest PASS。仍待：26.4 路由/UI 精度文案、旧 era 1 列/26.4 7 列。
- 2026-12-20 19:3x：**26.4 upscale 试验负结果**：只移植 26.4 linear upscale（x→z, c1/c2, y 乘法）后
  26.4 高度仍 287,993/288,000（同 7 列差，target −54 正确）→ 差异不在插值，在 ChunkTerrainBuilder/
  carver/aquifer/material。已回退代码。README 增加「开发线状态（未发布）」同步现状。
- 2026-12-20 19:1x：**CPU footprint 优化（round 11）**：`java263_eval_chunk_footprint` 只算 center+N+W+NW
  4 chunk（E/S/SW/SE 在中心之后，仅触 x/z=15，footprint 是 local 0..8）。full-vs-footprint：26.4 1125
  chunk + 26.2 900 chunk（x/z 0..8）**0 diff**；selftest、11/11 refs 通过。17-candidate exact search
  0.509→0.229 s，5-run 523.5→262.1 ms（~2.2×）；default-range ids0..3 0.188→0.130 s。
- 2026-12-20 19:2x：**26.4 (id6) 接入 native 路由（全 7 组）**：小范围 exact；大范围 cubiomes 候选 + native refine。
  target HPos −54；26.4 11 参考点与 trueY **11/11**（旧 approx 8/11）；default range 1 hit；33-hit 排序/y
  测试更新；core 2481 PASS。仍待：UI 精度/i18n 文案、旧 era 1 列 /26.4 7 列地形。
- 2026-12-20 19:3x：**26.4 upscale 逐位验证通过**：实现 26.4 linear upscale 并导出 final_density
  target chunk → 与 26.4 参考 **98,304/98,304 bits** 一致；保留变体（仅 26.4 tree profile）。7 列高度差
  确认来自 ChunkTerrainBuilder/carver/aquifer/material，非插值。selftest/core 2481 PASS。
- 2026-12-20 19:4x：**UI 精度文案/i18n 统一（round 14）**：7 组全部标「原生精确档」；qml_bridge 用
  javaNativeExactSupported、hint/log 改为 native；Settings/Help/LowY/About/MoreOptions/Validate
  全部 7 组说明、旧 26.4 近似标为历史；en/zh_TW 翻译 + .ts 重建。UI static 95、i18n 25、core 2481、selftest PASS。
- 2026-12-20 19:5x：**26.4 upscale pair3 验证 + 7 列差诊断（round 15）**：pair3 chunk 也 98,304/98,304
  bits 一致（合计 196,608）；7 列中 4 个 C mask=0（26.4 更低）、3 个 mask=1（26.4 更高）；biome carver
  集合未变 → 锁定 ChunkTerrainBuilder.fillColumn 的 carve/aquifer/material。旧 era 列用 26.4 upscale 仍 68。
- 2026-12-20 20:0x：**全版本 HPos/BB 交叉验证（round 16）**：`predictSwampHutVersion` 对 11 公开参考点
  trueY，7 组全部 11/11（77/77）；6 个 full-world target swamp_hut 实际 BB 全为
  `[15008,−54,−2784,15016,−48,−2778]`、HPos −54。残余仍只有高度列（旧 era 1 / 26.4 7）。
- 2026-12-20 20:1x：**7 列定位到 carver mask run 边界（round 17）**：7/7 差异点都在 C mask run 端点/洞；
  26.4 在这些点多/少 carve 1 格。carver/aquifer 源码语义等价、biome carver 集一致、upscale 逐位一致 →
  下一步用 26.4 Java 探针比实际 mask / 核查 C carver 端口边界。
- 2026-12-20 20:2x：**Aquifer 探针排除 aquifer（round 18）**：Java 26.4 与 C 在 7 点 `computeSubstance(0.0)`
  全部 AIR；3 个 mask=1 点 26.4 仍实心 → 26.4 mask 必为 0；反推 26.4 mask 与 C mask 在 7 点相反 →
  差异确认在 carving mask 生成边界（carver 端口 ellipsoid / start 判定），非 upscale/aquifer/material。
- 2026-12-20 20:3x：**939,−172 density 逐位一致 + 26.3 实际方块=C（round 19）**：第 3 个 26.4 density chunk
  98,304/98,304；26.3 实际方块与 C 一致（grass@63 / water top62），26.4 不同；carver JSON/源码/RNG/biome
  carver 列表全相同 → density/aquifer 排除完毕，只能直接 dump 26.4 实际 mask。
- 2026-12-20 20:4x：**直接 26.4 mask 探针（round 20）**：真实 carver JSON 重建 26.4 mask；7 点 Java mask
  1001101 = C 0110010 的精确互补；完整 chunk 938 target 0 diff（1610 bits），939,−172 仅 diff 1 bit
  local(15,63,3)（正是残差列）。→ 7 列高度差 = 26.4 mask 与 C mask 的个别边界 bit 差异；下一步定位该 bit 来源。
- 2026-12-20 20:5x：**差异 bit 来源定位（round 21）**：Java trace 显示 939,−172 的 (15,63,3) 由
  source 939,−174 cave(ci=0) 设置；C RNG 同 source f=0.09787≤0.15 也 start → 非 start/RNG；差在 cave
  carve 的 ellipsoid 边界（该 voxel）。下一步逐 voxel 对比 C vs Java。
- 2026-12-20 21:0x：**26.4 高度全闭环（round 22）**：`javap` 发现 26.4 `Mth.sin/cos` 改为
  `trunc(a*C+0.5)`（负数镜像）；C 在 26.4 tree profile 启用 `crv263_set_mth_264(1)` → 7 个 carver mask
  边界 bit 翻转，**26.4 五区 1125 chunk 高度 288,000/288,000 列 0 diff**。selftest/core 2481 PASS。
  残余高度差只剩旧 era 1/288,000。
- 2026-12-20 21:1x：**旧 era 唯一列定位（round 23）**：修正 local(11,z=2)；C mask y64..71=0；pre-carve
  y64..67 solid / 68..70 air → height68，而 26.2 actual y68 grass（height69）；26.4 Mth 用于 old tree 仍68
  → old era 1 列是 pre-carve density/aquifer 边界差，非 carver/Mth/upscale。26.4 已 288,000/288,000 exact。
