# 使用教程 · WitchFinder v0.5.6

适用版本：**WitchFinder v0.5.6（预览版，Windows 10/11 x64）**。
当前能力：Java 1.21–26.4（7 个版本组）原生精确筛选、Bedrock 0.14.0–26.71（17 组）刷怪球壳覆盖、
真实群系上色地图、OpenCL GPU 预筛（Java 原生精准档）。

> 更早的 v0.3.x / v0.4.0 界面截图与历史 QA 记录保留在 `docs/images`、`docs/qa-report.md` 与
> `docs/research`；当前版本行为以本页、`README.md`、`CHANGELOG.md` 与程序界面为准。

## 1. 启动前

- 系统：Windows 10/11 x64；解压便携包后双击 `WitchFinder.exe`。
- 必须保留整个目录：Qt DLL、`WitchFinder\`（QML 元数据）、`i18n\`、`WitchFinderBedrock.dll`、
  `licenses\`。不要只复制 exe。
- 不需要 JDK / Python / 安装器。OpenCL 加速使用系统显卡驱动自带的 `OpenCL.dll`；
  GPU 不可用时 GPU 开关禁用，搜索按显式选择的 CPU 模式运行（不会在 GPU 搜索中自动回退）。
- 游戏版本：Java 1.21–26.4（7 组，默认 26.4）；Bedrock 0.14.0–26.71（17 组，默认 26.60–26.71）。
  Java 1.20.6 及更早不支持；Bedrock 26.66 / 1.3 / 1.15 不存在。

## 2. 搜索工作台（Java 低 Y）

1. 平台选「Java」，选择版本组（26.3、26.4、26.2、1.21.x 等）。
2. 输入世界种子；设置中心 X / Z、半径（正方形半边长，按世界边界裁剪；Java 上限 30,000,000）。
3. 选择搜索档：
   - **原生精准档（默认）**：GPU 全程（预筛 + 收尾）或 CPU fast 预筛 + native exact 预测。
     候选发现是 **lossy**（可能漏候选）；GPU 开启时整条 fast 搜索在 GPU 内完成，不再把
     PSL/baseheight/gate/HPos 交给 CPU 逐候选收尾。
   - **完全穷举档**：枚举全部 placement candidate，仅用 lossless `gate263_precheck` 修枝，
     **不会漏候选**，但仅 CPU 且慢（大范围有 ETA、>60 秒确认与大范围守卫）。
4. 设置 Y 下限 / Y 上限（默认 −64 / −40）与最大结果数（默认 10；0 表示不限）。
5. 点击开始搜索。搜索期间可查看进度、取消；完全穷举档大范围会先要求确认。
6. 结果按 `(Y, X, Z)` 升序排序；点击结果行可复制 `/tp X Y Z`。
   默认种子 `-143551518615525778`、中心 0/0、半径 262144 → `(15008, −54, −2784)`。

### GPU 全程搜索（硬模式，无静默回退）

- **启动预检**：启动时后台完整预检（设备 + context/queue + fast 预筛 + strict PSL/RTree + density
  收尾内核）；期间界面显示「GPU 检测中…」，已保存的 GPU 偏好会阻止开始。预检通过后 GPU 开关才可用；
  预检失败则开关禁用且有效关闭，并显示原因。
- **选择即承诺**：`gpuEnabled` 只能在完整预检通过 + Java 原生精准档 + 非穷举时开启；运行中禁用。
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
  完全穷举档与 GPU 互斥（开始前阻止；不会悄悄清掉 GPU 请求）；Bedrock 目前 CPU-only，不使用 GPU。
- **精度边界**：GPU 的 63 列 baseheight 均值近似 exact HPos（全图 68 命中中 63 个 Y 精确、5 个差
  1–3；命中坐标集合与 v0.5.3 完全相同、0 误报；11 refs + target 的 Y 一致）。GPU fast 档不计算
  CPU-only early-risk flags。需要逐列 exact HPos / 风险标记时，关闭 GPU 用 CPU 原生精准档。
  v0.5.6 的 float32 swamp 快筛在全图边缘有极少数临界集合差异（见上）；默认范围与 11 refs / 68 hits
  完全保留。其他 seed 的 fast 档本来就 lossy，不能保证与 double fast / 穷举档逐候选一致。
- OpenCL 编译结果缓存到 `%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\`；首次完整预检需
  编译 fast/strict/density 程序（首次数秒至十余秒），之后加载缓存；预检在后台进行，不冻结窗口。
- 目标机（RX 6750 GRE 10GB / Ryzen 5 5600）实测（干净环境、缓存后）：默认范围 GPU 全程 **0.18 s**；
  全图 Y≤−40 **16.2 s**（hits 11）；全图 Y≤−10 **16.2 s**（hits 68）；oracle 320 小范围 **0.11 s**
  （33/33）。默认范围 CPU 仍为 0.314 s。其他硬件/首次冷启动会更慢。

### 搜索按钮与硬件面板动画（v0.5.6）

- **搜索按钮仍以真实进度为准**：WitchFinder 的 CPU/GPU 都有 `processed/total`，所以运行中始终是
  **整块背景填充 + 居中的两位小数百分比**；没有照搬 SlimeFinder 在 GPU 读不到百分比时的
  「静态背景 + 已用时」降级形态。填充上有一条按按钮宽度恒速扫过的拖尾高光（前缘硬切），只被当前
  进度边界裁剪；运行提示同时显示已用时间（`已用 mm:ss`）。进度填充/高光用圆角裁剪：左侧圆角与按钮
  一致、右端在真实进度处平切；小进度为胶囊形，100% 时四角圆角（v0.5.6 修复了运行中左侧被切成直角）。
- **取消**：搜索中把鼠标移到按钮上 → 整条变琥珀色「取消」（带扫光）；点击后显示「正在取消中…」
  直到引擎停止。取消不会进入空结果态。
- **空结果**：搜索完成、没有错误且结果为 0 时，按钮变为红色严重态「没有找到结果」，伴随红色填充
  淡入、中心光晕与警告图标弹出；失败/取消不会触发。修改种子、范围、版本等任意参数后自动恢复
  「开始搜索」；点击红色按钮可重新搜索。`最大结果数` 截断导致界面 0 行不是空结果（由搜索结果决定）。
- **硬件面板**：GPU 空闲时风扇静止淡显；GPU 搜索时全速旋转；切回 GPU 空闲时短暂起转自检一次。
  CPU 搜索时芯片由紫渐变为暖金（2.2 s），核心脉动，三条热浪错峰上升淡出；结束后渐退回空闲。
  搜索中开关锁定，底部显示「搜索中 · 模式已锁定」。配色仍为 WitchFinder 紫/金主题。
- 动画只改变表现，不改变搜索逻辑、GPU 硬契约或数据接口。

## 3. 结果、地图与 `/tp`

- 结果列表包含排名、Y、X / Z、early-risk 标记与 `/tp` 文本（CPU 原生精准档为 exact HPos；
  GPU fast 档的 Y 为 63 列 baseheight 均值近似，且不计算 early-risk flags）；
  点击行复制命令，粘贴到游戏聊天栏即可（Java；Bedrock 的 Y 使用 `~`）。
- `hposRisk()` / early-risk 标记来自 camp / trial / ruined portal / mineshaft / 其他 Beardifier 的保守包络；
  flagged 候选不应称为 certified exact，建议进游戏确认。
- 地图按当前版本、种子与范围绘制 y=63 真实群系颜色，叠加搜索框、命中点 / 覆盖球壳与图例；
  支持平移、缩放与「居中」。群系颜色仅用于参考，不参与搜索门。

## 4. Bedrock 覆盖搜索

- 平台选「基岩版」，选择版本组、种子、中心、半径与模拟距离 D（默认 4，可调 4–12）。
- 求解在给定范围内能覆盖最多沼泽小屋的单个 AFK 球壳方案（24 格内径；D 决定外径与 chunk 限制）。
- 96 格水平限制仅在 1.16–1.17.41、1.18、1.19 三组且 D≥6 时建模；1.20–1.20.41 子集未建模。
- 覆盖是**几何模型**：不模拟 Y / 地形 / 洞穴 / 真实刷怪与农场产出，非 BDS oracle；
  大簇为启发式，不保证全局最优；结果请进游戏验证。

## 5. 设置、GPU 面板与日志

- **通用**：主题、界面语言（简体中文 / 繁體中文 / English）。
- **搜索**：当前版本的范围、Y 区间、最大结果数、Java 搜索档等参数说明。
- **后端与 GPU**：GPU 加速开关、当前搜索后端、设备可用性 / 名称、逻辑核心 / 搜索线程、资源占用。
  「GPU 加速（OpenCL）」关闭后全部使用 CPU；完全穷举档 / Bedrock 不使用 GPU；GPU 不可用/大范围
  Y>0/穷举档会在开始前给出原因，不会自动降级。
- **日志 / 活动栏**：搜索进度、完成日志、后端提示；反馈与命令终端为预览功能。
- **高级**：恢复默认设置（会恢复浅色、GPU 开启、Java 26.4、中心 0/0、半径 262144、D=4，
  并清空当前结果；运行中不会生效）；检查更新仅访问 GitHub Releases。
- **帮助与教程**（F1）、**关于 WitchFinder**、**GPU 状态**、**低 Y 条件** 等弹层可从侧栏或顶栏打开。

## 6. 准确性与边界

- **fast / 原生精准档**：候选发现是 lossy 预筛；已知 11 公开参考点与 oracle 范围已对拍，
  但任意未知 seed 不保证与完全穷举档完全相同。
- **完全穷举档**：保证不漏 placement candidate；仍共用同一 exact 预测器；CPU-only，全图不可实际完成。
- **Java 版本**：7 组均为 native 精确档；26.4 高度 288,000/288,000 exact；旧 era 仍有
  1/288,000 列高度残余；Beardifier / stronghold 未逐列写回 HPos。
- **Bedrock**：见 §4，几何模型而非游戏内实测。
- 本工具是离线筛选辅助，不是官方生成验证；`/tp` 只是文本命令。

## 7. 故障排查

- **QML root failed to load**：缺少 `WitchFinder\` 或 Qt 插件，请解压完整 zip。
- **Bedrock 搜索失败 / 群系地图紫色**：缺少 `WitchFinderBedrock.dll`。
- **GPU 不可用 / GPU 搜索失败**：显卡驱动未提供 OpenCL 时 GPU 开关禁用（可查看 GPU 状态弹层原因）；
  搜索中 GPU 失败会报错且**不会回退 CPU**，请重试或主动关闭 GPU 后用 CPU 搜索。
- **首次 GPU 启动较慢**：完整预检会编译 fast/strict/density OpenCL 程序（首次数秒至十余秒）；之后使用磁盘缓存。
- **结果与参考不同**：确认版本组、种子、中心/半径、Y 上限与搜索档；fast 档为 lossy。

更多细节见 [README](../README.md)、[release-notes-v0.5.6.md](release-notes-v0.5.6.md)、
[research/opencl-gpu-feasibility.md](research/opencl-gpu-feasibility.md) 与 [CHANGELOG.md](../CHANGELOG.md)。
