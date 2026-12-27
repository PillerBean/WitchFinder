# WitchFinder v0.5.15 — 世界类型（群系巨大化 / 单群系沼泽 / 巨大化）+ GPU 搜索；输入框/地图/悬停/更新动画修复

发布日期：2026-12-27
上一版：v0.5.14
下载：`WitchFinder-v0.5.15-win64.zip`（SHA-256 见同目录 `.sha256`；解压整个目录后运行 `WitchFinder.exe`）

本版包含两类内容：**v0.5.15 世界类型功能**（严格基于 Minecraft 26.3 游戏逆向与真机 oracle）与
**上一次 `Unreleased` 中的 4 个 UI 修复**（BUG-001..004）。1.0.0 前仍执行快速自检：未跑全量 72 场景 smoke、
全量 benchmark、帧探针；完整证据见 `docs/BACKLOG.md` 与 `_scratch/flow/20261227-234116/`、`_scratch/java263/oracle_amp/`。

## 1. 世界类型（Java；Bedrock 保持默认/隐藏选择器）

搜索页「世界类型」现在有四选一（默认 / **巨大化** / **群系巨大化** / **单群系 · 沼泽**），并同时作用于群系地图与搜索；
切换会清空旧结果与地图缓存、持久化到 `search/worldType`。

- **群系巨大化 LargeBiomes**（B-001a/b）：cubiomes `LARGE_BIOMES` 等价气候（temperature/vegetation/continentalness/erosion
  使用 `*_large`；offset/ridge 不变）；map + CPU fast/exhaustive + GPU fast。默认种子 r10M 1 hit（-8,525,104, 3,189,856,
  Y=-47）1.29 s；GPU/CPU 对拍一致；真机 large 5/5 hit HPos/BB 精确。
- **单群系 · 沼泽 SingleSwamp**（B-001b）：群系门恒通过；CPU fast 旁路群系门，GPU 对全部 placement candidate 走
  entrance→PSL→baseheight→gate(全1)→HPos；默认种子 r262144 2 hits（15008,-2784,Y=-54；-256720,86384,Y=-41）0.28 s。
  UI 仅允许 GPU fast（GPU 关闭/完全穷举档会显示原因）；全图单群系未压测。
- **巨大化 Amplified**（B-001c，独立于群系巨大化；**只改地形算法**）：群系/气候保持 default；地形 router 严格按 26.3
  反编译 `NoiseRouterData` + 实际数据 `overworld_amplified/*` 实现：
  - 样条 `overworld_amplified/{offset,factor,jaggedness}` → 120 nodes/498 floats/249 children（生成器对 default 表
    bit-exact 自检）；`slideOverworld(true)` top 304→320、bottomTarget 0.4；PSL/upperBound/final density/aquifer/
    baseheight/HPos 全跟随；`depth=overworld_amplified/depth`（amplified offset）→ CPU/GPU RTree gate 使用 amplified
    depth（修复了 GPU gate 误用 default depth 的问题，验证 52 个 flip 点）。
  - CPU fast/exhaustive + GPU fast；CPU exhaustive 为精确档；GPU 对 amplified Y>0 generic 路径有特殊范围上限
    `2,000,000` 区域（默认 r262144 可用；r400000/全图 upfront 拒绝）。
  - 26.3 真机 oracle（真实 `server-26.3.jar`）：amplified terrain **401/401 chunk 逐位全等**；真实 13/13 hits HPos/BB
    全等；CPU 预测最低 15 候选 **15/15 真机 swamp_hut HPos=63**；8/8 gate-fail 负控无 hut；真实 28 hits HPos 63..137。

### 使用必读（Amplified）
- **Amplified 地形整体抬升**：该 seed ±131072 内无 HPos≤-40；默认 Y 上限 -40 时通常 **0 命中是正确结果**。把 Y 上限调到
  ≥63（例如 70/80）才有命中；UI 在选中巨大化时显示提示。真实命中示例：`(-131056, 63, -26624)`（r4096、Ymax=70，
  GPU 8 == CPU fast 8 == CPU exhaustive 8）。
- **GPU Y 上限>0 的精度边界**：既有 GPU generic HPos 代理在海平面 63/64 边界可能 ±1（r262144,Ymax70：GPU 7173 vs
  CPU fast 7183）；CPU fast 在 Ymax80 也可能漏 1。**需要逐格精确请用 CPU 完全穷举档**（exhaustive 与真机 HPos 一致）。
