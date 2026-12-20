# ADR 0005: 多版本组、可调中心 / 半径与真实群系上色地图（v0.3）

- 日期：2026-12-17
- 状态：已接受（v0.3.0 预览版）
- 相关：[ADR 0001](0001-cubiomes-algorithm-port.md)（cubiomes 独立移植）、[ADR 0004](0004-qml-purple-ui-and-placeholders.md)
  （紫色 QML 界面 / 占位策略）、[ADR 0006](0006-bedrock-coverage-and-dll-isolation.md)（Bedrock 版本组 / 覆盖）、
  [ADR 0007](0007-cpp-primary-and-port-language.md)（C++ 为主）

## 背景

v0.2 只支持 **Java 26.3**、固定区域 **−512…511**（1,048,576 个区域，约 ±262,144 格），地图只画搜索框与命中点。
用户随后要求：

1. Java 覆盖 1.21 起（女巫红石 buff 后）的**所有正式版**并按群系算法分组；同时支持 Bedrock 的版本（见 ADR 0006）；
2. 搜索范围可调：**中心 X/Z + 正方形半边长半径 R**，并处理世界边境；
3. 地图按**真实群系上色**（各平台 / 版本），加图例；
4. **不能以「上限大」为借口放弃性能**；可长时间运行、进度、取消；
5. 主语言尽量以 **C++ 为主**（见 ADR 0007）。

2026-12-17 的版本事实复核（Mojang manifest + Minecraft Wiki 版本史，详见
`docs/research/v0.3-versions-and-bedrock-mechanics.md`）纠正了过期信息：**Java 最新正式版是 26.4（2026-12-08）**，不是 26.3；
26.4.1 当时仅 RC/snapshot；Bedrock 最新是 **26.71**（2026-12-15），**26.66 不存在**；旧标签（1.16–1.17.30、1.21.60–26.10、
1.21.50、26.40–26.50、1.20–1.21、1.2–1.3、1.14–1.15）也被修正。同时 v0.2 的 Java `estimateFrameY` 为读 63 列而生成 4 个完整
chunk（1,024 列），有明确的性能冗余。

## 决定

1. **版本组 = 群系 / 噪声算法等价类**（不是每个 hotfix 一组）。Java 1.21+ 的 18 个正式版归为 **7 组**：
   `26.4`（默认）、`26.3`、`26.2`、`1.21.6–26.1.2`、`1.21.5`、`1.21.4`、`1.21–1.21.3`。
   依据：cubiomes 的群系树 / gate 换挡点（btree20 / btree21wd / btree215 / btree262 / btree263 / btree264）与各组的群系变化
   （1.21.4 pale garden；1.21.5 分布；26.2 sulfur caves；26.3 dappled forest；26.4 ice caves + MC-262252）。
   1.21.6–26.1.2 与 1.21.5 同树（1.21.9 仅有要塞的 cherry 门变化，不影响群系），故合并。26.4.1 不加入（未正式发布）；1.20.6 及更早不支持。
   Bedrock 的 17 组、默认 `26.60–26.71` 与分界见 ADR 0006。**版本表以 `src/core/worldgen/version_registry.*` 为唯一来源**，
   UI 只消费 `versionOptions`（新→旧；`approximate` 标记 0.14–0.16）。默认 Java id 6 = `26.4`、Bedrock id 100 = `26.60–26.71`。
2. **范围模型**：`SearchConfig` 改为 `centerX` / `centerZ`（int64）+ `radius`（半边长，int64，格），另加 `platform` / `versionId` /
   `bedrockSimDistance`。有效范围 `[max(cx−R, −B), min(cx+R, B)] × [max(cz−R, −B), min(cz+R, B)]`，**含边界**；
   `B = 29,999,984`（世界边境）。输入上限：Java **30,000,000**、Bedrock **2,097,152**；半径可为 0；中心必须在 ±29,999,984 内。
   **默认中心 (0,0)、R=262,144** → 方块 [−262,144, 262,144]（边长 524,289）、区域 X/Z −512…512、**1,050,625 个区域**。
   区域范围由 `floorDiv(coord, 512)` 推导；区域数按覆盖到的区域计（含部分重叠）。候选结构原点只有落在有效方块范围内才查询群系 / 地形；
   越界原点只计 `processed`。输入非整数 / 负半径 / 超上限 / 中心越界 / 空范围均拒绝开始并给出错误。
