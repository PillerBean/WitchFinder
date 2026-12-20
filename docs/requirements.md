# 已确认需求（v0.3.2，2026-12-20）

> 本文件记录 WitchFinder **v0.3.2 预览版**的目标、范围、口径与验收状态（v0.3.2 **仅地图交互 / 采样缓存**，其余沿用 v0.3.1）。
> v0.1 / v0.2 / v0.3.0 / v0.3.1 的历史需求与实现摘要见
> [CHANGELOG.md](../CHANGELOG.md)；对应 QA 见 [qa-report.md](qa-report.md) §1–§11 / §12–§22 / **v0.3.0 §23–§38**（历史）与
> **v0.3.1 §39–§53**（基线）；**v0.3.2 §54** 为地图增量（UI 静态 95、定向 env 8 场景 59 checks、i18n 633、core 2479 Lead 复跑；未重跑 probe/benchmark/52）。产品规格以本文件 + 源码 + QA §54 为准；
> 算法 / 几何依据见 [v0.3 研究](research/v0.3-versions-and-bedrock-mechanics.md)、[v0.3.1 研究](research/v0.3.1-precision-and-map-fixes.md)、
> [v0.3.2 地图短注](research/v0.3.2-map-zoom-tiles.md) 与 [ADR 0005–0009](adr/)。

## v0.3.2 增量（仅地图；取代 v0.3.1 §A2 的视图部分）

1. **绝对缩放 + 局部视图**：固定 **0.5–8.0 px/block**（默认 **1.0**），不再 fit 搜索范围 / 不再保证完整范围可见；`+` / `−` / 滚轮 / 聚焦同限，
  到 0.5 / 8 按钮变暗禁用；**平移始终可用**（世界边境 ±29,999,984 内）；窗口 resize 保留比例。`focusHits` 居中选中（否则首个）命中 @1.0；
  `focusCoverage` 居中 AFK 并使约 128 格球壳入镜（`plotH / max(2×outer×1.7, 420)`，限 0.5–8）。
2. **居中**：顶栏「适配」→「居中」→ 选中 / 首个命中（Bedrock 为 AFK）@1.0；无结果时搜索中心 @1.0；按钮 tooltip「重置视角：居中显示命中 / 覆盖；无结果时回到搜索中心」。
3. **世界对齐瓦片 + 有界 LRU**：48 采样格 / tile；cell 大小由 scale 选（`cell*scale ≥ 3.5`：0.5→8、1→4、2→2、4/8→1）；**最多 64 tiles**（约 14.7 万采样格）；
  同 scale 平移不重采样同一世界格、边界稳定；seed / 平台 / 版本变化清空；失败 tile 记录；平移去抖 120 ms、旧图保留至新图就绪；
  `QmlBridge::biomeGrid` 返回 `legendAll`，图例由可见瓦片聚合 top8（框外下方）。
4. **框内无文字**：删除种子条、X/Z 刻度、缩放读数、底部信息条、无命中 pill、`AFK` / `#N` 标签、空态文字（仅中央图标）；保留顶栏（标题 / 版本 / 色点 / 居中）、
  图例（框外）、图标按钮（缩放 / 聚焦 + Tooltip）、搜索框 / 网格 / 原点 / 球壳 / 标记 / 扫描线 / 四角括号。
5. **i18n / 版本 / QA**：新增 2 key（`居中` + 居中 Tooltip）、移除旧地图文字 key（最终 **633** 条）；版本 `0.3.2`
   ；**core 2479 PASS（Lead 复跑一次，4.2 s）**；QA 做静态 **95**、定向 env 预检 **8 场景 59 checks**、i18n 633、zip；**未重跑 probe / benchmark / 全量 52 场景**；13 张同名截图已重拍。
   候选 exe **11:54:06 / 4,803,584 B / SHA-256 `F2692F6C…115C3`**；最终 zip 以 QA §54 与发布附件为准。

## 产品定位

**WitchFinder（低 Y 女巫小屋查找器）** 是面向 Minecraft **Java 版与基岩版**的离线桌面工具。v0.3.2 在 v0.3.1 的
精确档 / 96 格 / 版本 / 范围基础上，**仅重做地图交互与采样**（局部视图 + 居中 + 世界对齐瓦片 / LRU + 框内无文字）：

- Java：1.21 起全部正式版按群系算法分 **7 组**（默认 **26.4**）；**26.3 / 26.2 / 1.21.6–26.1.2 / 1.21.5 自动使用第三方
  LowYSwampHutFinderBase 2.0.3 精确档**（精确 footprint + 含水层 / 雕刻 / 真实群系门；11/11；默认种子 Y −54；**26.3 沿用 btree262 属近似**）；
  **26.4（默认）、1.21.4、1.21–1.21.3 仍为 cubiomes 近似档**（11 点 8/11；默认 Y −55）；仅普通世界；非官方游戏内实测。
