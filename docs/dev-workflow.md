# 开发自检与打包流程（v0.5.13）

> ⚠️ **2026-12-27 起本文的 v1 默认流程已被 `AGENTS.md` + `docs/agent-workflow-v2.md`（v2.1）取代。**
> 现行默认：**1.0.0 前只做快速自检（不完整，省略未改动功能测试）**、**只测试一次**、**后台静默无弹窗**、
> **默认只提交代码（不擅自打包/发布/tag/bump 版本）**；唯一默认入口是 `scripts/flow.ps1`（change-scoped、headless、offscreen、树哈希缓存）。
> 下方 v1 的 `selfcheck standard/release`、全量 72 场景 smoke、帧探针、release/打包流程**不再是日常默认**：
> 全量回归仅在 **1.0.0** 或用户明确要求「全量回归」；打包/发布仅在用户明确说「打包/发布/tag/release」时按 v2.1 §8 执行。
> v1 内容保留作 selfcheck 工具细节参考（L0 quick 仍被 flow 使用），与 v2.1 冲突处以 `AGENTS.md` 为准。

> 目标：减少“每改一点就跑完整实机矩阵”的时间；把能自动判定的事交给分层自检，把全量 smoke / 帧率 /
> benchmark / 打包留到提交前或发布前。实现入口：[scripts/selfcheck.ps1](../scripts/selfcheck.ps1)；
> 本文是流程规划与用法，详细调研/耗时证据见 `_scratch/workflow-v0513/plan.md`（scratch，不发布）。
>
> **静默优先（2026-12-23 用户反馈）**：日常后台自检用 `quick` 或 `standard -NoSmoke`（**不弹任何窗口**）。
> GUI smoke / 帧探针会弹窗、置顶或移动鼠标，**只在用户离开电脑/约定安静窗口时运行**；不要在用户使用桌面时后台启动
> `standard`（默认非 Slow smoke）或 `release`（默认全量 smoke）。
> **v0.5.14 起可无窗口跑全量 smoke**：设置 `QT_QPA_PLATFORM=offscreen`、`QT_QUICK_BACKEND=software`、
> `QT_PLUGIN_PATH=C:\Qt\6.11.2\msvc2022_64\plugins`、PATH 前置 `C:\Qt\6.11.2\msvc2022_64\bin`、
> `QT_QPA_FONTDIR=C:\Windows\Fonts`，再运行 `tests\test_ui_smoke.ps1`（v0.5.14 实测 72 场景/508 checks 全部
> 无窗口通过，截图 1280×860 两两不同、stderr 空；软件渲染像素与真实窗口不同，偶尔仍需真实窗口目视抽查）。

## 1. 结论（日常循环）

```
改代码 → quick（秒级）→ 改哪测哪的 standard（分钟级）→ 发布前 release（10–14 分钟，一次）
```