3. **默认范围为何包含 +512**：范围是「中心 ± R」的闭区间，边界含入（`|x−cx| ≤ R && |z−cz| ≤ R`）；R=262,144 时跨到方块
   ±262,144，而 `floorDiv(262144, 512) = 512` → 区域 512 也被枚举。这使默认区域数从 1,048,576 变为 1,050,625；这是有意的含端语义，
   不是为了凑数；测试锁定边界含入（R=100 含、R=99 不含）与默认区域数。
4. **地图按真实群系上色**：`sampleBiomeGrid(settings, x0,z0,x1,z1,cols,rows)` 在给定可视矩形内按 **y=63 水平切片**中心采样
   `biomeAt(x,63,z)`（1:4 群系单元），返回 ARGB 颜色 + 图例（按出现格数降序，最多 8 种；颜色 / 英文 canonical 名）。
   `QmlBridge::biomeGrid` 同步返回；MapPanel 在可视范围变化后**去抖 + 按签名缓存**（seed/platform/version/范围/网格），网格 48–96。
   调色板来自同作者 SlimeFinder（`biome_palette.cpp`，含新群系覆盖）；不在运行时调用 SlimeFinder。无种子 / 群系不可用时保留紫色底图。
   地图保留搜索框 / 区域网格 / 命中点 / 覆盖球壳 / 覆盖小屋 / AFK 中心 / 缩放平移 / 适配 / 聚焦。**地图是近似**：0.14–0.16 用 1.0 proxy；
   26.60–26.65 的 ice caves、26.40 的 dappled forest 为组内近似；**y=63 切片与 Bedrock 1.18+ 群系门（≈block y=316）可不同**（ADR 0006）。
5. **Java 热路径优化**：`estimateFrameY` 只采样 footprint 覆盖的 4×4 噪声单元（`sampleNoiseColumn` + 相同的 `generateColumn` 插值），
   不再生成 4 个完整 16×16 chunk；新增 `earlyStopAbove`：因列高下界为 `kWorldMinY = −64`，若剩余列取最小也仍使平均 > 阈值，即可
   提前返回 `earlyStopAbove+1`（非命中）。**命中始终精确计算**；测试锁定早退与精确一致（命中 early==exact；非命中返回 −39，> −40；
   宽窗口 6 组 0 mismatch）。11 点、已知种子、33 命中 patch、线程一致性与 v0.2 相同——**无精度声明**。
6. **界面 / 持久化**：搜索设置卡增加版本下拉（随平台自动切换）；「搜索范围」卡改为可编辑（中心 X/Z、半径 R、上限 / 恢复默认、
   实时摘要 / 方块范围 / 区域范围；越界裁剪提示；错误条）；`QSettings` 增存 `search/platform`、`search/centerX/Z`、
   `search/radiusJava/Bedrock`、`search/bedrockSimDistance`、`ui/versionJava/Bedrock`；启动修复损坏 / 越界保存值。
   修改中心 / 半径 / 平台 / 版本 / D 清空当前会话（结果属于旧配置）。默认版本为各平台最新组；旧默认 26.3 / 固定区域被移除。
7. **测试 / 文档**：`test_core` 覆盖 7 组默认 / 映射、26.4 的 11 点与已知命中、早退、范围边界 / 裁剪 / 区域数与数个大范围例子、
   注册表 `versionOptions` / 默认 / `makeWorldGen` 平台校验；QA benchmark 45 checks；文档以 2026-12-17 版本事实为准、
   研究依据保留于 `docs/research/v0.3-versions-and-bedrock-mechanics.md`。

## 备选方案与取舍

- **保持 Java 26.3 + 固定范围**：不满足「1.21+ 全部正式版 / 可调范围 / 真实群系地图」的要求，放弃。
- **每个正式版一行**：18 个 Java + 60+ Bedrock 行，UI 难用且大多数组算法相同；按群系算法合并，保留官方范围 label。
- **默认 R 取 262,143，保持 1,048,576 区域**：会人为避开含端边界，反而让「中心 ± R」语义不直观；采用 R=262,144 的含端语义，
  文档明确区域数 1,050,625。
- **地图直接嵌真实截图 / 瓦片**：体积与版本一致性差；改为同步 y=63 群系网格（48–96）去抖缓存，足够表达分布与图例。
- **Java 优化只改线程 / 调度**：无效果；改为只算 footprint 列 + 早退，收益约 3.2× 且与旧结果逐位一致。
- **把 26.4 并入 26.3**：26.4 有 `ice_caves`、`btree264` 与 climate 距离修复，必须独立组。

## 后果