- Bedrock：0.14.0–26.71 按群系算法分 **17 组**（默认 **26.60–26.71**）；单种子覆盖搜索（覆盖最多小屋的单 AFK 中心方案）；
  **1.16–1.17.41 / 1.18 / 1.19 组且 D≥6 已精确建模 96 格水平限制**（MCPE-102197；chunk NW 中心 +7 欧氏 ≤96）；`1.20–1.21.44`
  混合组保持现代模型，其中 1.20–1.20.41 子集仍未建模；D=4/5、legacy、现代 26.x 不受 96 影响。
- 搜索范围：中心 X/Z + **正方形半边长半径 R**；Java 输入上限 30,000,000、Bedrock 2,097,152；裁剪到世界边境 ±29,999,984。
- 地图：铺满地图卡内容矩形（世界比例不拉伸；圆仍正圆）；**固定 0.5–8 px/block、默认 1.0 局部视图**；**居中 / 聚焦 / 始终可平移**；世界对齐 48 格瓦片 +
  64-tile LRU（约 14.7 万采样格）；**框内无文字**（图例在框外、顶栏保留、空态仅图标）；y=63 真实群系；叠加搜索框 / 命中 / 覆盖球壳 / 覆盖小屋 / AFK 中心。
- v0.3.2 仍是**预览版**：精确档不是官方 oracle、26.4 仍近似、96 仅部分组已建模；Bedrock 覆盖是几何模型；批量种子列表、Java 农场规划、
  真实生成验证、GPU/OpenCL、
  日志 / 反馈、更多世界类型 / 线程 / 最大结果数 / 范围预设仍为占位 / 规划中；不写「精确 / BDS 实测一致 / 100% 稳定」。

长期优先级：**兼容性 > 正确性 > 可复现性 > 性能 > 功能广度**。长期非目标：CUDA 绑定、首版覆盖全部结构查找、把 GPU 作为核心依赖。

## 已确认的长期工程要求（v0.2 起，v0.3 更新）

- **技术栈**：C++20、CMake ≥ 3.21、Qt 6（QML / Qt Quick + Quick Controls 2 + Quick Layouts + Svg + Network + LinguistTools）；
  Windows 构建链 MSVC + CMake + Qt 6.11.2 `msvc2022_64`（见 [ADR 0002](adr/0002-msvc-qt6-build.md)）。
- **算法独立 / 来源**：Java 近似档使用 cubiomes 的独立等效移植（MIT；`reference/cubiomes` 只读、不构建，见 ADR 0001）；Bedrock 使用
  原样 vendored 的 cubiomes-bedrock（MIT；独立 DLL，见 ADR 0006）；**v0.3.1 Java 精确档使用原样 vendored 的 MIT
  LowYSwampHutFinderBase 2.0.3**（`third_party/lowyswamphut/`；静态库，仅 core，见 ADR 0008）；不把上游作为外部运行时依赖、
  不基于现有同类查找器二次开发（LowYSwampHut 为 MIT 第三方内核，署名 / 许可完整保留）。
- **SlimeFinder 适配**：QML 布局 / 视觉组件 / 图标与**群系调色板**改编自同一作者 SlimeFinder（PN 1.0.0）；不含其搜索 / 史莱姆 /
  缓存 / GPU / 基岩版应用逻辑；Bedrock 世界生成来自独立 MIT 库（非 SlimeFinder 逻辑）。
- **分层隔离**：`QML UI → QmlBridge → SearchJob → core`；`core` / `app` 无 Qt；QML 不直接调用世界生成 / 搜索 / 覆盖求解；
  `QmlBridge` 是唯一 core↔QML 转换点。
- **C++ 为主**：Java cubiomes 端口改 `.cpp` 按 C++20 编译；新增代码全部 C++20；Bedrock 上游 C 原样 vendored 并隔离为
  `WitchFinderBedrock.dll`；v0.3.1 的 LowYSwampHut C 原样 vendored 为静态库 `WitchFinderLowYSwampHut`（只链入 core）；
  `reference/**`、`cubiomes_bedrock_port/**` 与 `third_party/lowyswamphut/**` 标 `linguist-vendored`；GitHub 语言预计 C++ 为主
  （发布后核对；见 ADR 0007）。
