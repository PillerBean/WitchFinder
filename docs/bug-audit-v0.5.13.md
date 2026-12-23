# WitchFinder v0.5.13 — Bug 只读审计汇总（审计快照；v0.5.14 已全部修复）

> **v0.5.14 更新（2026-12-23）**：本报告 25 项发现 + W-01 **已在 v0.5.14 全部修复**；逐项修复状态、测试与结果变化见
> [bug-audit-v0.5.14-fixes.md](bug-audit-v0.5.14-fixes.md)。以下保留 v0.5.13 审计快照原文（当时未修），供对照。

- 日期：2026-12-23；对象：v0.5.12 已发布代码 + v0.5.13 工作树（种子列表页移除中；未涉及被删页面）。
- 方式：两组独立**只读**审计（core/GPU/CPU/调度；UI/QmlBridge/日志/i18n/打包）+ 定向复现/探针；
  **不修任何 bug**、不改源码/测试/版本号（唯一由 lead 做的代码变更就是本版种子列表页移除本身）。
- 完整明细（每项含真实行号、触发条件、复现命令/证据、影响、建议修复方向、置信度、是否已知）：
  [core 附件](bug-audit-v0.5.13-core.md) · [app 附件](bug-audit-v0.5.13-app.md)。
- 证据/复现物：`_scratch/bug-audit-v0513/`（scratch，不发布）。部分 UI 项因只读 agent 无 CUA 授权，
  为严格代码/绑定路径证明（已标注）；其余有截图、日志或程序输出。
- **状态：全部未修，待排期。** 审计确认 v0.5.12 的 CPU erosion gate（B=1.10 数值上界成立）、GPU wrap 删除
  （坐标界安全）、动态 band 合并/取消/进度、GPU 全局 entrance buffer/probe 未发现新缺陷；已接受设计
  （GPU fast lossy、exhaustive CPU-only、GPU 失败不静默回退、日志默认关闭、反馈/日志按事件发生语言等）不算 bug。

## 结论速览

