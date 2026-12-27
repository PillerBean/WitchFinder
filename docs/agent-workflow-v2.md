# Agent Fast-Flow v2.1 — 开发流程（已按用户 2026-12-27 要求修订并生效）

> 状态：**已批准并生效**（2026-12-27）。用户在原提案基础上追加 5 条硬要求，本版据此修订；**从此刻起所有任务严格按此执行**，
> 且这些要求优先于本文其它条款。流程本身的修改必须经用户批准。根目录 `AGENTS.md` 是每次会话必须遵守的强制摘要。
> 适用：WitchFinder 本仓库（含 Agent Teams / 子代理）。`docs/dev-workflow.md` 保留为 selfcheck 工具细节；
> 与本文冲突时，以本文和用户当前指令为准。已发布基线 **v0.5.15**（2026-12-27，含 B-001a/b/c 世界类型与 BUG-001..004）；
> 上一版 v0.5.14；Backlog 见 `docs/BACKLOG.md`。

## 0. 用户 2026-12-27 的 5 条硬要求（最高优先级）

1. **只测试一次**：除非属于「测试稳定性」必须反复测试的项目（帧率/benchmark 重复取稳定值、网络/更新检查等易波动项，
   且须在 run plan 中事先标注），否则同一份代码树**只测试一次**；通过后不因“稳妥”重跑。失败→修复→新树→只重跑失败层一次。
2. **后台静默，不频繁弹窗**：开发/自检全程后台、无可见窗口；QML smoke 用 **offscreen + software**。可见窗口 smoke、
   帧探针（置顶+移鼠标）、真实点击仅在用户明确要求或离开电脑时进行，绝不在日常/后台运行。
3. **善用并行但负载均衡**：并行开发必须有**工作量估算与均衡**；不得把绝大多数工作塞给一个单元/agent 而其余等待。
   一个 lane 预计 >15 min 就拆成两个或由 lead/空闲 lane 分担；lead 不得空等，必须同时做集成/验收/文档骨架/脚本。
4. **只提交代码更新，不得擅自打包/发布**：从 2026-12-27 起默认交付 = 修改 + 对应测试/必要文档 + `git commit`/`git push`。
   **未经用户明确说“打包/发布/发版/tag/release”，绝不运行 `scripts/package.ps1`、不生成/更新 `dist/` zip、不 bump 版本号、
   不打 tag、不跑 `gh release`、不改 README 下载链接/release notes 发布版**。用户明确要求发布时才走 §8。
5. **1.0.0 前一律快速自检**：自检是**不完整的**——只测本次改动影响的功能，**省略未改动功能的测试**；默认不跑全量 72 场景 smoke、
   不跑全量 benchmark、不跑全量回归/帧探针。全量回归只在 **1.0.0** 或用户明确要求“全量回归”时进行；若用户明确要求发布，
   1.0.0 前也仍按快速自检（可加包结构/版本/SHA 校验，不默认全量）。

> 用户指令 > 本文；若用户在某次任务中明确覆盖某条（例如「这次跑全量」「可以发布」），仅该次生效，之后恢复本文。

## 1. 为什么改：v0.5.11–v0.5.14 的教训

| 轮次 | 墙钟 | 实际验证计算 | 主要浪费 |
|---|---:|---:|---|
| v0.5.11 | ~25 min | ~11 min | 全量可见 smoke + 人工截图/帧测 |
| v0.5.12 | ~60 min | ~10 min | 2 个探索型 agent + 并行计时干扰反复复测 |
| v0.5.13 | ~40 min | <2 min | 审计/workflow 大文档 + 全量 smoke 弹窗被打断 |
| v0.5.14 | ~57 min | ~10–12 min | 4 个 agent 重叠（app/QA 重复写 static+bridge）、多 build、文档晚于打包→重打 |

**慢的根因不是测试本身**：1) agent 过多、报告过大、重复做测试；2) 全量/可见窗口测试进入日常循环；3) 没有代码冻结和一次性打包；
4) 验收后置、口径返工；5) 无时间盒/负载估算；6) 手工串命令。v2.1 用 5 条硬要求 + 分层 change-scoped + 单一入口解决。