- **翻译外部化**：中文源为 key；`i18n/*.ts` 由脚本生成，`lrelease` → 外部 `.qm`（不嵌入 exe）；三语（简中 / 繁中 / 英文）；
  运行时 `QQmlEngine::retranslate()` 整窗切换（ADR 0003）。
- **公开仓库**：`PillerBean/WitchFinder`；原创代码 PN 1.0.0；cubiomes / cubiomes-bedrock / LowYSwampHut MIT；Qt / SlimeFinder 声明；CI 示例
  `scripts/github-actions-ci.yml.example` 未启用（token 缺 `workflow` scope）；已合并到 `main`、打 `v0.3.1` 标签、未上传 GitHub Release 资产。
- **文档 / 决策**：README、USAGE、requirements、architecture、verification、ADR 0001–0008、research、QA 报告、CHANGELOG；
  THIRD_PARTY_NOTICES / licenses 索引；v0.2 / v0.3.0 历史保留。

## v0.3.1 新增 / 修订范围

### A2. 地图 / 缩放的交互修复（v0.3.1 初版；视图 / 缩放 / 文字 / 采样部分已被 v0.3.2 取代，见上）

1. **矩形铺满**：plot 填满地图卡内容矩形（SearchPage 左右 12 px 边距；plotY=4、plotH=height−8）；`aspect=plotW/plotH`；
   `pxPerBlock=plotH/curSpanZ`；`spanX=spanZ×aspect` → 世界比例不拉伸（圆正圆）；`fitSpanZ=max(searchSpanZ, searchSpanX/aspect)`；
   搜索框 / 网格 / 球壳 / 标记 / biomeGrid / 刻度 / 浮层全部矩形化；适配可见完整范围（宽屏 X 多显示上下文）。
2. **缩放**：参考 SlimeFinder `MapPreviewWidget` 的绝对 **0.5–8.0 px/block**；`fitScale=plotH/fitSpanZ`、`minScale=min(0.5,fitScale)`、
   `maxScale=max(8.0,fitScale)`；大范围最远即适配、小范围可到 0.5 px/block；最多放大 8 px/block；滚轮 ×1.25 / 按钮与聚焦 ×1.45 共用限；
   `−` 在最小缩放变暗禁用；读数相对 fit（<1× 比适配更远）；`atFit` 禁拖；平移 / 聚焦受 ±29,999,984 钳制；聚焦不超出 fit。
3. 地图采样网格 48–96 → **48–128**；刻度图内胶囊化、种子条居中、缩放读数右上；D 行去重为「模拟距离 D」+「= N」+ 4..12 对齐刻度；legacy 徽标保留。

### B2. Java 第三方精确档（LowYSwampHutFinderBase 2.0.3）

1. Vendored `third_party/lowyswamphut/`（44 文件；17 `.c` + 24 `.h`/表 + README / LICENSE / VENDORED；上游 `89df28b5…`；MIT，
   Copyright (c) 2026 **M33Galaxy, SunnySlopes**）；`licenses/lowyswamphut-MIT.txt`；`.gitattributes` `-text linguist-vendored`；
   静态 C11 `WitchFinderLowYSwampHut` 只链入 `witchfinder_core`，不进 Bedrock DLL；`/fp:precise /source-charset:utf-8`（非 MSVC `-ffp-contract=off`）。
2. 自动路由：Java `versionId` 0=26.3、1=26.2、2=1.21.6–26.1.2、3=1.21.5 → 精确引擎；26.4（默认）、1.21.4、1.21–1.21.3、全部 Bedrock → 近似 / 既有路径。
   映射：0/1 → `V26_2_26_3` + `biome_tree_262.h`；2/3 → `V1_19_TO_26_1` + `biome_tree_215.h`；**26.3 无独立上游分支，沿用 btree262，属近似**；
   26.4 上游不支持（ice caves / MC-262252）；上游 1.18.2 分支不映射；**精确档仅普通世界（Normal）**。
3. 语义：阶段 1 完整检查（气候门 / 洞穴梯子 / 大陆性 / 含水层 floodedness）+ 阶段 2 精确 footprint 63 列平均高度 + 雕刻层 + 灌水 + 真实 swamp 群系门；
   命中 = `ok && avg_y ≤ threshold` 且原点在有效范围；`SearchHit::approxY` 精确档下为精确 `avg_y`；按 `(Y,x,z)`；取消 / 进度 / 异常 / 配置语义同前。
   不是官方游戏内实测 / 真实 piece 生成；验证 = 上游分层对拍 + 11 参考点（26.2 **11/11**）+ 4 支持组默认命中 `(15008, −54, −2784)`；26.4 fallback −55。
