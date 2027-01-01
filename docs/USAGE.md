# 使用教程 · WitchFinder v0.5.15

适用版本：**WitchFinder v0.5.15（预览版，Windows 10/11 x64）**。
当前能力：Java 1.18–26.4.1（11 个版本组，其中 1.18–1.20.6 为 B-003 新增、尚未发布）原生精确筛选、Bedrock 0.14.0–26.71（17 组）刷怪球壳覆盖、
真实群系上色地图、OpenCL GPU 预筛（Java 原生精准档）。

> 更早的 v0.3.x / v0.4.0 界面截图与历史 QA 记录保留在 `docs/images`、`docs/qa-report.md` 与
> `docs/research`；当前版本行为以本页、`README.md`、`CHANGELOG.md` 与程序界面为准。

> **v0.5.15**：Java 搜索页新增「世界类型」四选一（默认 / 巨大化 / 群系巨大化 / 单群系 · 沼泽），同时影响群系地图与搜索；
> 巨大化严格按 26.3 游戏逆向实现（只改地形），群系巨大化用 large 气候；另有 4 个 UI 修复（输入框整框可点、地图边界、
> hover 不再从纯黑、更新检查动画）。详见 [release-notes-v0.5.15.md](release-notes-v0.5.15.md)。
>
> **巨大化使用注意**：巨大化地形整体抬升，默认 Y 上限 `-40` 通常 **0 命中**（是正确结果）；请把 Y 上限调到 ≥63（如 70/80）。
> 单群系·沼泽需要开启 GPU（只支持原生精准档）。GPU 的 Y 上限>0 generic 结果在 63/64 海平面边界可能 ±1；需要精确请用
> CPU 完全穷举档。

> **v0.5.14**：修复 v0.5.13 审计全部 25 项 + W-01（[修复状态](bug-audit-v0.5.14-fixes.md)）。用户可见变化：GPU 检测失败后
> 「重试」真正重试；搜索进行中命中数实时更新；切换平台/搜索档后 GPU 状态 UI 立即正确；日志「详细」有真实 DEBUG
> 事件、英文界面日志不再中英混排；Help/LowY 性能数字/Y 范围/快捷半径说明更新；群系图例本地化；日志/进度上滚不再
> 被拉回；终端欢迎语随语言切换；关闭窗口不再等待 GPU 预检（有界等待+后台 detach）；打包/benchmark 严格化。
> 详见 [release-notes-v0.5.14.md](release-notes-v0.5.14.md)。

> **v0.5.13**：种子列表（多种子批量筛选）页已永久移除，不再开发；工作区只有 **搜索工作台** 与 **设置** 两页。
> 单种子搜索仍是唯一搜索入口（`种子` 输入框在搜索工作台）；旧的 `WITCHFINDER_PAGE=2` QA 钩子仍兼容落到设置页，
> 新值为 `WITCHFINDER_PAGE=1`。种子列表相关导入/导出/批量筛选不再规划。详见
> [release-notes-v0.5.13.md](release-notes-v0.5.13.md)、[bug-audit-v0.5.13.md](bug-audit-v0.5.13.md) 与 [dev-workflow.md](dev-workflow.md)。

## 1. 启动前