## 2. 角色、并行与负载均衡

| 角色 | 数量 | 职责 | 禁止 | 时间盒 |
|---|---|---|---|---|
| **Lead** | 1 | run plan/验收、**唯一** build/integration、唯一 `flow`/commit/push、文档、最终汇报；用户明确要求时才打包/发布 | 不把可并行工作堆给单个 lane；不重复 lane 测试；不空等（并行做验收/文档/脚本） | 计划 ≤2 min；集成 ≤5 min；汇报 ≤2 min |
| **Lane agent** | 1–2（大改最多 3） | 修代码 + 写本 lane 测试 + 自测 + ≤25 行报告 | 不改 docs/版本号/git；不 build `build`；不跑 full/benchmark/package；不弹窗 | 小 10 min / 中 15 min / 硬上限 20 min |
| **QA/Verifier** | 0–1（跨模块或大改） | 从开始就写验收/失败用例；lane 完成后只做一次独立验证与盲区；发现 bug 退回 lane | 不重写 lane 测试、不写产品代码、不做开放式审计 | 10–12 min |
| **Docs** | 0–1（仅大版本/新功能且 lead 忙时） | 写指定 docs/README/CHANGELOG | 不碰代码/测试/版本号；不发布 | 10–15 min |
| **Audit/Optimizer** | 仅用户明确要求 | 只读审计/单点优化 | 不修产品代码、不跑 full、不弹窗 | 15 min 上限 |

**负载均衡硬规则**（用户第 3 条）：
- 开工时每个 lane 写**预计工作量**（按条目数×难度/涉及文件/预计分钟）；任何 lane 预计 >15 min **必须拆分**（按模块/条目/依赖切两半）或由 lead/空闲 agent 分担；不得出现「一个单元 20+ min、其它 lane 5 min 就空闲等待」。
- 计划中最大 lane 与最小 lane 预计时长差 ≤50%；例：25 个 bug 若 app 侧 ~17 项，拆为 app-core（state/log）与 app-ui/copy 两个 lane，或让 lead 并行负责文案/i18n 与验收；core 与 QA 同时开始写测试。
- **Lead 不允许空等**：等待 lane 时做可并行的 = 基线 build、验收命令/run plan、文档骨架（不含未定数字）、测试/脚本准备、检查 diff。
- 50% 时间点每 lane 发 3 行 checkpoint（已完成/剩余/风险）；若某 lane ETA 超过上限，lead 立即**拆分剩余**给空闲 lane 或自己接管，不等它慢慢做完。
- 依赖尽量并行：测试编写与实现可同时（QA 先写红用例）；只有真正依赖（如必须 build 后才能跑）才串行。
- 不做「为并行而并行」：若只有一个 ≤10 min 的独立小任务，直接 1 个 lane 或 lead 自己做；不要凑 4 个 agent。

## 3. 新原则（强制）

