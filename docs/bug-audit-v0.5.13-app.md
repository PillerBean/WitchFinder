# WitchFinder v0.5.13 — UI / QmlBridge / 日志 / i18n / 打包 只读审计

> **v0.5.14 更新**：本报告 APP-01~19 已全部修复（APP-18 测试盲区已补 core/static/bridge/offscreen smoke）；逐项状态/测试见 [bug-audit-v0.5.14-fixes.md](bug-audit-v0.5.14-fixes.md)。以下为 v0.5.13 审计快照（当时未修）。

- 审计 agent：`bug-audit-app`（task-30）
- 审计快照：**2026-12-23 12:36 +08:00**；基线 `a139e42` + lead 正在进行的 v0.5.13 工作树（`CMakeLists.txt` / `kAppVersion` 已为 0.5.13，SeedsPage 已删，i18n 594 条）。
- 方式：只读代码审计 + 定向静态检查 + 2 次定向 GUI 启动（未跑完整 smoke，未改源码/测试/docs/版本号，未做任何 git 写操作）。
- 运行所写文件仅：`_scratch/bug-audit-v0513/app.md`、`app-evidence.txt`、`startup-log-en.png`、`close-during-probe.png`、`test-i18n-output.txt`、`i18n-build/`、`localappdata/`、`qsettings-before.reg`。
- 不重复的已接受设计：日志默认关闭；反馈/日志逐条按事件发生时语言；lossy fast 档；`resetPreferences` 只重置主题/语言/线程 + Java 重检 GPU（Bedrock 保留 GPU 偏好）；`WITCHFINDER_PAGE=2 → 设置页` 兼容；Bedrock 仅 CPU；GPU 失败不静默回退 CPU。

> 运行时限制：本会话为 delegated subagent，CUA 的应用授权不可用（`APP_APPROVAL_UNAVAILABLE`），因此无法做真实点击的运行时复现；APP-01/APP-10/APP-12 等为严格的代码路径/绑定依赖证明，其余带“运行时”字样的证据均已实际执行（截图 + 日志文件）。`build\bin\Release\WitchFinder.exe` 是 12:28:21 重建的 v0.5.13，可直接用于复现。

## 结论速览（按优先级）

| ID | 级别 | 置信 | 一句话结论 |
|---|---|---|---|
| APP-01 | **P2** | 高 | 切换平台 / 搜索档位时 `gpuActive` 变化却不发 `gpuChanged`：GPU 状态弹层、侧栏硬件面板会继续显示旧后端，与实际本次/下次搜索矛盾 |
| APP-02 | **P2** | 高 | 日志「详细」档和「全部」过滤器没有实际效果：全仓没有任何 `LogBus::debug` 调用 |
| APP-03 | P3 | 高 | 已保存的界面语言在启动日志之后才加载：英文 UI 的日志前两行仍是中文，且写着“界面语言 zh_CN”（已实测截图/日志） |
| APP-04 | P3 | 高 | 多处 `LogBus` 事件字符串硬编码中文、绕过 `I18n::t`（如“GPU 检测开始”），英文 UI 的日志中英混排（已实测） |
| APP-05 | P3 | 高 | 帮助/条件说明仍写 v0.5.8 时代性能“约 0.65 s / 3.4 s 单线程”和已移除的 `final_get` 低 Y 代理 |
| APP-06 | P3 | 中 | 帮助仍写“范围预设档位仍是预览 / 规划中，不会产生结果”，而 Java 快捷半径 pills 已实装并可正常参与搜索 |
| APP-07 | P3 | 中 | 帮助写“仅保留 Y ≤ −40 的候选”，但 Y 上限/下限均可编辑（−64..320），实际并非固定 −40 |
| APP-08 | P3 | 中 | 更新检查失败文案未本地化：缺 `tag_name` 是硬编码中文，网络错误是 Qt 英文 `errorString()` |
| APP-09 | P3 | 中 | 群系图例名称永远显示核心层英文规范名（`swamp` / `plains` / `deep_ocean`），zh_CN/zh_TW 不翻译 |
| APP-10 | P3 | 中 | 日志/进度 tab 的自动跟随是硬编码 `true`（反馈 tab 才有 `atYEnd` 跟随开关）；用户上滚查看旧日志时会被 500 ms 刷新反复拉回底部 |
| APP-11 | P3 | 中 | 运行时切换语言后，命令终端首屏欢迎语不重新翻译（`terminalBuffer_` 只在构造时生成一次）；`WITCHFINDER_LOCALE` 下同样中文 |
| APP-12 | P3 | 中 | `setPlatform()` 读入另一平台已保存半径时不校验；在半径框清空/输入超限后切平台，会把非法半径带回来并阻塞搜索 |
| APP-13 | P3 | 中 | GPU 检测中的正常等待被渲染成“搜索范围”卡内的红色错误条，同时开始按钮写“缺少必要信息” |
| APP-14 | P3 | 低 | `feedbackEntries_` 有 2000 条上限，但 `feedbackLog_` 无限增长；“复制全部”会包含列表里已丢弃的条目 |
| APP-15 | P3 | 低 | 搜索运行中在终端执行 `seed <新值>`：静默被忽略，却返回“世界种子已设为 <旧值>。” |
| APP-16 | P3 | 低 | 关闭窗口/截图退出时析构 `join()` 正在进行的 GPU 检测线程；冷启动编译内核期间会留下无窗口进程（实测暖缓存 1.60 s；文档称冷启动数秒–十余秒） |
| APP-17 | P3 | 中 | 打包：`release-notes-v0.5.13.md` 不存在时静默跳过；`docs/images` 整目录复制仍带已删页面 `screenshot-seeds.png`；`-SkipBuild` 不校验 exe 版本与 zip 名一致 |
| APP-18 | P3 | 高 | 测试盲区：所有 smoke 场景都 `RESET_SETTINGS=1`（不测持久化/已保存语言）；env-only（不测运行中状态转移）；PAGE=2 只静态正则；旧文案/性能数字全部通过 144 条静态检查 |
| APP-19 | P3 | 中 | QA 钩子应用顺序：`WITCHFINDER_LOG=1` / `WITCHFINDER_LOCALE` 在 `QmlBridge` 构造之后才生效，启动日志与初始 GPU 探针日志不能被 smoke 的日志场景捕获 |

---

## P2

### APP-01 [P2][高] 平台 / 搜索档位切换后 `gpuActive` 不通知，GPU 状态 UI 停留在旧值