- 系统：Windows 10/11 x64；解压便携包后双击 `WitchFinder.exe`。
- 必须保留整个目录：Qt DLL、`WitchFinder\`（QML 元数据）、`i18n\`、`WitchFinderBedrock.dll`、
  `licenses\`。不要只复制 exe。
- 不需要 JDK / Python / 安装器。OpenCL 加速使用系统显卡驱动自带的 `OpenCL.dll`；
  **开启 GPU 时先检测**：失败则开关回退关闭并保持 CPU 模式（可重试），不会在 GPU 搜索中自动回退。
- 游戏版本：Java 1.18–26.4.1（11 组，默认 `26.4–26.4.1`；26.4.1 正式版已并入 26.4 组——worldgen 数据逐字节相同、无地形/RTree 类改动；新增 1.20–1.20.6、1.19.3–1.19.4、1.19–1.19.2、1.18–1.18.2）；
  Bedrock 0.14.0–26.71（17 组，默认 26.60–26.71）。Java 1.17 及更早不支持；Bedrock 26.66 / 1.3 / 1.15 不存在。

## 2. 搜索工作台（Java 低 Y）

1. 平台选「Java」，选择版本组（26.3、26.4、26.2、1.21.x 等）。
   - **世界类型**（Java 专属；Bedrock 隐藏并固定默认）：**默认 / 巨大化 / 群系巨大化 / 单群系 · 沼泽**。
     - **巨大化（Amplified）**：只改地形算法（群系/气候与默认相同）；地形抬升，默认 Y 上限 −40 通常 0 命中，请调高 Y 上限
       （≥63，如 70/80）。CPU 完全穷举档为精确档；GPU generic（Y 上限>0）是既有 lossy HPos 代理，63/64 边界可能 ±1；
       GPU 范围上限 2,000,000 区域（默认半径 262144 可走 GPU，更大范围会提示；可改用 CPU/缩小范围）。
     - **群系巨大化（Large Biomes）**：large 气候/群系布局；地图与搜索支持 CPU/GPU；Y≤0 仍按低 Y 档。
     - **单群系 · 沼泽**：群系门恒通过；只支持 GPU 原生精准档（完全穷举档/关闭 GPU 会提示不可开始）。
     - 切换世界类型会清空旧结果与地图缓存；`恢复默认` 不清世界类型。
2. 输入世界种子；设置中心 X / Z、半径（正方形半边长，按世界边界裁剪；Java 上限 30,000,000）。
   Java 的「半径 R」下方还有 4 个快捷 pill（与 SlimeFinder 同位置）：**局部 10,000 / 附近 100,000 /
   较大 2,000,000 / 全图 30,000,000 格**；点击即填入半径，当前值高亮，运行中禁用。Bedrock 不显示这些预设。
3. 选择搜索档（位于「搜索设置」下方、「搜索范围」上方）：
   - **原生精准档（默认）**：GPU 全程（预筛 + 收尾）或 CPU fast 预筛 + native exact 预测。
     候选发现是 **lossy**（可能漏候选）；GPU 开启时整条 fast 搜索在 GPU 内完成，不再把
     PSL/baseheight/gate/HPos 交给 CPU 逐候选收尾。v0.5.8 起 CPU fast 在 `Y 上限 ≤ 0` 时
     与 GPU 使用同一 low-Y 代理（entrance y40..60 + PSL≥56 → baseheight），−10 与 −40 都
     不再走昂贵的 `final_get` 探针；这仍是 lossy fast 代理，exhaustive 不使用。
   - **完全穷举档**：枚举全部 placement candidate，仅用 lossless `gate263_precheck` 修枝，
     **不会漏候选**，但仅 CPU 且慢。**只提醒、不阻止开始**：UI 显示预计耗时并说明仅使用 CPU
     （已开启的 GPU 不参与）；没有确认开关、没有大范围拒绝、也不会因开了 GPU 被拒绝。
4. 设置 Y 下限 / Y 上限（默认 −64 / −40）与最大结果数（默认 10；0 表示不限）。
5. 点击开始搜索。搜索期间可查看进度、取消；完全穷举档仅显示 ETA 提醒，不会阻止开始。
6. 结果按 `(Y, X, Z)` 升序排序；**点击结果行会自动选中并让地图跳到该结果**，复制按钮在行尾
   （`/tp X Y Z` / Bedrock `/tp X ~ Z`）；复制也会选中并跳转。
   默认种子 `-143551518615525778`、中心 0/0、半径 262144 → `(15008, −54, −2784)`。

### GPU 全程搜索（硬模式，无静默回退）

- **按需检测（v0.5.7）**：每次点击开启 GPU 都发起完整预检（设备 + context/queue + fast 预筛 +
  strict PSL/RTree + density 收尾内核）；期间显示「GPU 检测中…」并阻止开始。通过则开启并保存偏好；
  **失败则开关回退关闭、保持 CPU**，GPU 状态弹层显示错误摘要与「重新检测」，侧栏面板显示
  「GPU 检测未通过 · 保持 CPU 模式 / 点击重试」；开关可再次点击重试。启动时只有已保存偏好为开启
  才自动检测；偏好关闭则显示「尚未检测 GPU · 开启时自动检测」/「待检测」，不会永久禁用开关。
- **选择即承诺**：GPU 开启后仅 Java 原生精准档会使用 GPU 全程搜索；运行中禁用。完全穷举档
  保留 GPU 开关但不使用 GPU（CPU-only，只提醒）；Bedrock 仍 CPU-only。
  GPU 请求失败（预筛/PSL/baseheight/gate/收尾/异常）→ 本次搜索失败，**不会**改为 CPU 搜索，
  `searchUsesGpu` 保持 true。要改用 CPU，必须由你主动关闭 GPU 后重新搜索。
- **GPU 收尾链**（Y 上限 ≤ 0，任意合法范围到 30,000,000）：
  候选生成 → erosion → climate → 9 叶 swamp 决策树 → entrance(40..60) 低 Y 预筛 →
  **精确 PSL ≥ 56** → **精确 baseheight**（density final_col + aquifer）→
  **精确 RTree start gate** → **63 列 footprint baseheight 均值（≈HPos）** → hits。
  CPU 只做主机编排（列坐标/排序/过滤/显示），不做逐候选 PSL/baseheight/gate/HPos/final_get。
- **v0.5.6 快筛优化**：swamp 预筛（候选生成/erosion/climate/决策树）使用 **float32** 坐标与 Perlin，
  并把 climate 的 `off`、`(f, f2)` 频率表在主机端预转 float32；strict PSL/RTree/density 收尾仍逐位
  精确，不受影响。float32 是 lossy fast 档的一部分：默认范围 58 个 entrance 候选与 double 版完全
  一致；全图 entrance 657,173 → 658,082（约 +0.14%），对 ridge 中段上界加 +20 小裕量后，68 hits 的
  坐标与 Y 与 v0.5.3 完全相同、11/11 refs 保留、oracle 320 仍 33/33。
- **覆盖**：Java 原生精准档 fast 且 Y 上限 ≤ 0 支持任意范围；Y 上限 > 0 仅支持小范围
  （区域数 ≤ 20,000，如 320-oracle 的 1,600 区域），大范围会在开始前被阻止并提示。
  完全穷举档不与 GPU 互斥、也不会被阻止：保留 GPU 偏好但只用 CPU（日志会写「完全穷举档；GPU
  不参与」）；Bedrock 目前 CPU-only，不使用 GPU。
- **精度边界**：GPU 的 63 列 baseheight 均值近似 exact HPos（全图 68 命中中 63 个 Y 精确、5 个差
  1–3；命中坐标集合与 v0.5.3 完全相同、0 误报；11 refs + target 的 Y 一致）。GPU fast 档不计算
  CPU-only early-risk flags。需要逐列 exact HPos / 风险标记时，关闭 GPU 用 CPU 原生精准档。
  v0.5.6 的 float32 swamp 快筛在全图边缘有极少数临界集合差异（见上）；默认范围与 11 refs / 68 hits
  完全保留。其他 seed 的 fast 档本来就 lossy，不能保证与 double fast / 穷举档逐候选一致。
- OpenCL 编译结果缓存到 `%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\`；首次完整预检需
  编译 fast/strict/density 程序（首次数秒至十余秒），之后加载缓存；预检在后台进行，不冻结窗口。
- **v0.5.8 优化**：`GRAD` 常量表改 float4（同表达式）使 `screenSwamp` 12.11→9.68 s；chunk
  4096→8192、修复候选 vector 二次方复制（readPairs 0.77→0.12 s）使 entrance 1.13→0.88 s；
  PSL 后用 **sound final-density probe**（只采样 footprint centre `y=maxY+17`）把进入完整
  baseheight 的候选 106,324→14,123（−10）/10,339（−40），`footBH` 1.32→0.20 s；base/gate/hits
  不变（probe 是 baseheight 通过集的数学超集）。
- 目标机（RX 6750 GRE 10GB / Ryzen 5 5600）实测（v0.5.8，缓存后）：默认范围 GPU 全程
  **0.154 s**（best）；全图 Y≤−40 **11.08 s**（hits 11）；全图 Y≤−10 **11.47 s**（hits 68，
  16.21→11.47，−29%）；r10M **1.51 s**（12 hits）；oracle 320 小范围 **0.11 s**（33/33）。
  默认范围 CPU fast **0.125 s**（−40）/ **0.126 s**（−10）；r=1M −10 **0.878 s**（旧 ~7.6 s，
  8.6×）；CPU full-map −10 实测 **801.98 s（13 min 22 s，t12）**，68 hits 坐标集合与 GPU 一致
  （5 个既有 GPU 均值 Y 差 1–3）。其他硬件/首次冷启动会更慢。
- **v0.5.11 GPU 帧率优先的自适应 chunk**：长范围默认 8192→2048（每次阻塞 dispatch 从约 44 ms
  降到约 3 ms）。全图 −10 benchmark **13.32 s**（v0.5.8 11.47 s；hits 68 不变），−40 **12.95 s**
  （hits 11 不变），r10M **2.27 s**；帧探针（含悬停取消按钮动画）**avg 8.37 ms / p95 25 ms /
  max 49 ms / >33 ms 2 / >50 ms 0**（v0.5.8 chunk 8192 时 p95 100 ms、>50 ms 119）。≤250M 网格
  单元（r≤3M）与默认范围仍用 8192：r3M **0.336 s**、default best **0.155 s**。需要最大吞吐可设
  `WF_GPU_CHUNK=8192`（全图约 11.7 s，但约 36 fps）。CPU 搜索帧率不变（avg 8.34 ms / p95 24 ms /
  >33 ms 0）。
- **v0.5.12 CPU/GPU 算法继续优化（结果不变）**：CPU 新增 erosion 可证明部分和早退 gate（erosion
  Perlin 8→4.09，仅 fast 档）、Perlin 镜像 perm/lerp 微优化、`final_chunk/final_col` 角缓存
  （finalize 44.6→33.4 ms）、内联 floor、动态 `workers×8` band 调度。本机 clean best/median：
  default −10 **0.091/0.108 s**（v0.5.11 0.124/0.125）、−40 **0.082/0.107 s**、r1M **0.721/0.758 s**
  （0.874/0.963）、r3M **6.321/6.766 s**、r10M **71.49 s**（v0.5.8 记录 86.1 s；12 hits 一致）。
  GPU 新增 entrance 死 wrap 删除 + `ce2<=thr` 早退、更强免费 low-Y probe（probePass −10
  14,123→13,496、−40 10,339→5,972）、baseheight batch 16384→32768（finalBH 0.64→0.57 s）、
  entrance 候选跨 chunk 全局追加（去掉 3364 次 pair 阻塞读）。同窗 A/B：full −10 **12.718→11.900 s
  （−6.4%）**、−40 **12.327→11.551 s（−6.3%）**、r10M **1.645→1.548 s（−5.9%）**；r3M/default 不变；
  默认 chunk 策略不变；帧探针 avg≈8.35 ms / p95 25 / >50 ms 0（一轮 idle 1 帧 58 ms），搜索 12.86→~12.0 s。
  结果对拍：CPU hits default/r1M/r3M/r10M 1/1/1/12 一致、逐位 dump SHA 一致；GPU full 68/11、r10M 12、
  r3M 1、default 1 一致，五负载 counts 逐项不变；core **2617**、静态 **144**、i18n 25（648）、
  smoke **501 checks / 71 scenarios**。调参开关 `WF_CPU_BANDS`（默认 8）、`WF_GPU_BANDS`（默认 1）、
  `WF_GPU_CHUNK` 仍为 QA 用。CPU full-map（约 13 分钟）本轮未重跑；r10M 同比例约 1.20–1.24×。

### CPU fast 优化（v0.5.8）

- **单次分阶段 climate gate**：旧路径 4 个 `d263_*_get` wrapper 每次都会重算全部 climate
  字段（每个候选约 208 Perlin）；现 `d263_climate_begin` 只算一次 offset，字段按
  `ero → temp → ridge → cont` 懒计算并记忆化（约 20 Perlin/候选）。字段值与阈值逐位不变。
- **noise263 热路径**：TLS hash 查找缓存、解析一次噪声句柄、y=0 与 z=0 的 Perlin 特化
  （offset 的第二项是转置 `(bz,bx,0)`，用 z=0 特化）、float GRAD 表、`__forceinline`。
  逐位验证：20k 坐标×5 字段、xz 1.2M、宽坐标 140k、z0 50k，全部 0 mismatch。
- **`maxY ≤ 0` 统一 entrance+PSL**：CPU fast 与 GPU 用同一代理；旧 −10 分支对 1,469 个
  climate-pass 候选调用 ~12 µs 的 8 角 `final_get` 插值，现只 58 个 entrance 候选。
  召回验证：68/68 full-map GPU −10 hits 位于 ±8192 CPU fast 窗口内；10/10 代表窗口
  fast==exhaustive；r10M CPU vs GPU hits 12/12 一致（1 个既有 HPos 均值 Y 差 1）。
  这是 fast 档 lossy 语义；exhaustive/`maxY>0` 路径不用该代理。

### 搜索按钮、动画与流畅度（v0.5.7）

- **搜索按钮仍以真实进度为准**：WitchFinder 的 CPU/GPU 都有 `processed/total`，所以运行中始终是
  **整块背景填充 + 居中的两位小数百分比**；没有照搬 SlimeFinder 在 GPU 读不到百分比时的
  「静态背景 + 已用时」降级形态。填充上有一条按按钮宽度恒速扫过的拖尾高光（前缘硬切），只被当前
  进度边界裁剪；运行提示同时显示已用时间（`已用 mm:ss`）。**v0.5.7 起进度填充/高光使用双层裁剪**：
  先裁成完整按钮的圆角形状（四角与按钮一致），再按真实进度水平平切。因此 0.27% 这种不足 1 px 的
  极细进度也只能出现在圆角按钮内部，不会从圆角外溢出；100% 四角圆角，右端始终在真实进度处平切。
- **取消**：搜索中把鼠标移到按钮上 → 整条变琥珀色「取消」（带扫光）；点击后显示「正在取消中…」
  直到引擎停止。取消不会进入空结果态。
- **空结果**：搜索完成、没有错误且结果为 0 时，按钮变为红色严重态「没有找到结果」，伴随红色填充
  淡入、中心光晕与警告图标弹出；失败/取消不会触发。修改种子、范围、版本等任意参数后自动恢复
  「开始搜索」；点击红色按钮可重新搜索。`最大结果数` 截断导致界面 0 行不是空结果（由搜索结果决定）。
- **硬件面板**：GPU 空闲时风扇静止淡显；GPU 搜索/检测时旋转（v0.5.7 起为静态 Canvas + 场景图
  `RotationAnimator`，不再 60 fps 重绘）；切回 GPU 空闲时短暂起转自检一次。
  CPU 搜索时芯片由紫渐变为暖金（2.2 s），核心脉动，三条热浪错峰上升淡出；结束后渐退回空闲。
  搜索中开关锁定，底部显示「搜索中 · 模式已锁定」。配色仍为 WitchFinder 紫/金主题。
- **流畅度（v0.5.7）**：进度 sheen 与 CPU 热浪改为 30 fps；PDH 资源采样移到后台线程；自动
  线程数默认给界面留 2 个逻辑核心（12 核机器默认 10 线程，可在「更多选项」手动 1–12）。
  可选帧探针 `WITCHFINDER_FRAME_LOG=<path>` 实测本机 GPU 全图 p95 33 ms / 最大 42 ms / >50 ms
  0 次；CPU 自动 10 线程 p95 24 ms / 最大 26 ms / >33 ms 0 次。动画只改变表现，不改变搜索
  逻辑、GPU 硬契约或数据接口。

## 3. 结果、地图与 `/tp`

- 结果列表包含排名、Y、X / Z、精度 pill 与 `/tp` 文本（CPU 原生精准档为 exact HPos；
  GPU fast 档的 Y 为 63 列 baseheight 均值近似，且不计算 early-risk flags）；Java 不再显示
  「农场」占位列 / 农场评分（农场规划属于 Bedrock 的覆盖模式）。
  v0.5.10 起不再提供「验证候选」入口或真实生成验证；原「验证」列改名「精度」，仅表示预测档位。
  点击结果行会选中并**自动跳转地图**（Java 聚焦命中点、Bedrock 聚焦所选覆盖小屋）；行尾
  「复制 /tp」同样会选中并跳转后复制命令，粘贴到游戏聊天栏即可（Java；Bedrock 的 Y 使用 `~`）。
- `hposRisk()` / early-risk 标记来自 camp / trial / ruined portal / mineshaft / 其他 Beardifier 的保守包络；
  flagged 候选不应称为 certified exact，建议进游戏确认。
- 地图按当前版本、种子、范围与**世界类型**绘制真实群系颜色（默认/巨大化同群系布局；群系巨大化用 large 气候；
  单群系·沼泽全沼泽），叠加搜索框、命中点 / 覆盖球壳与图例；
  支持平移、缩放与「居中」。v0.5.7 移除地图上的聚焦/target 按钮（结果点击会自动跳转）；
  「居中」仍可重置视角。群系颜色仅用于参考，不参与搜索门。

## 4. Bedrock 覆盖搜索

- 平台选「基岩版」，选择版本组、种子、中心、半径与模拟距离 D（默认 4，可调 4–12）。
- 求解在给定范围内能覆盖最多沼泽小屋的单个 AFK 球壳方案（24 格内径；D 决定外径与 chunk 限制）。
- 96 格水平限制仅在 1.16–1.17.41、1.18、1.19 三组且 D≥6 时建模；1.20–1.20.41 子集未建模。
- 覆盖是**几何模型**：不模拟 Y / 地形 / 洞穴 / 真实刷怪与农场产出，非 BDS oracle；
  大簇为启发式，不保证全局最优；结果请进游戏验证。

## 5. 设置、GPU 面板与活动栏（反馈/日志/终端）

设置页（v0.5.9 重做）只有 **3 个分类 / 4 张卡**；只放真实可写项与明确入口，不再展示功能状态清单、
假开关或「规划中」占位。

- **通用 → 外观与语言**：界面主题（浅色 / 深色）、界面语言（简体中文 / 繁體中文 / English）。
  即时生效并保存到本机，运行中也可改；不影响当前搜索或结果。语言文件加载失败会保留当前语言并提示。
- **搜索与 GPU → GPU 加速**：
  - 开关：仅 Java 原生精准档使用 GPU；开启即做完整检测（设备 + OpenCL 内核），失败则开关回退为
    关闭并保持 CPU；运行中 / 检测中 / Bedrock 禁用并显示原因。
  - **GPU 状态**：检测中 / 已开启 / 已关闭 / 尚未检测 / 检测未通过 / 完全穷举档 · 仅 CPU /
    Bedrock 仅 CPU；提示说明实际行为（穷举档保留 GPU 偏好但仅 CPU；Bedrock 仅 CPU）。
  - 失败区：红色错误摘要 +「重试 GPU 检测」（同一检测路径）+「查看 GPU 详情」；设备名
    （如 `AMD Radeon RX 6750 GRE 10GB`）、架构、资源占用与完整错误仍在 **GPU 状态**弹层。
- **搜索与 GPU → 搜索线程与工作台**：
  - 搜索线程只显示摘要（如「自动 · 10 / 12 线程」）；「在更多选项中调整…」会打开搜索工作台并弹出
    MoreOptions；运行中入口禁用。**线程控件仍只在「更多选项」里**（自动/手动，1–12；自动为界面
    留 2 个逻辑核心；只影响 CPU 搜索，下一次搜索生效）。
  - 搜索参数只给「打开搜索工作台」入口与规则说明；平台、版本、种子、范围、Y 区间、最大结果数、
    搜索档只在工作台修改（修改会按原有规则清空旧结果并重置阶段）。设置页不复制这些值或控件。
- **高级 → 恢复默认设置**：**只重置应用级偏好**：
  - 浅色主题、系统语言、自动搜索线程（`search/threadSetting=0`）；
  - Java 工作台会重新检测 GPU：通过则开启，失败则回退关闭并显示错误；
  - Bedrock 下不改 GPU 偏好（GPU 设置请到 Java 工作台操作）；
  - **不修改**平台 / 版本 / 种子 / 中心 / 半径 / D / Y 区间 / 最大结果数 / 搜索档，**不清空**
    当前结果、阶段、活动日志或终端；搜索 / 取消 / GPU 检测进行中按钮禁用并显示原因；
  - 语言加载失败会保留原语言、其余默认项仍生效，并提示「部分设置未恢复」；成功提示不宣称 GPU 已开启。
- **活动栏（Ctrl+`）**：4 个 tab 都是真功能——
  - **进度**：累积流式进度 + 实时进度条/已扫描/命中数/已用时间；错误与阶段提示在 `进度` 与 `反馈` 中可见。
  - **反馈**：真实事件流（搜索开始/完成/取消/失败、GPU 检测通过/失败、参数阻止、语言或重置失败、命令错误等），
    扁平时间序、错误/警告/信息配色；tab 上显示警告/错误数量徽标（只统计当前列表内的警告+错误）；
    可「复制全部」「清空」，上限 2000 条。
  - **日志**：默认关闭、不写盘、不收集遥测。在日志 tab 打开「启用日志」后写入
    `%LOCALAPPDATA%\PillerBean\WitchFinder\logs\performance-YYYY-MM-DD.log`（UTF-8，每日文件，保留 7 天；
    内存环 10000 条与丢弃计数；500 ms 节流刷新）。可切换 简要（INFO+）/详细（DEBUG+）；筛选
    全部/信息+/警告+/错误；复制当前筛选；清空内存缓冲（不删除已写文件）；打开日志文件夹；自动跟随。
    QA 可用 `WITCHFINDER_LOG=1` / `WITCHFINDER_LOG_MODE=detailed`。
  - **命令终端**：`help` / `status` / `version` / `seed` / `start` / `cancel` / `clear` / `theme` / `language`；
    命令与搜索线程独立，可插队；↑↓ 历史、Tab 补全。