- 优点：Java 覆盖 1.21–26.4 全部正式版；范围语义统一、可调且安全裁剪；默认区域数明确；地图真正显示群系且可解释；
  Java 默认搜索中位从 4.834 s（v0.2）降到 1.499 s（约 3.2×），no-hit 中位 1.550 s；精度声明不变；现有测试 / 11 点全部保持。
- 代价 / 限制：大半径可能是极大搜索（Java 上限 30M → 13,733,027,344 区域；Bedrock 上限 → 67,125,249 区域），耗时 / 内存需用户评估；
  地图仅 y=63 近似、组内版本可能不同（0.14–0.16 / ice caves / dappled forest 等）；版本状态时间敏感（26.4 / 26.71 刚发布，
  须按发布时 manifest 复核）；超上限半径实拍正确阻止（smoke-41 无并存告警；空种子空态先显示裁剪提示）；`恢复默认设置` 文案滞后于实际清空行为（见 README 限制）。
- 后续：范围预设档位、更多世界类型 / 精确地图、官方 26.4 / 各组的 oracle 与真实生成对拍、Bedrock BDS 对拍（ADR 0006）。

## v0.3.1 修订（2026-12-17 晚，地图交互与 Java 精度档）

- **地图矩形化**：用户实机反馈地图只在卡片中央画方形。`MapPanel` 改为 plot 填满地图卡内容矩形（SearchPage 左右 12px 边距；plotY=4、plotH=height−8）；
  `aspect = plotW/plotH`；`pxPerBlock = plotH / curSpanZ`；`spanX = spanZ × aspect`；适配 `fitSpanZ = max(searchSpanZ, searchSpanX/aspect)`。
  世界几何按统一 `pxPerBlock` 映射（圆仍正圆、不拉伸）；搜索框 / 网格 / 球壳 / 标记 / biomeGrid / 刻度 / 浮层全部矩形化；适配可见完整搜索范围
  （宽屏 X 多显示上下文）。地图采样网格 48–96 → **48–128**（约 3 px 一格；后端上限 256 不变）。
- **缩放**：参考同作者 SlimeFinder `MapPreviewWidget` 的绝对 px/block 限 0.5–8.0；`fitScale=plotH/fitSpanZ`、
  `minScale=min(0.5,fitScale)`、`maxScale=max(8.0,fitScale)`；大范围最远即适配、小范围可缩到 0.5 px/block、最多放大到 8 px/block；
  滚轮 ×1.25 / 按钮 ×1.45 / 聚焦共用限；`−` 在最小缩放变暗禁用；「适配」仍完整范围；缩放读数相对 fit（<1× 表示比适配更远）；`atFit` 时禁止拖动；
  拖动 / 聚焦受世界边境钳制。`focusHits` / `focusCoverage` 不超出 fit（want ≥ fit 时回到适配）。
- 同批 UI：Bedrock 模拟距离行去重（左「模拟距离 D」、右「= N」）；9 个刻度 4..12 对齐滑块柄心，当前值高亮；legacy 徽标保留。
- 这些是交互 / 视图修复，不改变版本表、范围语义、地图 y=63 近似与占位策略；截图重拍（v0.3.1 13 张）；QA 第四部分 §39–§53 记录实测。
- Java 精确档 / 96 模型是另一项决定：见 [ADR 0008](0008-v031-exact-tier-and-pre12050-limit.md)；旧「地图 48–96、最小可视跨度 256、
  fitSpan 取长边方形」等描述已由本节替代。

## v0.3.2 修订（2026-12-20）— 地图视图部分被 ADR 0009 取代

- v0.3.1 的 fit 感知缩放（`fitScale` / `minScale=min(0.5,fitScale)` / `maxScale=max(8,fitScale)`）、「适配」完整范围、缩放读数相对 fit、`atFit` 禁拖、
  `focusHits/focusCoverage` 不超 fit、48–128 视野网格、框内种子条 / 刻度 / 底部信息等，已被 **v0.3.2** 取代：固定 **0.5–8 px/block**、默认 **1.0** 局部视图、
  「**居中**」、始终可平移、**世界对齐 48 格瓦片 + 64-tile LRU**、框内**无文字**、`legendAll` 聚合图例。完整决定见 [ADR 0009](0009-v032-local-map-tiles-cache.md)。
- D 行 / 刻度、矩形铺满 / 比例不拉伸、y=63 近似、版本表 / 范围语义 / 占位策略等其余内容不变；v0.3.1 的 D 行 / 精确档 UI 仍为基线。