**位置**
- `src/ui/qml_bridge.cpp:607-637`（`setPlatform` 末尾 632-636 只 emit `platformChanged/versionChanged/rangeChanged/bedrockSimDistanceChanged/stateChanged`，**没有 `gpuChanged`**）
- `src/ui/qml_bridge.cpp:710-721`（`setJavaSearchMode` 只 emit `javaSearchModeChanged/rangeChanged/stateChanged`，**没有 `gpuChanged`**）
- `src/ui/qml_bridge.cpp:1735-1738`（`gpuActive()` 依赖 `platform_`、`javaSearchMode_`、`mode_`）
- `src/ui/qml_bridge.cpp:863-886`（`resetSession()` 仅当 `searchUsesGpu_ == true` 才 emit `gpuChanged`，即只有“刚跑过一次 GPU 搜索”时才顺带纠正）
- `src/ui/qml_bridge.h:124-125`（`gpuActive` / `gpuSelectable` 的 NOTIFY 是 `gpuChanged`）
- 消费绑定：`src/ui/qml/components/GpuOverlay.qml:14` `gpuNext: backend.gpuActive`、`:60`（当前后端大字）、`:74-79`（“下次搜索将使用 GPU（全程）”）；`src/ui/qml/components/HardwareActivityPanel.qml:21-23` `previewGpu: backend.gpuActive` / `gpuView: previewGpu || gpuDetecting`、`:300-310`（文本）、`:124-125`/`:217-218`（GPU/CPU 图案切换）、`:347-355`（CPU/GPU 标签高亮）

**触发（任一，且 `searchUsesGpu_ == false`：启动后、或任何会 resetSession 的参数改动之后——这是绝大多数时间）**
1. Java 工作台、`search/gpuEnabled=true`、GPU 可用；等启动探针通过（`gpuActive` 由 `gpuChanged` 正确刷成 true）→ 切到 Bedrock（`setPlatform(1)`）。
2. 同上，在 Java 工作台从“原生精准档”切到“完全穷举档”（`setJavaSearchMode(1)`）。
3. 反方向：启动在 Bedrock（GPU 偏好 true、探针通过；`gpuActive` 为 false），切回 Java。
（只有“刚跑完一次 GPU 搜索且随后没改任何参数”时 `searchUsesGpu_` 为 true，`resetSession()` 会顺带 emit `gpuChanged` 而自愈；一旦改过参数又回到受影响的常见状态。）

**为什么不会自愈**：`gpuActive` 的读值确实变了，但 QML 绑定只在 `gpuChanged` 时重新求值；`previewGpu`/`gpuNext` 都只读 `backend.gpuActive`。`setPlatform`/`setJavaSearchMode` 里的 `resetSession()` 只有 `searchUsesGpu_` 为 true 才 emit `gpuChanged`；启动后尚未搜索时它是 false。下一次 `gpuChanged`（切开关/重新检测）才会纠正。

**影响（运行时预期，代码路径）**
- Java→Bedrock：侧栏硬件面板仍显示 GPU 图案/“GPU 全程加速已开启”，同一面板第二行却写“Bedrock 覆盖搜索 · 仅 CPU”；`GpuOverlay` 当前后端大字为 **GPU**，而状态 pill 为“Bedrock · 仅 CPU”。
- Java 精准→完全穷举：`GpuOverlay` 的 pill 命中 `root.gpuNext` 分支，显示“**下次搜索将使用 GPU（全程）**”，而副标题同时说“完全穷举档仅使用 CPU · GPU 开关已保留”；侧栏 `exhaustiveCpu` 文字虽优先显示正确，图案仍走 GPU。
- Bedrock→Java：仍显示 CPU 模式/“CPU 多线程”，但 `gpuEnabled && gpuAvailable`，下一次搜索实际会走 GPU；`SettingsPage` 因为先读了 `platform`，同一时刻显示“已开启”，两个界面互相矛盾。
- 这不影响搜索结果本身，但会直接误导“下一次搜索用 CPU 还是 GPU”。

**建议方向**：在 `setPlatform`、`setJavaSearchMode`（以及未使用的 `setMode`）在 `gpuActive()/gpuSelectable()` 可能变化的路径上 emit `gpuChanged()`；把 `gpuChanged` 的触发条件从“`set*` 各自记得发”改成集中比较；加一个非 GUI 的桥接测试：记录 `gpuActive()` 改变前后 `gpuChanged` 次数。QML 也可让 `previewGpu`/`gpuNext` 额外依赖 `backend.platform` 与 `backend.javaSearchMode` 作为防御。

**是否已知**：未在 `docs/qa-report.md`、release notes、CHANGELOG 或静态/冒烟断言中见到；新发现。`test_ui_static.ps1:348,356` 只检查属性存在和 QML 使用 `backend.gpuActive`，不检查 NOTIFY。

---

### APP-02 [P2][高] 日志「详细」档与「全部」过滤器是空控件：全仓没有任何 DEBUG 日志

**位置**
- `src/ui/qml/components/ActivityDock.qml:446-453`：`model: [简要, 详细]` → `backend.logMode`；`:507-508` 展示当前档位；`:454-462` 过滤器 `[全部, 信息+, 警告+, 错误]`。
- `src/app/log_bus.cpp:191`：`if (s.mode == LogMode::Brief && level < Info) return;`——Detailed 只是放行 `Debug`；`:237` `LogBus::debug()` 定义。
- `src/ui/qml_bridge.cpp:971-977`：`applyLogMode` 仅把 `logMode_` 映射到 `LogMode::Detailed/Brief`；`:999-1001` 的过滤器“全部”=不过滤、“信息+”= `>= Info`。
- 全 `src/` 检索 `LogBus::debug|LogLevel::Debug`：只有 `log_bus.cpp:67`（name）和 `:237`（定义）。**没有任何调用点**。

**触发**：任何时刻启用日志 → 切到「详细」→ 观察日志内容和文件：内容与「简要」只有“日志级别切换为详细/简要”这一行不同。过滤器「全部」与「信息+」也永远等价（实际只有 INFO/WARN/ERROR 进入 ring）。

**证据**
- 上文 grep 结果；`test_core.cpp` 对 Brief/Detailed 的断言用合成日志条目，因此测试能过，但产品代码没有 DEBUG 事件。
- v0.5.11 release notes 将“Detailed=DEBUG+”列为真实功能；用户会期待详细档给出更细的排查信息（GPU 分阶段、线程/band、设置变更等）。

**影响**：一个对用户可见的日志能力实际是 no-op；排查问题时“详细”不提供更多信息，且“全部/信息+”无区别。不是数据错误，但属于功能未兑现。