4. UI：`javaExact` / `javaPrecisionHint` / `versionOptions[].exact`；精确 / 近似徽标、提示、低 Y 卡「精确 Y 门槛」等、结果表「精确 Y」「精确」、详情 / 空态 / 地图
   信息胶囊、`/tp`、开始日志「精确档 LowYSwampHut · 精确 Y ≤」；Help / 低 Y 条件 / MoreOptions / Settings 更新；26.3 例外必须显示。
5. 验证 / 性能：core **2479 checks**（+736；原 1743 全保留）；默认范围 best **0.144 s** / median **0.155 s** vs 近似 median **1.574 s**（约 **10×**；QA benchmark 60 checks）；
   1/4/12 线程一致；取消 / 边界 / 回调异常 / 非法配置已测；最终 QA §39–§53。

### C2. Bedrock pre-1.20.50 96 格限制（精确建模）

1. 规则：仅 `1.16–1.17.41`（idx 7）/ `1.18`（8）/ `1.19`（9）整组且 **D≥6**，在 24–128 球壳 + taxicab ≤ D−1 外，额外要求
   `cc=(floorDiv(hx,16)*16+7, floorDiv(hz,16)*16+7)`（hut chunk NW 中心）到 AFK 整数中心欧氏距离 ≤96（含端点）；D=4/5、legacy、现代 26.x 不受影响；
   `1.20–1.21.44` 混合组保持现代模型，**1.20–1.20.41 子集仍未建模**；不拆组。
2. 求解器：96 进入 cover predicate / 单小屋扫描 / 精确列扫描域（环 ∪ 96 圆盘）/ 候选（96 环、交点、方边、taxicab 吸附）/ 聚类与 upper-bound cell **208**
   （origin 对最大轴距 207）/ covered 重算 / tie；`exactScanWorkBudget=128,000,000`；大簇启发式未证明最优。
3. Hint：idx 7–9 D≥6「chunk 中心(+7) 距玩家 ≤96 格限制已建模」；idx 10 D≥6「1.20.50 前 D≥6 的 96 格限制未建模」；1.16 组「1.16.100 前为近似」；legacy 忽略 D。
4. 验证：probe **134 checks**（72 + 62）；19 定向 96 case；随机 pre12050 **615** cases + chunk-edge **120** cases 对独立穷举 **0 mismatch**；
   单调性 120 / 0 violations / 9 strictly reduced；默认 26.60 / D=4 不变；受影响组覆盖可能下降。

### D2. 版本 / 测试 / 文档

- 版本 **0.3.1**（CMake / `kAppVersion` / `package.ps1` / tests）；`WitchFinder-v0.3.1-win64.zip`；13 张截图（11 同名重拍 + `screenshot-java-exact.png` +
  `screenshot-bedrock-96.png`）；i18n **642 条** × 3（597 + 45 新增；以最终 `.ts` / QA §39–§53 为准）。
- core **2479 checks PASS（4.24 s）**、probe **134 checks PASS（5.73 s）**、CTest **2/2（4.19 + 5.73 = 9.93 s）**；UI 静态 **73**、UI smoke **52/52 场景 / 368 checks**；benchmark **60 checks（14.9 s）**；i18n **642 条**（重打包后 25/25）；最终 zip 见 QA §39–§53。
- 新增 ADR 0008、research v0.3.1、THIRD_PARTY_NOTICES / licenses 更新；ADR 0005/0006/0007 补 v0.3.1 修订；README / USAGE / architecture / verification 同步。
- 已知 / 后置：26.4 / 1.21.4 / 1.21–1.21.3 精确化（等上游或自研）；26.3 独立树；混合组 1.20–1.20.41 子集 96；BDS / 官方 oracle；D=5；
  大簇最优性；恢复默认文案 / 取消 totalHuts / 无 CUA 等既有项。

## v0.3.0 已确认范围（历史基线；v0.3.1 修订见上）

> 以下为 v0.3.0 时点需求原文（保留作历史基线）。其中「Java 全部为估算」「地图 48–96 / 方形 / 最小跨度 256」「96 格未建模」「i18n 597」
> 「exact 预算 64M」「26.3 未分精确 / 近似」等已被上文 **v0.3.1 新增 / 修订范围**取代；当前规格以 v0.3.1 部分与原文中的未变项为准。

## v0.3 已确认范围

### A. 版本（2026-12-17 复核）

1. **Java 1.21+ 正式版** → 7 组（新→旧）：`26.4`（**默认**；26.4 于 2026-12-08 发布，+ice caves / btree264 / MC-262252）、`26.3`、
   `26.2`、`1.21.6–26.1.2`、`1.21.5`、`1.21.4`、`1.21–1.21.3`。26.4.1 未正式发布（仅 RC），不列入；1.20.6 及更早不支持。