- **入口归位**：关于 WitchFinder、检查更新在侧栏（更新只访问 GitHub Releases）；进度、反馈、日志与
  命令终端在活动栏（ActivityDock）；GPU 详细状态在 GpuOverlay；低 Y 条件在侧栏。
- **仍未实现/不做**：自定义日志目录、崩溃转储/诊断包导出、减少动画、更新通道、可建农场评分；
  设置页仍不占位这些项。日志相关开关只在活动栏日志 tab，不重复加到设置页。
- **帮助与教程**（F1）可从侧栏或顶栏打开。

## 6. 准确性与边界

- **fast / 原生精准档**：候选发现是 lossy 预筛；已知 11 公开参考点与 oracle 范围已对拍，
  但任意未知 seed 不保证与完全穷举档完全相同。v0.5.8 起 CPU `maxY≤0` 与 GPU 使用同一
  entrance+PSL 代理（−10 / −40 都适用）；`maxY>0` 仍是旧通用 `final_get` 探针。
- **完全穷举档**：保证不漏 placement candidate；仍共用同一 exact 预测器；CPU-only，仅提醒
  不阻止；全图不可实际完成，默认范围约 4–5 分钟。
- **Java 版本**：11 组均为 native 精确档；26.4 高度 288,000/288,000 exact。B-005 后旧 era 的 float32 边界列与
  fluid source 转换已修：clean 3×3 interior、1.21.5 五区 288,000 列、旧 amplified 401 chunk 对拍 0 残差；5×5 边缘
  chunk 仍有偶发差异（疑 oracle 边界伪影，未完全定因）。Beardifier / stronghold 未逐列写回 HPos。