**建议方向**：补真实 `LogBus::debug(...)` 事件（例如 GPU probe 阶段、region/band 调度摘要、QSettings 保存、locale 解析、biome tile 命中/失败等），并加一条“真 app 启用详细档能看到 DEBUG 行”的 smoke；或者在 UI 上暂不提供/标注“详细（暂无额外 DEBUG 事件）”。静态检查可加“若 UI 暴露 Detailed，则至少存在 N 个 LogBus::debug 调用点”。

**是否已知**：未在已接受设计/文档中见到“DEBUG 暂无事件”的说明；新发现。

---

## P3 — 日志 / i18n（与运行时证据）

### APP-03 [P3][高] 已保存的界面语言在启动日志之后才加载：英文 UI 的日志开头仍是中文，且“界面语言”字段错误

**位置**
- `src/ui/qml_bridge.cpp:168-177`：构造中 `initLogging()` → `LogBus::info(I18n::t("WitchFinder v%1 启动 · 界面语言 %2 ..."))` → `startGpuDetection()`。
- `src/ui/qml_bridge.cpp:182-185`：**之后**才读取 `ui/language` 并 `I18n::instance().load(savedLocale)`。
- `src/ui/qml_bridge.cpp:208-209`：`terminalBuffer_` 在这之后生成（所以“已保存语言”的终端欢迎语恰好正确；运行时切语言见 APP-11）。
- `src/main.cpp:64` 先 `I18n::initialize()`（系统语言）；`src/main.cpp:81-83` 的 `WITCHFINDER_LOCALE` 更晚（在 `QmlBridge` 构造之后）才 `setLocale`。

**触发**
1. 系统语言 zh_CN，QSettings 保存 `ui/language=en`、`logging/enabled=true`（真实用户切过英文并开过日志），启动程序。
2. 或 QA：`WITCHFINDER_RESET_SETTINGS=1 WITCHFINDER_LOCALE=en WITCHFINDER_LOG=1`（`LOG` 也晚于构造，见 APP-19）。

**证据（已实测）**
- 用 `build\bin\Release\WitchFinder.exe`（v0.5.13）在 `ui\language=en`、`logging\enabled=true` 下以 `WITCHFINDER_ACTIVITY=1 WITCHFINDER_ACTIVITY_TAB=2 WITCHFINDER_SHOT=... WITCHFINDER_SHOT_DELAY=4500` 启动；截图英文 UI，但日志 tab 首两行：
  - `12:29:48 [INFO] WitchFinder v0.5.13 启动 · 界面语言 zh_CN · 逻辑核心 12 · GPU 偏好 已开启`
  - `12:29:48 [INFO] GPU 检测开始`
- 同一个日志文件随后出现英文 `GPU check passed: ... switched to GPU mode.`（说明 saved locale 生效了，只是顺序晚于启动日志）；12:34:49→12:34:50 的一次运行同样复现。
- 证据文件：`startup-log-en.png`、`app-evidence.txt`（含日志原文）。

**影响**：日志/文件开头与实际 UI 语言不一致（中英混排）；“界面语言 zh_CN”字段对排查用户环境是错误信息；日志用于反馈/问题时需额外解释。

**建议方向**：构造时把 saved-locale 解析/加载提前到 `initLogging()` 和首条 `LogBus::info` 之前（`I18n` 已在 `main` 初始化，加载 saved locale 无需 QML）；或把启动日志挪到 saved locale 加载之后。QA 侧把 `WITCHFINDER_LOG/LOCALE` 也提前（见 APP-19）。

**是否已知**：未在 docs/QA 中发现；新发现。

---

### APP-04 [P3][高] 多处 LogBus 消息硬编码中文，绕过 `I18n::t`：英文界面日志中英混排

**位置**（`src/ui/qml_bridge.cpp`）
- `:1215` `LogBus::warning(logUtf8("GPU 已开启但完全穷举档仅使用 CPU"));`
- `:1242` `LogBus::info("收到取消请求");`
- `:1615` `LogBus::info("已恢复默认设置（主题/语言/搜索线程）");`
- `:1618` `LogBus::warning("恢复默认设置时界面语言加载失败，已保留当前语言");`
- `:1753` `LogBus::info("GPU 检测开始");`
- `:1820` `LogBus::info("GPU 加速已关闭");`
- `:1122` `LogBus::error("start: buildConfig failed");`（正常路径难触发）
- 对照：同一批事件里 `GPU 检测通过`（`:1789-1797`）、`搜索完成`（`:1481`）等是 `I18n::t` 并已翻译。

**触发/证据（已实测）**：英文 UI 下启动（saved locale=en）→ 日志第一行是中文“WitchFinder … 启动 …”，第二行固定是中文“GPU 检测开始”（见 APP-03 的截图）；同一个英文运行里随后的“GPU check passed: … switched to GPU mode.”是英文。即同一文件内同一事件族一半中文一半英文。

**影响**：英文/繁中用户截日志、提 issue、复制给他人时得到中英混排；也不满足项目“外部 .qm 管理所有 UI 文案”的 i18n 模型（`test_i18n` 只检查 `I18n::t(...)` 字面量，抓不到裸 `LogBus::info("中文")`）。

**建议方向**：给上述调用统一包 `I18n::t(...)` 并补 en/zh_TW 词条（或统一改为英文技术日志并在 UI 注明日志为英文）；在 `test_i18n.ps1` 增加“LogBus::(info|warning|error|debug) 的字符串实参不得含 CJK 且不得裸传中文”的检查。

**是否已知**：未在已接受设计中出现；新发现。

---

### APP-14 [P3][低] 反馈列表 2000 条封顶，但 `feedbackLog_` 不封顶：复制内容会多于列表，且字符串无限增长

**位置**
- `src/ui/qml_bridge.cpp:900-924`：`feedbackEntries_` 超过 2000 条时 `takeAt(0)` 丢弃并维护计数（`:912-916`）；而 `feedbackLog_`（`:920-922`）**只追加、从不裁剪**。
- `src/ui/qml_bridge.cpp:1079-1085`：`clearFeedback()` 两者一起清。
- `src/ui/qml/components/ActivityDock.qml:334-339`：“复制全部”复制的是 `backend.feedbackLog`（`Copy all` 应复制当前反馈集）。
- `:357` ListView 的 model 是 `feedbackEntries`（封顶后的集）。

**触发**：用终端反复制造告警（例如每次 `start` 缺种子 / 未知命令）或用多轮搜索累计 >2000 条反馈；此后列表只显示最后 2000 条，但“复制全部”仍包含已被丢弃的更早条目；`feedbackLog_` 随事件数无界增长（每条几十到上百字节，5000 条约数百 KB 级，长会话更多）。