2. **Bedrock 0.14.0–26.71** → 17 组：`26.60–26.71`（默认；最新 26.71，2026-12-15）、`26.40–26.52`、`26.30–26.35`、`26.20–26.23`、
   `1.21.60–26.13`、`1.21.50–1.21.51`、`1.20–1.21.44`、`1.19`、`1.18`、`1.16–1.17.41`、`1.14`、`1.7–1.13`、`1.4–1.6`、`1.2`、`1.1`、
   `1.0`、`0.14–0.16`（`approximate`：1.0 proxy）。**26.66 不存在**；无 1.3 / 1.15。
3. 版本组 = 群系 / 噪声算法等价类；默认版本：Java `26.4`（id 6）、Bedrock `26.60–26.71`（id 100）；平台切换时版本列表与默认值切换；
   版本切换清空会话；`0.14–0.16` 标「近似」；`version_registry.*` 为唯一来源。
4. 版本状态时间敏感：README / UI 写明 2026-12-17 时点；26.4 / 26.71 刚发布；后续以 Mojang manifest / Wiki 复核。

### B. 搜索范围

1. `centerX` / `centerZ`（int64）+ `radius`（半边长，int64，格）；有效范围 `|x−cx| ≤ R && |z−cz| ≤ R`，**含边界**，裁剪到
   `±29,999,984`；候选结构原点必须落在有效方块范围内才查询群系 / 地形。
2. 输入上限：Java **30,000,000**、Bedrock **2,097,152**；半径 ≥ 0；中心必须在 ±29,999,984 内；非整数 / 负半径 / 超上限 / 中心越界 /
   空范围拒绝开始并提示错误。
3. **默认**：中心 (0,0)、R=262,144 → 方块 [−262,144, 262,144]（边长 524,289）、区域 −512…512、**1,050,625 个区域**。
   区域由 `floorDiv(coord,512)` 推导；区域数含部分重叠区域。记录：Java 上限 30M → 13,733,027,344 区域；Bedrock 上限 → 67,125,249 区域；
   Java 上限 + 角落 → 3,433,374,025 区域。
4. 范围 UI：可编辑中心 / 半径、上限 / 恢复默认（0/0/262,144）、实时摘要 / 方块范围 / 区域范围 / 区域数、越界自动裁剪提示、
   按平台记住半径；修改中心 / 半径 / 平台 / 版本 / D 清空当前结果；运行中禁用。
5. 超上限半径：显示半径超上限错误、范围卡「搜索范围参数无效」、开始按钮禁用；实拍核对无「已自动裁剪」并存（空种子空态下曾先显示裁剪提示，
   属空种子优先；QA §35.2 / smoke-41）。

### C. Java 低 Y 搜索（真实可用）

1. 7 组均可选；结构位置 salt 14357620 / spacing 32 / separation 24；群系门仅 `swamp`（Java 1.18+ gate；1.21–26.4 未变）；
   朝向 / footprint（7×9 / 9×7，63 列）；估算 Y = 63 列地形噪声地表高度平均、`sum/63` 向零取整；仅 ≤ **−40**；按 `(估算Y,X,Z)` 升序；
   「距中心」= 到搜索中心水平距离。
2. **v0.3 只优化路径不改精度**：仅采样 footprint 覆盖的 4×4 噪声单元；`earlyStopAbove` 早退（命中精确；非命中用 −64 下界剪枝）；
   测试早退 0 mismatch；11 点 / 已知命中 / 33-hit patch / 线程一致性与 v0.2 相同。
3. 11 个公开参考点（26.4 复测；与 26.3 旧参考一致）：exact **8/11**、within1 **10/11**、within10 **11/11**、#11 **−9**；
   已知种子 `(15008, −55, −2784)`；`123456789` 0 命中；其他 Java 组沿用同一估算方法、精度可能不同、请进游戏确认。
4. 无官方 26.4 oracle / 真实生成对拍；不含 carver / 含水层 / 真实结构；不保证候选生成；不保证找到全部。

### D. Bedrock 覆盖搜索（真实可用）

1. 17 组均可选；结构位置来自 cubiomes-bedrock `getStructurePos`（**chunk 中心 +8**；salt 14357617、region 32 chunk、chunkRange 24；
   跨版本位置不变）；群系门仅 `swamp` / `swamp_hills`（**排除 mangrove_swamp**）；门采样随代际（≤1.14 / 1.15–1.17.41 / ≥1.18）；
   `≥1.18` 用 1:4 y=79（≈ block 316）三维群系（与地图 y=63 不同）；候选原点须在有效方块范围内；`totalHuts` = 通过门的原点数。