| ID | 级别 | 置信 | 一句话 | 建议优先级 |
|---|---|---|---|---|
| **CORE-01** | **P1** | 高（缺陷）/中（最终 hit 频率） | `java263_zoom.c` 5×5 角点表实际需要 6×6：栈越界读 + y=62 swamp mask 错误；实测 4/6561 chunks 高度图 ±1；fast/exhaustive 共用 | **下一轮优先修** |
| **CORE-02** | P2 | 高 | 前哨站频率校验把 chunk 坐标当 block 坐标（helper 再 `>>4`），保守风险标志漏报；实测 gate-pass 候选 risk 0→0x40 | 下一轮 |
| **CORE-03** | P2 | 高 | GPU 预检失败后 `deviceTried/tried` 永不重置：重试/恢复默认/关开开关仍返回旧错误，只能重启进程 | 下一轮（违背“可重试”承诺） |
| **CORE-04** | P2 | 高 | Java 搜索进行中 `SearchProgress.hits` 恒 0（`progressAdapter` 读未赋值 `result`）：运行中徽标/进度日志全程 0，完成才跳真实数 | 下一轮 |
| **APP-01** | P2 | 高 | `setPlatform()`/`setJavaSearchMode()` 改变 `gpuActive()` 却不发 `gpuChanged`：侧栏/GpuOverlay 显示旧后端（Java↔Bedrock、精准↔穷举） | 下一轮（绑定路径证明） |
| **APP-02** | P2 | 高 | 日志「详细」/「全部」为空控件：全仓无任何 `LogBus::debug` 调用，Detailed≡Brief、全部≡信息+ | 下一轮（功能未兑现） |
| APP-03 | P3 | 高 | 已保存语言在启动日志之后加载：英文 UI 的日志开头仍是中文且写“界面语言 zh_CN”（已实测） | 文案/i18n 批 |
| APP-04 | P3 | 高 | 多处 `LogBus` 事件裸中文绕过 `I18n::t`（GPU 检测开始/取消请求/恢复默认/关闭 GPU 等），英文日志中英混排 | 文案/i18n 批 |
| APP-05 | P3 | 高 | Help/LowY 仍写“0.65 s / 3.4 s 单线程”与已移除的 `final_get` 低 Y 代理（v0.5.12 实测 0.082–0.107 s / 12T、0.336–0.358 s / 1T） | 文案批 |
| APP-06 | P3 | 中 | Help 仍写“范围预设档位仍是预览/规划中”，与已实装 Java 快捷半径矛盾 | 文案批 |
| APP-07 | P3 | 中 | Help 写“仅保留 Y ≤ −40”，但 Y 上下限可编辑 | 文案批 |
| APP-08 | P3 | 中 | 更新检查错误文案未本地化（缺 tag_name 中文硬编码；网络错误 Qt 英文 errorString） | i18n 批 |
| APP-09 | P3 | 中 | 群系图例名称始终显示英文核心规范名（swamp/plains/deep_ocean），不随语言翻译 | i18n/体验 |
| APP-10 | P3 | 中 | 日志/进度 tab 自动跟硬编码 true，上滚查看旧内容会被 500 ms 刷新拉回底部 | 体验 |
| APP-11 | P3 | 中 | 运行时切语言后命令终端欢迎语不重译（只在构造时生成） | i18n 批 |
| APP-12 | P3 | 中 | `setPlatform()` 读入另一平台已保存半径时不校验，可把非法半径带回来阻塞搜索 | 边界 |
| APP-13 | P3 | 中 | GPU 检测中的正常等待被显示成搜索范围卡里的红色错误条，开始按钮写“缺少必要信息” | 体验 |
| APP-14 | P3 | 低 | 反馈 entries 有 2000 上限但 `feedbackLog_` 无上限；复制全部会包含列表已丢弃条目 | 边界 |
| APP-15 | P3 | 低 | 运行中终端 `seed <值>` 静默失败却回复“世界种子已设为 <旧值>。” | 体验 |
| APP-16 | P3 | 低 | 关闭窗口时析构 `join()` 进行中的 GPU 检测；冷启动会留下无窗口进程（暖缓存实测 1.60 s） | 体验 |
| APP-17 | P3 | 中 | 打包：`release-notes` 缺失时 `package.ps1` 静默跳过；`docs/images` 带已删页截图；`-SkipBuild` 不验 exe 版本/新鲜度（本版已建 release notes 并删 `screenshot-seeds.png`；脚本缺口未修） | 打包批 |
| APP-18 | P3 | 高 | smoke 全 `RESET_SETTINGS=1`、env-only、无运行中状态转移/点击 → 上述状态/持久化/文案问题全绿 | 测试改进 |
| APP-19 | P3 | 中 | `WITCHFINDER_LOG/LOCALE` 在 bridge 构造后生效：启动日志/初始 GPU 探针日志不能被 smoke 钩子捕获 | 测试改进 |
| CORE-05 | P3 | 高 | 陈旧注释：`java263_predictor.h` 仍称 native 搜索 not thread-safe（实际 TLS 并行）；`java263_opencl.cpp` 仍写 16384=24MiB/7 chunks（现 32768/48MiB→约 4 chunks） | 清理批 |
| CORE-06 | P3 | 中（待复核） | `rng.c` 与 GPU `next_int` 的 `u - v + (bound - 1)` 在 bound=24、u≥2³¹−8 时有符号溢出 UB（Java 依赖回绕）；全图理论约 51 次，未观察到实机错配 | 低概率复核 |
| W-01（workflow 实测补充） | P3 | 高 | `benchmarks/benchmark.ps1` 期望值过时：default/scaling/tiny `approxY=-55` 实际 `-54`；consistency 期望 33 hits 实际 10 → **8/60 FAIL**（≤v0.5.12 起 pre-existing）；`-WithBenchmark` 修好前不可用 | 工程批（先修测试期望） |

## 重点发现（摘要；完整证据见附件）

### CORE-01 — zoom 5×5 角点表越界，高度图/群系 mask 错误（P1）

- 位置：`src/core/worldgen/java263/java263_zoom.c:128` `int qb[5][5][2]`、`:132-133` 循环 `<5`、`:169` 索引
  `qb[bx-qx0][bz-qz0]`；实际 block→parent quart 范围是 `[4cx−1, 4cx+4]`（6×6）。
- 复现（参考种子 26.3，中心 938,−174，±40 chunks，6,561 chunks）：32,175 次越界角点选择
  （6,053 chunks 至少一次）；3,306/6,561 chunks 的 y=62 swamp mask 错误（12,297 cells）；
  用 scratch 6×6 副本替换后 **4 个 chunk 高度图 ±1**（903,−163 (15,5) 62→63；941,−152 (0,3) 62→63；
  961,−194 (14,7/8) 62→63；961,−201 (7,0) 63→62）。
