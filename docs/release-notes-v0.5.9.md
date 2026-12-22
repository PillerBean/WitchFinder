# WitchFinder v0.5.9 — 设置页重做：3 类 4 卡，只留真实可写项；恢复默认只重置应用级设置

发布日期：2026-12-22
上一版：v0.5.8

按已批准的设置页方案实施。**只改设置页、导航接线与 `resetPreferences()` 语义**；搜索算法、结果定义、GPU 硬契约与 v0.5.8 的性能数字不变（core 仍 2589 checks）。

## 1. 新信息架构：3 类 / 4 张卡

- **通用 → 外观与语言**：界面主题（浅色/深色）、界面语言（简中/繁中/English）；立即生效并及时保存，运行中也可改；不影响当前搜索或结果。
  - 语言加载失败时保留原语言并 toast 提示「界面语言加载失败 / 已保留当前语言，请检查 i18n 文件」。
- **搜索与 GPU → GPU 加速**：
  - GPU 开关（`backend.gpuEnabled` + `gpuToggleEnabled`）：开启即走真实完整检测；失败回退为关闭并保持 CPU；运行中/检测中/非 Java 平台禁用，旁边有原因文案。
  - **GPU 状态**一行：检测中 / 已开启 / 已关闭 / 尚未检测 / 检测未通过 / 完全穷举档 · 仅 CPU / Bedrock 仅 CPU；提示说明当前实际行为（例如穷举档保留 GPU 偏好但仅 CPU；Bedrock 仅 CPU）。
  - 失败区：危险色错误摘要（不翻译原始 OpenCL/驱动文本）、**重试 GPU 检测**（复用 `backend.gpuEnabled = true` 的同一条检测路径，不另建探测）、**查看 GPU 详情**。
  - 设备名 / 架构 / 资源 / 完整错误仍只在 GpuOverlay；设置页只保留「查看 GPU 详情」入口。
- **搜索与 GPU → 搜索线程与工作台**：
  - 搜索线程只显示摘要（自动 · 10 / 12 线程等）+「在更多选项中调整…」入口（`Main.openOverlay("more")` → 搜索工作台 + MoreOptions）；运行中入口禁用并说明；**线程控件仍只在 MoreOptions**。
  - 搜索参数只给「打开搜索工作台」入口（`switchPage(0)`）与规则说明，不复制平台/版本/范围/Y/最大结果数/搜索档的值或控件。
- **高级 → 恢复默认设置**：重做后的语义见 §2；运行中 / 取消中 / GPU 检测中按钮禁用并显示原因。

### 已删除的旧入口（不再显示）

「关于本版本」「当前搜索设置」「日志与反馈」「更新与版本」四张状态卡；「启用日志」禁用假开关、「日志目录 —」、「反馈面板（规划中）」；「结果说明 / 更新通道 GitHub-only / 世界类型 / 精度模式（未来版本预留）/ 默认线程数（自定义线程数规划中）/ 搜索范围（预设档位规划中）/ 最大结果数（全部）」等只读/占位项；页头的本地保存 pill 与版本号；类别「日志」。

这些内容归位：关于/更新检查在侧栏「关于 WitchFinder」「检查更新」与 UpdateOverlay；活动日志与命令终端在活动栏（ActivityDock）；GPU 状态细节在 GpuOverlay；工作台参数在搜索工作台。**日志落盘、自定义日志目录、反馈面板、范围预设、世界类型、更新通道、减少动画等仍未实现**，但设置页不再以假控件/规划中入口展示（只在 Help 等路线说明或规划文档中提及）。

## 2. 「恢复默认设置」：只重置应用级偏好

新版 `QmlBridge::resetPreferences()`（`Q_INVOKABLE bool`）：

| 项目 | 新行为 |
|---|---|
| 主题 | → 浅色（写 `ui/theme`） |
| 语言 | → 系统语言（写 `ui/language`）；加载失败保留当前语言、设置 translation error 并返回 false（其他默认项已应用） |
| CPU 线程 | → 自动（`search/threadSetting=0`） |
| GPU | **仅 Java 工作台**：重新发起完整检测；通过则开启，失败则回退关闭并显示错误。**Bedrock 跳过，GPU 偏好保持不变** |
| 工作台参数 | 平台 / 版本 / 种子 / 中心 / 半径 / D / Y 区间 / 最大结果数 / 搜索档 **全部保持**（不再 `persistScope()`） |
| 当前结果 / 阶段 / 日志 / 终端 | **全部保持**（不再 `resetSession()`） |
| 运行中 / GPU 检测中 | 返回 false；按钮禁用并显示原因（不是点了没反应/假成功） |

- QML 只调用 `backend.resetPreferences()`，不自行读写 QSettings，也没有第二套重置逻辑。
- 成功 toast：`已恢复默认设置 / 浅色主题、系统语言与自动搜索线程已恢复；当前搜索参数与结果保持不变。`
- 返回 false（语言加载失败）toast：`部分设置未恢复 / 界面语言加载失败，已保留当前语言；其他默认项已恢复。`
- Java 成功重置的不同之处是 GPU 会重新检测；toast 不宣称 GPU 一定已开启，状态由 GPU 卡片/GpuOverlay 实时反馈。

## 3. 导航与接线