| 层 | 何时跑 | 命令 | 内容 | 本机耗时（v0.5.14 实测/预算） |
|---|---|---|---|---|
| **quick**（默认） | 每次保存/小改动；提交前 | `powershell -NoProfile -ExecutionPolicy Bypass -File scripts\selfcheck.ps1` | 版本一致（CMake↔types.h↔release notes/README/CHANGELOG 门禁按级别）→ 工作树基本检查 → UI static → i18n（源/ts/lrelease/probe/build qm） | **~5.2 s / 210 checks**（v0.5.14：static181 + i18n25 等）；不构建、不启动 GUI |
| **standard** | 提交/合并前；改 C++/QML 行为 | `... selfcheck.ps1 -Level standard`（**静默**：`-NoSmoke`；会弹窗的是默认非 Slow smoke） | quick 静态 → 增量 build → i18n → core → Bedrock coverage probe → Java 26.3 probe → **headless bridge probe** → 定向 smoke（默认非 Slow 或 `-Filter`） | `-SkipBuild -NoSmoke` 实测 **1m07s / 3267 checks**（core 2797、coverage 134、bridge 125/36.4 s、i18n 25）；默认非 Slow smoke 约 **2.5 min**；合计预算 **4–5 min** |
| **standard 变更聚焦** | 只改某块（地图/设置/i18n/某 hook） | `... -Level standard -SkipBuild -Filter 'smoke-(01|03|18)'` | 同上，但 smoke 只跑匹配场景（需当前 build；`-Filter` 是正则） | 单场景约 **3.5–11 s**；5 场景约 20–40 s |
| **standard + 帧率/基准层** | 改 GPU/CPU 算法、动画、布局后 | `... -WithFrameProbe -WithBenchmark`（W-01 已修，benchmark `-Quick` 60/60 可用） | 安静窗口 → 帧探针（idle+hover，2×~16 s；阈值 avg≤12 ms / p95≤45 ms / >50ms≤3）→ 官方 benchmark（`-Quick` 60 checks；`-FullBenchmark` 可选；`-FullScaling` 63） | 帧探针约 35–40 s；benchmark 约 5.7 s；**opt-in，不在 quick 跑** |
| **release** | 发版/打 tag 前；高风险改动；**用户不在使用电脑时** | `... -Level release`（可加 `-WithFrameProbe -WithBenchmark`；**全量 smoke 可 offscreen 无窗口**） | 上述全部 + **full smoke** → 备份旧 zip → `package.ps1 -SkipBuild -SkipTests` → zip/SHA/文档/逐文件哈希校验 → 解压版 i18n 复核 → 从 zip 动态抽 5 个 smoke 场景复跑 | 预算 **10–15 min**；v0.5.14 full smoke **72 场景/508 checks** offscreen 通过；v0.5.12 真窗口 71/501/465 s；quick/standard 数字见上 |
| **release 仅校验现有包** | 上传附件前/收到旧包复核 | `... -Level release -SkipPackage -SkipBuild -SkipStatic -SkipI18n -SkipCore -SkipProbe -NoSmoke` | 版本 + release 文档门禁 → zip/SHA/内容/解压校验 | 约 10–30 s |

通用参数：`-OutDir <dir>`（必须不存在或为空；默认 `_scratch\selfcheck\<yyyyMMdd-HHmmss>-<level>`，不覆盖旧证据）、
`-Verbose`、`-SkipBuild/-SkipStatic/-SkipI18n/-SkipCore/-SkipProbe/-SkipBridgeProbe/-SkipCoverageProbe/-SkipPackage/-SkipDistSmoke/-NoSmoke/-SkipSlow/-Filter/-AllowOtherGui/-NoLock/-KeepUnzip`。
输出：`<OutDir>\logs\NN-<stage>.log`、`summary.txt`、`selfcheck.json`；**失败即停，退出码 1**；每阶段打印耗时。
脚本**不硬编码**版本、场景数、checks 数、页码：从 CMakeLists/types.h、各脚本汇总行、退出码、`ui-smoke-results.json`
动态读取（所以移除 1 个场景 / i18n 594→726 条不需要改脚本）。

## 2. 改什么 → 跑哪层（路由表）

| 改动类型 | 最低自检 | 额外建议 |
|---|---|---|
| 只改 docs / README / release notes | quick（版本/i18n/static）+ `git diff --check` | 发布前 release 的 zip 文档/哈希校验 |
| 改 QML 布局 / 文案 / i18n | quick → `standard -SkipBuild?` → `-Filter` 相关 smoke（首页/设置/overlay/英文/繁中/1000×650） | 改共享组件（AppButton/Theme/Main）→ 全量 non-slow smoke；改版本号→检查 About/Help/LowY |
| 改 QmlBridge / 设置 / 活动栏 / 日志 | standard（core+static+i18n+**bridge probe**）→ 定向 offscreen smoke（`activity|settings|locale|log`） | `WITCHFINDER_LOG=1` 测落盘；bridge probe 覆盖 gpuChanged/持久化/env hooks/welcome/feedback cap/seed 等（APP-18） |
| 改 CPU/GPU 搜索算法 | standard（core/probe）+ benchmark/hits 对拍 | `-WithFrameProbe -WithBenchmark`（W-01 已修）；r10M/full 安静窗口；对 baseline `hit` 行 diff；逐位/计数对拍；**不要与其他 build/smoke 并行** |
| 改 Bedrock 覆盖 / 版本模型 | standard（coverage probe + core） | 定向 smoke：Bedrock 覆盖场景（D=4/5/8/12、96 格、1.18–1.20 混合组） |
| 改 package / 测试脚本 | standard（对应脚本） | 单测脚本的退出码/失败摘要；发布前 release 全链路 + zip 校验 |
| 发布 / 打 tag | **release** | 全量 smoke on final dist + i18n + zip SHA 远端复核 + tag/release |

