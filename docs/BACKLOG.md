# WitchFinder 待办（Backlog）

> 记录日期：2026-12-27（用户口述待办，**现在不实现**；未经排期批准不要动代码）。
> 规则：本表是待办的唯一来源；新待办先记录 ID/范围/验收，再进入 `docs/agent-workflow-v2.md` 的排期流程。
> 当前已发布基线：**v0.5.15**（2026-12-27；见 [release-notes-v0.5.15.md](release-notes-v0.5.15.md)）。上一版 v0.5.14（`81aadda`）。
> 状态：`Recorded`（已记录，未排期）/ `Scheduled` / `Doing` / `Done`。
> 参考项目：`D:\DeepSeek harness\史莱姆区块查找器\SlimeFinder`（只读参考，不修改）。

| ID | 类型 | 状态 | 一句话 |
|---|---|---|---|
| **B-001a** | Feature | **Done** (2026-12-27) | 世界类型选择 UI/状态/持久化 + 群系地图（默认 / 群系巨大化 / 单群系·沼泽）；搜索非默认类型明确阻止 |
| **B-001b** | Feature | **Done** (2026-12-27) | 世界类型搜索 + GPU：LargeBiomes（large 气候/地形）与单群系·沼泽（群系门旁路 + GPU 全候选 entrance；单群系 UI 仅 GPU fast） |
| **B-001c** | Feature | **Done** (2026-12-27) | **巨大化（Amplified，Java）真实实现**：严格按 26.3 逆向 `overworld_amplified` 地形 router（样条/PSL/final/slide/gate depth/GPU），默认群系；UI 新增巨大化 |
| **BUG-001** | Bug | **Done** (2026-12-27) | 鼠标在输入框下半部分时无法点击进入填写模式 |
| **BUG-002** | Bug | **Done** (2026-12-27) | 地图边界与窗口不契合 |
| **BUG-003** | Bug | **Done** (2026-12-27) | 悬停动画总是从纯黑渐变，而不是从背景色渐变（问题处很多） |
| **BUG-004** | Bug | **Done** (2026-12-27) | 检查更新动画卡顿（若是静止图片则改为动态） |
| **B-002** | Feature | **Done** (2026-12-28) | 其他 Java 版本世界类型/地形生成适配：逐版本逆向 + 真机 amplified oracle 对拍 26.4/26.2/1.21.6–26.1.2/1.21.5/1.21.4/1.21–1.21.3；共享引擎已适配（无新表/引擎），新增逐版本探针与 core 断言 |
| **B-003** | Feature | **Done** (2026-12-31) | 补充剩余 Java 版本支持：Java 1.18–1.20.6 全部正式版（4 组：1.20–1.20.6 / 1.19.3–1.19.4 / 1.19–1.19.2 / 1.18–1.18.2），旧 RTree/GPU/early gates/UI 11 组 + 真机 oracle（未发布） |
| **B-004** | Feature | **Done** (2027-01-01) | 覆盖 2026-12-17 正式发布的 Java **26.4.1**：worldgen 数据与 26.4 逐字节相同（仅 datafix/修复类）→ 并入 `26.4–26.4.1` 组（MC_26_4/btree264），默认 id6 不变；未单独真机 oracle |
| **B-005** | Bug/Accuracy | **Done** (2027-01-01) | 修掉 Java 地形残差：legacy-double `final_density` 边界 fallback（far/amp 3 列）+ `spread263` source 转换补 below 条件（default 2 列）；clean interior/五区/amp401 全部 0 残差；旧报告 70/8 列多为 5×5 外圈边界口径污染 |

## 2026-12-27 round 完成情况（只提交代码；未打包/未发布/未 bump 版本）

> B-001a 最初只做地图预览、非默认搜索被阻止；**同日晚 B-001b 已补上搜索与 GPU 支持**（见下节），现在世界类型同时作用于群系地图与搜索。

- **BUG-001 Done**：`Field.qml` TextInput `anchors.fill: parent` + `leftPadding: 9`/动态 rightPadding/上下 0 + `activeFocusOnPress: true`、
  `objectName: wfFieldInput`；clearButton 在其上层（`wfFieldClear`）。qmltestrunner offscreen 探针 **15 passed / 0 failed**
  （中心/下半 y=height−3/左 padding/右 padding/左上角均聚焦；下半点击后输入 123；clear 保焦点；拖选；Enter 只触发 1 次；disabled 不聚焦；
  invalid+label+unit）。证据 `_scratch/runs/20261227-round/lane-a-probe/`。static 哨兵（lead）+3。
- **BUG-002 Done**：`MapPanel` plot 统一为 `plotX/Y=0, plotW/H=width/height`；两个 Canvas + MouseArea 对齐同一 plot；
  根 `clip:true`；`mapCard clip:true`；圆角绘制统一 `Theme.radius`（去掉旧 12/4px 上下空带/角标）；图例占固定 44px 槽位
  （仅在卡片≥320 且有种子时显示；MapPanel 固定 bottomMargin 12），地图高度不再随异步群系图例加载跳动。offscreen
  1280×860 与 1000×650 截图检查：地图填满圆角框、无未绘制带/溢出/漏缝；拖拽/缩放/命中映射同用 plot+pxPerBlock。
- **BUG-003 Done**：`containsMouse/hovered ? X : "transparent"` + `Behavior on color` 全部改为从 `Theme.alpha(X,0)` 起
  （同 RGB alpha0，不再穿过纯黑）：Field clear、AppButton ghost、Main 导航+侧栏、SettingsPage 分类、ActivityDock 标签、
  AppComboBox 选中项等；SearchPage/MapPanel grep 确认无 transparent+ColorAnimation（仅 2 个静态描边样块改 `Theme.alpha(surface,0)`）。
  static 全局哨兵禁止 hover 回退 transparent。
- **BUG-004 Done**：`UpdateOverlay` stateIconWrap（20×20）：`RotationAnimator`（0→360，900ms∞，`running: root.checking`，停止复位）
  + `SequentialAnimation` opacity 1.0↔0.6（2×600ms）；结果出现自动停；不新增文案。qmltestrunner 实测脉冲 opacity（1.0→0.86→0.66）；
  rotation 由 scene-graph Animator 驱动（qmltestrunner 不 tick Animator，实际窗口由 offscreen smoke 加载验证无警告）。