- 影响：栈越界读 UB；y=62 水/地表材质错误→3×3 流体传播后高度图 ±1。`height263` 同时服务 fast 与 exhaustive，
  不属于可接受 lossy。已查 ±4096 chunks 的 65,565 candidate 与 11 refs 未观察到 gate/HPos 改变，
  **最终 hit 可见频率待更大范围评估**；但缺陷本身已证实。
- 建议方向：`qb` 扩为 6×6 + 循环 `<6`（修正注释/边界推导）；加 1–2 个已知高度差列的 oracle 回归；
  全图/大范围对拍 hits 与高度摘要。**未修**。

### CORE-02 — 前哨站频率坐标错位，风险标志漏报（P2）

- `java263_predictor.cpp:150-151` 把 chunk 坐标传给 `pillagerOutpostFrequency`，后者 `:77-80` 再 `>>4`
  （应传 block 坐标或 helper 不位移）。参考种子 200×200 chunks 的 11 个真实 outpost 漏 7 个；
  gate-pass 候选 4931,−3291 附近真实 outpost 4931,−3293：当前 `risk=0x0/hposRisk=0`，只修调用后 `0x40/hposRisk=1`。
- 当前 UI 未渲染 hposRisk 且生产 `certifiedOnly=false`，故 P2；但违反“保守风险标志”契约。**未修**。

### CORE-03 — GPU 预检失败后无法真正重试（P2）

- `java263_opencl.cpp:320,324,435,439` 的 `deviceTried/tried` 失败后不重置；`probe()` 遇 tried 直接返回旧错误。
- 复现：`WF_GPU_DISABLE=1` 首次 probe 失败；同进程改回 `0` 后 probe #2 仍返回旧错误
  `GPU disabled by WF_GPU_DISABLE`；UI“重试 GPU 检测”/恢复默认/关开开关均无效，要重启进程。
- 与 USAGE/release notes 的“可重试”承诺冲突。建议：失败缓存只缓存成功/或提供 reset 探测状态（线程安全），
  保留已编译 program 缓存。**未修**。

### CORE-04 — 运行中命中数恒 0（P2）

- `java263_search.cpp:693,708,755,771-775`：`progressAdapter` 捕获的 `result` 在 `searchNativeParallel/Gpu`
  返回后才赋值；`SearchProgress.hits` 中间回调始终 0。`live_hits_probe`：midEvents=2 全部 hits=0，完成回调=1。
- 影响 `qml_bridge.cpp:1286` 的 `liveHits_`、`SearchPage.qml:436` 运行中“0 个”、25/50/75% 进度日志/徽标；
  最终结果正确。建议：搜索实现内部把累计命中数写入进度回调参数（或在 adapter 前用 atomic/独立变量）；
  注意 GPU 阶段 `hits` 在 gate 前无法知，需按阶段语义处理。**未修**。

### APP-01 — 切换平台/搜索档后 `gpuActive` 不通知（P2）

- `qml_bridge.cpp:607-637`（`setPlatform`）与 `:710-721`（`setJavaSearchMode`）没 emit `gpuChanged`；
  `gpuActive()`（`:1735-1738`）依赖 `platform_/javaSearchMode_/mode_`；`resetSession()`（`:863-886`）仅
  `searchUsesGpu_==true` 才顺带发。启动后尚未搜索时 `searchUsesGpu_` 为 false → UI 停留旧值。
- 消费：`GpuOverlay.qml:14,60,74-79`（gpuNext）；`HardwareActivityPanel.qml:21-23,300-310`（previewGpu）。
  Java(GPU 开)→Bedrock：侧栏仍“GPU 全程加速已开启”同时第二行“Bedrock 仅 CPU”；GpuOverlay 大字 GPU + pill
  “Bedrock · 仅 CPU”；精准→穷举显示“下次搜索将使用 GPU（全程）”；Bedrock→Java 反向仍显示 CPU。
- 建议：在 `setPlatform`/`setJavaSearchMode`（及 `setMode`）比较旧/新 `gpuActive()/gpuSelectable()` 后 emit
  `gpuChanged`，并加非 GUI 桥接信号测试。**未修**。

### APP-02 — “详细”日志/“全部”过滤是空控件（P2）