- 单群系沼泽：需开启 GPU；完全穷举档不支持（界面会提示）；默认 r262144 0.28 s/2 hits。
- 地图：巨大化群系布局与 default 相同（Amplified 只改地形）；搜索 gate 用 amplified depth 精确。
- 验证边界：真机 oracle 仅 26.3（26.4 同树只做 CPU 小范围 8==8）；其它 seed/全图 amplified 低 Y 未全图穷举；
  默认/frozen 全量地形 358/401、43 个残差均在 default hit 邻域（carver/aquifer/fluid 表面效应，非公式回归）；
  该残留不影响 16/16 样本与真实 HPos。

## 2. UI 修复（BUG-001..004）

- **BUG-001 输入框点击**：`Field.qml` TextInput 铺满整框（`anchors.fill` + 左右 padding + `activeFocusOnPress`）；点击
  中心/下半/四角/padding 均能聚焦；清除按钮仍在上层；Enter-only、拖选、disabled、invalid 保留。offscreen qmltestrunner
  探针 15 passed。
- **BUG-002 地图边界**：`MapPanel` 单一 plot 几何（Canvas/MouseArea/绘制/命中一致）、根与 `mapCard` clip、圆角
  `Theme.radius`、去掉上下 4px 未绘制带/旧角标；图例固定槽位，异步群系图例加载不再跳高。1280×860、1000×650 截图已核对。
- **BUG-003 悬停从纯黑**：所有 hover `"transparent"` 起始改为 `Theme.alpha(target,0)`（同 RGB alpha0）；全局静态哨兵；
  SearchPage/MapPanel 无 transparent+ColorAnimation。
- **BUG-004 更新检查动画**：`UpdateOverlay` checking 状态加入 `RotationAnimator`（900ms∞，停止复位）+ opacity 脉冲；
  结果出现自动停止。

## 3. 验证摘要（v0.5.15）

- 版本/快速自检：`selfcheck -Level quick` **241 checks**（static **212**、i18n 24/**735**、version/worktree）。
- core：`witchfinder_tests.exe` **ALL TESTS PASSED（3507 checks）**（含 default/large/amplified 真机 HPos/BB 固定值、
  amplified 401/401 heightmap、gate depth flip、config 校验等）。
- worldtype probe：**27/27**（Large r10M 1 hit；Single r262144 2 hits；Amplified r4096 Ymax70 8==8==8，含真机 hit Y63）。
- headless bridge probe：11 scenarios/**125 checks**；benchmark `-Quick` **60/60**；java probe PASS；coverage probe 134。
- offscreen smoke：**10 场景/73 checks PASS**（含 75/76 世界类型地图、77/78 Large/Single 搜索完成、79/80/81 Amplified
  地图/低Y空结果/真实命中；01、60、12）。无可见窗口、无弹窗；未跑全量 72 smoke/全量 benchmark/帧探针。
- 26.3 真机 oracle：amplified 401/401 heightmaps、13/13 real HPos+BB、15/15 lowest candidates、8/8 negatives；large
  5/5 HPos+BB、397/400 heightmaps；default frozen 16/16 samples、13/13 real HPos+gate、358/401 全量（43 残差见上）。
- 打包：`scripts/package.ps1`（构建 + core tests + 版本/依赖/文档/i18n/zip 校验）；zip SHA-256 见 `.sha256`。

## 4. 未做 / 已知限制

- 真机 oracle 仅 26.3；26.4 用同树只验证 CPU 小范围 8==8，未跑 26.4 真机 server；更旧 Java 版本组的 amplified 未逐版本对拍。
- Amplified 低 Y 结论仅该 seed ±131072 + 28 真机 hits；其它 seed/全图未穷举。
- 全图单群系（13.7B）未压测；单群系完全穷举/CPU 不提供（UI 明确提示）。
- GPU generic Y>0 是既有 lossy HPos 代理（±1）/范围限制见上；精确走 CPU exhaustive。
- 未做全量 72 smoke / 全量 benchmark / 帧探针（1.0.0 前快速自检）；版本号未升到 1.0.0。

## 5. 升级说明

- 便携目录整体替换（exe、`WitchFinder\` QML 元数据、`i18n\*.qm`、Qt 运行库、`WitchFinderBedrock.dll`、docs）。
- 旧 `QSettings` 兼容；新键 `search/worldType`（默认 0）；`resetPreferences` 不重置世界类型；旧设置保留。
- 世界种子、搜索范围、Y 区间、语言、主题、GPU 偏好原样保留。

致谢：Minecraft 26.3 反编译/数据用于严格地形还原与真机 oracle；cubiomes（MIT）与 SlimeFinder 参考；
版本说明与完整技术边界见 [docs/BACKLOG.md](BACKLOG.md)、[CHANGELOG.md](../CHANGELOG.md)。