- **B-001a Done（地图/状态层；搜索门 B-001b 未做）**：`WorldGenType` 0 Default / 1 LargeBiomes（cubiomes `LARGE_BIOMES`，
  `setupGenerator` flags，biomeAt 与 isViableSwampHut 共用 large `bn`）/ 2 SingleSwamp（biomeAt=6，gate=true）；
  `QmlBridge.worldType` 持久化 `search/worldType`、切类型 resetSession、resetPreferences 不重置、平台切换保留、Bedrock map 强制默认；
  SearchPage 世界类型下拉（默认/群系巨大化/单群系·沼泽，Java-only，running/gpuProbing 禁用）+ 琥珀 banner + 地图 header pill；
  MapPanel.worldType 进 tile cache key 并在变化时 resetBiome；非默认类型 `startBlockReason()=="worldTypeUnsupported"`、
  按钮「仅群系地图预览 · 请切回「默认」搜索」+ 精确提示，**不会静默用默认世界类型搜索**；`WITCHFINDER_WORLD_TYPE` QA hook。
  core tests：**3088 PASS**（+291：large 与 default 212/240 cell 不同、single 240/240=6、single gate true、Bedrock 忽略等）；
  static **202 checks**（v0.5.15 哨兵 +17，lead +3）；i18n **734** 条（+8）；core smoke **75 large / 76 single** 截图
  与 default 两两不同（legend：large 4 群系、single 沼泽）。
- **本轮门禁**（v2.1 `scripts/flow.ps1`，一次，无窗口）：build（128s 全量增量）→ quick 231（static 202 + i18n 24/734）→
  core **3088 PASS** → java probe / coverage 134 PASS → benchmark `-Quick` **60/60** → bridge **11 场景/125 checks** →
  offscreen smoke **8 场景/60 checks PASS**（含 75/76/60/12/22/01/03/05）。证据 `_scratch/flow/20261227-223859/`。
- **未做/保留**：B-001b 世界类型搜索门；未跑全量 72 场景 smoke / 全量 benchmark / 帧探针（1.0.0 前按 v2.1 快速自检）；
  未 version bump、未打包、未发布（需用户明确要求）。

## 2026-12-27 round 2：B-001b 其他世界类型搜索 + GPU（完成；仍只提交代码）

**范围**：世界类型现在作用于 Java 搜索与群系地图：LargeBiomes (1) 与 SingleSwamp (2) 均支持 GPU fast；LargeBiomes 还可 CPU fast/exhaustive。

- **LargeBiomes（搜索）**：搜索气候用 `temperature_large/vegetation_large/continentalness_large/erosion_large`（offset/ridge 不变），
  `estimateFrameY` 用 `setupTerrainNoise(..., LARGE_BIOMES)`；CPU gate/PSL/baseheight/HPos 走 large climate；
  GPU fast/strict climate pack 与 density pack（31 ids 的 1..4→`_large`）走 large；erosion gate upper 放宽（树只要求 >0.54995，
  CPU/GPU 均不再用 1.30 上界）；`SearchConfig.worldType` 贯通 runSearch→CPU/GPU。
  证据：core cubiomes 26.4 oracle（`isViableSwampHut` qy=79 vs `gate263_biome_at`）**default 180 样本 0 mismatch；Large 180 样本 0 mismatch**；
  large climate 与 default 16/16 点不同；**GPU fast** knownSeed r10M **1 hit (-8,525,104, 3,189,856, Y=-47) 1.29s**（r262144=0 hits，swamp 9,394）；
  GPU fast == CPU fast（r4096 邻域 & r1M 邻域）；CPU exhaustive 包含 fast hits；默认世界 r262144 逐项不变（swamp13,976/entrance58/PSL8/base1/gate1/hit1）。
- **SingleSwamp（搜索）**：群系门恒通过；CPU fast 跳过 swamp climate/precheck、gate/precheck/bool=1、`biomeAt=6`、地形/HPos/entrance/PSL 用默认气候；
  GPU `swamp_indices(..., singleSwamp, eroMax)` 在 single 时跳过气候，为每个 grid cell 直接写 placement candidate（全部过群系门），
  由既有 entrance 对全部候选筛选；`gateCandidates` single 返回全 1、PSL/probe/baseheight 用 default packs；默认范围 `pairCap=min(totalGrid, 64M)`。
  **UI 仅允许 GPU fast**：`singleSwampFastOnly`（完全穷举档不支持）与 `singleSwampNeedsGpu`（需开启 GPU）；CPU API 仍可运行但很慢。
  证据：GPU fast knownSeed r262144 **2 hits**（15008,-2784,Y=-54；-256720,86384,Y=-41）**0.28s**；
  entrance 3,755 / 1,050,625、PSL1,744→probe104→base3→gate3；r1M 4 hits 0.47s，r3M 42 hits 1.56s，r10M 379 hits 15.2s（全图单群系未实测；
  估算 entrance ~49M < 64M cap）；GPU fast == CPU fast（r262144 整范围 2==2，及两个 hit 邻域）；邻域 CPU exhaustive 包含/等于；
  default 世界不变。超限时明确报错不截断。已知：Y>0 generic 路径单个 non-default 的 GPU/CPU 轻微差异为此前既有 lossy 代理差异（r20000,yMax60 29 vs 31），不在本轮 Y≤-40 范围。
- **Bridge/UI**：移除 B-001a 的 preview-only banner/阻止/旧文案；`buildConfig` 写 `c.worldType`；`startBlockReason` 顺序：
  singleSwampFastOnly → singleSwampNeedsGpu → gpuProbing → gpuUnavailable → gpuUnsupportedY；Large 不受阻；新说明+map pill；
  i18n **733** 条（−4 旧 preview 字符串 +3 新）；static **207** checks；新增 autostart GPU 场景
  `smoke-77-worldtype-large-done`（r10M，1 hit）、`smoke-78-worldtype-single-done`（r262144，2 hits），两张截图结果/地图均正确。