**影响**：复制文本与可见列表不一致（用户以为复制的是当前反馈）；内存/每次复制开销随事件数无上限增长。与注释“counts always describe the entries still shown”的意图不一致。

**建议方向**：在 `addFeedback` 丢弃条目时同步从 `feedbackLog_` 去掉对应首行（或直接把 `feedbackLog_` 由 `feedbackEntries_` 派生/按 2000 条封顶），并把上限作为可测试常量；smoke 难触发，可加 core/probe 级单测。

**是否已知**：未在文档中作为已接受行为出现；新发现。

---

### APP-15 [P3][低] 终端 `seed <值>` 在搜索运行中被静默忽略，却回复“世界种子已设为 <旧值>。”

**位置**
- `src/ui/qml_bridge.cpp:2032-2036`：`if (cmd == "seed") { ... setSeed(arg); return I18n::t("世界种子已设为 %1。").arg(seed_); }`
- `src/ui/qml_bridge.cpp:593-595`：`setSeed()` 第一行 `if (running_ || cancelling_) return;`。

**触发**：搜索运行中，在活动栏命令终端输入 `seed 12345`（或 `seed <当前 seed>`）。`setSeed` 无操作；返回文本用的是 `seed_`（旧值），不提示正在运行。若当前 seed 为空则返回“世界种子已设为 。”。相同情况下 `start`/`cancel`/`clear` 都有明确的运行中提示，只有 `seed` 没有。

**影响**：终端用户以为种子已改，实际未改；不造成数据错误，但命令反馈错误。

**建议方向**：`seed` 分支先检查 `running_ || cancelling_`，返回“搜索进行中，暂时不能修改种子。”；或用 `arg` 显示被拒绝的目标值；同时 `start` 的 blocked 分支可与 `start()` 一致地设置 `errorKind`。

**是否已知**：未在 QA 记录中发现（`test_ui_static` 只检查 9 个命令均实现）；新发现。

---

## P3 — 文案陈旧 / 不一致（未改）

### APP-05 [P3][高] 帮助与条件说明仍写 v0.5.8 时代的性能数字，并引用已移除的 `final_get` 低 Y 代理

**位置**
- `src/ui/qml/components/HelpOverlay.qml:42`
- `src/ui/qml/components/LowYConditionOverlay.qml:114`（同一段文字复制两处）
- 原文：`“默认范围（种子 -143551518615525778、中心 0,0、半径 262,144）下，原生精准档为 Y −54，约 0.65 s（12 线程）/3.4 s 单线程（erosion 早退 + final_get 低 Y 代理 + TLS 并行）；……”`

**证据**
- `docs/release-notes-v0.5.12.md:15-16`：default −40 best **0.082 s** / median **0.107 s**（12 线程）；`:55`：1T default **0.336–0.358 s**。即 12 线程差距约 8×、单线程约 10×（同一台 Ryzen 5 5600 + RX 6750 GRE，机器与帮助提到的环境一致）。
- `README.md:352` 与 `docs/USAGE.md:36`：v0.5.8 起“旧 CPU 在 −40<Y≤0 的 `final_get` 探针已移除（与 GPU 一致，仍为 lossy fast）”。帮助仍把 `final_get 低 Y 代理` 当作当前机制，与 README/USAGE 矛盾。
- `HelpOverlay.qml:28` 还把 `26.4` 列在“新→旧”列表的最后并说默认取最新组 26.4（轻微格式问题，可顺带）；不是主要点。

**影响**：用户/评测引用帮助里的数字会得到与当前版本差一个数量级的性能描述；机制描述（erosion 早退、final_get、TLS）也与 v0.5.12 的 5 项 CPU 优化不一致（corner cache / dynamic band / inline floor / perm-lerp 等）。属于误导性旧文档而非功能错误。

**建议方向**：改为引用最新 release notes（或只给“约 0.08–0.11 s / 12 线程；单线程约 0.34 s，机器相关”并注明测量条件），同步机制列表；如果不想每次版本改数字，直接移除硬编码数字、链接 `release-notes-v0.5.12.md`。

**是否已知**：用户任务中已点名“Help 还写约 0.65s/3.4s”，作为 P3 候选；未修。

---

### APP-06 [P3][中] 帮助仍写“范围预设档位仍是预览 / 规划中，不会产生结果”，与已实装的 Java 快捷半径冲突

**位置**：`src/ui/qml/components/HelpOverlay.qml:32`。
**对照实现**：`src/ui/qml/pages/SearchPage.qml:54-61` 定义 `rangePresets`（局部 10000 / 附近 100000 / 较大 2000000 / 全图 30000000）；`:1170-1212` 渲染为半径输入框下方 pills，`onClicked: backend.radius = modelData.value`；`onToggled` 不是 not-wired；`setRadius` 会 `resetSession()` 并立即参与后续 `buildConfig`，点击后确实能产生结果。v0.5.11 release notes §2 与 README 明确“Java 快捷半径”已上线并人工点击实测。

**触发**：打开“帮助与快速开始”→“当前版本（v0.5.13）提供什么”→ 读到该句；回到工作台可选“全图”等并立即搜索成功。

**影响**：文案把已可用功能说成“预览 / 规划中，不会产生结果”，用户可能不敢点 pills，或误以为快捷半径是假的。也可能是“范围预设档位”本指另一项（保存自定义范围档），与快捷半径并非同一功能——但当前 UI 没有第二个“范围预设”概念，README/architecture 仍把“范围预设”列为未实装，建议明确区分，否则就是自相矛盾。

**建议方向**：改成“快捷半径（局部/附近/较大/全图）已可用，点击即改半径并参与搜索；自定义范围预设档仍未实装”。同步清理 README/USAGE 中“范围预设仍规划”的泛称，或明确它指自定义预设而非快捷半径。

**是否已知**：用户任务点名为 P3 候选；未修。

---

### APP-07 [P3][中] 帮助写“仅保留 Y ≤ −40 的候选”，但 Y 上下限都可编辑

**位置**：`src/ui/qml/components/HelpOverlay.qml:28`（“...均使用原生精确档。仅保留 Y ≤ −40 的候选，按...”）。
**对照**：`src/ui/qml/pages/SearchPage.qml:1225-1250` 的 `yMinField` / `yMaxField` 默认 −64 / −40，`onTextChanged` 即写回 `backend.lowYMin/lowYMax`，范围 −64..320；`LowYConditionOverlay.qml:124` 明确写“默认 [−64, −40]，两栏均可填写”；`qml_bridge.cpp:804-810` 也按用户值校验后传给搜索。实际搜索保留的是 `[lowYMin, lowYMax]`（默认 ≤ −40，并非固定）。