2. 刷怪球壳（水平投影，忽略 Y）：内 **24**；legacy（**仅 1.14 及更早**，含 0.14–0.16）24–54、忽略 D（近似）；
   **1.16–1.17.41 起**现代 D 模型：D=4 → 24–44；D=5–12 → 24–128 且 chunk taxicab ≤ D−1（`floorDiv(coord,16)`）；D 默认 **4**、范围 4–12。
3. 边界含入（`24² ≤ d² ≤ Rout²`，整数）；候选 AFK 中心为有效范围整数 block；每原点只计一次；只输出**一个方案**：
   `count`、`centerX/Z`、`huts`（按 `(x,z)` 升序；界面显示距 AFK）、`totalHuts`、`inner/outerRadius`、`simDistance`、`chunkTaxicabLimit`、
   `legacySpawn`、`versionLabel`；`valid = count > 0`；无方案时 `valid=false`。
4. 并列规则：覆盖数最大、并列保留确定性遍历首见者（簇大小降序 → `firstHut (x,z)` 升序；簇内精确扫描 x 升序再 z 升序；输入顺序无关）。
   小 / 中簇精确列扫描（`exactScanWorkBudget = 64,000,000`）；大簇确定性启发式 + 局部细化；**不保证大簇全局最优**；
   取消丢弃部分覆盖（`totalHuts` 取消结果不保留）。
5. 已知近似 / 未建模：legacy 24–54 粗近似（1.16.x 早期真实半径不同；1.16.100.57 起才现代）；1.16–1.17.41 组含 1.16.100 前近似 +
   旧群系门；pre-1.20.50 96 格水平限制未建模；D=5 口径冲突；0.14–0.16 / 26.60–26.65 / 26.40 / 1.7–1.13 等组内近似；
   +8 vs NW 角；±1 格整数化；忽略 Y / 洞穴 / 地表名额 / 亮度 / 真实刷怪 / 农场产出；无 BDS oracle / 游戏内 AFK 实测。
6. Bedrock UI：隐藏 Java 低 Y / 农场规划；显示「球壳覆盖」、D 滑块（默认 4，4–12，球壳 hint 含 1.16 / 1.20.50 前近似注记）、
   「规则」；结果卡覆盖数 / totalHuts / AFK 中心 + 复制 `/tp` / 球壳参数 / 覆盖小屋表（X/Z、距 AFK、`/tp`）/ 选中详情；
   `/tp x ~ z`；地图 AFK / 球壳 / 覆盖小屋、「聚焦覆盖方案」；无覆盖 / 无小屋空态；取消不生成方案。

### E. 真实群系上色地图

1. 按当前 seed / platform / version / 可视范围，以 **y=63** 水平切片采样真实群系（`sampleBiomeGrid`，48–96 × 48–96 网格）；
   `biomeAt` 用 1:4 群系单元；颜色 / 名称来自 `biome_palette`（SlimeFinder 调色板 + 新群系覆盖）；图例按格数降序取前 8；
   去抖 + 签名缓存；可视变化重新采样。
2. 叠加：搜索框 / 区域网格 / 命中点（Java）/ 覆盖球壳 / 覆盖小屋 / AFK 中心（Bedrock）/ 选中高亮 / 坐标刻度；缩放 / 平移 / 适配 /
   聚焦命中 / 聚焦覆盖方案；地图点击只选中不复制。
3. 回退：无种子 / 无有效范围 / 群系不可用 → 紫色底图（不影响搜索逻辑）。近似：0.14–0.16 用 1.0 proxy；26.60–26.65 / 26.40 等组内差异；
   **y=63 地图与 Bedrock 1.18+ gate（y≈316）可不同**；地图不是生成 / 门保证。

### F. UI / i18n / 持久化 / 其它

1. 版本下拉、范围卡、Bedrock D 滑块、覆盖结果、地图图例、帮助 / 关于 / 条件与规则 / 更多选项 / 设置页更新；保留紫色主题、浅色默认 +
   深色、活动栏、终端 9 命令、检查更新、GPU 预览、AMD 规避、B8 修复。
2. i18n：**597 条**源文案 × 3（简中 / 繁中 / en）；中文源 key；外部 `.qm`；运行时 `retranslate` 整窗切换；`en` 无 CJK；占位符 /
   `.arg()` 一致；不嵌入 exe。
3. QSettings：`ui/theme`、`ui/language`、`preview/gpuEnabled`、`search/platform`、`search/centerX/Z`、`search/radiusJava/Bedrock`、
   `search/bedrockSimDistance`、`ui/versionJava/Bedrock`；不保存结果 / 历史 / 日志 / 窗口几何；修复损坏 / 越界保存值。
