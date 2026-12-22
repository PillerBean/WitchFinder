# WitchFinder v0.5.11 — 活动栏真实反馈/日志、Java 快捷半径、GPU 搜索帧率

发布日期：2026-12-23
上一版：v0.5.10

本版实现三件事：**活动栏的反馈与日志**（参考 SlimeFinder 的 FeedbackPanel / LogBus / LogPanel 行为）、
**Java 搜索范围快捷按钮**（位置参考 SlimeFinder）、以及**搜索期间界面动画帧率**（GPU 长搜索的 chunk 自适应）。
搜索算法、结果集与 GPU 硬契约不变（全图 68 / 11 hits 对拍通过）；CPU 路径无性能回退。

## 1. 活动栏：反馈与日志变成真实功能

进度与命令终端此前已是真实功能；本版替换最后两个占位 tab。

### 反馈（`ActivityDock` 反馈 tab）

- 真实事件流（非静态文本）：搜索开始/完成/取消/失败、GPU 检测通过/失败、GPU 关闭、参数阻止、
  语言加载失败、部分恢复默认、命令未知/阻止、日志启用失败等。
- 扁平时间序、按错误/警告/信息着色；**不含成功级**（进度与日志已覆盖）；活动栏「反馈」tab 显示
  警告+错误数量徽标（错误优先红色，否则琥珀色）。
- 「复制全部」复制 `HH:mm:ss [级别] 消息` 文本；「清空」清空列表与计数；最多保留 2000 条（丢弃最旧）；
  空态给出明确说明。
- `QmlBridge::feedbackEntries / feedbackWarningCount / feedbackErrorCount` 为真实数据；
  事件在真实生命周期路径产生（`start()`, `pollJob()`, GPU probe, `setLocale()`, `resetPreferences()`,
  `runCommand()` 等）。

### 日志（`ActivityDock` 日志 tab）

- 新 `app/log_bus.{h,cpp}`（纯 C++、线程安全、可单测）：
  - 默认 **Off**（不分配、不写盘）；开启后 **简要 = INFO+** / **详细 = DEBUG+**；
  - 内存环 10000 条 + 丢弃计数；`revision` 供 500 ms 节流刷新；
  - 每日文件 `<AppLocalDataLocation>/logs/performance-YYYY-MM-DD.log`（Windows 即
    `%LOCALAPPDATA%\PillerBean\WitchFinder\logs\...`），UTF-8，逐条 flush，跨日自动换文件，保留 7 天；
  - 目录/文件打开失败会回到 Off 并在面板显示 `logError`，不会伪装成已启用。
- 日志 tab：启用开关、简要/详细、级别筛选（全部/信息+/警告+/错误，只影响视图与复制）、
  复制当前筛选、清空内存缓冲（不删文件）、打开日志文件夹、自动跟随、状态行（级别 · 条数 · 丢弃 · 文件）、
  空状态/错误提示。`WITCHFINDER_LOG=1` / `WITCHFINDER_LOG_MODE=detailed` 是 QA 钩子。
- 记录内容（真实）：启动环境摘要、日志开关/级别、GPU 检测开始/结果、搜索参数（种子/平台/版本/
  中心/半径/模式/线程）、搜索完成/取消/失败/GPU detail、GPU 检测失败、语言失败和部分重置等；
  详细模式下可扩展 DEBUG 事件。搜索进度本身仍走活动栏「进度」流，不逐 tick 写日志。
- 持久化：`logging/enabled`（默认 false）、`logging/mode`（`brief`/`detailed`，默认 brief）。
  日志开关/级别控制在活动栏日志 tab（未在设置页重复加卡；设置页仍 3 类 4 卡）。
- 未做（仍属后续）：自定义日志目录、崩溃转储/IncidentLog、诊断包导出、日志保留天数/最大行数的用户配置
  （目前固定 7 天 / 10000）。

## 2. Java 快捷半径（参考 SlimeFinder 位置）

- 搜索范围卡「半径 R」输入框**正下方**（与 SlimeFinder 预设 pill 同位置）新增 4 个等宽 pill：
  **局部 10,000 / 附近 100,000 / 较大 2,000,000 / 全图 30,000,000 格**（顺序与值固定）。
- 点击立即把半径写入 `backend.radius`（走现有 setter / 校验 / 清结果规则）；当前半径匹配时高亮；
  Tooltip 显示「半径 N 格」；运行中禁用（置灰不可点）。
- **仅 Java**：`visible: !page.isBedrock`，Bedrock 不显示（其上限/语义不同）。
- 实测：点击「局部」→ `radiusJava=10000`；点击「全图」→ `radiusJava=30000000`；Bedrock 首屏无该行。
- 「全图」= 30,000,000（Java 上限，按世界边界裁剪）；「恢复默认」仍是 262,144。

## 3. GPU 搜索帧率：chunk 自适应（速度 ↔ 流畅度）