**触发**：打开帮助读该句；在 Y 上限填 `0` 后可搜到 Y 在 (−40, 0] 的候选。

**影响**：误导用户认为 Y 上限固定 −40、不知道可调；属于 stale copy。建议改为“默认 Y ∈ [−64, −40]（两栏均可改）”。

**是否已知**：未在任务中单独点名；同属 Help 文案陈旧。

---

### APP-08 [P3][中] 更新检查的错误详情未本地化

**位置**
- `src/ui/qml_bridge.cpp:1920`：`updateMessage_ = QStringLiteral("GitHub API 返回的 Release 信息缺少 tag_name。");`（硬编码中文，未 `I18n::t`）
- `src/ui/qml_bridge.cpp:1934-1938`：`updateMessage_ = reply->errorString();`（Qt 英文；缺省兜底 `HTTP %1` 也是硬编码中文）
- `src/ui/qml/components/UpdateOverlay.qml:46-48`：`stateDetail()` 直接显示 `backend.updateMessage`，不再走 `qsTranslate`。
- 对照 `:1928-1932` 的 404 noRelease 走 QML 翻译；只有错误详情混合。

**触发**：英文 UI 下断网/超时/证书错误 → 显示 English Qt error（可接受）；英文 UI 下收到 200 但 JSON 缺 `tag_name` → 显示中文；中文 UI 下网络错误 → 中文标题 + 英文 `errorString()`。`QNetworkRequest` 默认 30 s 超时，非无限等待（已查 `qnetworkrequest.h` `DefaultTransferTimeoutConstant=30000`，不是 bug）。

**影响**：更新错误状态中英混排；低概率 API 异常时最明显。

**建议方向**：给 `updateMessage_` 的固定中文改用 `I18n::t`；网络错误映射成翻译后的通用原因（如“无法连接 GitHub，请检查网络/代理”），原始 `errorString()` 仅作详情/日志；`HTTP n` 同样 i18n。`test_i18n` 可扫描 `QStringLiteral("…中文…")` 的 user-facing 字符串。

**是否已知**：未在 QA 中发现；新发现。

---

### APP-09 [P3][中] 群系图例名称始终是英文核心规范名，不随界面语言翻译

**位置**
- `src/core/worldgen/biome_palette.cpp:11-133`（`kEntries` 的 `name` 为 `"swamp"`、`"plains"`、`"deep_ocean"` 等 canonical English），`:139-142` `biomeName()`。
- `src/ui/qml_bridge.cpp:1688-1707` 原样把 `e.name` 放入 `legend/legendAll`（无 `I18n::t`）。
- `src/ui/qml/pages/SearchPage.qml:1997-2015` 图例直接 `text: modelData.name`。

**触发**：zh_CN / zh_TW 界面、有种子时查看地图下方群系图例 → 显示 `swamp`、`plains`、`deep_ocean` 等小写英文；英文 UI 也是这些内部名（不是展示名）。

**影响**：中文用户看到英文/内部标识；不影响配色/地图，属于 i18n 缺口。地图内无文字是既定的（静态测试断言），图例在框外，是唯一可翻译位置。

**建议方向**：在 `biomeName` 的展示层加中文名表（或 QML 侧映射），保留英文 canonical 作 id 排序；若刻意保留英文规范名，至少在帮助里说明。加 i18n/静态检查防未来新增群系漏译。

**是否已知**：未在 QA 中见到；新发现（低风险）。

---

### APP-10 [P3][中] 日志与进度 tab 的“自动跟随”硬编码 `true`：滚动查看旧内容会被持续拉回

**位置**
- `src/ui/qml/components/ActivityDock.qml:18` `progressFollow: true`、`:20` `logFollow: true`；全文只有读取（`:63`、`:113`），**没有任何写入 `false` 的路径**。
- `:60-67` `refreshProgress` 每次变化都在 `progressFollow` 为真时 `contentY = 0`（进度是最新在上，滚动到旧行查看会被拉回顶部）。
- `:112-118` `onLogTextChanged` 在 `logFollow` 为真时 `contentY = contentHeight - height`，日志每 500 ms 刷新一次追加内容 → 用户上滚阅读旧日志会被反复拉到底。
- 对照反馈 tab 有正确实现：`:19` `feedbackFollow: true` + `:359` `onMovementEnded: root.feedbackFollow = atYEnd`，并仅在 `root.feedbackFollow` 时 `positionViewAtEnd()`（`:108-111`）。

**触发**：搜索运行中/日志开启后，打开日志 tab → 向上滚动看旧日志 → 下一条日志到达（≤500 ms）→ 视图跳回底部。进度 tab 同理（新进度到达时回到顶部）。

**影响**：运行中无法阅读历史日志/进度；属小体验 bug。`logFollow`/`progressFollow` 是死属性，显然是反馈 tab 的 follow 逻辑漏同步。

**建议方向**：日志 ScrollView/TextArea 监听滚动位置，更新 `logFollow = atYEnd`（或用户手动滚离后旁路自动滚动，提供“回到底部”）；进度同理以 `contentY <= 1` 判断“跟随最新”。也可给 `TextArea` 加 `onContentYChanged` 判断。

**是否已知**：未在 QA/静态测试中覆盖（无运行中滚动测试）；新发现。

---

### APP-11 [P3][中] 运行时切换界面语言后，命令终端欢迎语不重译

**位置**
- `src/ui/qml_bridge.cpp:208-209`：`terminalBuffer_ = I18n::t("WitchFinder 命令终端\n输入 help 查看命令；↑↓ 历史，Tab 补全。\n");`——构造时生成一次。
- `src/ui/qml_bridge.cpp:1544-1571` `setLocale`（以及 `:1580-1623` `resetPreferences`）只 emit `localeChanged/rangeChanged/bedrockSimDistanceChanged/stateChanged`，未重建 `terminalBuffer_`。
- `src/ui/qml/components/ActivityDock.qml:93-95` 仅在 `Component.onCompleted` 时把 `backend.terminalBuffer` 拷进 `transcript`；之后只通过 `onTerminalBufferChanged` 的“空→填”分支（`:101-107`）同步。
- `src/main.cpp:81-83` 的 `WITCHFINDER_LOCALE` 晚于 `QmlBridge` 构造，所以 QA 语言场景下欢迎语也是中文（saved-language 的正常路径在 ctor 内加载，反而是正确语言）。