## 3. 代替人工实机测试的自动化

| 原人工检查 | 自动化 |
|---|---|
| 每个页面能打开、无 QML 报错 | smoke：进程 exit 0、stderr 为空、stdout 为空、PNG 有效、尺寸≥20KB、像素尺寸（1280×860 / 1000×650） |
| 每个 hook 真的改变了界面 | 全量/子集截图 **两两 SHA-256 不同**；initial vs completed 不同 |
| 英文/繁中/深色/最小尺寸/设置分类/overlay/活动栏各 tab | env 矩阵（`WITCHFINDER_LOCALE/DARK/WIDTH/HEIGHT/PAGE/SETTINGS_CATEGORY/ACTIVITY/ACTIVITY_TAB/OVERLAY`） |
| 功能模型/结果集没回归 | core 2617 checks（hits/oracle/fast==exhaustive/线程一致/取消）、coverage probe 134、Java probe selftest；算法轮另加 CLI/`_scratch/opt-harness` 的 `hit` 行 vs baseline diff（`--dump --max-results 0`） |
| 文案/i18n 没漏 | i18n：源=ts=translations=**726** 条、三语非空、placeholder 一致、lrelease 字节一致、dist `.qm` 新鲜、exe 不内嵌长翻译 |
| 结构/边界没被改坏 | static **181** checks：backend 属性/信号/命令、真实事件、结果只来自 SearchOutcome、i18n literal、版本、防回归（v0.5.14 +37：gpuChanged/debug/help/bridge/package/benchmark/CORE） |
| 状态/持久化/运行中转移 | **`tests/bridge_probe`**（11 场景/125 checks，headless 独立 CMake，不弹窗）：gpu-signals、saved-locale-log、env-log-detailed/brief、welcome、radius-switch、feedback-cap、seed-running、probe-close/destroy；备份恢复 QSettings/env/OpenCL cache；selfcheck standard/release 自动跑 |
| 打包没带旧文件/缺文档 | release zip 校验：必需文件、exe/README/CHANGELOG/release notes/USAGE 与工作树逐文件 SHA、qm 新鲜、`dist` 与 zip 一致、解压版 i18n + 5 场景 smoke；**package.ps1 自身**强制 release notes/文档/exe版本/新鲜度/Seeds 防线（27/27 fixture） |
| 帧率/卡顿 | `-WithFrameProbe`：全图 −10 默认 2048，idle+hover 取消动画；阈值 avg≤12 ms / p95≤45 ms / >50ms≤3 / frames≥200；记录 avg/p95/p99/max/计数 |
| 耗时没退化 | **官方 `benchmarks/benchmark.ps1` 已修复（W-01）**：`-Quick` 60/60、Repeat=3 60/60、`-Quick -FullScaling` 63/63；`selfcheck -WithBenchmark` 可用；算法轮另用 `_scratch/opt-harness`/CLI dump 对拍（baseline `_scratch/opt-baseline/`） |

**仍保留人工**（自动化收益低）：主观视觉/审美、首次干净真机/真实驱动环境、真实鼠标键盘交互（拖动/地图平移/缩放）、
真实游戏内确认（工具本身不做游戏内验证）、发布说明语气。遇到审计清单中的“测试盲区”（§5）优先加自动断言而非扩大人工。

## 4. 安静窗口与并发规则

- **帧探针 / benchmark / full smoke 不与 build、core、其他 smoke、CPU/GPU 算法优化并行**：会互相抢 CPU/GPU/音频与窗口焦点；
  `selfcheck` 会等 `WitchFinder.exe` 与相关 probe 退出（`-QuietTimeoutSeconds`，默认 120），frame 会置顶窗口并移动鼠标 ~32 s。
- 同时只允许一个 selfcheck（`%TEMP%` 下 lock；`-NoLock` 仅调试）；默认唯一 `OutDir`，不覆盖历史证据。
- `-Filter`/`-NoSmoke`/`-SkipDistSmoke` 仅用于**非发布**迭代；release 始终 full smoke（不带 `-SkipSlow`）。
- 帧探针/benchmark 为 opt-in；任何性能代码改动手动加 `-WithFrameProbe -WithBenchmark`；否则默认标准层不会跑。
- 残留 `WitchFinder.exe` 会锁 exe 导致增量 build 链接失败；先关闭再跑。`WITCHFINDER_RESET_SETTINGS=1` 的 smoke 会动测试
  QSettings；frame 探针会备份/恢复 HKCU `PillerBean\WitchFinder` 树（自检脚本负责）。