4. **恢复默认设置实际行为**：浅色 + GPU 预览关 + 系统语言 + 平台 Java + 默认版本 + 模式 0 + 中心 0/0 + 半径 262,144 + D=4，
   并清空当前会话；运行中不可用。设置页「不影响当前搜索结果」文案滞后——已知项。
5. 占位（不产生结果 / 不伪造数据）：种子列表批量筛选（本地计数 / 预览；导入 / 导出 / 开始筛选不可用）；Java 农场规划；
   真实生成验证 / 验证候选（仅 Java）；更多世界类型 / 线程 / 最大结果数 / 范围预设 / 耗时预测；反馈 / 日志；GPU/OpenCL。
6. 检查更新：仅 GitHub Releases、仅用户点击；无 Release → `noRelease`；不自动下载 / 安装；无显式超时（仅实测 404）。
7. 构建 / 测试：CMake 目标 `witchfinder_cubiomes_port`（C++20）、`WitchFinderBedrock`（C11 共享库）、`witchfinder_core`、`witchfinder_app`、
   `witchfinder_tests`、`witchfinder_coverage_probe`、`WitchFinderApp`；`cd build && ctest` **2/2**；`tests/test_ui_static.ps1` 51 checks；
   `test_ui_smoke.ps1` 42 场景；`benchmark.ps1` 45 checks；`test_i18n.ps1` 597 条；`scripts/package.ps1` 复制 Bedrock DLL / QML 元数据 / qm / 许可。
8. 许可 / 来源：原创代码 PN 1.0.0；cubiomes MIT（Java）；cubiomes-bedrock MIT（DLL；`VENDORED.md` / `TEST_VECTORS.md`）；
   SlimeFinder UI / 调色板（PN；同作者）；Qt（LGPLv3/GPLv3/商业）；`THIRD_PARTY_NOTICES.md`、`licenses/README.md` 更新。
9. 文档：README / USAGE / requirements / architecture / verification / CHANGELOG；ADR 0001–0004 历史状态 + 新增 0005–0007；
   `docs/research/` 保留研究记录、`v0.3-contract-draft.md` 标为过期内部草稿；QA 第三部分 §23–§38。

## v0.3.1 实现 / 验收状态（2026-12-17 晚）

- **已落地**：地图矩形铺满 / fit 感知 0.5–8 px/block 缩放 / 减号禁用 / 缩放读数 / 48–128 网格；模拟距离 D 行与刻度对齐；Java LowYSwampHut 2.0.3 精确档
  （4 组自动、26.3 btree262 近似、26.4 默认仍近似、UI 徽标 / 提示 / 精确 Y 条件化、Help / LOWY / More / Settings）；Bedrock 96 格限制精确建模
  （3 组 D≥6；混合组 1.20–1.20.41 子集未建模；求解器 / hint / 限制更新）；i18n 642 条；13 张截图已写入 docs/images；ADR 0008 / research / notices / licenses 更新。
- **测试 / 性能（当前实测，最终 QA §39–§53 为准）**：`witchfinder_tests` **2479 checks**（+736；原 1743 全保留）；CTest 2/2；probe **134 checks**（72+62）；
  Java 精确档 11/11；4 支持组默认 Y −54；26.4 fallback Y −55；默认范围 best **0.144 s** / median **0.155 s** vs 近似 **1.574 s**（约 **10×**；QA benchmark 60 checks）；
  96：615+120 对拍 0 mismatch、单调性 0 violation / 9 strictly reduced；默认 26.60 / D=4 不变。
- **i18n / UI**：**642 条** × 3（597 → 642，净 +45；`en` "Exact Y" / `zh_TW` "精確 Y"）；UI 静态 **73 checks**；UI env smoke **52/52 场景 / 368 checks 全 PASS（344.1 s）**；i18n **25/25**（重打包后；重打包前 24/25 仅旧 dist `.qm`）；
  benchmark **60 checks（14.9 s）**；最终 zip / hash 见 QA §39–§53；QA 结论：无阻断缺陷、**建议发布 v0.3.1**。最终候选 exe 20:58:17（4,891,136 B；
  SHA-256 `5202768B…40B9`）；已合并 `main`、打 `v0.3.1` 标签、未上传 Release 资产。