**触发**：中文启动 → 在设置页切 English → 打开活动栏“命令终端” → 首屏欢迎语仍是中文（后续命令输出是英文）；或 `WITCHFINDER_LOCALE=en` 场景。`resetPreferences` 切回系统语言同样不更新。

**影响**：i18n 小残留；不涉及搜索结果。欢迎语只有被 `clear` 清掉后才消失，且清掉后不再恢复。

**建议方向**：把欢迎语也纳入 `localeChanged` 处理（保留当前 transcript 的话，仅在“尚未有任何用户输入”的初始状态下替换首段；或把欢迎语在 QML 侧用 `qsTranslate` 生成，随 retranslate 自动更新）。`terminalBuffer_` 同理可做成 `QString` 派生。

**是否已知**：未在 QA 中发现；新发现。

---

## P3 — 边界 / UX / 状态

### APP-12 [P3][中] `setPlatform()` 读入另一平台保存的半径时不做范围校验，可把非法半径带回来

**位置**
- `src/ui/qml_bridge.cpp:612-623`：`setPlatform` 先把当前 `radius_` 写到旧平台 key，再读新平台 key 到 `radius_`，**没有**像 `loadScope()` 那样校验。
- 启动时的修复在 `src/ui/qml_bridge.cpp:267-276`（`parseCenterRadius` + `inBorder` + `rad > radiusMaxForPlatform` 才重置 0/0/262144）。
- 校验只在 `startBlockReason` `:787-795` 拒绝（返回 `invalidRadius`/`radiusTooLarge`），不会自动修复。

**触发（可实际发生）**
1. 在 Bedrock 工作台把“半径 R”清空（或输入 `30000000` / `abc`）→ 不改回 → 切到 Java（存 `radiusBedrock=""` / `"30000000"`）→ 再切回 Bedrock：`radius_` 读取为 `""`（或 30000000 > 2,097,152）→ 开始按钮被禁用、范围卡红字 `invalidRadius`/`radiusTooLarge`，且此时 `loadScope` 的启动修复不会再执行。
2. 同理任何被写坏的另一平台 key；只有重启/手动改正才恢复。

**影响**：边界操作后搜索被阻塞，需要用户理解并手动改半径；属于状态修复路径不一致。概率低（需切换平台时保留非法输入）。

**建议方向**：把 `loadScope` 的“parse + inBorder + 当前平台 radiusMax”提取为一个 `validateScopeValues()`，`setPlatform` 读入后复用；或在读取时直接 clamp/回退默认并 `persistScope`。加一个非 GUI 桥接测试：先设非法半径，切平台再切回，断言 `startBlockReason` 为空或半径已修复。

**是否已知**：未在 QA 记录中；新发现。

---

### APP-13 [P3][中] GPU 检测中的正常等待被显示成“搜索范围”卡片里的红色错误条

**位置**
- `src/ui/qml/pages/SearchPage.qml:1269-1276`：范围错误卡 `visible: page.rangeIssueText().length > 0`，统一 `color: Theme.dangerSoft`、`border Theme.danger`、文字 `Theme.danger`。
- `:295`：`if (r === "gpuProbing") return qsTranslate("WitchFinder", "正在检测 GPU，请稍候。");` —— 被纳入该“范围错误”；`isRangeError()` `:274-280` 却**不**包含 `gpuProbing`（`actionHintColor` 对它返回 muted，`rangeIssueText` 的红色与 hint 不一致）。
- 同时 `:1639-1643` 开始按钮的 idle 文案只看 `backend.canStart`：探针期间显示“缺少必要信息”。
- `:1271` 的卡在左栏滚动区底部，可能不在首屏；用户滚下去会看到红色“错误”。

**触发**：默认 `gpuEnabled=true` 且 GPU 可用/或首次编译内核（USAGE 76-77：首次数秒–十余秒），刚启动、默认空种子，或任何 `gpuProbing` 期间查看范围卡。虽然此时 `startBlockReason` 不是错误，只是准备中。

**影响**：把正常启动检测误报成红错，且按钮文案“缺少必要信息”与实际原因（GPU 检测中）不符；新用户可能以为配置有错。`ActionHint` 同时是“正在检测 GPU…”（muted），UI 自相矛盾。

**建议方向**：`rangeIssueText()` 对 `gpuProbing` 返回空（或返回中性信息，不放在红色错误卡），把“正在检测 GPU”放到开始按钮/hint；按钮 `text` 区分 `canStart`/`gpuProbing`/`gpuUnavailable`/缺字段；`rangeIssueText` 的 GPU 类文案可移到 GPU 卡/弹层。

**是否已知**：未在 QA 中发现；新发现。

---

### APP-16 [P3][低] 关闭窗口时析构 `join()` 正在进行的 GPU 检测；冷启动会留下无窗口进程

**位置**
- `src/ui/qml_bridge.cpp:213-226`：`~QmlBridge` 对 `gpuProbeThread_`、`resourceThread_` 做 `join()`。
- `src/ui/qml_bridge.cpp:1507-1517` `shutdown()` 只停 pollTimer、取消/等待搜索线程，**不处理** GPU 检测线程。
- `src/ui/qml_bridge.cpp:1747-1771` `startGpuDetection()` 的线程做完整 probe（不可取消）。
- `src/ui/qml/components/../Main.qml:31-35` `onClosing` 只调 `backend.shutdown()`。
- `docs/USAGE.md:76-77`：首次完整预检需编译 OpenCL 程序，“首次数秒至十余秒”。

**触发**：启动时 saved `gpuEnabled=true` → 启动探针运行中（首次冷启动会编译内核）→ 用户立即关闭窗口。窗口立即消失，但 `~QmlBridge` 等 probe 线程结束才退出进程；期间任务管理器里仍有一个无窗口的 WitchFinder.exe。

**证据（部分实测）**：暖缓存、`WITCHFINDER_SHOT_DELAY=200` 的定向运行，进程在 1.60 s 后才退出（日志显示 probe 在启动后约 1 s 通过）；200 ms 时窗口已截图并 `app.quit()`。冷缓存按 USAGE 可能数十倍于此。`close-during-probe.png` 仅用于证明 200 ms 退出路径；窗口关闭路径同一析构。

**影响**：关闭响应被后台 probe 拖慢；用户重复双击/任务管理器看到残留进程。没有数据损坏。