- **Bedrock**：见 §4，几何模型而非游戏内实测。
- 本工具是离线筛选辅助，**不做真实生成验证（官方 oracle）**，也不自动进入游戏验证；
  结果请进游戏确认；`/tp` 只是文本命令。

## 7. 故障排查

- **QML root failed to load**：缺少 `WitchFinder\` 或 Qt 插件，请解压完整 zip。
- **Bedrock 搜索失败 / 群系地图紫色**：缺少 `WitchFinderBedrock.dll`。
- **GPU 不可用 / GPU 搜索失败**：显卡驱动未提供 OpenCL 或检测失败时，开关会回退关闭、保持
  CPU，并显示原因与「重试 GPU 检测」/「查看 GPU 详情」（设置 → 搜索与 GPU；错误摘要与完整
  错误在 GPU 状态弹层）；可再次点击开关或重试按钮。
  搜索中 GPU 失败会报错且**不会回退 CPU**，请重试或主动关闭 GPU 后用 CPU 搜索。
- **首次 GPU 启动较慢**：完整预检会编译 fast/strict/density OpenCL 程序（首次数秒至十余秒）；之后使用磁盘缓存。
- **结果与参考不同**：确认版本组、种子、中心/半径、Y 上限与搜索档；fast 档为 lossy。

更多细节见 [README](../README.md)、[release-notes-v0.5.14.md](release-notes-v0.5.14.md)、
[research/opencl-gpu-feasibility.md](research/opencl-gpu-feasibility.md) 与 [CHANGELOG.md](../CHANGELOG.md)。