- **构建 / 分支**：`fix/v0.3.1-map-controls` → 已合并 `main`、打 `v0.3.1` 标签（Lead 执行）；未上传 Release 资产；zip hash / 大小仅进 QA §39–§53 / 发布附件。
- **未验证 / 待办**：26.4 / 1.21.4 / 1.21–1.21.3 精确化（等上游或自研）；26.3 独立树；混合组 1.20–1.20.41 子集 96；BDS / 官方 oracle；D=5；
  大簇全局最优性；CUA 真实输入级回归；母语审校；4K / 高 DPI / 干净 VM / 代码签名；公开 Release 后核对 GitHub 语言统计（预期 C++ 为主）。

## 历史：v0.3.0 实现 / 验收状态（2026-12-17 晚）

- 已落地：版本表与 UI 下拉（7 Java + 17 Bedrock）、范围卡与校验 / 裁剪、Bedrock 结构 / 门 / 球壳 / 覆盖求解、真实群系地图 + 图例、
  Java 早退优化、Bedrock DLL、i18n 597、QSettings 扩展、帮助 / 关于 / 规则 / 更多选项 / 设置更新、测试 / 基准 / QA 资产、文档 / ADR。
- **QA 结果**（`docs/qa-report.md` 第三部分 §23–§38；v0.1/v0.2 历史保留）：
- 核心 `witchfinder_tests` **1743 checks**、exit 0；CTest **2/2**（core 1.52 s + coverage probe 2.87 s / 72 checks，总 4.40 s）；
  - Java 26.4 11 点与 v0.2 一致（exact 8/11、within1 10/11、within10 11/11、#11 −9）；已知种子 `(15008, −55, −2784)`；早退 0 mismatch；
  - 版本 / 范围 / Bedrock 向量 / 覆盖边界 / tie-break / 取消等见 §25–§29；benchmark **45 checks**、Java 默认中位 **1.499 s**（v0.2 4.834 s，
    约 3.2×）、Bedrock D4 0.657 s / D8 0.686 s（§30）；
  - i18n 597×3：`test_i18n.ps1` **25/25 checks 全 PASS**（dist `.qm` 与新鲜编译字节一致）；UI 静态 **51 checks**；UI env smoke（42 场景）：**298 checks 全 PASS、42/42 场景 exit 0**（stderr 空、截图有效且两两不同；最终 build）；打包：QA 独立解压最终 zip（1,438 文件）→ 12 场景 / **87 checks 全 PASS**、README / CHANGELOG / USAGE / 许可 / 11 图一致（zip 大小 / SHA-256 见 QA §34 与发布附件）；
  - QA 结论：覆盖范围内未发现应用逻辑级阻断缺陷，**建议发布 v0.3.0**；残余风险见 QA §35–§36 与 README / verification 限制。
- **构建 / 分支**：已合并到 `main`、打 `v0.3.0` 标签、未上传 GitHub Release 资产；最终 zip hash / 大小 / 文件数以 QA §34 与发布附件为准（README / CHANGELOG 不硬编码）。
- 未验证 / 待办：BDS oracle / 真实 AFK；大簇全局最优性；pre-1.20.50 96 格；D=5；1.16 细分 era；26.4.1 / 27.0 版本表跟踪；
  CUA 真实输入级回归；母语审校；4K / 高 DPI / 干净 VM / 代码签名；公开 Release 后再核对 GitHub 语言统计（预期 C++ 为主）。

## 后续里程碑（不在 v0.3.1 开工）

- **Java 精确化**：26.4（默认；ice caves / MC-262252）、1.21.4、1.21–1.21.3 等上游或自研精确引擎；26.3 独立参数树（当前沿用 btree262）；
  1.18.2 / 1.19.2 carver 配置；官方 oracle / 真实生成对拍；更多世界类型（Large Biomes / Single Biome）。
- **Bedrock 准确性**：BDS oracle 对拍（结构 / 群系门 / 实际生成 / 覆盖）；混合组 `1.20–1.21.44` 拆出 / 建模 1.20–1.20.41 子集（96 格）；
  1.16 era 细分；D=5 实测；大簇更优 / 可证明求解；Y / 洞穴 / 地表名额 / 农场效率；真实 AFK 实测。
- **接入占位**：批量种子与导入导出、Java 农场评分 / 覆盖率 / AFK 安全点、真实生成验证、日志 / 反馈、范围预设 / 线程 / 最大结果数。
- **工程**：覆盖求解优化（96 域 / cell 208 / 128M 预算）、GPU/OpenCL 评估（准确性里程碑后）、真实鼠标键盘自动化回归、i18n 母语审校、
  恢复默认文案 / 取消 totalHuts / 版本元数据 / 更新超时 / 终端提示小项、CI 启用（workflow scope）、26.4.1 / 27.0 与 Bedrock enum 跟踪。
