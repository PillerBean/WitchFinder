# WitchFinder · 低 Y 女巫小屋查找器

面向 Minecraft **Java 版与基岩版**的离线 Windows 桌面工具：按版本精确筛选低 Y 沼泽女巫小屋、
求解 Bedrock 刷怪球壳最大覆盖，并支持真实群系上色地图、`/tp` 命令与 OpenCL GPU 加速。

Windows 10/11 x64 · C++20 · Qt 6.11.2 · CMake · OpenCL 2.0（动态加载，无需 SDK）

## 下载

- **[WitchFinder v0.5.15](https://github.com/PillerBean/WitchFinder/releases/tag/v0.5.15)** — `WitchFinder-v0.5.15-win64.zip`
  - SHA-256 见同目录 `WitchFinder-v0.5.15-win64.zip.sha256`
- 解压**整个目录**后双击 `WitchFinder.exe`；无需 JDK / Python / 安装器。
  请保留 Qt DLL、`WitchFinder\`（QML 元数据）、`i18n\` 与 `WitchFinderBedrock.dll`。

## v0.5.15 亮点 — 世界类型（群系巨大化 / 单群系沼泽 / 巨大化）+ GPU 搜索；输入框/地图/悬停/更新动画修复

> Java 搜索页「世界类型」现在四选一：**默认 / 巨大化 / 群系巨大化 / 单群系 · 沼泽**；同时影响群系地图与搜索。
> 严格基于 Minecraft **26.3 游戏逆向**（反编译 `NoiseRouterData` + `overworld_amplified` 实际数据）与真实
> `server-26.3.jar` oracle；详见 [release-notes-v0.5.15.md](docs/release-notes-v0.5.15.md) 与
> [docs/BACKLOG.md](docs/BACKLOG.md) round 3。

- **巨大化 Amplified（只改地形）**：群系/气候仍 default；地形 router 换 `overworld_amplified` 样条（120 nodes/498
  floats）+ `slideOverworld(true)`（top 304→320、bottomTarget 0.4）+ amplified `depth` 进 gate；CPU fast/exhaustive +
  GPU fast。26.3 真机：amplified terrain **401/401 chunk 逐位全等**、13/13 真实 hit HPos/BB 全等、CPU 预测最低 15
  候选 15/15 真机 HPos=63、8/8 gate-fail 负控无 hut。
  **使用注意**：巨大化地形整体抬升，默认 Y 上限 `-40` 通常 **0 命中**（该 seed ±131072 无 HPos≤-40）；请调高 Y 上限
  （如 70/80）。真实 hit 例：`(-131056, 63, -26624)`。CPU exhaustive 为精确档；GPU generic Y>0 在 63/64 边界可能 ±1
  （既有 lossy 代理；r262144,Ymax70：GPU 7173 vs CPU fast 7183），UI 已提示。
- **群系巨大化 LargeBiomes**：`*_large` 气候（temp/veg/cont/ero）+ CPU/GPU 搜索；26.3 真机 large 5/5 真实 hit
  HPos/BB 精确；复核确认 `overworld_large_biomes` 与 default 样条表相同（差异仅在 large 气候输入），无额外地形公式改动。
  默认种子 r10M 1 hit 1.29 s；真机 r262144 默认命中与旧版一致。
- **单群系 · 沼泽 SingleSwamp**：群系门恒通过；GPU 对全部 placement candidate 走 entrance→PSL→baseheight→HPos；
  默认种子 r262144 2 hits（15008,-2784,Y=-54；-256720,86384,Y=-41）0.28 s。UI 仅允许 GPU fast（关闭 GPU/穷举会提示）。
- **4 个 UI 修复**：BUG-001 输入框整框可点（下半/四角/padding 聚焦；offscreen 探针 15 passed）；BUG-002 地图边界/
  圆角/裁剪/图例槽统一（1280×860、1000×650）；BUG-003 hover 不再从纯黑（`Theme.alpha(target,0)` 全局哨兵）；
  BUG-004 检查更新 checking 旋转+脉冲动画。
- **验证**：core **3507**、quick **241**（static **212**、i18n **735**）、worldtype probe **27/27**（含 Amplified 真实
  hit 8==8==8）、bridge 11 场景/125、benchmark 60/60、offscreen smoke **10 场景/73 checks**（75–81 世界类型/放大化）。
  1.0.0 前未跑全量 72 smoke/全量 benchmark/帧探针；真机 oracle 仅 26.3；详见发布说明的验证边界。

## v0.5.14 亮点（上一版）— 修复全部已知 bug（v0.5.13 审计 25 项 + W-01）

> v0.5.13 只读审计的 **25 项发现（CORE-01~06、APP-01~19）+ W-01 全部修复**，并补齐 core / static /
> headless bridge / offscreen smoke 回归；hits 与 v0.5.13 逐行一致。逐项状态见
> [bug-audit-v0.5.14-fixes.md](docs/bug-audit-v0.5.14-fixes.md)。

- **CORE**：CORE-01 zoom 角点表 5×5→6×6（越界读 + swamp mask/高度图；81×81 diff=0，仅 4 chunks/5 列高度 ±1
  修正，target oracle 不变）；CORE-02 outpost 频率 block 坐标（5/5 对照 risk 0→0x40）；CORE-03 GPU 预检失败后
  真正可重试（失败清理 + 完整重试）；CORE-04 进行中 hits 实时（原子 liveHits；并行渐进 9→31→33）；
  CORE-06 `nextInt` 溢出 UB（CPU/GPU；全图 raw swamp 183,945,393→**183,945,392**，下游 hits/counts 不变）；
  CORE-05 注释。
- **APP**：APP-01 `gpuChanged` 集中快照通知（侧栏/GpuOverlay 不再显示旧后端）；APP-02 真实 DEBUG 事件
  （详细档/全部过滤生效）；APP-03/19 saved/env locale、`WITCHFINDER_LOG=_MODE` 在启动日志/首探针前生效；
  APP-04 日志全 i18n；APP-05/06/07 Help/LowY 新性能/快捷半径/Y 范围（动态版本号）；APP-08 更新错误 i18n；
  APP-09 群系图例 102+unknown 本地化；APP-10 进度/日志自动跟随；APP-11 欢迎语重译；APP-12 切平台半径校验；
  APP-13 GPU 检测不再显示红错；APP-14 feedbackLog 2000 封顶；APP-15 运行中 seed 提示；APP-16 关窗 API
  有界等待+detach（冷缓存 probe 8.3s→关窗进程墙钟 0.78–2.8s）；APP-17 package 严格校验（27/27 fixture）；
  APP-18 测试盲区（core+180、static +37、headless bridge 125、smoke +2）。
- **W-01**：`benchmarks/benchmark.ps1` 期望修正（−55→−54；consistency 恢复 `--max-results 0` 重验完整
  **33 hits**）→ 60/60、FullScaling 63/63；`-WithBenchmark` 恢复可用。
- 验证：core **2797**（+180）、Java probe PASS、coverage 134、static **181**、i18n **25（726 条）**、
  headless bridge **11 场景/125 checks**、全量 offscreen smoke **72 场景/508 checks**（无弹窗）、
  selfcheck quick 210 / standard 3267、benchmark 60/60、package fixture 27/27；详见
  [release-notes-v0.5.14.md](docs/release-notes-v0.5.14.md)。

## v0.5.13 亮点 — 移除种子列表页；bug 排查记录；自检打包流程

> 种子列表（多种子/批量筛选）不再单独开页，也不再把批量筛选作为规划功能：**永久移除**。
> 另两项是工程改进：排查出的 bug 先记录、不立即修；把“自检 + 打包”整理成可重复的分层流程。

- **种子列表页移除（永久）**：删除 `SeedsPage.qml`、侧栏「种子列表」入口与「预览」标记、相关 QML/翻译/测试场景/文档入口；
  工作区现在只有 **搜索工作台 / 设置** 两页。`WITCHFINDER_PAGE=1` 为设置页；旧 hook 值 `2` 仍兼容
  （clamp 到设置页）；批量筛选 / 导入 TXT / 导出 CSV 不再开发。
  Help 改为「种子列表（批量筛选）已移除，不再开发」；i18n 648→**594 条**，QML placeholder marker 29→**5**。
- **Bug 排查（只记录，不修）**：独立只读审计（core/算法 与 UI/桥接/日志/i18n/打包两组）结果见
  [docs/bug-audit-v0.5.13.md](docs/bug-audit-v0.5.13.md)；本版除种子页移除相关的文案/入口清理外**没有修任何审计 bug**。
- **自检/打包流程**：见 [docs/dev-workflow.md](docs/dev-workflow.md) 与 `scripts/selfcheck.ps1`；
  分层（quick 秒级静态/i18n/版本 → standard core+probe+定向 smoke → release 全量 smoke/打包/zip 校验）、
  安静窗口、失败快停、证据/日志路径；把全量实机矩阵从日常循环移到发布前/高风险改动。
  验证：core **2617**、Java probe PASS、UI static **144**、i18n **25（594 条）**；v0.5.13 **定向 smoke**
  5 场景/38 checks（build）与 workflow 4 场景/31 checks PASS（含搜索页/设置页/两页导航）；**全量 70 场景**
  因避免弹窗干扰用户本轮未重跑（v0.5.12 全量 71 场景/501 checks 通过；预期 494/70 待安静环境复跑）。
  本轮**无算法/UI 功能新增**（仅两页导航）。详见
  [release-notes-v0.5.13.md](docs/release-notes-v0.5.13.md)。

## v0.5.12 亮点 — CPU / GPU 算法继续优化（结果不变）

> 只优化算法与调度：不改 UI、结果语义、GPU 硬契约、默认 chunk 策略。hits 全部逐位对拍一致；
> CPU 噪声/`final_chunk` 二进制 dump SHA-256 完全一致；GPU 五负载 counts 逐项不变；帧率保持。

- **CPU fast 5 项**：① erosion 可证明部分和早退 gate（`B=1.10`，erosion Perlin 8→**4.09**，仅 fast tier）；
  ② Perlin 镜像 perm 表 + 等价 lerp 树（15.4→13.5 ns）；③ `d263_final_chunk/final_col` 按 (bx,bz) 角缓存
  spline+jagged（final_chunk 5.39→**2.62 ms**，target finalize 44.6→**33.4 ms**）；④ 内联 floor；
  ⑤ 动态 `workers×8` band 调度（原子领取、结果排序/取消/进度语义不变，`WF_CPU_BANDS` 可调）。
  **default −10 0.124→0.091 s（1.36×）**、−40 0.124→0.082 s（1.51×）、**r1M 0.874→0.721 s（1.21×）**、
  r3M ≈7.96→**6.32 s**、**r10M 86.1→71.49 s（1.20×；12 hits 一致）**。
- **GPU 4 项**：① 删除 entrance double Perlin 的死 wrap 选择链 + `ce2<=thr` 早退；
  ② 更强且免费的 low-Y probe（复用 8-cell 角点，逐位同累加；probePass −10 14,123→13,496、−40 10,339→5,972）；
  ③ `kBaseheightBatch` 16384→32768（foot63 2→1 launch，finalBH 0.64→0.57 s）；
  ④ entrance 候选跨 chunk 追加到同一 device buffer（全局 atomic + `pairCap` guard/溢出报错），
  去掉 3364 次 per-chunk pair 阻塞读（rawScreen 11.83→11.09 s）。
  **同窗 A/B：full −10 12.718→11.900 s（−6.4%）、−40 12.327→11.551 s（−6.3%）、r10M 1.645→1.548 s（−5.9%）**；
  r3M/default 不变；默认 chunk 策略保持；帧探针 p95 25 ms、>50 ms 0（一轮 idle 1 帧>50 ms）、搜索 12.86→~12.0 s。
- 验证：core **2617**、probe PASS、静态 **144**（+3 条 CPU/GPU 算法防回归）、i18n **25（648）**、
  dist smoke **501 checks / 71 scenarios**；clean benchmark `_scratch/v0512-clean/`；hits 对拍
  CPU 1/1/1/12、GPU 68/11/12/1/1 全部一致。详见 [release-notes-v0.5.12.md](docs/release-notes-v0.5.12.md)。

## v0.5.11 亮点 — 活动栏反馈/日志真实化、Java 快捷半径、GPU 搜索帧率

> 活动栏（进度 / 反馈 / 日志 / 命令终端）现在全部是真实功能；Java 范围卡加入参考 SlimeFinder 位置的快捷半径；
> GPU 搜索改用自适应 chunk，长搜索保持按钮/进度动画流畅。搜索算法与结果集不变，CPU 路径无性能回退。

- **活动栏 · 反馈**：真实事件流（搜索开始/完成/取消/失败、GPU 检测通过/失败/重试、参数阻止、语言/重置失败、
  重试与错误等），扁平时间序、错误/警告/信息配色；活动栏「反馈」tab 显示警告/错误徽标；可复制全部 / 清空；
  成功级不灌入反馈，上限 2000 条。替换原先「反馈面板规划中」占位。
- **活动栏 · 日志**：真正的可选用 `LogBus`（默认关闭、零写盘）；日志 tab 可开关、简要（INFO+）/详细（DEBUG+）、
  级别筛选（全部/信息+/警告+/错误）、复制当前筛选、清空内存缓冲、打开日志文件夹、自动跟随；
  写入 `%LOCALAPPDATA%/PillerBean/WitchFinder/logs/performance-YYYY-MM-DD.log`（UTF-8，每日文件，保留 7 天，
  环形 10000 条 + 丢弃计数，500 ms 节流刷新，线程安全）；空态/错误明确显示。QA 钩子
  `WITCHFINDER_LOG` / `WITCHFINDER_LOG_MODE`。
- **Java 快捷半径**：搜索范围卡「半径 R」下方（与 SlimeFinder 位置一致）新增 4 个 pill：
  **局部 10,000 / 附近 100,000 / 较大 2,000,000 / 全图 30,000,000 格**；当前值高亮、Tooltip 显示数值、
  运行中禁用；**仅 Java**，Bedrock 不显示（其半径上限不同）。
- **搜索期 GPU 帧率**：长范围默认 `chunk 8192→2048`，full-map 每次 blocking dispatch 从 ~44 ms 降到 ~3 ms：
  实测 1280×860 `frameSwapped` **avg 27.5→8.4 ms、p95 100→25 ms、>33ms 140→2、>50ms 119→0**；
  悬停取消按钮触发 amber 动画时同样 **p95 25 ms / >50ms 0**。代价：全图 −10 benchmark 11.47→**13.32 s**
  （−40 12.95 s）、r10M 1.51→**2.27 s**；**≤250M 网格单元（r≤3M）仍用 8192**（r3M 0.336 s、default best 0.155 s），
  `WF_GPU_CHUNK=8192` 可强制最大吞吐（但约 36 fps）。CPU 搜索保持流畅（avg 8.34 ms / p95 24 ms / >33ms 0）。
- 验证：core **2617**（+28 LogBus 文件/模式/上限断言）、probe PASS、UI static **141**、i18n **25（648 条）**、
  dist smoke **501 checks / 71 scenarios**（新增 GPU 失败反馈、启用日志两个真实活动栏场景）；并实测快捷半径点击
  （局部→10000、全图→30000000）与帧探针。详见 [release-notes-v0.5.11.md](docs/release-notes-v0.5.11.md)。

## v0.5.10 亮点 — 取消并移除「真实生成验证」占位

> 官方 oracle 的本质是启动官方服务端并用脚本检查结构生成，无法脱离“开官方游戏/服务端”原理。经 PoC 评估后决定取消该功能；只移除入口与文案，不改搜索算法/结果/性能。

- **删除「验证候选」入口与弹层**：`ValidateCandidateOverlay.qml` 移除；搜索结果选中条不再有「验证候选」按钮；
  `openOverlay("validate")` / `WITCHFINDER_OVERLAY=validate` 一并移除。
- **结果表「验证」列改名「精度」**：`精确` / `估算` pill 仍保留，仅表示预测档位，不代表已进游戏验证；
  选中摘要不再显示「真实生成：未验证（规划中）」。
- **Help / 低 Y 条件说明**：明确「本工具不做真实生成验证（官方 oracle），也不自动进入游戏验证」；
  移除所有「验证入口（规划中）」「真实生成验证规划中」的文案。可建农场评分、种子列表批量筛选、
  范围预设等仍未实装（保持原样）。
- 顺手修正活动栏日志占位空态：不再指向已删除的「设置 → 日志」，改为「当前版本不写入日志文件，
  日志落盘功能仍在规划中」。活动栏反馈/日志真实实现仍按已确认方案留待后续，本版不实施。
- 验证：core **2589**、Java probe PASS、UI static **137**（新增移除/防回归断言）、i18n **25（605 条）**、
  dist smoke **487 checks / 69 scenarios**（移除 2 个 validate 场景）。详见
  [release-notes-v0.5.10.md](docs/release-notes-v0.5.10.md)。

## v0.5.9 亮点 — 设置页重做：3 类 4 卡，只留真实可写项；恢复默认只重置应用级设置

> 按已批准方案实施**设置页重做**。搜索算法、结果定义与 v0.5.8 的性能数字不变；新增 `WITCHFINDER_SETTINGS_CATEGORY` 截图钩子。

- **3 个分类、4 张卡**：通用（外观与语言）；搜索与 GPU（GPU 加速、搜索线程与工作台）；高级（恢复默认设置）。
  删除「关于本版本」「当前搜索设置」「日志与反馈」「更新与版本」旧状态卡与「启用日志」禁用假开关、
  日志目录/反馈面板/世界类型/范围预设/默认线程数/精度模式/最大结果数/更新通道等规划/只读占位。
- **搜索与 GPU**：GPU 开关（开启即真实检测；失败回退并保持 CPU；运行/检测中/非 Java 禁用并说明原因）、
  GPU 状态摘要（检测中/已开启/已关闭/尚未检测/检测未通过/完全穷举档·仅 CPU/Bedrock 仅 CPU）、
  失败区（错误摘要 +「重试 GPU 检测」+「查看 GPU 详情」）；设备/架构/资源/完整错误仍只在 GpuOverlay。
  搜索线程只显示摘要 +「在更多选项中调整…」入口（运行中禁用，控件仍只在 MoreOptions）；
  工作台只给「打开搜索工作台」入口与规则说明，不复制平台/版本/范围/Y/结果数/档位。
- **高级 · 恢复默认**：**只重置应用级偏好**——浅色主题、系统语言、自动搜索线程；Java 下重新检测 GPU
  （通过则开启，失败回退关闭并显示错误）；Bedrock 跳过、GPU 偏好不变。**不动工作台参数、当前结果、
  活动日志与终端**；运行中/取消中/GPU 检测中禁用并显示原因；`resetPreferences()` 改为返回 bool，
  语言加载失败时保留原语言并提示「部分设置未恢复」，不再假成功。
- 导航：设置页「查看 GPU 详情」→ GpuOverlay；「在更多选项中调整…」→ 工作台 + MoreOptions；
  「打开搜索工作台」→ 搜索工作台。关于/更新检查、活动日志/终端仍从侧栏/活动栏进入；未实现的
  减少动画、日志落盘、范围预设、世界类型、更新通道等不再在设置页显示占位入口。
- 验证：core **2589**、UI static **134**（+10 设置页/重置语义断言）、i18n **25（626 条）**、
  最终 dist smoke **501 checks / 71 scenarios**（新增 8 个设置场景）、probe PASS；另用点击实测
  Java/Bedrock 重置、导航、运行中禁用、GPU 失败/穷举与 1000×650 英文。详见
  [release-notes-v0.5.9.md](docs/release-notes-v0.5.9.md)。

## v0.5.8 亮点 — CPU fast 最高约 9×、GPU 全图 11.1–11.5 s

> **只做 CPU / GPU 搜索算法优化**，不改界面、设置页、版本策略或结果定义。全图 Y≤−10 的
> **68 hits**（坐标/Y）、Y≤−40 的 **11 hits**、11/11 refs、target 与 Oracle 全部保持；
> GPU 搜集中仍为逐位精确的 PSL/RTree/density 收尾，失败不回落 CPU。

- **GPU 全图：16.213 → 11.466 s（−29.3%）**；Y≤−40：16.19 → **11.083 s**（−31.5%）；
  r10M 1.875 → **1.507 s**；default best 0.18 → **0.154 s**；r3M 0.333 s 持平。
  - `GRAD` 常量表 int[16][3] → **float4**（同表达式），`screenSwamp` 12.11 → **9.68 s**；
  - `kChunk` 4096 → **8192**；修复 `candidates.reserve(size+n)` 全图约 2 GB 的二次方复制
    （readPairs 0.77→0.12 s），`screenEntrance` 1.13 → **0.88 s**；
  - **Sound final-density probe**：PSL 后只对 `y=maxY+17` 的单点 exact 列值 ≤0 者跑完整
    baseheight（low-Y 过滤的数学超集、无需 epsilon）：106,324 → **14,123**（−10）/
    **10,339**（−40）；`footBH` 1.32 → **0.20 s**；base/gate/hits 逐位不变。
  - 全图分段：`screenSwamp 9.68 + screenEntrance 0.88 + PSL 0.01 + probe 0.02 + footBH 0.21
    + finalBH 0.64 + overhead ≈ 11.47 s`。
- **CPU fast：默认范围 −10 0.569 → 0.126 s（4.5×）；−40 0.296 → 0.125 s（2.4×）；
  r=1M −10 7.59 → 0.878 s（8.6×）；1T default 1.834 → 0.400 s（4.6×）；全图 −10 12T 实测
  801.98 s（13 min 22 s，旧外推 ~1.9 h，~8.5×），68 hits 坐标集合与 GPU 68 完全一致。**
  - **单次分阶段 climate gate**：旧 `fastSwampClimatePass` 的 4 个 wrapper 每次都重算整份
    climate（208 Perlin/候选）；现 offset 只算一次、`ero→temp→ridge→cont` 懒计算/记忆化
    （≈20 Perlin/候选；字段逐位相同）。
  - **noise263 热路径**：TLS hash 查找缓存、解析一次噪声句柄、y=0 与 z=0 的 Perlin 特化
    （注意 offset 的第二项是转置 `(bz,bx,0)`，走 z=0 特化并逐位验证）、float GRAD 表。
  - **`maxY≤0` 统一 entrance(y40..60)+PSL≥56 代理**（与 GPU 自 v0.5.2 起一致）：−10 不再对
    1,469 个候选做 ~12 µs 的 8 角 `final_get` 插值（只 58 个 entrance 候选）；−10 与 −40
    耗时持平。召回：68/68 full-map GPU −10 hits 在各自 ±8192 CPU 窗口找到；r10M CPU/GPU
    hits 12/12 一致（1 个既有 HPos 均值 Y 差 1）；11 refs / Oracle 保持。
- 验证：core **2589 checks PASS**（+54 staged-climate 逐位等价断言）；GPU full-map counts
  与 68/11 hits 对基线 diff 为空；Java probe PASS；UI static 124、i18n 25（664 条）、
  最终 dist smoke 445 checks / 63 scenarios PASS（UI 未改）。详见
  [release-notes-v0.5.8.md](docs/release-notes-v0.5.8.md)。

## v0.5.7 亮点 — 交互修正、GPU 按需检测、穷举只提醒、搜索更流畅

> **一轮针对真实使用问题的修正**：点击结果自动跳转到地图；进度不再在 0.27% 时溢出圆角按钮；
> GPU 显示可读名称；开启 GPU 时才做检测、失败回退并提示；完全穷举档不再拒绝，只提醒（CPU-only）；
> 更多选项只保留可调线程数；移除 Java 的农场规划切换；搜索期间界面帧率实测无长卡顿。
> **设置页整体重做只出方案、本轮未实施**：[docs/plans/settings-page-redesign-v0.5.7.md](docs/plans/settings-page-redesign-v0.5.7.md)。

### 交互与显示

- **进度条圆角**：`progressCanvas` 改为**双层裁剪**——完整按钮圆角形状 + 真实进度水平平切，删除
  小进度胶囊分支。0.27% 细竖线不再可能画到圆角之外；0.61% 首个可见帧像素采样确认圆角外为页面背景。
- **点击结果自动跳转**：Java 聚焦命中点、Bedrock 聚焦所选覆盖小屋；行点击与复制 chip 都走
  `activateRow() → mapPanel.focusSelection()`。移除地图聚焦/target 按钮；「居中」、±缩放保留。
- **GPU 友好名称**：读取 Windows 显示适配器注册表 `DriverDesc`（过滤虚拟适配器），失败再按
  gfx 系列映射；本机 `gfx1031` 显示 **AMD Radeon RX 6750 GRE 10GB**，并在下方保留
  `gfx1031 · RDNA 2 · RX 6700/6750` 架构说明。NVIDIA / Intel 直接使用其可读 OpenCL 名称。
- **顺序与结果种类**：搜索档移到搜索范围之前；Java 不再有「低 Y 查找 / 农场规划」切换、农场
  占位卡、农场列与「农场评分」文案（Bedrock 才是覆盖/农场规划）。
- **更多选项**：只保留真正可调的**搜索线程**（自动：为界面留 2 核心，本机 10/12 线程；手动
  1–12），持久化到 `search/threadSetting` 并传入下一次 CPU 搜索。其余只读行/规划中标签全部移除。

### GPU 切换与完全穷举

- **按需检测**：每次尝试开启 GPU 都发起完整预检（设备 + context/queue + fast/strict/density
  内核）。通过 → 开启并保存；失败 → **开关回退关闭、保持 CPU**、显示错误摘要与「重新检测」，
  开关仍可再次点击重试。启动时仅在已保存偏好为开启时自动检测；偏好关闭则显示「尚未检测/待检测」。
  搜索中的 GPU 硬契约不变：GPU 失败直接报错，绝不静默回退 CPU。
- **穷举只提醒**：删除 core/UI 的 GPU+穷举非法配置、>6,000,000 区域拒绝、确认开关与
  `gpuUnsupportedMode`。UI 保留 ETA 提醒并说明「只使用 CPU；已开启的 GPU 不参与」；保留 GPU
  偏好但本次 `searchUsesGpu=false`，不会误报 GPU 失败。`Y 上限 > 0` 大范围的 GPU fast 限制仍保留。

### 流畅度（含实测帧探针）

- GPU 风扇改用**静态 Canvas + 场景图 `RotationAnimator`**（不再 60 fps 重绘 Canvas）；进度 sheen
  30 fps（1.35 s InQuad 循环不变）；CPU 热浪 16→33 ms；PDH 资源采样移到后台线程；自动线程留 2 核。
- 新增 `WITCHFINDER_FRAME_LOG=<path>`，仅统计搜索运行中的 `frameSwapped` 间隔。本机 1280×860：
  GPU 全图约 12 s 样本 **841 帧 / 平均 14.23 ms / p95 33 ms / p99 37 ms / 最大 42 ms / >50 ms 0 次**；
  CPU 半径 8M 自动 10 线程 **956 帧 / 平均 8.33 ms / p95 24 ms / 最大 26 ms / >33 ms 0 次**；
  手动 12 线程也平滑（平均 8.35 ms / p95 25 ms / 最大 31 ms / >33 ms 0 次）。

### 设置页（v0.5.7 当时待批准；已在 v0.5.9 实施）

- 方案文档：[docs/plans/settings-page-redesign-v0.5.7.md](docs/plans/settings-page-redesign-v0.5.7.md)。
  建议缩为「通用 / 搜索与 GPU / 高级」3 类，只留真实可写项（主题、语言、GPU 开关/错误重试、
  线程入口、恢复默认），删除只读状态/假开关；工作台只管本次搜索，设置页只放应用级偏好；
  「恢复默认」改为不动当前工作台与结果（运行/探测中禁用）。该方案已在 v0.5.9 实施。

## v0.5.6 亮点 — 运行中进度条圆角修复

> 修复 v0.5.5 运行中进度填充盖住按钮**左侧圆角**的问题：QML 的 `clip: true` 只按矩形裁剪，之前填充/高光
> 会把左侧圆角切成直角。现在改用 **Canvas 圆角裁剪路径** 绘制进度填充与 sheen：左端按 `actionBar.radius`
> 圆角，右端在真实进度处平切；填充少于 2r 时画成小胶囊，达到 100% 时四角都按按钮圆角收圆。空闲/悬停取消/
> 取消中/空结果继续使用圆角 Rectangle 层，不受影响。静态断言 +1 → `UI static 119 PASS`。

## v0.5.5 亮点 — 硬件面板与搜索按钮动画（参考 SlimeFinder 提案，保留真实进度）

> 参考 SlimeFinder 的 `hardware-activity-preview.html` / `search-button-proposal.html`，给 WitchFinder 的
> 硬件动画面板和搜索按钮补上同一套动画语言。**关键差异**：SlimeFinder 的 GPU 阶段读不到百分比，所以它的
> 按钮用「静态背景 + 已用时」；**WitchFinder 的 CPU 和 GPU 都有真实 processed/total 进度**，因此按钮继续用
> **真实百分比 + 整块背景填充**，没有照搬无进度的降级形态。

### 搜索按钮（真实进度 + sheen + 取消/空结果过渡）

- **真实进度仍是唯一依据**：整块背景按 `processed/total` 填充，居中显示两位小数百分比（如 `32.68%`），
  全程 `determinate`；不伪造、不切到「忙碌 + 已用时」的 indeterminate 设计。运行中下方提示同时显示已用时间。
- **进度高光**：整条按钮宽度的 70% 渐变拖尾 + 前缘硬切，按完整按钮尺度恒速扫过（1.35 s 循环、持续加速），
  只被**当前进度边界**裁剪；进度填充的渐变改为水平铺满整条按钮。
- **取消**：运行中鼠标移入整条按钮 → 整块琥珀色「取消」层 + 扫光（2 s）；点击后进入独立的「正在取消中…」
  层（spin + 1.6 s 扫光），直到引擎真正停止。取消不会进入空结果状态。
- **空结果**：只有搜索 **completed 且 0 行**、且没有错误时进入红色严重态：红色填充淡入（0.48 s）+
  中心径向光晕扩散淡出（0.78 s）+ 警告图标弹出/回正 + 文案「没有找到结果」上滑。失败、取消、参数改变
  都不会触发/保留它（QmlBridge 参数修改会把 phase 重置为 idle）；点击红色按钮可直接重新搜索。
- 未就绪仍显示「缺少必要信息」并禁用；完成且 >0 结果回到「开始搜索」；运行中悬停/取消/空结果的
  z 层与点击行为保持原有单一按钮交互。

### 硬件动画面板（GPU 风扇 / CPU 升温 / 模式切换）

- **GPU**：空闲时风扇静止且叶片淡显（0.32）；GPU 搜索时以约 32°/帧全速旋转、叶片满亮；从 CPU 切回/预检
  完成进入 GPU 空闲时，做一次 **0.9 s 的短暂起转自检**（CPU 不播自检）；搜索结束恢复静止。
- **CPU**：空闲为 WitchFinder 紫色；CPU 实际搜索时在 2.2 s 内渐变为暖金色，核心 1.8 s 脉动，
  3 条热浪以 2.6 s 周期错峰从芯片上方上升、淡出（延迟 1 s 出现，1200 ms 渐显）；结束后颜色和热浪渐退回空闲。
- **切换**：开关滑块 240 ms 滑动 + 图标交叉缩放/淡入淡出；旧 GPU 自检只触发一次；搜索中锁定开关，
  底部提示改为「搜索中 · 模式已锁定」。配色沿用 WitchFinder 紫/金，不照抄 SlimeFinder 的绿/橙。
- GPU 不可用/当前档位不支持 GPU/预检中：仍显示 CPU 图标与既有提示，开关禁用/有效关闭逻辑不变。

### 验证（v0.5.5）

- `UI static` **119 PASS**（新增 7 条动画/数据语义断言：真实百分比、sheen 裁剪、取消/取消中扫光、
  空结果状态机与过渡、GPU 自检/风扇、CPU 升温/热浪）。
- `smoke` 重点场景 **53 checks / 7 scenarios PASS**：新增 `smoke-02-running`（全图 3.5 s 运行中）
  与 `smoke-02b-cpu-running`（CPU 1M 半径 3.2 s 运行中，热浪/金色）；另含初始、完成、无结果、GPU overlay、
  GPU 不可用。`i18n` 25 PASS（683 条，新增 1 条运行时已用时间文案）。
- core 回归 **ALL TESTS PASSED（2533 checks）** 不受 UI 改动影响。

## v0.5.4 亮点 — GPU 再提速约 2.1×

> **v0.5.4 GPU 再提速约 2.1×（结果集不变）**：全图 `Y 上限 −10` 从 **35.5 s → 16.2 s**
> （benchmark 36.0 s → **16.9 s**；hits 68 的坐标与 Y 和 v0.5.3 **完全相同**，11/11 refs 保留）；
> 全图 `Y 上限 −40` 36.5 s → **16.2 s**（hits 11）；默认范围 **0.18 s**；oracle 320 仍 **33/33**。
> 硬 GPU 契约、纯 GPU 收尾与无静默回退均保持不变。

### 这轮快在哪里

- **fast 预筛 float32 化**（保留 3D offset 语义）：`erosion → climate → swamp` 的坐标/Perlin 用
  float32 计算；strict PSL/RTree/density 收尾仍是逐位精确的 double/strict 内核，不受影响。
- **主机预转换 float32 气候表**：climate 的 `off` 预转 float32，`freq` 打包成 `(f, f2)`
  （`f2 = f * (float)NZ_INPUT_FACTOR`），省掉每 Perlin 的 double 载入/转换与每层乘法。
- **去掉多余的 32-band 分段**：那原是为 CPU 后处理重叠而设；纯 GPU 收尾后单次 GPU 扫描更省同步。
- **gate 先于 63 列 baseheight**：先算 chunk-centre baseheight → RTree gate → 只对 gate 通过者算
  63 列 footprint baseheight（全图 final baseheight 0.97 s → 0.62 s）。
- **边界补偿**：float32 对全图边缘极少数临界 swamp 候选会翻转；实测主要影响一条 ridge 上界临界
  命中（`ridge=3988`），对 ridge 中段上界加 **+20** 小裕量（约 0.002）后该命中恢复。默认范围
  58 个 entrance 候选与 double 版**完全一致**，11 refs 全部保留，oracle 320 仍 33/33。
- **fast 预筛的 lossy 边界**：全图 swamp 183,643,907 → **183,945,393**，entrance 657,173 → **658,082**；
  PSL/baseheight/RTree gate/63 列均值仍精确 GPU 收尾，最终 68 hits 与 v0.5.3 **逐项一致**。

> 实测命令：
> `build\bin\Release\witchfinder_tests.exe --benchmark --version 6 --seed -143551518615525778 --center-x 0 --center-z 0 --radius 30000000 --threads 12 --threshold -10 --gpu`

## v0.5.3 亮点 — 硬 GPU 契约 + 纯 GPU 收尾

> **v0.5.3 硬 GPU 策略**：选 GPU = 硬承诺。Java 原生精准档 fast 搜索的**预筛 + 收尾全部在 GPU 内完成**：
> 候选/entrance 预筛 → 精确 PSL≥56 → 精确 baseheight（density final_col + aquifer）→ 精确 RTree
> start gate → 63 列 footprint baseheight 均值收尾。**GPU 失败直接报错终止，不静默回退 CPU**；
> GPU 不可用/不支持的档位或大范围 Y>0 在开始前就禁用/阻止，不会搜索中降级。

### GPU 全程搜索（严格模式，无默认回退）

- **选 GPU 前先完整预检**：设备 + OpenCL context/queue + fast 预筛 + strict PSL/RTree + density
  收尾内核全部编译/加载成功才算可用。预检在后台进行（界面显示「GPU 检测中…」），失败则 GPU 开关
  禁用且有效关闭；`gpuEnabled` 不可在不可用/不支持/探测中/运行中被设为 true。
- **GPU 收尾链**（Java 原生精准档 fast，Y 上限 ≤ 0；任意合法范围到 30,000,000 全图）：
  `候选生成 → erosion → climate → swamp 决策树 → entrance(40..60) → 精确 PSL≥56 →
  exact baseheight（density final_col + aquifer）→ exact RTree start gate →
  63 列 footprint baseheight 均值（≈HPos）→ hits`。
- **覆盖**：`Y 上限 ≤ 0` 任意范围；`Y 上限 > 0` 仅小范围（≤20,000 区域，generic GPU 收尾）。
  GPU 与完全穷举档互斥且开始前阻止；Bedrock 目前仍 CPU-only、不使用 GPU 开关（后续单独处理）。
- **不静默回退**：GPU 预筛/PSL/baseheight/gate/收尾任一步失败 → `GpuFailure`，本次搜索失败、
  `searchUsesGpu` 保持 true、日志提示「未回退到 CPU」。GPU 失败后可用 CPU 的唯一方式是用户**主动**
  关闭 GPU 后重新搜索。
- **精度边界**：GPU 收尾用 63 列 `gate263_baseheight` 均值近似 exact HPos（全图 68 hits 中 63 个 Y
  完全相同、其余差 1–3；命中坐标集合 68/68 一致、0 误报）；GPU fast 档不计算 CPU-only
  early-risk flags。需要逐列 exact HPos / 风险标记时，请关闭 GPU 用 CPU 原生精准档。
- **首次启动**：完整预检会编译 fast/strict/density 程序（首次数秒至十余秒，写入
  `%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\` 后后续启动加载缓存）；预检在后台进行，
  不冻结窗口；预检完成前已保存的 GPU 偏好会阻止开始（显示「GPU 检测中…」）。
- GPU 开关默认偏好开启（fresh profile，`search/gpuEnabled`），但只在预检成功后生效；可在
  GPU 状态页 / 设置页 / 侧栏关闭。GPU 风扇只在搜索运行时旋转。

| 场景（RX 6750 GRE 10GB / Ryzen 5 5600） | CPU 12T | GPU 全程 |
|---|---:|---:|
| 默认范围 1,050,625 区域（threshold −10） | **0.314 s** | **0.18 s**（benchmark 含唤醒 0.85 s） |
| oracle 1,600 区域，Y≤320（generic GPU） | — | **0.11 s**（33/33 hits；benchmark 0.80 s） |
| 全图 13,733,027,344 区域，Y ≤ −40 | 约 57 min | **16.2 s**（hits 11，gate 81，benchmark 16.9 s） |
| 全图 13,733,027,344 区域，Y ≤ −10 | — | **16.2 s**（hits 68，gate 430，benchmark 16.9 s） |

> 全图 GPU 为纯 GPU 收尾（含 105k foot baseheight + 28k final baseheight）；首次预检/无缓存会额外变慢。
> 实测命令：
> `build\bin\Release\witchfinder_tests.exe --benchmark --version 6 --seed -143551518615525778 --center-x 0 --center-z 0 --radius 30000000 --threads 12 --threshold -10 --gpu`

### 全部 11 个 Java 版本组原生精确档

- **26.4–26.4.1**、26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、**1.20–1.20.6、1.19.3–1.19.4、1.19–1.19.2、1.18–1.18.2**
  （后 4 组为 B-003 新增、尚未发布）均使用自研 native 引擎：
  逐版本真实 RTree / 群系门 + 共享精确地形 / carver / aquifer / 高度图 + exact start gate / HPos。
- **26.4.1** 于 2026-12-17 正式发布；client 的 `data/minecraft/worldgen/**` 与 26.4 **逐字节相同**（仅新增
  `ClearLevelChunkHeightmapsFix` 等修复类，无地形/群系/RTree 相关类改动）→ 并入 `26.4–26.4.1` 组（MC_26_4 / btree264）；
  未单独跑 26.4.1 真机 oracle。
- **B-005 残差修正（未发布）**：旧 era 的 float32→legacy-double `final_density` 边界列（far / amplified）与 `spread263`
  source 转换漏 `below` 条件（2 个 default 列）已修。clean 3×3 interior（144 chunk/版）、1.21.5 default 五区 1125 chunk
  （288,000 列）、旧 amplified 401 chunk（102,656 列）对拍均 **0 残差**；1.18.2 与 1.19.2 真机 strict-clean 为 0。
  5×5 forceload 的**边缘 chunk** 仍有偶发差异（如 `-853420,-1369461#186`：旧 25/模型 63；旧版与 26.3 真机同值，疑邻域
  生成顺序/边界伪影，未完全定因）；此前报告的“旧版 70/8 列残差”大多是外圈/边界 chunk 口径污染，不是 clean 内部残差。
  详见 [java-old-versions-support.md](docs/research/java-old-versions-support.md)。
- **原生精准档（默认）**：GPU 全程或 CPU fast 预筛 + native exact 预测；候选发现是 **lossy**，可能漏候选。
- **完全穷举档**：枚举全部 placement candidate，仅用 lossless `gate263_precheck` 修枝；不保证速度但
  **不会漏候选**（CPU-only，带 ETA、>60s 确认与大范围保护）。
- 11 个公开参考点（26.2）exact 11/11；默认种子 target `(15008, −54, −2784)` 在全部 11 组一致（旧 4 组经 fast/exhaustive/GPU 与
  early flags 验证）。
- CPU 原生精准档的 early-structure / Beardifier 只提供保守 risk flags（`hposRisk()` / `--certified-only`），
  未逐列写回 HPos；stronghold 未 gate。GPU fast 档不计算这些 flags。结果请进游戏确认。

### 界面 / 国际化

- 真实 GPU 状态面板：设备名、完整预检状态（探测中 / 可用 / 不可用原因）、是否 GPU 全程搜索、
  当前档位是否支持 GPU 与明确的 GPU 失败提示；Settings / 侧栏 / Help 文案同步。
- Bedrock 刷怪球壳覆盖（17 组，96 格限制仅旧 3 组 D≥6 建模）、真实群系上色地图、
  可调中心 / 半径 / Y 范围 / 最大结果数、`/tp` 复制、完全穷举档保护与 ETA。
- 英文 / 繁体中文 683 条外部 `.qm` 翻译；主题切换、检查更新（GitHub Releases）。

## 快速开始

1. 解压 `WitchFinder-v0.5.8-win64.zip`，双击 `WitchFinder.exe`。
2. 默认 Java 26.4、种子 `-143551518615525778`、中心 0/0、半径 262144 → 命中 `(15008, −54, −2784)`，
   复制 `/tp 15008 -54 -2784`。
3. 在「设置 → 搜索与 GPU」或侧栏确认 GPU 状态；全图搜索可将半径设为 `30000000`。
   开启 GPU 时才检测：通过则开启，失败则开关回退并保持 CPU（可点开关或「重新检测」重试）；
   搜索中 GPU 失败会报错且不会自动改用 CPU（可主动关 GPU 后用 CPU 重搜）。完全穷举档只提醒、
   仅使用 CPU（已开启的 GPU 不参与），不会阻止开始。
4. Bedrock：平台选「基岩版」、版本 `26.60–26.71`、种子 `12345`、半径 30000、D=8 可得到覆盖方案。
5. 操作与界面说明：[docs/USAGE.md](docs/USAGE.md)。

## 准确性与边界（先读）

- **fast 档 lossy**：GPU / CPU 快速预筛不保证穷尽；已知公开参考点 / Oracle 范围已对拍，
  任意未知 seed 不能保证与穷举档完全一致。
- **CPU fast 与 GPU 使用同一代理（v0.5.8）**：`Y 上限 ≤ 0` 时两者都先做
  entrance(y=40..60) + PSL≥56，再 footprint-centre baseheight；旧 CPU 在 −40<Y≤0 的
  `final_get` 探针已移除（与 GPU 一致，仍为 lossy fast）。验证：68/68 full-map GPU −10
  hits 均在各自 ±8192 CPU fast 窗口命中、10/10 代表窗口 fast==exhaustive；r10M CPU/GPU
  hits 12/12 一致（1 个既有 HPos 均值 Y 差 1）；exhaustive 仍走 lossless precheck，不用代理。
- **GPU fast 预筛**：v0.5.4 的 float32 swamp 预筛是 lossy fast 档的一部分；默认范围 entrance 集与
  double 版一致，全图 counts 有约 0.16% 的临界差异，但 68 hits 坐标/Y 与 v0.5.3 完全相同、11/11 refs 保留。
- **GPU fast 收尾**：Y 使用 63 列 `gate263_baseheight` 均值近似 exact HPos（全图 68 命中中
  63 个 Y 完全相等、另 5 个差 1–3；命中坐标集合与 CPU exact 收尾 68/68 一致、0 误报）；
  GPU fast 档不计算 CPU-only early-risk flags。需要 exact HPos / flags 请关闭 GPU 用 CPU 原生精准档。
- **GPU 硬模式**：GPU 失败不会回退 CPU；GPU 未通过检测时不能以 GPU 开始。`Y 上限 ≤ 0`
  任意合法范围走 GPU 完整预筛+收尾；GPU fast 的 `Y 上限 > 0` 仅小范围（≤20,000 区域），
  大范围在开始前阻止。完全穷举档不是 GPU 搜索：只提醒、仅 CPU（已开启 GPU 也不参与）。
- **exhaustive 档**：CPU-only，不再有确认/大范围拒绝或 GPU+穷举互相阻止；默认/大范围很慢
  （默认约 4–5 分钟，全图不可实际完成），UI 只给 ETA 提醒。
- **Beardifier / camp / trial 等**未逐列写回 HPos；flagged 候选不是 certified exact。
- **旧 era 1 列高度边界**：287,999/288,000 列一致；26.4 为 288,000/288,000。
- **Bedrock 覆盖**为球壳几何模型，不是 BDS oracle；1.20–1.20.41 子集 96 格限制未建模。
- 种子列表 / 批量筛选已在 v0.5.13 **永久移除且不再开发**；其他未实现能力（如可建农场评分）不占页面入口。
  **真实生成验证（官方 oracle）已取消**，
  不再提供「验证候选」入口或自动游戏内验证；结果请进游戏确认。Java 已不显示
  农场规划（Bedrock 的刷怪球壳覆盖即其覆盖/农场规划）。

## 验证摘要（v0.5.15）

| 检查 | 结果 |
|---|---|
| 世界类型 + 4 UI 修复（v0.5.15） | **巨大化**：26.3 真机 amplified terrain 401/401 heightmap、13/13 真实 hit HPos/BB、15/15 候选 HPos=63、8/8 gate 负控、28 真实 hits 63..137；**群系巨大化** 真机 5/5 hit HPos/BB、r10M 1 hit；**单群系沼泽** 默认 r262144 2 hits 0.28 s；默认冻结 16/16 样本、13/13 真机 HPos；core **3507**、quick **241**（static **212**/i18n **735**）、worldtype probe **27/27**、bridge 125、benchmark 60/60、offscreen smoke **10 场景/73**（未跑全量 72）；BUG-001 探针 15 passed；真机仅 26.3（26.4 CPU 小范围 8==8） |
| core 回归 | `witchfinder_tests.exe` **ALL TESTS PASSED（2797 checks）**（2617 + 180 v0.5.14 CORE-01~06 回归：zoom 6×6/高度、outpost risk、GPU retry、liveHits、nextInt 溢出）；ctest 3/3 |
| Java probe | `witchfinder_java263_probe --selftest` PASS |
| 公开参考点 / Oracle | 11/11 refs exact；3 个 fast-vs-exhaustive oracle 范围 identical（1 / 33 / 1） |
| GPU vs CPU | 默认范围 / Y≤0 / oracle 320（generic GPU 33/33）hits 一致；r10M −10 hits 12/12 一致（1 个既有 Y 差 1）；强制 GPU 失败不回落 CPU；GPU+穷举成功但 `usedGpu=false` / CPU-only |
| GPU 收尾对拍 | PSL 657,169/657,169 bitwise；final_col 1,744 列、baseheight 1,744 列、RTree 850→435 全 0 mismatch |
| float32 快筛 | 默认 13,976 swamp / 58 entrance（与 double 版 58/58 相同）；r3M 1,839,263 / 6,431；全图 183,945,393 / 658,082；oracle 33 |
| 全图计数 | Y≤−40：entrance 658,082 → PSL 106,324 → base 129 → gate 81 → hits 11；Y≤−10：→ base 859 → gate 430 → hits 68 |
| 全图结果集 | v0.5.4 与 v0.5.3 的 68 hits 坐标/Y **完全一致**（含 11/11 refs；v0.5.3 计数 183,643,907→657,173→105,552→850→435→68） |
| v0.5.8 加速 | **GPU full −10 16.213→11.466 s（−29.3%）；−40 16.19→11.083 s（−31.5%）**；CPU default −10 0.569→0.126 s（4.5×）、−40 0.296→0.125 s（2.4×）、r1M −10 7.59→0.878 s（8.6×）；全图 counts/68 hits/11 hits 与基线 diff 为空 |
| CPU 全图（v0.5.8） | r30M −10 t12 **801.98 s（13 min 22 s）**；68 hits 与 GPU 68 坐标集合 0 缺失/0 多余；5 个既有 GPU 均值 Y 差（CPU exact） |
| GPU 收尾细分（v0.5.8） | `screenSwamp` 12.11→9.68 s、`screenEntrance` 1.13→0.88 s、`footBH` 1.32→0.20 s、probe 0.018 s；`finalBH` 0.64 s；sound probe 使 106,324→14,123（−10）/10,339（−40） |
| 设置页重做（v0.5.9） | 3 类 4 卡；旧 4 张状态卡/假开关/规划占位删除；reset 只重建主题/语言/线程（Java 重检 GPU；Bedrock 保留 GPU 偏好），工作台/结果/日志/终端不动；点击实测 Java 与 Bedrock 重置、导航、运行中禁用、失败重试、1000×650 英文 |
| 移除验证占位（v0.5.10） | `ValidateCandidateOverlay` 删除；无「验证候选」/`openOverlay("validate")`/「真实生成：未验证」；结果列改「精度」；Help/LowY 明示「不做真实生成验证」；活动栏日志空态不再指向已删除的设置分类；点击/截图核对无残留入口 |
| 活动栏 / 快捷半径 / 帧率（v0.5.11） | 反馈真实事件 + 警告/错误徽标 + 复制/清空；LogBus 默认关闭、简要/详细、每日文件、保留 7 天、筛选/复制/清空/打开文件夹；`WITCHFINDER_LOG=1` 实测落盘；快捷半径 局部10000/附近100000/较大2000000/全图30000000（点击实测）；GPU full-map 帧探针 p95 100→25 ms、>50ms 119→0（悬停取消按钮同样），r3M 0.336 s、full 13.32 s |
| CPU / GPU 算法（v0.5.12） | CPU：erosion gate / Perlin / 角缓存 / floor / 动态 band；clean default −10 0.091 s（median 0.108）、−40 0.082 s、r1M 0.721 s、r3M 6.321 s、r10M 71.49 s；CPU hits 1/1/1/12 一致；逐位 dump SHA 一致。GPU：entrance 早退 / 强 probe / batch 32768 / 全局 pairs；同窗 full −10 12.718→11.900 s、−40 12.327→11.551 s、r10M 1.645→1.548 s；counts 五负载逐项不变、hits 68/11/12/1/1 一致；帧探针 avg 8.35 / p95 25 / >50 ms 0（一轮 idle 1 帧）；core 2617 + probe PASS |
| 修复全部已知 bug（v0.5.14） | CORE-01~06 + APP-01~19 + W-01 全部修复；hits CPU 1/1/12、GPU 1/12/68/11 逐行一致；GPU full raw swamp −1（CORE-06 正确性修复）；core 2797、static 181、bridge 125、i18n 726、benchmark 60/60（FullScaling 63/63）、package fixture 27/27；offscreen 全量 smoke 72/508 PASS（无弹窗） |
| 种子列表页移除（v0.5.13） | `SeedsPage.qml` 删除、pages 仅 Search/Settings、侧栏 2 项、帮助改「已移除，不再开发」；`WITCHFINDER_PAGE=1`→设置、旧 `=2` clamp→设置（截图实测）；QML 无 Seeds/种子列表/批量筛选 UI 引用；marker 29→5；i18n 648→594；smoke 移除 1 场景（静态/组合预期 70/494；v0.5.13 只跑定向 5 场景/38 checks + workflow 4/31 PASS；全量因避免弹窗干扰未重跑，见下） |
| 审计 / workflow（v0.5.13） | 只读 bug 审计报告 `docs/bug-audit-v0.5.13.md`（**未修 bug**，仅记录）；`docs/dev-workflow.md` + `scripts/selfcheck.ps1` 分层自检/打包流程（quick/standard/release；安静窗口、快停、zip 校验） |
| UI / i18n | UI static **181 PASS**（+37 修复哨兵）；i18n **25 PASS**（726 条）；headless bridge **125 PASS**；全量 offscreen smoke **72 场景/508 checks PASS**（无弹窗；73 legacy PAGE2、74 detailed 日志）；selfcheck quick 210 / standard 3267；`-WithBenchmark` 60/60 |
| 帧探针（v0.5.7） | GPU 全图 841 帧 / avg 14.23 ms / p95 33 / max 42 ms / >50 ms 0；CPU r=8M auto 10T 956 帧 / avg 8.33 / p95 24 / max 26 ms / >33 ms 0；手动 12T avg 8.35 / max 31 ms |

研究文档：[opencl-gpu-feasibility.md](docs/research/opencl-gpu-feasibility.md)、
[cpu-full-map-limit.md](docs/research/cpu-full-map-limit.md)、
[java-versions-oracle-reuse.md](docs/research/java-versions-oracle-reuse.md)。

## 构建（Windows）

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH=C:\Qt\6.11.2\msvc2022_64
cmake --build build --config Release --parallel
build\bin\Release\witchfinder_tests.exe
powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
```

产物：`dist\WitchFinder\`、`dist\WitchFinder-v<version>-win64.zip` 与 `.sha256`（版本取自 `CMakeLists.txt`）。
构建需要 MSVC（VS 2026）、CMake、Qt 6.11.2 `msvc2022_64`；运行时 OpenCL 通过系统 `OpenCL.dll`
动态加载（编译期只用到 `third_party/opencl/CL` 头文件，无需安装 OpenCL SDK）。

## 文档

- [docs/release-notes-v0.5.15.md](docs/release-notes-v0.5.15.md) — 本版发布说明（历史版本见 `docs/release-notes-v*.md`）
- [docs/release-notes-v0.5.14.md](docs/release-notes-v0.5.14.md) — 上一版发布说明
- [docs/bug-audit-v0.5.14-fixes.md](docs/bug-audit-v0.5.14-fixes.md) — v0.5.13 审计 25 项 + W-01 的逐项修复状态
- [docs/bug-audit-v0.5.13.md](docs/bug-audit-v0.5.13.md) — 只读 bug 审计汇总（未修复；含 [core](docs/bug-audit-v0.5.13-core.md) / [app](docs/bug-audit-v0.5.13-app.md) 附件）
- [docs/dev-workflow.md](docs/dev-workflow.md) — 分层自检/打包流程规划（`scripts/selfcheck.ps1`）
- [AGENTS.md](AGENTS.md) · [docs/agent-workflow-v2.md](docs/agent-workflow-v2.md) — **2026-12-27 起生效的开发流程（v2.1）**：后台静默、只测一次、change-scoped 快速自检、只提交不擅自发布
- [docs/BACKLOG.md](docs/BACKLOG.md) — 待办与实施记录（v0.5.15 世界类型/UI 修复已完成；含严格 26.3 逆向验证边界）
- [docs/plans/settings-page-redesign-v0.5.7.md](docs/plans/settings-page-redesign-v0.5.7.md) — 设置页重做方案（v0.5.9 已实施）
- [CHANGELOG.md](CHANGELOG.md) — 完整变更历史
- [docs/USAGE.md](docs/USAGE.md) — 使用教程
- [docs/research/README.md](docs/research/README.md) — 研究 / 验证索引
- [src/core/worldgen/java263/README.md](src/core/worldgen/java263/README.md) — native Java 模块说明
- [GitHub Wiki](https://github.com/PillerBean/WitchFinder/wiki) — 首页、精度边界、构建与 FAQ

## 许可与致谢

原创代码 **PolyForm Noncommercial License 1.0.0**（[LICENSE](LICENSE)），Copyright 2026 PillerBean (Guodong)。
第三方：cubiomes（MIT，Java 群系 / RTree 表与参考）、cubiomes-bedrock（MIT，独立 DLL）、
Qt 6（LGPLv3/GPLv3/商业）、Khronos OpenCL Headers（Apache-2.0，仅编译期）、SlimeFinder（UI/调色板改编）。
完整声明：[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)、[licenses/](licenses/)。