- `SettingsPage.openOverlay(name)` 通过 `Window.window.openOverlay(name)` 复用 `Main.openOverlay`：`"gpu"` → GpuOverlay；`"more"` → 工作台 + MoreOptionsOverlay。
- `SettingsPage.openWorkbench()` 通过 `Window.window.switchPage(0)` 打开搜索工作台。
- 新增 QA 截图钩子 `WITCHFINDER_SETTINGS_CATEGORY=0/1/2`（context 属性 `initialSettingsCategory` → `SettingsPage.category`）；已加入 `test_ui_static` 与 smoke hook 清理清单。
- 版本号只在当前版本的 QML 文案（About/Help/LowY）更新到 v0.5.9；其余界面/算法不动。

## 4. 验证

- `witchfinder_tests.exe`：**ALL TESTS PASSED（2589 checks）**（v0.5.8 的 staged-climate 断言保留，未改核心/算法）；Java probe `--selftest` PASS。
- `tests/test_ui_static.ps1`：**134 PASS**（原 124；删除「SettingsPage marks planned settings」1 条，新增 11 条：3 分类 / 4 卡、无旧卡/占位/假开关、不写工作台属性与 threadSetting、真实绑定、reset 禁用与调用、导航路径、分类 hook、reset 返回 bool 与源码语义（不 resetSession/persistScope/不写工作台/Java 重检、Bedrock 跳过 GPU））。
- `tests/test_i18n.ps1`：**25 PASS（626 条）**（旧设置占位 key 清理；新增 42 条设置页文案翻译 + 1 条工作台提示；三语补齐）。
- `tests/test_ui_smoke.ps1`（dist）：**501 checks / 71 scenarios PASS**（新 8 场景：`smoke-63-settings-search-gpu`、`smoke-64-settings-gpu-failed`、`smoke-65-settings-advanced`、`smoke-66-settings-advanced-en-min`、`smoke-67-settings-search-gpu-running`、`smoke-68-settings-advanced-running`、`smoke-69-settings-search-gpu-exhaustive`、`smoke-70-settings-search-gpu-bedrock`；`smoke-09-settings-page`、`smoke-30-settings-en-min` 重截；71 张截图两两不同、stderr 全空）。
- **点击 / 持久化实测**（Win32 点击 + App 截图 + QSettings 检查）：
  - Java reset：前置 dark、en、threadSetting=8、gpuEnabled=false、seed `-143551518615525778`、centerX=`15008`、centerZ=`-2784`、r=`30000`、lowYMax=`-40`、已完成 1 条结果 → 点击「恢复默认设置」后：theme=light、language=zh_CN、threadSetting=0、gpuEnabled=true（重新检测通过）；centerX/Z、r、lowYMax、种子、平台、1 条结果 **全部保持**（截图 `reset-java-after.png`）。
  - Bedrock reset：gpuEnabled=false、threadSetting=8、dark/en、platform=1 → 点击重置后：threadSetting=0、theme=light、language=zh_CN、**platform=1 与 gpuEnabled=false 保持不变**（截图 `reset-bedrock-after.png`）。
  - 导航：设置页「查看 GPU 详情」→ GpuOverlay；「在更多选项中调整…」→ 搜索工作台 + MoreOptions；「打开搜索工作台」→ 搜索工作台（截图 `nav-gpu-overlay.png` / `nav-more-overlay.png` / `nav-workbench.png`）。
  - 运行中：GPU 全图搜索 3.3 s 时，搜索与 GPU 页开关/「在更多选项中调整…」禁用并显示「搜索进行中，结束后可修改…」；高级页「恢复默认设置」禁用并显示「搜索进行中，暂时不能恢复默认设置」（`smoke-67/68`）。
  - 失败/穷举/Bedrock：`smoke-64` 显示「GPU 检测未通过，已回退为 CPU」+ 错误摘要 +「重试 GPU 检测」+「查看 GPU 详情」，不显示可用；`smoke-69` 显示「完全穷举档 · 仅 CPU」；`smoke-70` 显示「Bedrock 仅 CPU」且开关禁用。
  - 1000×650 English：通用、搜索与 GPU（含失败态）、高级均无关键文案裁切（缩短了若干英文单行 hint；重置说明/错误摘要整段换行）。截图：`smoke-30-settings-en-min`、`smoke-66-settings-advanced-en-min`、`en-cat1-fail.png` 等。
- 各次截图在 `_scratch/ui-v059-settings/` 与 `_scratch/ui-v059-settings-smoke/`（scratch，不发布）。

## 5. 边界与未做项

- 恢复默认**不再重置**平台、版本、种子、中心、半径、D、Y 区间、最大结果数、搜索档，也不清空结果/日志/终端；这是相对 v0.5.8 的明确行为变化。
- Java 下重置总会重新检测 GPU；若当前离线/失败，会回退关闭并显示错误，不宣称成功开启。Bedrock 下不碰 GPU 偏好（想改 GPU 请在 Java 工作台操作）。
- 设置页不再包含「日志」分类、关于/版本/更新通道；这些能力按 §1 归位，未实现项未新增。
- 语言加载失败属于异常路径（i18n `.qm` 缺失/损坏）：其他默认项仍生效并由返回 false 触发「部分设置未恢复」提示。
- v0.5.8 的 CPU/GPU 算法、结果集、GPU 硬契约与性能保持不变；本版无算法回归。

## 6. 文档

- `docs/plans/settings-page-redesign-v0.5.7.md`：已标记为已批准/已实施（v0.5.9）。
- `docs/USAGE.md` §5 重写设置/GPU/日志/恢复默认；§7 更新失败重试与入口；README、CHANGELOG、architecture、verification 同步。