- 根因：v0.5.8 的 chunk=8192 减少阻塞同步、提高吞吐，但每次 `screenSwamp` dispatch 约 44 ms，
  在 AMD GPU 上与 Qt 合成竞争，导致按钮/进度动画掉帧。
- 本版 **长范围默认 chunk=2048**（每次 dispatch 约 3 ms）；**≤250M 网格单元（r≤3M 与默认范围）
  仍用 8192** 保留短搜索吞吐；`WF_GPU_CHUNK` 可强制覆盖（2 的幂，256–16384）。
- 实测（1280×860，窗口置顶避免 DWM 遮挡节流；`WITCHFINDER_FRAME_LOG` 仅统计搜索运行中 frameSwapped）：
  - GPU 全图 −10，chunk 2048：**avg 8.37 ms / p95 25 ms / p99 25 ms / max 49 ms / >33 ms 2 / >50 ms 0**，
    fps≈119.5；累计 1544 帧。
  - 同一场景鼠标悬停在「取消」按钮（触发 amber 取消层与扫光动画）：**avg 8.37 / p95 25 / max 49 /
    >33 ms 2 / >50 ms 0**。
  - 旧 chunk 8192：avg 27.7 ms / p95 100 ms / max 109 ms / >33 ms 137 / >50 ms 119（约 36 fps）。
  - CPU 自动 10 线程 r4M：avg 8.34 ms / p95 24 ms / >33 ms 0（不变）。
- 速度代价（本机 benchmark，缓存后）：
  | 负载 | v0.5.8 (8192) | **v0.5.11 (自适应)** |
  |---|---:|---:|
  | GPU 全图 −10（68 hits） | 11.47 s | **13.32 s**（frame probe 12.86 s） |
  | GPU 全图 −40（11 hits） | 11.08 s | **12.95 s** |
  | GPU r10M −10（12 hits） | 1.51 s | **2.27 s** |
  | GPU r3M −10（1 hit） | 0.333 s | **0.336 s**（仍 8192） |
  | GPU 默认范围 −10 best | 0.154 s | **0.155 s**（仍 8192） |
  - 全图 hits 68/11、坐标与 Y 与 v0.5.8 完全一致（基准对拍 OK）。若追求最大吞吐可 `WF_GPU_CHUNK=8192`
    （全图约 11.7 s，但帧率回落约 36 fps，按钮动画不再流畅）。
- 说明：本机实测；不同 GPU/驱动/桌面合成器下帧间隔会不同，但 2048 的 dispatch 粒度优势应可迁移。

## 4. 验证

- core：**2617 PASS**（v0.5.8 2589 + 28 条 LogBus 断言：默认 Off 不记录、目录失败显式报错、Brief 过滤
  DEBUG、Detailed 包含 DEBUG、每日文件落盘、清空只清内存、10000 环 + dropped、Off 后不记录）。
- UI static：**141 PASS**（新增：活动栏真实反馈/日志绑定与无占位文案、QmlBridge feedback ring/LogBus、
  真实事件接线、快捷半径值/顺序/位置/Java-only、GPU 自适应 chunk；剩余 preview/planned marker 29，
  阈值 28）。
- i18n：**25 PASS（648 条）**（新增 43 条活动栏/反馈/日志/预设/日志事件文案，三语补齐）。
- 最终 dist smoke：**501 checks / 71 scenarios PASS**（原 69 + `smoke-71-activity-feedback-gpu-fail`、
  `smoke-72-activity-log-enabled`；71 张截图两两不同、stderr 全空；`smoke-21/22` 重截真实反馈/日志）。
- 人工实测：快捷半径点击（10000/30000000）；Bedrock 无预设行；日志默认关闭态/启用态；`WITCHFINDER_LOG=1`
  实际写入 `performance-YYYY-MM-DD.log` 并显示 GPU/搜索/完成条目；GPU 失败反馈显示错误徽标与条目；
  GPU 帧探针（普通/悬停取消）；CPU 帧探针；`gpu-full-m10/m40`、`gpu-r3m-m10`、default/r10M benchmark。
- 回归：v0.5.8 的 CPU/GPU 算法与 v0.5.9 设置页/重置语义、v0.5.10 移除验证占位均保持；core 全绿、probe PASS。

## 5. 边界

- 日志只在内存与本地文件；不联网、不收集遥测；默认关闭。反馈与日志事件在发生时按当时界面语言生成
  （切换语言不会重译旧条目）；日志模块固定简体中文诊断文本与英文级别标签（`INFO/WARN/ERROR/DEBUG`）。
- 快捷半径只改半径，不改中心/版本/Y/搜索档，也不新增「默认搜索配置」持久层。
- `r10M`/全图 GPU 比 v0.5.8 慢约 0.76 s / 1.85 s，是换取 UI 流畅度的明确取舍；短范围保持原速度。
  需要极限吞吐可用 `WF_GPU_CHUNK=8192`。
- 活动栏的日志设置仅在日志 tab；没有加回设置页占位/假开关；自定义日志目录、崩溃诊断等仍未做。