- **门禁（一次，headless，无窗口；`scripts/flow.ps1`）**：build → quick **236**（static **207**、i18n 24/**733**）→ core **3182**（3088+94；
  含 GPU parity/默认回归）→ java/coverage probes → benchmark 60/60 → bridge 11 场景/125 → **worldtype probe 19/19 PASS**
  （GPU fast large/single + CPU fast/exhaustive parity）→ offscreen smoke **8 场景/59 checks**（含 77/78 世界类型搜索完成）。
  证据 `_scratch/flow/20261227-225930/`（`smoke-77-worldtype-large-done.png`、`smoke-78-worldtype-single-done.png`、`08-worldtype-probe.log`）。
- **未做/保留**：全图单群系（13.7B）未实测/未压测；Bedrock 世界类型不支持（校验拒绝非 Default）；全量 72 场景 smoke/全量 benchmark/帧探针未跑；
  未 version bump、未打包、未发布（需用户明确要求）。
- **B-001b 验证边界（重要，别当成“真实 Minecraft 地形已实机证明”）**：
  - 已证：LargeBiomes 在 **Java 26.4** 上气候/群系门与 cubiomes 26.4 oracle 对照（180 样本 0 mismatch）；
    CPU/GPU fast 邻域一致、CPU exhaustive 包含 fast hits（已知 Large hit 附近，及 single r262144 全范围/邻域）；
    `estimateFrameY` 已按 cubiomes `LARGE_BIOMES` 走 large 地形噪声；默认世界 r262144 逐项未变。
  - 未证（剩余风险）：① **没有真实 Minecraft LargeBiomes 存档/区块 NBT 的 HPos/地形对拍**；本工具仍是既有的
    HPos/PSL/baseheight/entrance 近似模型（不是完整 Minecraft 地形生成器），large 只替换了它所依赖的 4 个气候噪声
    （temp/veg/cont/ero）；② 其它 Java 版本组（26.3/26.2/1.21.x）的 large gate/terrain 未逐版本独立对照（同一套
    `*_large` 噪声表 + 各版本 RTree，26.4 才做了 cubiomes 对照）；③ LargeBiomes **fast 档**的 entrance/PSL 低 Y 代理阈值
    沿用 default 校准，尚未做“fast vs exhaustive 大范围召回”验证（fast 本来就是 lossy；exhaustive 对 large 门是 lossless）；
    ④ 全图单群系未压测。
  - 若要升级为“实机可信”：优先做真实 LargeBiomes 世界 NBT/地形高度对拍 + 其它版本组 cubiomes 对照 + Large fast 召回评测。

---

## 2026-12-27 round 3：B-001c 巨大化（Amplified）真实实现（完成；仍只提交代码）

**用户要求**：开始真实实现；巨大化只改地形算法；群系巨大化主要改群系算法、地形算法微调；为保证准确性，严格基于游戏逆向实现还原。
**依据**：只读 26.3 反编译 `NoiseRouterData.java`（`registerTerrainNoises`/`preliminarySurfaceLevel`/`slideOverworld`/`slide`）+
26.3 客户端实际数据 `_scratch/java263/decomp/data/minecraft/worldgen/density_function/overworld_amplified/*.json` + 真机 26.3 server；
不用记忆/近似。

- **Amplified 地形（严格 26.3）**：
  - 样条：解析 `overworld_amplified/{offset,factor,jaggedness}.json` 得 120 nodes/498 floats/249 children（roots 0/74/108）；同一生成器对
    `overworld/` 复现现有 default 表 bit-exact（115/490/245，roots 0/74/103），存 `terrain_table_amplified.h`；CPU `spline` 表参数化；GPU
    `DG_AMP_SPLINE_*`/`PSL_AMP_SPLINE_*` 同源生成。
  - `slideOverworld(amplified=true)`：PSL/final 的 top gradient **304→320**、bottomTarget **0.4**（topTarget -0.078125；default 240→256 / 0.1171875）；
    PSL upperBound/findTopSurface、final density/probe/baseheight/HPos、aquifer PSL 全跟随。
  - 气候/群系仍 **default**（`noise_settings/amplified.json`：temp/veg/cont/ero/ridge=default）；但 **`depth=overworld_amplified/depth`**
    （offsetToDepth(amplified offset)）→ `gate263_climate np[4]` 用 amplified offset；RTree 表仍 default。CPU gate/precheck 与 GPU
    `rtree_gate_pairs` 均改用 amplified depth（GPU 原默认 depth 的 bug 已修；发现 52 个 amplified-depth RTree flip 点并对拍）。
  - 实现文件：`spline.{c,h}`、`terrain_table_amplified.h`、`density263.{c,h}`、`gate263.{c,h}`、`java263_predictor.{cpp,h}`、
    `cubiomes_adapter.cpp`、GPU density/strict/opencl/search。
- **LargeBiomes 复核（地形微调）**：`overworld_large_biomes/*` 的 large 气候 refs 规范化后与 default 函数树逐项相等（唯一差异是
  continents/erosion large inputs 与 large offset；样条表相同）；真机 large：5/5 `/locate` hits HPos/BB/gate 全等，terrain heightmap 397/400
  （3 个差异都在 default 真机 hit 的 Cheb≤2 邻域）。**没有可证实的 large 地形公式需微调；现有 large 路径保留。**
- **26.3 真机 oracle（`_scratch/java263/oracle_amp/`，真实 server-26.3.jar，seed -143551518615525778）**：
  - preset 证据：amplified=`minecraft:amplified`、large=`minecraft:large_biomes`、default=`minecraft:overworld`；biome source 均
    `minecraft:overworld`（large 仅 large noise settings/气候输入）。
  - **Amplified**：terrain heightmap **401/401 chunk 逐位全等**（`terrain_all_chunks`）；真实结构 **13/13** hit 的 HPos/BB origin/wide 全等
    （HPos 63..137；如 (938,-174) 真机 HPos **107**，BB [15008,107,-2784,15016,113,-2778]）；CPU 预测最低 15 候选 **15/15 真机 swamp_hut
    HPos=63+wide 全等**；8/8 gate-fail 负控真机无 hut；真实 28 hits HPos 63..137，**无 ≤−40**（该 seed ±131072 扫描：0 low-Y，最低 gate-passing 63）。
  - **Default 复核**：frozen terrain 16/16 样本全等（938,-174 256/256，h0=-54、BB avg -54.0）；真实 default 13/13 hit HPos+gate 全等
    （11/11 public refs）；全量 frozen 358/401，其余 43 个全在 13 个 default hit 的 Cheb≤2 邻域且该簇有 154 个表面流体 chunk，oracle 倾向
    **carver/aquifer/fluid 表面效应**（非公式回归；先前 9/16 差异已定位为未冻结世界 ~90s ticking 的流体流动抬高
    `MOTION_BLOCKING_NO_LEAVES`，已用 `/tick freeze` 排除）。Large 其余 3/400 差异同样在 default hit 邻域。
  - HPos 语义：Java `total/count` 整数除法（正 floor、负向 0 截断）；与 `java263_mean_height` 一致；仅采信 Status=full/BB.minY==HPos。
- **搜索行为**：`worldType=3` 走 CPU fast/exhaustive 与 GPU fast；默认 Y 上限 -40 在 amplified 通常 **0 hits**（地形抬升；UI 新增
  「巨大化地形整体抬升…可调高 Y 上限」提示）。真实 hit 例：(-131056, 63, -26624)（chunk -8191,-1664）：CPU fast/exhaustive + GPU 均找到 Y=63；
  r4096 ymax70 GPU 8 == CPU fast 8 == exhaustive 8；r16384 28==28==28。Amplified GPU generic Y>0：amplified 专属区域上限
  `kGpuGenericMaxRegionsAmplified=2,000,000`（默认 r262144 可走 GPU；r400000/full map 仍 upfront 拒绝；100,000 swamp candidate 上限）；
  **既有 lossy HPos 代理**：r262144 ymax70 GPU 7173 vs CPU fast 7183（海平面 63/64 边界 ±1，net -10）；需要精确用 CPU 完全穷举档
  （r4096/16384 已证一致）。CPU fast 在 Ymax80 也可漏 1（36 vs exhaustive37）→ fast 是 lossy；exhaustive 精确。
- **Bridge/UI**：世界类型下拉四项（默认0 / 巨大化3 / 群系巨大化1 / 单群系·沼泽2；按 value 映射 index）；`worldTypeLabel(3)=巨大化`；
  amplified 地图群系与 default 相同；单群系限制保留；bridge 对 amplified Y>0 使用 2M cap；警告文案；i18n **735**；static **212**；
  新 smoke：79（地图）、80（r262144、Ymax-40→0 hits）、81（center=-131056,-26624 r4096 Ymax70 → 8 hits，含真机 hit Y63）。
- **最终门禁（一次，headless，无窗口）**：build → quick **241**（static **212**、i18n 24/**735**）→ core **3507** → java/coverage probes →
  benchmark 60/60 → bridge 11/125 → **worldtype probe 27/27 PASS**（Large 19 + Amplified 8）→ offscreen smoke **10 场景/73 checks**
  （01,60,75,76,77,78,79,80,81,12）。证据 `_scratch/flow/20261227-234116/`、`_scratch/java263/oracle_amp/oracle.json`、
  `_scratch/runs/20261227-amplified/`。
- **验证边界/未做**：真实 oracle 仅 26.3（26.4 同树只做 CPU 小范围 8==8 与旧测试，无 26.4 真机；地形数据以 26.3 为准）；
  amplified 低 Y 结论基于该 seed ±131072 扫描 + 28 真机 hits（其它 seed/全图可能有罕见低 Y，未全图穷举）；GPU generic Y>0 的 ±1 HPos 与
  2M 区域/100k candidate 上限为已知快速档边界（精确走 CPU 完全穷举）；map 按 default 群系布局（amplified depth 在极少数 surface biome 边界
  理论上可能不同，本样本 gate 0/4 翻转；搜索 gate 用 amplified depth 精确）；未跑全量 72 smoke/全量 benchmark/帧探针；
  未 bump 版本/未打包/未发布（需用户明确要求）；dist 便携 exe 本轮另行同步（见交付说明）。

---

## 2026-12-28 round 4：B-002 其他 Java 版本世界类型/地形生成适配（完成；仍只提交代码）

**用户要求**：接下来做其他版本的适配（逆向补充其他版本的生成代码）。承接 B-001c：Amplified 此前只按 26.3 逆向/真机对拍；
本轮核对其他 6 个 Java 版本组（26.4 / 26.2 / 1.21.6–26.1.2 / 1.21.5 / 1.21.4 / 1.21–1.21.3）的生成代码/数据 + 真机 oracle。
详细矩阵/证据：`docs/research/java-versions-worldtype-adaptation.md`、`_scratch/runs/20261228-version-adapt/re-audit/AUDIT.md`。

- **逆向结论**：amplified 样条数值、`slideOverworld(true)`（304→320/−0.078125，−64→−40→0.4）、offsetToDepth **全版本相同**；
  26.4 只多 `UpscaleFunction` 包装（现有 `upscale264` 已正确复现）；26.2 的含 `0.64` 位置与 `flat_cache` 在 amplified 上无差
  （26.2 oracle == 1.21.5）；1.21.9 PSL 改 `find_top_surface` 数学等价且不进 gate/HPos；LargeBiomes 样条数值 == default（仅
  `*_large` climate）、SingleSwamp preset=overworld 地形 → **共享 26.3 引擎无需新增表/legacy 引擎/生产代码改动**。
- **真机 amplified terrain-only（frozen，seed -143551518615525778）**：
  * 16 个采样 chunk（4096 列）：**6 个其他版本全部 0 差异**（additive：26.1.2/26.2/26.4/1.21.3/4/5）。
  * 26.4 全量 401 chunk / 102,656 列：C `versionId=6`（+upscale264）**0 差异**；26.4 与 26.3 的 3 个 ±1 列全由 upscale264 复现
    （(107,259)#111=96、(-1695827,1270253)#196=101、(1824391,-784962)#188=74；非 upscale 为 97/102/73）。
  * legacy（1.21.3/4/5、26.1.2、26.2 互相逐列相等）：401 公共 chunk **2 列**残差；1.21.5 整个 1345 chunk 世界（344,320 列）
    **8 列**残差（6×±1、+7、+59；worst 908437,-1128692 local(9,7) 182 vs 241 悬浮草方块边缘）→ legacy double/插值顺序
    ULP 级分支翻转，非表/公式差异；`0.64`/旧 PSL 变体均不修复；独立 legacy double 引擎 5–10+ 人日只为 ≈0.002% 列 → 不建，记录为已知残差。
  * 27 号/early/gate：per-version RTree 映射已正确（20/21wd/215/262/263/264，26.4 +1）；amplified gate depth 用 amplified offset；
    26.4 `gate263_baseheight` vs Java ref **343/343**；GPU 与 CPU 同假设、无新增 profile 需求。
- **真机 amplified REAL（structures+features on，frozen，16×5×5 采样区）**：
  * 1.21.3 / 1.21.4 / 1.21.5：16 个采样区各 **13 个真实 swamp_hut**（HPos 63..137）；CPU exhaustive（versionId 5/4/3）在
    16 区 hit 集合 **13/13 完全一致**（HPos+BB origin；pred-only/real-only=0）；7 个版本预测均在采样区给出同一 13 hits。
  * 候选区（center -131048,-26616, r4096, ymax70）：三版预测同一 8 hits → 新候选 forceload 真机 **8/8 命中、8/8 HPos 精确、
    missing0/unpredicted0**；4 个 old-only 新候选为 (-134304,63,-27296)、(-130944,64,-26768)、(-128496,64,-23216)、
    (-128672,69,-23376)。每版共 **21 个真实 amplified huts**；与 26.3 共同 17 chunks 的 HPos+BB **17/17 全等**；
    26.3 的 28 hits 另 11 个未被旧版 real 加载，不矛盾。
  * **26.1.2 / 26.2 / 26.4**：每版 **32 个真实 amplified huts**（与 26.3 real 的 28 个公共 hits HPos+BB 28/28 全等；
    候选区 8 hits 预测/真实 8/8；4 个 26.3 未加载候选 hits：(-134304,63,-27296)、(-130944,64,-26768)、
    (-128496,64,-23216)、(-128672,69,-23376) 不是 26.3 缺失，26.3 CPU 预测同样有）。Lead 复核 CPU exhaustive
    versionId 2/1/6 逐 hit **32/32** 命中；26.4 upscale 下 32 hits HPos/BB 与其它版本完全一致。
- **新增工具/测试**：`tests/version_terrain_probe.cpp`（`--version/--world-type/--chunks`，16×16 生成期高度图 + 可选
  `--gpu-columns` baseheight 对拍）、`tests/version_search_probe.cpp`（逐版本搜索）；CMake targets
  `witchfinder_version_terrain_probe` / `witchfinder_version_search_probe`；core `testB002VersionAdaptation()`（+55 checks）：
  7 组 16-chunk amplified oracle FNV `0x951cc8bd72fc849c` 全等；26.4 三列 upscale 断言；真实 hit
  `(-12547840,63,13669712)` 在全部 7 组 CPU exhaustive 命中；7 组 LargeBiomes 16-chunk oracle hash
  （v6=26.4 `0x35233e72129030ff`，v0..5=legacy `0x0dcc5188d8b40650`）。**core tests 3562 checks PASS（39s）**。
- **LargeBiomes 其他版本真机（1.21.5 / 26.2 / 26.4，terrain-only frozen，same seed）**：preset=`minecraft:large_biomes`；
  16 采样 chunk 三版均 **0 列差**；全量 1.21.5 433 chunks = **13 列/5 chunk ±1**、26.2 400 = 同 13 列、26.4 400 =
  **11 列/3 chunk ±1**（正是既有 26.4 default 的 3 个残差 chunk：(-1695825,1270250)、(107,262)、(108,262)；26.4 另 2 个
  legacy 残差 chunk 被 upscale 修正）；无 large 专属公式差异。其他版本 large real hit/HPos 未跑（gate=各版 RTree + large climate；
  26.3 real large 5/5 与 26.4 cubiomes gate 保留）。
- **边界**：真机 amplified 仅 1 seed/16 采样区（401/1345 chunk），非全图；legacy 8/344,320 列残差保留（63 列 footprint
  约 0.15% 概率碰残差，最坏 HPos 差1）；SingleSwamp 本轮未新跑真机世界（仅数据/预设等价 + default 真机证据）；
  large 残差 ±1 见上（26.4 11列/3chunk；1.21.5/26.2 13列/5chunk）；26.4 default 历史 7/288k 残差未在 amplified 出现，
  在 large 出现（疑 SurfaceExtensions/ChunkTerrainBuilder）；未跑全量
  smoke/benchmark/帧探针；不 bump/不打包/不发布（commit+push only）。

---

## 2026-12-31 round 5：B-003 补充剩余 Java 版本（1.18–1.20.6）（完成；仍只提交代码）

**用户要求**：补充剩余版本的支持。此前 Java 只到 1.21+（7 组），1.20.6 及更早不支持；本轮追加 **Java 1.18–1.20.6**
全部正式版 4 组（ids 7..10）：`1.20–1.20.6`（MC_1_20_6 / btree20）、`1.19.3–1.19.4`（MC_1_19_4 / btree19）、
`1.19–1.19.2`（MC_1_19_2 / btree192）、`1.18–1.18.2`（MC_1_18_2 / btree18）。默认仍 26.4，既有 id 不动。
详细：`docs/research/java-old-versions-support.md`、`_scratch/runs/20261231-old-java/re/AUDIT.md`。

- **接入**：`version_registry` 4 组 + `qml_bridge` 0..10；UI/帮助/About/LowY/精确档 hint/i18n 改 11 组；由 cubiomes 真实表生成
  `biome_lookup_{18,192,194,120}`（旧树结构校验 0 problems，节点 8421/8438/9112/9112）；`GATE263_TREE_*` 6..9；
  `biome_tree_export`+GPU `trees[10]`（order10 路径已跑）；predictor 7→120,8→194,9→192,10→18；cubiomes map/biome/estimate 用旧 MC。
  旧4组 `version_search_probe` CPU fast/exhaustive 与 GPU fast 在已知 default hit (15008,−54,−2784) 均命中。
- **early-risk 修复**：trial_chambers 仅 id0..6、trail_ruins 仅0..7、ancient_city 仅0..9（旧版本不存在；修前旧 hit 会被假
  trial flag 从 certifiedOnly 剔除）；mineshaft mc 加 7..10（旧分支；moveBelowSeaLevel 在1.18.2/1.19.2 反编译确认）。
- **LargeBiomes 澄清（防误改）**：RE 曾据整文件 JSON 不等声称 large 样条不同；独立数值对比（规范化坐标名/包装）
  normal/large 的 offset/factor/jaggedness **数值完全相同**（diffs=0），真机 large 对拍（B-002）亦证实现有实现正确 → 不改表。
  Amplified 样条/slide 在1.19.4–1.21.5相同；1.18.2 实测高度图无整体偏差（见下）。
- **真机 oracle（各版本 server，seed −143551518615525778；`_scratch/runs/20261231-old-java/oracle/`）**：
  * 1.19.4 / 1.20.6（terrainonly；1.19.4 用 gamerules 因无 `/tick`，1.20.6 `/tick freeze`）：default **16/16 样本 0 列差**
    （hash `0x0862f8bfda266577`）；amplified **16/16 0 列差**（hash `0x951cc8bd72fc849c`）。1.19.4 amp 抽样150 0差；
    1.20.6 amp 抽样200 仅1列 −7（同一 legacy 残差列）。default 全量 1.20.6 1345 chunk：24 chunk/70列残差（0.020%；大多±1，
    少数 cave/fluid −43/−38/−15；5×5 邻域）；1.19.4 在同24 chunk残差逐列相同（共享 legacy 残差，非1.20.6特有），
    1.19.4 抽样200 chunk仅1列 −1；16 样本中心 chunk 全0差。
  * 1.18.2（inline worldgen，无 terrainonly；features on）：8 个无叶/木 chunk 0 列差；120 陆地 chunk（30,720列）：oracle<模型 仅
    2列（−38 同一 cave/fluid 残差列 `-853420,-1369461` x10,z11 在1.18.2/1.19.4/1.20.6 均出现；−1 1列），其余 oracle>模型 879列
    为树/特征增高（hist峰6–8，max29）→ 未观察到 1.18 地形整体错位；RE 理论上的 1.18 legacy BlendedNoise 结构差实测为极少数列，
    沿用共享引擎、记录残差（不新增 legacy-double 引擎）。
  * 未做：旧4组 real hut/HPos 真机（terrain-only 已证 + 已知 default hit 搜索/flags 通过）；旧 RTree 全量 NBT biome 对照
    （仅结构校验 + 已知 hit 门）；1.19.2 真机（inline；RE 判与1.19.4等价，按此假设支持）；1.18/1.18.1 未单独 oracle；
    旧版 Large/Single real 未跑；不 bump/不打包/不发布。
- **测试**：`testB003OldJavaVersions`（+61 checks：4旧树 validate0、default/amp16 hash、旧4组 default hit fast/exh/flags0、
  amplified HPos107）；B-002 amp hash loop 扩到11组；core **3757 checks PASS**；static 216（B-003 哨兵）；i18n 735 更新。

---

## 2027-01-01 round 6：B-004 覆盖 Java 26.4.1 正式版（完成；仍只提交代码）

用户问「JAVA 在指定支持范围内的版本都全部支持了吗？」→ 复核 Mojang 最新 manifest：**26.4.1 已于 2026-12-17 正式发布**
（此前文档错误沿用 12-17 旧口径称“仅 RC”），registry 只到 26.4 → **当时并未全部覆盖**。本轮补上：

- 下载 26.4.1 官方 client/server（sha1 校验）并对比 26.4：`data/minecraft/worldgen/**` **1195 文件逐字节相同**，
  dimension_type/tags 亦相同；client 仅新增 `ClearLevelChunkHeightmapsFix` datafix（+修复类；无 Climate/Noise/RTree/
  ChunkGenerator 类改动）→ 并入既有 `26.4–26.4.1` 组（id6，MC_26_4/btree264）；默认仍 id6；`WITCHFINDER_VERSION=26.4`
  仍经前缀匹配到该组。更新 UI 列表/About/Help/LowY/精确档 hint/i18n、README/USAGE/研究文档与静态哨兵。
- **未做**：26.4.1 未单独跑真机 server oracle（依据：worldgen 数据逐字节相同 + 无地形/群系/RTree 类改动）；其余真机
  验证边界同 B-003（1.19–1.19.2 real 未完成、旧 RTree 未全量 NBT、旧版 Large/Single real 未跑）。
- **正式版覆盖核对**：Mojang manifest 当前 release 共 34 个 ≥1.18（1.18…26.4.1）；11 个算法组覆盖全部 34 个；snapshot/RC
  不在支持范围。验证层级：26.3/26.4/26.4.1 数据与既有 oracle 最强；1.21.x–26.2 有真机 amplified；1.19.4/1.20.6 有真机
  default+amplified；1.18.2 仅 feature-on 部分真机；1.19–1.19.2 为同数据假设（真机未完成）。
- 验证：core/quick 重跑；commit+push（不 bump/不打包/不发布）。

---

## 2027-01-01 round 7：B-005 修掉 Java 地形残差（完成；仍只提交代码）

用户要求“把残差全部修正（修复明知与原代码不等价的地方），要仔细检查，这样才能有实际测试的价值”。复核发现必须先纠正旧口径：
- 旧报告 “1.20.6 default 70列/24chunk、旧 amplified 8列” 大多来自 **5×5 forceload 外圈/边界 chunk**（邻域未就绪的 oracle 口径
  污染）。按 3×3 完全邻域 interior（144 chunk/版）重比，真残差只有：旧 default 2 列（1824390,-784961#216；
  1824391,-784959#186；旧62/模型63）、旧 amp 1 列（-784239,854357#250；旧64/模型65）、far default 1 列（2010,-1993#43；
  旧69/模型68）、amp 边缘 908437,-1128692#121（旧182/模型241）。
- **根因 1（3 个密度边界列）**：float32 vs 旧 legacy-double 在 `density≈0` 的最后分支翻转（far y68=0 / archive +2.15e-8；
  amp y64 +1.68e-7；y240 +2.44e-8）。新增 `src/core/worldgen/java_legacy/`（archive legacy-double 最小 density 源 + amplified
  表/slide；源码加 `lgl_` 前缀避免与 26.3 的 `lysh_*` 符号/对象重名冲突）；`height263` 对旧 era（非26.3/26.4）在
  `|d263 final_density|≤1e-4` 时用 legacy double final_density 重新判 solid/air。**26.3/26.4 不走 fallback**。
- **根因 2（default 2 列）**：`spread263.c` source 转换漏 vanilla 条件。`FlowingFluid.getNewLiquid`（1.20.6/26.3 同）要求
  `source_neighbors>=2 && canConvertToSource && (below.isSolid() || below 为同类 source)`；旧实现只判邻居数，把“下方 air 的水洞”
  误升为 source → 不再是 slope-distance-0 水洞，source 改为向残差列扩散。两处（local + region）补齐 below 条件；938 样本等
  水列保持正确。该条件 26.3 源码也有，26.3 真机 default 在残差2列同样=62（旧模型63）→ **不是版本门控**，26.3 也一并修正。
- **验证（全部 0 残差）**：旧1.19.4/1.20.6 default interior144=0；旧1.19.4/1.20.6/1.21.5 amp interior144=0；旧1.21.5 amp
  401/102,656=0；旧1.21.5 default 五区1125/288,000=0；旧1.19.4 default 400=只剩1个 **5×5 边缘列** `-853420,-1369461#186`
  （旧25/模型63；旧1.18.2–1.20.6 与 26.3 真机同值；疑边界邻域/carver 伪影，未完全定因；不计入 clean 验收）；
  1.19.2 真机 oracle（重试成功，features-on）：strict-clean85=0/21,760、clean122 差异全为 feature；1.18.2 feature-on：
  default16 0 差（无树8 chunk 0差；含叶 chunk差=树），120 陆地 chunk 仅剩前已存在的边缘 −38 列；26.4 amp401=0（未回归）。
- **测试**：`testB003LegacyResidualFix`（9 个 oracle full-chunk hash + 938 水扩散 control）；core **3785 checks PASS**；
  flow PASS（build/quick/core/java-probe/coverage-probe/benchmark-quick）；B-003/B-004 哈希保持。
  A/B 诊断：新 source 条件使 26.3 default interior 残差 11→9（剩余9为 5×5 边界伪影；旧 oracle 有9×9余量时 interior=0）。
- **文档**：本表、CHANGELOG、README/USAGE、`java-old-versions-support.md` 修正旧“70/8列残差”口径并记录真正残差/边界;
  `java-versions-worldtype-adaptation.md` 加更正注：之前报的 legacy 8列/边界差为边界口径，clean 为0。
- **仍未做**：5×5 边缘 `-853420,-1369461#186` 根因（新发现）；旧版完整 legacy carver/aquifer/SurfaceRules 重写（仅 density
  边界 fallback + source 修正，未重写全引擎）；旧 RTree 全量 NBT、旧 real hit/HPos、旧 Large/Single real 等仍按 B-003 边界。

---

## B-001 — 世界类型选择（群系巨大化；单群系只支持沼泽）

**用户原话**：「世界类型选择支持（群系巨大化，单群系只支持沼泽群系）（参考SlimeFinder实现方式）」

> ### 2026-12-27 用户澄清（重要更正）
> **「巨大化（Amplified）」与「群系巨大化（Large Biomes）」不是同一种类型。** B-001a/B-001b **只完成了**
> **默认 / 群系巨大化（Large Biomes）/ 单群系·沼泽（Single Biome: Swamp）**；**巨大化（Amplified）没有实现，
> 当前 UI / dist exe 也没有「巨大化」选项**。之前把「巨大化」误当成「群系巨大化」并回答“做了”，是错误。
>
> - **群系巨大化 (Large Biomes)**：改气候/群系布局（cubiomes `LARGE_BIOMES`，temp/veg/cont/ero 用 `*_large`）；
>   地图 + CPU/GPU 搜索已完成（B-001b，验证边界见上文 round 2）。
> - **巨大化 (Amplified)**：群系布局与默认相同（SlimeFinder 的 `DefaultOrAmplified` 只是因为它只画群系地图）；
>   但 **地形噪声 router 被替换**：`overworld_amplified/{factor, offset, jaggedness, sloped_cheese, depth}` +
>   amplified `applySurfaceSlides`；山体/地表高度幅度大幅变化，直接影响女巫小屋 `start_y`、HPos、PSL、baseheight、entrance
>   及低 Y 命中。需要在 CPU `density263/height263/entrance` 与 GPU density/strict/finalProbe/baseheight/PSL 内核
>   另移植一整套 amplified router，并用真实数据/独立实现做 oracle。
> - **禁止**用 default 或 LargeBiomes 冒充 Amplified（会静默给出错误低 Y 结果），也**不能只加 UI 选项**。
> - **B-001c 状态**：`Done`（round 3，见下文）；此前 `Recorded` 时 UI 只有默认 / 群系巨大化 / 单群系·沼泽。

- **状态（2026-12-27 排期）**：拆成 **B-001a（本轮 Doing：UI/状态 + 群系地图）** 与 **B-001b（Recorded：世界类型搜索门）**。
  地图层可用 cubiomes `LARGE_BIOMES` / 单群系固定 swamp；搜索门（fast/exhaustive/GPU）的 swamp climate tree 与 RTree
  以默认世界类型的气候噪声/种子为前提，LargeBiomes 要换整套气候噪声，单群系沼泽所有 placement candidate 都过群系门
  （候选从 ~1.3% 暴增到 100%，full-map 不可行），需单独设计/对拍，**本轮不得静默用默认门冒充**。
  B-001a 本轮：选择器（Java；默认/群系巨大化/单群系·沼泽）、持久化、地图采样（大群系布局/全沼泽）、地图缓存 key；
  非默认类型时搜索明确阻止（`worldTypeUnsupported`，仅群系地图预览），默认搜索/结果不变。B-001b 后续接入搜索门。
- **需求范围（待排期确认）**：
  - Java 搜索新增「世界类型」选择：默认（Default）/ **群系巨大化（Large Biomes）** / **单群系（Single Biome，只提供沼泽 swamp）**。
  - 用户明确「单群系只支持沼泽群系」：单群系选项候选仅沼泽（不要暴露 SlimeFinder 的其它 102 个单群系选项；与女巫小屋搜索场景一致）。
  - Bedrock 是否固定默认/禁用（SlimeFinder 的做法是仅 Java 可用、Bedrock 固定默认）；待确认，倾向与 SlimeFinder 相同。
  - 巨大化改变群系布局（cubiomes `LARGE_BIOMES`），必须贯穿：Java 低 Y fast/exhaustive、GPU/CPU 预筛与收尾、群系地图/图例/瓦片缓存、Bedrock 覆盖（若仅 Java 则不受影响）、QSettings/重置、终端 `status`、Help/文案/i18n/静态与 smoke、结果对拍。仅换地图颜色不行。
- **SlimeFinder 参考入口（只读）**：
  - UI：`SlimeFinder/src/ui_qml/pages/SearchPage.qml:183-245`（`worldGenCombo`、`singleBiomeCombo`、世界类型说明、固定群系说明；三语 key 在 `qml-zh-CN/zh-TW/en-US.json` 的「世界类型 / 群系巨大化 / 默认 / 巨大化：…」）。
  - 数据/模型：`SlimeFinder/src/core/BiomeMap.h:25-68`（`WorldGenType {DefaultOrAmplified, LargeBiomes, SingleBiome}`、版本支持 `LargeBiomes ≥1.3.0`、`SingleBiome ≥1.13.0`、缓存 key 带 `large_biomes`/`single_biome:<id>`）、`BiomeMap.cpp:226-395`（layers 标志 `LARGE_BIOMES`、singleBiome 固定 id、版本校验、网格采样）。
  - 桥接/状态：`singleBiomeLabels/Index`、`worldGenChoices/Index`、`singleBiomeInfo/ZeroWeight`（grep `worldGenType|singleBiome` 见 `src/gpu/GpuBiome.*`、`GpuSession.cpp:3428-3515`、`MultiFarmPlanner.h:128-132`）。
  - 单群系约束：SlimeFinder 以 `singleBiomeId` 固定 biome；本项目只保留 swamp（女巫小屋群系）选项。
- **WitchFinder 当前状态**：搜索页/桥接/核心无世界类型字段；群系地图与搜索默认群系布局。需要新增状态并让所有路径一致（不可只改 UI）。
- **验收建议（排期后细化）**：
  - UI：Java 下可见世界类型选择；默认/巨大化/单群系（沼泽）；Bedrock 按确认行为；运行中禁用；切类型清结果/地图缓存；终端/设置/重置语义一致。
  - 正确性：SlimeFinder 或 cubiomes `LARGE_BIOMES`/单群系对照；至少小范围 fast/exhaustive/GPU 对拍；已知种子/参考；地图群系抽样；hits 与默认模式在正确条件下不相同/相同都要有证据。
  - 性能：巨大化/单群系不破坏 GPU/CPU 契约（GPU 失败不回退等）；必要时独立基准。
  - 文档/测试：i18n 三语、Help/About/USAGE、static 哨兵、offscreen smoke、QSettings 持久化/重置。
- **已确认（2026-12-27）**：巨大化（Amplified）与群系巨大化（Large Biomes）都要，且是两种不同世界类型；SlimeFinder 的“默认/巨大化合并”
  只适用于它的群系地图，不能用于女巫小屋低 Y 搜索。Amplified 曾未实现（B-001c）；**round 3 已完成**。
- **B-001c（巨大化 Amplified，待做）范围草稿**：
  1. 取得与 26.3/26.4 对应的 amplified noise router 数据（`factor/offset/jaggedness/sloped_cheese/depth` + surface slides；
     注意 1.18–26.x 间可能变动），与当前 default `terrain_table` 对照；
  2. CPU：`density263`（factor/offset/jaggedness/sloped_cheese/depth/slides）→ `height263`/HPos、PSL、baseheight、entrance 全链路；
     gate 群系布局与 default 相同（不用 large 气候）；新增 `WorldGenType::Amplified`；
  3. GPU：density pack / density kernel / strict PSL+gate / finalProbe / baseheight 全用 amplified 表/逻辑；parity 与默认/large 隔离；
  4. UI：世界类型下拉新增「巨大化」，地图（biome 同 default）与搜索按 Amplified；持久化/阻止逻辑/文案/i18n/static/smoke；
  5. 验证：真实 amplified 世界/独立实现（cubiomes 标准版没有 AMPLIFIED；可参考数据包/其它实现或实机 NBT）对拍；fast/exhaustive/GPU 对拍；
     在验证完成前不得宣称支持或输出结果；不要用 default/large 代替。

---

## BUG-001 — 输入框下半部分点击无法进入填写

**用户原话**：「鼠标处于输入框下半部分时，无法点击输入框进入填写模式的问题」

- **状态**：Recorded — 未修。
- **已定位（只读）**：`src/ui/qml/components/Field.qml` 的 `Rectangle`（输入框外框，`inputHeight: Theme.controlHeight` 约 34–36 px）里，`TextInput`（`id: input`）只 `anchors.left/right/verticalCenter`，没有 fill 整个外框，也没有覆盖整框的 `MouseArea`；只有 `HoverHandler`（仅光标形状，不 focus）和一个可能更小的内部文本命中区。鼠标落在 `TextInput` 文本行下方（或左/右 padding、空白处）时不触发 focus，表现为只有上半部分能点进输入。
- **修复方向（未实施）**：给输入框矩形加整框点击 `MouseArea`/`TapHandler`，点击非清除按钮区域统一 `input.forceActiveFocus()`（考虑事件优先级/清除按钮不抢焦点、拖选文本 `selectByMouse` 不被双触发、拖拽选择仍可用）；或让 `TextInput` 纵向 fill + 保留内边距并处理空白处点击。覆盖 `Field` 被用到的所有位置（种子、X/Z、半径、Y、最大结果数、sim 距离、设置/overlay 等），保持 Enter-only 触发、disabled 禁止 focus、清除按钮行为不变。
- **回归**：所有 Field 变体（带 label/unit/clearable/invalid/mono）在 34/36px 下点击中心、下 1/4、左右 padding 均可聚焦并可输入；清除按钮仍只清空并保持/恢复焦点；Tab/Enter 行为不变。可用 offscreen 点击/焦点探针或 Win32 点击手测；记录具体坐标/结果。

---

## BUG-002 — 地图边界与窗口不契合

**用户原话**：「地图边界与窗口不契合的问题」

- **状态**：Recorded — 未修；**需排期时先复现确认具体边界**（用户可提供截图/窗口尺寸）。
- **相关代码（只读）**：`src/ui/qml/components/MapPanel.qml`（`plotX:0`、`plotY:4`、`plotW:width`、`plotH:height-8`、`biomeCanvas`/`canvas` 绘制/裁剪，`clip`、阴影、圆角、`MapCard` 外框）；`src/ui/qml/pages/SearchPage.qml` 地图卡布局/边距/`Layout` 尺寸；`Main.qml` 窗口/最小尺寸 1000×650；`docs/USAGE` 地图卡区域。
- **疑似**：地图 Canvas 的可见/绘制区域与承载卡片边框、圆角、内边距或窗口客户区不一致（`plotY=4`、`plotH=height-8` 预留、`clip` 缺失/多余、背景渐变/边框外溢）；缩放/窗口拖拽后 Canvas 重绘区域/尺寸不同步；需要确认是「地图内容超出边框/被裁」，还是「地图与窗口边缘留缝/被遮挡」。
- **修复方向（未实施）**：统一地图“边框/圆角/阴影/绘制区”的几何来源（单一 rect + `clip:true` 到圆角），按实际客户区/窗口 DPR 校准；在 1280×860、1000×650、最大化/缩放和不同系统缩放 100%/125%/150% 下验证；加 offscreen 截图边界像素哨兵/尺寸断言。
- **验收**：窗口各尺寸/DPI 下地图内容完整贴合框内，无黑边/漏缝/溢出；地图平移缩放/拖拽后仍正确；不影响命中点/搜索框/图例。

---

## BUG-003 — 悬停动画从纯黑渐变，而非背景色渐变（多处）

**用户原话**：「悬停动画总是从纯黑渐变，而不是从背景色渐变的问题（问题处很多）」

- **状态**：Recorded — 未修。
- **已定位（只读）**：大量 hover 用 `color: mouse.containsMouse ? Theme.surfaceHover : "transparent"`（或 `transparent` ↔ 背景色）并配 `Behavior on color { ColorAnimation {...} }`。`transparent` 是 `rgba(0,0,0,0)`；Qt 颜色动画在非预乘通道上从 RGB(0,0,0) 插值到目标浅色，会经过黑/灰的中间色 → 用户看到“从纯黑渐变”。主要文件（仅供参考，需逐个核对）：`Main.qml` 侧栏/按钮、`Field.qml` 清除按钮、`AppComboBox.qml`、`SegmentedControl.qml`、`AppButton.qml`、`AppSwitch.qml`、`AppScrollBar.qml`、`HardwareActivityPanel.qml`、`SearchPage.qml`、`SettingsPage.qml`、`ActivityDock.qml` 等（`grep -R "transparent"` + `ColorAnimation`）。
- **修复方向（未实施）**：从与父背景/目标同 RGB、alpha=0 的颜色开始（如 `Theme.alpha(Theme.surface,0)` / `Theme.alpha(hoverBase,0)`，或 `Theme.alpha(Theme.surfaceHover,0)`），或改用独立 hover overlay 的 `opacity` 动画（只改 alpha）；统一封装 `HoverColor`/`Theme.hover...`，逐处替换 `"transparent"` 起始色；保留按下的 scale/其他动画不变；检查深色主题与透明背景上的效果（不能变成白/灰过渡）。
- **验收**：所有 hover/focus/press 颜色过渡的中间帧不出现黑色/灰色穿越；浅色/深色主题下从当前背景色平滑到目标色；静态哨兵禁止 `Behavior on color` 与 `"transparent"` 直接组合；offscreen 中间帧采样/录屏/慢动作手动抽查；不要误改刻意用透明淡入的 overlay 遮罩（仅背景色 hover）。

---

## BUG-004 — 检查更新动画卡顿（若静止则改动态）

**用户原话**：「检查更新动画卡顿的问题（如果是静止图片，就变为动态的）」

- **状态**：Recorded — 未修。
- **相关代码（只读）**：
  - `src/ui/qml/components/UpdateOverlay.qml`：`checking` 时 `primaryBusy: checking`（按钮的 `refresh` 图标由 `AppButton.qml` 的 `RotationAnimator on rotation` 旋转，700ms∞）；状态面板 `stateIcon()` 在 `checking` 返回 `"refresh"` 的静态 `AppIcon`（`AppIcon` 是否支持旋转未定）——很可能用户看到的是**静止的刷新图标**；`primaryEnabled: !checking` 期间不可重复点。
  - `AppButton.qml:43-64`（`RotationAnimator`）、`AppIcon.qml`（静态 Image/Canvas）及 `UpdateOverlay` 排版；`qml_bridge` 的检查更新状态流（`checking`→结果）与计时器/动画帧率。
- **修复方向（未实施）**：状态面板 checking 图标改为真实动态（旋转/脉冲/扫光，优先 `RotationAnimator`/Canvas，避免每帧 JS 重绘）；按钮 busy 旋转保持平滑（30/60fps 或场景图动画）；如果确认是静止图片就替换为动态；检查更新进行中时长可能很短，不要在结果出现前硬切/闪回；验证 CPU/GPU 占用和帧率，不阻塞网络线程；加 offscreen/帧探针或截图序列验证 checking 不同时刻画面变化（动画有帧差）。
- **验收**：点击检查更新后至少一个可见动画连续平滑（帧率≥稳定阈值，无卡顿/跳回静态）；结果返回瞬间自然过渡；不引入额外资源占用/不拖慢更新请求；`checking` 期间反复点击禁用正确；深色/浅色/英文繁中均正常；记录帧探针或连续截图证据。

---

## 排期规则（摘要）

1. 本表只记录，不因“顺手”修改；排期时由 lead 拆成独立任务/验收并更新状态字段。
2. 实现必须走 `docs/agent-workflow-v2.md`（待批准）；UI 类 bug 尽量用 offscreen 验证，默认不弹窗。
3. 每个完成项更新本表状态为 `Done` 并链接 release notes/回归证据；未做项保持 `Recorded`。
