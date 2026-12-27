# WitchFinder 待办（Backlog）

> 记录日期：2026-12-27（用户口述待办，**现在不实现**；未经排期批准不要动代码）。
> 规则：本表是待办的唯一来源；新待办先记录 ID/范围/验收，再进入 `docs/agent-workflow-v2.md` 的排期流程。
> 当前已发布基线：v0.5.14（`81aadda`）。状态：`Recorded`（已记录，未排期）/ `Scheduled` / `Doing` / `Done`。
> 参考项目：`D:\DeepSeek harness\史莱姆区块查找器\SlimeFinder`（只读参考，不修改）。

| ID | 类型 | 状态 | 一句话 |
|---|---|---|---|
| **B-001a** | Feature | **Done** (2026-12-27) | 世界类型选择 UI/状态/持久化 + 群系地图（默认 / 群系巨大化 / 单群系·沼泽）；搜索非默认类型明确阻止 |
| **B-001b** | Feature | Recorded | 世界类型搜索门：LargeBiomes / 单群系沼泽的 CPU/GPU fast/exhaustive 与候选爆炸 |
| **BUG-001** | Bug | **Done** (2026-12-27) | 鼠标在输入框下半部分时无法点击进入填写模式 |
| **BUG-002** | Bug | **Done** (2026-12-27) | 地图边界与窗口不契合 |
| **BUG-003** | Bug | **Done** (2026-12-27) | 悬停动画总是从纯黑渐变，而不是从背景色渐变（问题处很多） |
| **BUG-004** | Bug | **Done** (2026-12-27) | 检查更新动画卡顿（若是静止图片则改为动态） |

## 2026-12-27 round 完成情况（只提交代码；未打包/未发布/未 bump 版本）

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

---

## B-001 — 世界类型选择（群系巨大化；单群系只支持沼泽）

**用户原话**：「世界类型选择支持（群系巨大化，单群系只支持沼泽群系）（参考SlimeFinder实现方式）」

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
- **排期前需确认**：默认/巨大化是否要像 SlimeFinder 一样合并成“默认/巨大化”一项（女巫小屋是否区分 Amplified？用户只点名「群系巨大化」）；是否只 Java；旧版本（<1.3 / <1.13）禁用或隐藏；巨大化对低 Y 女巫小屋放置的实际影响与测试基准。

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