- 结果目录：`_scratch\selfcheck\<时间戳>-<level>\`（被 `.gitignore` 忽略）；发布证据另存 `_scratch\<version>/`。

## 5. 当前边界与测试盲区（来自 v0.5.13 只读审计，未修）

- 全量 smoke 每个场景都 `WITCHFINDER_RESET_SETTINGS=1` → **不测已保存语言/持久化/首次启动路径**（如 APP-03）。
- 场景都是 env-only → **不测运行中点击/状态转移**（如 Java↔Bedrock/精准↔穷举的 `gpuActive` 通知、按钮点击、右键等）。
- `PAGE=2` 兼容只做静态正则/人工截图；全量 smoke 用新值 `PAGE=1`。
- 文案类 bug（旧性能数字、范围预设、Y≤−40 等）目前仍会通过 static；审计报告 `docs/bug-audit-v0.5.13.md` 已列出。
- 帧探针是**本机参考机阈值**（RX 6750 GRE / Ryzen 5 5600），换硬件请用参数覆盖或只做相对比较；不测首次冷启动/shader 编译。
- 没有 click 自动化/golden 图像 diff；视觉回归靠截图 hash 不同而非像素相似度；主观布局仍需看一张合眼截图。
- 算法优化轮的长 benchmark/对拍（r10M 72 s、full 12 s、CPU full 13 min 等）不进默认 quick/standard，按需手动跑。
- **W-01 已修（v0.5.14）**：`benchmarks/benchmark.ps1` 默认/缩放/tiny `−55→−54`；consistency 恢复 `--max-results 0` 后重验完整 **33 hits**（不是降到10）；`-FullScaling` 3 处同修；**`-Quick` 60/60、Repeat=3 60/60、`-Quick -FullScaling` 63/63**（v0.5.14 exe；_scratch/fix-v0514/qa.md、pack.md）。`-WithBenchmark` 已恢复可用。
- `test_i18n.ps1` 的 build qm 对比写死 `build\bin\Release`；用 selfcheck 的 `-BuildDir` 指向别的目录时，该比较仍读默认 build（已知限制，待脚本参数化）。
- 帧探针 hover 轮若窗口中途失焦/被切走，`span_ms` 可能偏短（实测一次 5814 ms）；selfcheck 已对 `span_ms<10000` 给 warning，关键回归以 idle 轮 + 重复为准。
- 详见 [docs/bug-audit-v0.5.13.md](bug-audit-v0.5.13.md) 的 APP-18/19 等测试盲区与打包发现。

## 6. 后续改进（尚未做）

1. **持久化/状态转移测试（v0.5.14 已做大部分）**：已新增 headless `tests/bridge_probe`（saved-locale/log、env hooks、gpuChanged、radius、feedback cap、seed、welcome、probe close/destroy）+ smoke PAGE2/detailed；仍可补真实点击/滚轮注入与“不 RESET”的 GUI 持久化场景（APP-10 手测、APP-08 断网注入）。
2. **Golden 图/像素 diff**：关键页（搜索、设置、活动栏、Help）固定基准图 + 容差 diff，能抓住旧文案/布局回归（当前只看“截图不同”）。
3. **验证自身单测**：对 `selfcheck.ps1` 的失败注入（缺 release notes、zip 缺文件、坏的 .qm、失败 exit code）已做隔离 fixture；后续补 frame 阈值反例。
4. **CI/预提交**：quick 可挂 pre-commit；standard 挂 CI；release 只在 tag 前手动/受保护 runner；CI 需注意 OpenCL/帧探针需要真 GPU。
5. **更快的 smoke**：慢场景拆分/并行桌面、复用同一进程多截图、缓存首次 GPU 预检（已有 opencl-cache）；把 70 场景压到 <3 min。
6. **benchmark 自动对拍**：W-01 已修（60/60）；下一步把 `_scratch/opt-baseline` 的 `hit`/counts 纳入 selfcheck 的 `-WithBenchmark` 或独立 `-WithAlgoBaseline`，比较 r3M/r10M/full 与 GPU/CPU 路径。