- 全仓 `LogBus::debug` 只有定义/名称，**无调用点**；实际仅 INFO/WARN/ERROR。`Detailed` 仅多放行不存在的
  DEBUG；`全部`≡`信息+`。`test_core` 用合成条目测模式，所以全绿；`v0.5.11` release notes 将 Detailed=DEBUG+
  列为真实功能。
- 建议：补真实 DEBUG 事件（GPU 检测阶段、band 摘要、设置/语言、biome tile 等）或 UI 暂标“暂无额外事件”；
  加真实 app 启用详细档的 smoke/断言。**未修**。

### APP-03 / APP-04 — 英文 UI 日志仍中文（P3，已实测）

- `qml_bridge.cpp:168-177` 先 initLogging/启动日志/startGpuDetection，`:182-185` 才加载 saved `ui/language`；
  且 `:1215,1242,1615,1618,1753,1820` 等 LogBus 消息裸中文。实测英文 UI 日志前两行：
  `WitchFinder v0.5.13 启动 · 界面语言 zh_CN …`、`GPU 检测开始`；随后才出现英文 `GPU check passed…`。
- 建议：saved locale 解析/加载提前到 initLogging 前；裸中文包 `I18n::t` 并加 test_i18n 扫描；QA 钩子提前。
  **未修**。

### 其他（完整见附件）

- **文案陈旧**：APP-05（Help/LowY 0.65 s / final_get）、APP-06（范围预设仍规划）、APP-07（仅 Y≤−40）。
  本版只改了种子列表相关 Help 句；上述未修。
- **日志/体验/边界**：APP-08 更新错误未本地化；APP-09 图例英文；APP-10 自动跟随硬编码；APP-11 终端欢迎语不重译；
  APP-12 切平台不校验半径；APP-13 GPU 检测显示红错；APP-14 feedbackLog 不封顶；APP-15 运行中 seed 命令假成功；
  APP-16 关闭时 join GPU 检测（暖缓存 1.60 s）。
- **打包/测试**：APP-17（release notes 缺失静默跳过；`docs/images` 旧截图；`-SkipBuild` 不验版本/新鲜度；
  v0.5.13 已补 release notes 并删 `screenshot-seeds.png`，脚本两处未修）；APP-18（smoke 全 reset、env-only、
  无状态转移/持久化/点击 → 此类 bug 全绿）；APP-19（QA 钩子晚于构造，启动日志捕获不到）。
- **CORE-05/06**：陈旧注释；`nextInt` 拒绝采样溢出 UB（低置信待复核）。
- **W-01（不在原只读审计快照内；workflow agent 实测补充）**：`benchmarks/benchmark.ps1` 的期望值未随 v0.5.8–v0.5.12 更新——
  default/scaling/tiny 期望 `approxY=-55`、实际 `-54`；consistency threads 1/4/12 期望 **33 hits**、实际 **10 hits**；
  **8/60 FAIL**（`_scratch/workflow-v0513/benchmark-test1/logs/03-benchmark.log`）。不影响搜索本身，但使
  `selfcheck -WithBenchmark` 在打包前失败；**本轮未修**，先不要使用 `-WithBenchmark`，算法轮用 CLI/`_scratch/opt-harness`。

## 建议排期（仅建议，未实施）

1. **下一轮 hotfix（P1+真实 P2）**：CORE-01（高度图/越界，加 oracle 回归）→ CORE-02 → CORE-03 → CORE-04 →
   APP-01 → APP-02。修后跑 `selfcheck -Level standard` + 针对上述复现/新测试 + 全量 smoke + benchmark/hits 对拍。
2. **文案/i18n 批**：APP-03/04/05/06/07/08/09/11 + CORE-05；把 Help/About 的数字与版本一致作为发布门禁。
3. **体验/边界批**：APP-10/12/13/14/15/16。
4. **工程批**：APP-17（package 缺少 release notes 直接失败、校验 exe 版本/新鲜度、清理旧图/旧文件）、
   APP-18/19（持久化/状态转移 smoke、QA 钩子提前、金图 diff、LogBus 中文扫描）。
5. `_scratch/bug-audit-v0513/` 保留所有复现脚本/输出；可把关键复现转成 core 测试（CORE-01 高度列、CORE-02 risk、
   CORE-03 retry、CORE-04 live hits、APP-01 信号）——**本轮未改测试/代码**。