1. **记录不实现**：用户说「记录/以后做/现在不做」→ 只更新 `docs/BACKLOG.md`；不写产品代码、不改行为。
2. **先验收后写码**：≤2 min 写 `_scratch/runs/<id>/plan.md`：范围/不做/验收命令/写文件与 owner/**工作量估算**/时间盒。
3. **Lead 单点集成**：唯一 build `build`、唯一 `scripts/flow.ps1` 运行者、唯一 git 提交/推送者；agent 不提交、不改版本号/README/release notes（docs lane 例外）。
4. **文件单一 writer**：每个文件一个 owner；agent 不改他人文件/共享测试/流程文件。
5. **测试一次**：同一代码树同一检查只跑一次；通过即记录证据，**不“再确认一遍”**。`scripts/flow.ps1` 以树哈希缓存已通过结果。只有：代码变了、失败修复后、用户明确要求、或 stability 项目（plan 中标注）可重复。**禁止** `-Force` 式重复通过的门禁。
6. **静默/headless**：默认只跑 headless/offscreen；QML smoke 必须 offscreen 环境；不启动会弹窗的窗口；不跑帧探针/真实点击（除非用户要求）。
7. **1.0.0 前只做 change-scoped 快速自检**：按 §4 路由；只测改动相关功能 + 1 次构建/静态守卫；**省略未改动的功能测试**；不跑全量 72 场景、不全量 benchmark、不跑全量回归；全量只在 1.0.0 或用户明确要求。
8. **只提交代码，不擅自发布**：默认结束于 commit+push；无版本 bump/tag/zip/gh release/package；除非用户明确要求（§8）。
9. **代码冻结后文档一次写完**：测试绿了再写必要文档；文档定稿才提交。若用户要求发布，打包/zip 校验在文档定稿后只做一次。
10. **时间盒/输出预算**：lane 10–20 min 硬上限；50% checkpoint；agent 最终报告 ≤25 行（细节放日志）；不出 20 KB 报告。
11. **评审只针对改动**：lead review `git diff` + lane 测试证据；不做全库代码审查/重新审计，除非用户要求。
12. **环境清理**：不遗留 WitchFinder/子进程；不改用户 QSettings/OpenCL cache（测试用隔离/备份恢复）；`git status` 只含预期改动。

## 4. 验证：1.0.0 前的快速自检（唯一默认门禁）

**入口：`powershell -NoProfile -ExecutionPolicy Bypass -File scripts\flow.ps1`**（自动按改动路由，headless；细节见 §6）。
`scripts/selfcheck.ps1` 仍是 L0 quick 的实现与底层工具（不直接日常手串多条命令）。

| 改动类型 | 自动运行（只一次） | 明确不跑（未改动功能） |
|---|---|---|
| 仅 docs/BACKLOG/AGENTS/流程文档 | quick：版本/worktree/static/i18n（~5 s） | build/core/probe/bridge/smoke/benchmark |
| QML/文案/主题/输入/动画/overlay（BUG-001/003/004…） | quick → build → 相关 **offscreen** smoke 1–4 场景（按文件映射） | core 全量、benchmark、全量 smoke、bridge（除非同时改 bridge） |
| QmlBridge/日志/设置/状态/更新检查（需要时） | quick → build → `tests/bridge_probe`（一次性）→ 相关 offscreen 1–3 场景 | core/benchmark/全量 smoke |
| core/搜索/GPU/群系/算法（含 B-001 世界类型） | quick → build → core tests（一次）→ java/coverage probe → 若算法相关：`benchmarks/benchmark.ps1 -Quick` 一次 + 必要 hits/counts 对拍（按 plan 标 stability 可重复）→ 受影响 GPU/CPU 验证 | 全量 72 场景 smoke、帧探针、全量回归；未改动的 UI/设置测试 |
| 打包/benchmark/流程脚本 | quick + 对应脚本正/反例（只跑受影响项） | core/smoke（除非其改动影响） |
| 用户明确要求发布 | 快速自检（按上表）+ 版本/包结构/SHA/zip 校验；**不做全量回归**（1.0.0 前） | 全量 smoke/benchmark/帧探针（除非用户要求） |
| 1.0.0 或用户明确要求「全量回归」 | 全量 core/probe/bridge/offscreen smoke/benchmark/回归对拍（一次；稳定性项按标注重复） | — |

**规则**：
- `flow.ps1` 的映射只选与变更文件相关的 smoke 场景（如 `Field.qml`→输入相关场景；`HelpOverlay`→help/overlay；`ActivityDock`→activity 场景）；用户可在 run plan 用 `-Filter` 增加，但默认不扩大。
- **不重跑已通过项**：树哈希未变时 `flow.ps1` 直接返回缓存 PASS（"already verified"）；`-Force` 只用于用户明确要求重测或 stability 项。
- **失败**：只重跑失败层，修复后再跑该层一次；同一 gate 最多 2 次。失败日志路径要给 lead。
- **稳定性例外**（须在 plan 标注）：帧探针多轮、benchmark 重复取 best/median、网络/更新检查/带随机性的 UI smoke；默认仍只跑一次 `-Quick` benchmark；帧探针只在用户要求时。
- offscreen 环境固定：`QT_QPA_PLATFORM=offscreen`、`QT_QUICK_BACKEND=software`、`QT_PLUGIN_PATH=C:\Qt\6.11.2\msvc2022_64\plugins`、`PATH` 前置 `C:\Qt\6.11.2\msvc2022_64\bin`、`QT_QPA_FONTDIR=C:\Windows\Fonts`。软件渲染仅作尺寸/内容/两两不同/布局检查，不等于主观视觉；主观视觉抽查只在用户要求或 1.0.0 前偶尔一次（由用户决定）。
- 不跑全量 72 场景 smoke / 全量 benchmark / 帧探针；不做未改动功能的回归；不因“感觉不稳”重复跑通过项。