**建议方向**：给 GPU probe 加取消标志（OpenCL 编译通常无法细粒度取消，可在 probe 前后检查、把 join 放到可等待的后台线程并让进程尽快退出；或启动检测延迟到首帧后，并允许 close 时不 join（需保证线程不触碰已销毁对象——可改成 shared state 或 detached + 进程退出））。至少要文档化“首次检测中关闭会等检测完成”。

**是否已知**：未在 QA 中覆盖；新发现（低概率、受硬件/冷缓存影响）。

---

## P3 — 打包 / 测试盲区

### APP-17 [P3][中] 打包脚本：单独运行时当前 release notes 缺失仍静默成功；仍打包已删 Seeds 的旧截图；`-SkipBuild` 不校验版本/新鲜度

**位置 / 事实**
- `scripts/package.ps1:125-131`：`foreach ($doc in @("docs\release-notes-v0.5.13.md", ...)) { if (Test-Path -LiteralPath $srcDoc) { ...复制 } }` —— 缺失时**无 warning、无 throw**，与本脚本对 exe / DLL / qml module / qmDir 的强制校验不同。
- 审计快照时 `docs\release-notes-v0.5.13.md` **尚不存在**（`README.md` 与 `docs/USAGE.md` 已链接它，`package.ps1` 已引用它）；`CHANGELOG.md` 仍停在 `## [0.5.12]`。**新出现的 `scripts/selfcheck.ps1`（12:36:53，untracked，workflow-v0513）在 `-Level release` 会 gate release docs/CHANGELOG/README 并检查 zip 内必须含当前 release notes**，所以按 selfcheck release 跑会正确失败、不会错发；但直接运行 `scripts/package.ps1` 仍会静默成功并打出缺 release notes 的 zip（与本脚本对 exe/DLL/qmDir 的严格失败风格不一致）。
- `scripts/package.ps1:133-135` 整目录复制 `docs\images`；当前仓库 `docs/images/screenshot-seeds.png` 仍存在（已删页面的旧截图），v0.5.13 包会继续携带。新 selfcheck 的 zip 检查只要求 `docs/images/*.png >= 1` 且与 repo 同名文件字节一致，不会因为包含已删页面截图而失败。
- `scripts/package.ps1:24-29` + `:44-45` + `:140-147`：`-SkipBuild` 跳过构建，只检查 `$exe` 存在；zip 名称与 `$zip.sha256` 来自 `CMakeLists.txt` 的版本，不验证 exe 的 `kAppVersion`/时间戳。改了版本号但忘重建时，会用旧 exe 打出新版本号的 zip（静默）。新 `selfcheck.ps1` 对构建产物新鲜度只是 `WARN`（“existing build outputs were used (not rebuilt from current sources)”），不是失败门槛。
- `:50-56` 只删 `dist\WitchFinder`（appDir）；`dist` 下旧的 `WitchFinder-v0.5.12-win64.zip` 等继续留存（若发布整个 dist 目录会带上旧包；可能是有意保留历史，仅提示）。

**建议方向**：把当前 release notes 列为 `package.ps1` 的必需输入（缺失就 throw，与 exe/DLL/qmDir 一致）；删除或排除 `screenshot-seeds.png`（并在测试中断言 `docs/images` 不含已删页面截图 / README 不引用）；打包前校验 exe 的 `kAppVersion` 与 CMake 版本一致（`-SkipBuild` 也校验），或强制 `-SkipBuild` 时检查 exe 更新时间晚于源码；发布流程只上传当前版本 zip。

**是否已知**：lead 12:33 左右已把 package.ps1 改到 v0.5.13 并计划新增 release notes；本项是“直接打包时静默跳过”的流程风险，需在最终打包前复核（按新 selfcheck release 流程会被 gate）。未在 docs 中作为已知风险记录。

---

### APP-18 [P3][高] UI 测试的覆盖盲区：无法发现本案中的运行时通知 / 持久化 / 文案陈旧问题

**位置 / 事实**
- `tests/test_ui_smoke.ps1:34-36,93-95,243-245`：**每个**场景缺省 `WITCHFINDER_RESET_SETTINGS=1`，`WITCHFINDER_DARK=0`，`WITCHFINDER_LOCALE=zh_CN`（`:243-245`）。因此没有任何“保存设置后重启读取”的场景：saved UI language、saved theme、saved thread、saved logging、saved scope 的读回路径均未覆盖。APP-03 只能在 saved-language + saved-log 场景出现，当前测试永远测不到。
- 所有场景都是 env-only + 定时截图，**没有真实点击/键盘**（需要 CUA 或脚本注入）；平台、搜索档、GPU 开关都是在 QML 加载前用 env 设好。因此 APP-01（运行中切平台/档位不发 NOTIFY）、APP-13、APP-10 这类“状态转移/交互”永远不会被 smoke 触发。
- `tests/test_ui_smoke.ps1:239` 的 smoke-72 用 `WITCHFINDER_LOG=1`；`src/main.cpp:117-122` 在 `QmlBridge` 构造（`initLogging`/启动日志/GPU 探针启动）之后才 `setLogEnabled(true)`，所以该场景的截图/日志不可能包含启动行与“GPU 检测开始”；日志初始态与 saved-enabled 态未覆盖（APP-19）。
- 旧 `WITCHFINDER_PAGE=2` 兼容只在 `tests/test_ui_static.ps1:218` 用正则检查 `Math.min(1, index)`；smoke 场景全部改为 `PAGE=1`（`:142,164,227-234`），没有实际运行 `PAGE=2` 验“落到设置页”。
- `tests/test_ui_static.ps1:219` 对 Help 只断言“种子列表（批量筛选）已移除，不再开发”；`:161` 把占位 marker 阈值从 28 降到 4；全 QML 允许残留 5 个 preview/planned marker。APP-05 的 0.65s/3.4s、APP-06 的“范围预设仍规划中”、APP-07 的“仅保留 Y≤−40”全部通过 144 条静态检查（本快照 `test_ui_static.ps1` 实际运行 = 144 PASS）。
- `ActivityDock`/日志的测试只在 `tests/test_core.cpp` 用 LogBus 合成条目验证 Brief/Detailed 过滤器；没有“真实 app 详细档必须出现 DEBUG 行”的断言，因此 APP-02 的 0 个 debug 调用点可全绿。
- 静态测试的覆盖检查只查 `backend.<name>` 是否存在、Connections handler 是否有声明，不查 `NOTIFY` 是否在所有改写路径 emit；APP-01 属于此类盲区。