## 5. 日常 Runbook（默认，只提交代码；不打包/不发布）

```text
[0] Intake + plan（≤2 min，lead）
    ├─ 用户说“记录/以后做”→ 只改 docs/BACKLOG.md → 汇报结束。
    ├─ 要做 → 写 _scratch/runs/<id>/plan.md（≤40 行）：ID、范围/不做、验收、写文件/owner、工作量估算、时间盒。
    └─ 建 shared tasks（写范围）并明确 lane 划分（负载均衡，见 §2）。
[1] 并行执行（≤10–20 min，1–2 lanes，必要时 QA）
    ├─ lane：先写/改 1–3 条验收测试（红）→ 最小修复 → 绿；只跑本 lane 快速测试一次；≤25 行报告。
    ├─ lead：同时做基线 build、验收命令、文档骨架、diff 评审准备（不空等）。
    ├─ QA（如启用）：开始即写独立验收/盲区测试；lane 完成后只做一次复核；不重写 lane 测试。
    └─ 50% checkpoint：每 lane 3 行；超时/超载 → 拆分或 lead 接管，不允许别人空闲等。
[2] 代码冻结 + 一次快速门禁（≤2–3 min）
    ├─ lead：review `git diff`（仅改动）；跑 `scripts\flow.ps1` 一次（自动 quick + 受影响检查，headless）。
    ├─ 失败 → 原 owner 修 → 新树 → 只重跑失败层一次；成功 → 冻结。
    └─ 写必要文档：多为不写；用户可见改动补 CHANGELOG 一句/README 一句（不是发布说明）；版本号默认不动。
[3] 提交（≤1 min）
    ├─ lead：`git add` 预期文件 → commit（message 说明范围/验证）→ `git push origin main`。
    ├─ 不 bump 版本、不打包、不打 tag、不 gh release、不改 dist。**除非用户明确要求（→ §8）。**
    └─ 更新 BACKLOG 状态（已做项 Done/链接 commit）；结束。
[4] 汇报（≤20 行，lead）
    └─ 改了什么/文件/测试数字（实际跑过的）/已知限制/下一步；≤3 条 retrospective（若异常）。
```

**完成定义（DoD，默认）**：验收项满足 + 对应测试（只跑一次）通过 + 改动文件/必要文档已提交推送 + 无遗留进程/QSettings 脏状态。
**不包含**：打包、版本号、tag、GitHub Release、README 下载链接、全量回归。

## 6. `scripts/flow.ps1`（落地后的唯一自检入口）

- `flow`（默认，change-scoped）：计算当前树哈希；若与上次 PASS 相同→直接“already verified”退出 0（test-once 缓存）。
  否则：`selfcheck quick` → 按改动文件路由：
  - `src/core/**` 或核心测试：增量 build → `witchfinder_tests` 一次 → java/coverage probe → 算法文件（gpu/search/worldgen 算法）另跑 `benchmark.ps1 -Quick` 一次 + plan 要求的对拍；
  - `src/ui/**`、`src/main.cpp`：增量 build → 相关 offscreen smoke（1–4 场景）→ 若 QmlBridge/日志/设置/状态/更新检查被改：`tests/test_bridge_probe.ps1` 一次；
  - 仅 docs/scripts：quick；`-Filter` 可显式加 offscreen 场景；`-DryRun` 只看路由；`-Force` 仅用户要求/稳定性重测。
  - 默认**不跑**：全量 smoke、帧探针、全量 benchmark、未改动区域测试；**不弹窗**；不打包/不发布。