**建议方向**（按性价比）：
1. Smoke 增加一个“不 RESET”的两阶段持久化场景（先启动设置 `DARK=1/LOCALE=en/LOG=1/RADIUS=...` 或脚本写 QSettings，再不带 reset 重启截图/读日志）——可直接抓 APP-03 与 QSettings 读回。
2. 至少一个运行中交互场景（例如 CUA/UI Automation 或 app 内测试钩子：探针完成后延时设 `gpuEnabled/javaSearchMode/platform`）断言 `gpuChanged` 次数或截图；或加一个非 GUI 的桥接信号测试（推荐，成本低）。
3. `PAGE=2` 加一个真实 smoke 场景（与 PAGE=1 截图相同或加标记），而不只是正则。
4. 静态测试增加文案/数字哨兵：禁止 Help/LowY 出现旧数字（0.65 s、3.4 s、final_get 低 Y 代理）；若快捷半径存在则 Help 不得再称“范围预设…规划中/不会产生结果”，除非同时说明“快捷半径已可用”。
5. 真实 app 的日志级别测试：存在 `ActivityDock` 详细档时至少 N 个 `LogBus::debug` 调用点；或删除该控件。

**是否已知**：部分盲区在 docs 中有零星说明（smoke 全部 reset、无 CUA）；未系统记录；新发现。

---

### APP-19 [P3][中] QA 钩子顺序：`WITCHFINDER_LOG` / `WITCHFINDER_LOCALE` 在 bridge 构造后应用，启动日志无法被钩子捕获

**位置**
- `src/ui/qml_bridge.cpp:148-177`：构造中 `initLogging()` 读 `logging/enabled`（默认 false，直接决定 `LogBus` 是否记录）、打启动日志、开始 GPU 探针。
- `src/main.cpp:117-122`：`WITCHFINDER_LOG_MODE` / `WITCHFINDER_LOG` 在 `QmlBridge bridge;`（`:74`）之后才调用 `setLogMode/setLogEnabled`。
- `src/main.cpp:81-83`：`WITCHFINDER_LOCALE` 也在构造后 `setLocale` → 构造期的启动日志、GPU 探针开头、`terminalBuffer_` 欢迎语都仍是系统语言（**即使最终界面/后续日志是目标语言**）。
- 对照：只有“保存设置”路径会在构造中读 `logging/enabled`/`ui/language`；但保存路径又有 APP-03 的顺序问题。

**证据**：`smoke-72-activity-log-enabled`（`tests/test_ui_smoke.ps1:239`）只通过 env `WITCHFINDER_LOG=1` 开启日志；按上述顺序 `LogBus` 在构造期是 Off，启动行/“GPU 检测开始”不会进入 ring/文件。本审计的 saved-enabled 运行（APP-03）证明启动行只有 saved 路径能记录，但以系统语言记录。

**影响**：QA 用 `WITCHFINDER_LOG=1` 无法验证/截图启动与探针起始日志；文档/测试对“日志自启动起完整”的保证不成立。用 `WITCHFINDER_LOCALE=en` 的 smoke 也不能证明 saved-locale 路径（它绕过了 `initLogging` 前加载 locale 的问题）。

**建议方向**：在 `main` 中先读取 `WITCHFINDER_LOG/LOG_MODE/LOCALE` 这类 hooks，通过参数/静态 setter 传给 `QmlBridge` 构造，让 `initLogging`/saved-locale 逻辑与真实 saved 路径一致；或在 `QmlBridge` 构造最前面读取 env 覆盖。加一个 `WITCHFINDER_LOG=1` 场景后断言日志包含启动/探针行（可读日志文件或截图文字）。

**是否已知**：未在 docs 中作为已知限制；新发现。

---

## 未报告 / 已排除（避免重复与噪声）

- **日志默认关闭**、反馈事件按发生时语言、lossy fast 档的语义：已接受设计，未报。
- **恢复默认不重置工作台参数/结果/日志/终端**；Bedrock 保留 GPU 偏好：v0.5.9 设计 + 静态测试断言，未报。
- **`WITCHFINDER_PAGE=2` clamp 到设置页、`PAGE=1` 语义改为设置**：v0.5.13 有意兼容/变更，未报（仅指出 smoke 未实际跑 PAGE=2）。
- **`QNetworkRequest` 无显式超时**：Qt 6.11 默认 `DefaultTransferTimeoutConstant=30000`，不是无限等待，未报。
- **`gpuSelectable` 未使用 / `mode_` 遗留 / `lastSearchedSeed_` 只写不读 / `InfoOverlay.qml` 未引用**：死代码或为保留接口，未见用户影响，不单列。
- **`-SkipBuild` 旧 zip 残留**：若发布流程只上传当前 zip 则无害；仅并入 APP-17 备注。
- **`test_ui_static.ps1` 的 “AboutOverlay states v0.2 is a preview” 文案**：检查名陈旧，但实际断言仍通过且不检查版本，属测试命名问题，不单列。
- **快捷键/焦点/overlay Esc**：未找到可复现错误；`Field.qml` 已经用 `onAccepted` 避免失焦启动，不重复旧 QA 记录。
- **`ActivityDock` progress 顺序/时间、`copy all`、`clear`**：与 v0.5.11 已验收一致，除 APP-10/14 外未见新问题。

## 建议给 lead 的 Top 3
1. **APP-01**：P2，真实跨平台/跨档位必现（在 GPU 已开启且未跑过 GPU 搜索时），UI 明示“下次用 GPU/已开启”与实际相反；修一个 emit 即可，建议加桥接信号测试。
2. **APP-02**：P2，日志“详细”档/“全部”过滤是空控件；补 debug 事件或隐藏该档。
3. **APP-03 + APP-04**：P3 但已有运行时截图/日志证据（英文 UI 的日志开头中文 + “界面语言 zh_CN” + “GPU 检测开始”硬编码）；修启动顺序和裸中文 LogBus 字符串即可。

## 复现/证据文件
- `_scratch/bug-audit-v0513/app-evidence.txt`：运行命令、日志原文、静态 grep 结果、测试盲区行号。
- `_scratch/bug-audit-v0513/startup-log-en.png`：saved-en + saved-log 启动截图（英文 UI / 中文日志首两行 / 侧栏 Detecting GPU）。
- `_scratch/bug-audit-v0513/close-during-probe.png`：200 ms 退出路径截图；同次运行墙钟 1.60 s。
- `_scratch/bug-audit-v0513/test-i18n-output.txt`：`tests/test_i18n.ps1` 输出（594 keys；仅 `dist\WitchFinder\i18n` 旧 0.5.12 qm 对比失败，属发布前 dist 未重建的正常中间态）。
- 本快照 `tests/test_ui_static.ps1`：144 checks PASS（无失败）。