- `scripts/selfcheck.ps1`：保留 L0 quick（`-Level quick` = version/worktree/static/i18n ~5 s）。它的 `standard/release` 全量路径
  **不再是日常/默认流程**；只有用户明确要求全量或 1.0.0 才用，且需 lead 明确批准。
- 输出：`_scratch/flow/<时间戳>/summary.txt`、各阶段日志；缓存 `_scratch/flow/last-pass.json`（树哈希）；失败退出码 1。
- 不在 `flow` 里做：package/dist/tag/push/release/版本 bump。这些只在 §8 用户明确要求时另走发布步骤。

## 7. Agent 任务单与报告（限长）

**task brief（lead→lane，≤20 行）**：只读相关 backlog/审计小节（不读全库）；允许/禁止文件；验收命令/期望与要写的测试；**预计工作量/时间盒**；50% checkpoint；报告格式。
**lane 最终报告（≤25 行）**：结果 DONE/PARTIAL/BLOCKED；改了哪些文件（≤8）；测试/命令→实际数字（只贴摘要）；风险≤5 条；需 lead 做的事。
**QA 报告（≤20 行）**：独立验证的场景/checks、发现（附文件:行）、是否退回 lane；不重写已有测试。
**禁止**：长报告/全量目录/重复日志/“应该可以”；agent 改 docs/版本/git/构建 `build`/跑 full/弹窗。

## 8. 用户明确要求「打包 / 发布 / tag / release」时（仅此才做）

1. 先确认用户原话包含发布意图（如「发布 vX」「打包上传」「打 tag」）；仅这些词才触发；**没有就不做**。
2. 默认仍按 §4 快速自检 + 包校验；全量回归仅在 1.0.0 或用户明确要求「全量」时做（1.0.0 前不做）。
3. 版本号/README/CHANGELOG/release notes 仅在发布任务中更新；`package.ps1`/zip/SHA/tag/gh release 只在发布任务中执行；完成后核对远端 SHA。
4. 发布流程尽量一次到位：文档先定稿 → 快速自检 → package → zip 校验 → commit/tag/push/release；最多重打 1 次（自动/明确原因）。
5. 1.0.0 前不得以“发布需要”为借口顺手跑全量 smoke/benchmark；除非用户明确说全量。

## 9. 批准后的落地（本版实际执行项）

- [x] 根 `AGENTS.md`：硬规则摘要（会话必读；违反即停）。
- [x] 本文 v2.1：按用户 5 条要求修订并生效（本文件）。
- [x] 新增 `scripts/flow.ps1`：change-scoped、headless、offscreen、树哈希缓存、只测一次；默认不发布。
- [x] `docs/dev-workflow.md` 顶部注明：日常/默认以 v2.1 + flow 为准；release/full 仅在用户要求或 1.0.0。
- [x] 未改产品源码/版本号/打包/发布；Backlog 5 项保持 `Recorded`（现在不实现）。
- 下一个任务开始，所有开发严格按本流程；如某次实际运行发现流程问题，lead 先报告并提议改流程（经用户批准），不自行放宽。

## 10. 目标（v2.1，试行 5 个任务后回看）

- 小任务（≤3 项 UI/文案/bug）：**≤10 min** 到 commit+push；中等（≤10 项）：**≤20 min**；大（25 项/新功能）：**≤30 min**。
- 每个 lane ≤15–20 min；任何 lane 卡住 >50% 预算立即拆分/接管；无空闲等工。
- 日常测试计算 ≤1–2 min（核心改动 ≤1 min + 受影响 smoke ≤1 min）；0 弹窗；通过项只跑一次。
- 返工 ≤1 次；无重复测试/重复打包；文档返工 0；不擅自发布（0 次）。
- 若目标连续两次未达成，lead 必须做 3 条 retrospective 并向用户提案调整（需批准）。
