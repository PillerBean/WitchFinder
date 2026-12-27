# Agent Fast-Flow v2 — 开发流程重构提案（待批准）

> 状态：**提案（待用户批准）**。批准后本文 + 根目录 `AGENTS.md` 生效，后续所有任务**永久严格按此执行**；
> 修改流程本身也必须经用户批准。记录日期：2026-12-27；适用：WitchFinder 本仓库（含 Agent Teams / 子代理）。
> 已有工具文档 `docs/dev-workflow.md` 保留为 selfcheck 细节参考；两者冲突时以本文为准。

## 1. 为什么慢：v0.5.11–v0.5.14 的实测诊断

| 轮次 | 内容 | 墙钟 | 实际计算/测试量（约） | 主要浪费 |
|---|---|---:|---:|---|
| v0.5.11 | 活动栏/快捷半径/帧率 | ~25 min | smoke ~8 min + 探针/基准 ~3 min | 全量 smoke + 多次实机帧测；人工截图 |
| v0.5.12 | CPU/GPU 算法优化 | ~60 min | 基准/探针 ~10 min | 2 个优化 agent 探索+接力；计时受并行负载干扰多次复测 |
| v0.5.13 | 移除种子页 + 审计 + workflow | ~40 min | 定向 smoke <1 min；全量因弹窗中止 | 2 个只读审计 + 1 个 workflow agent（写 1790 行脚本/57 KB 计划）；全量 smoke 弹窗被打断 |
| v0.5.14 | 修 25 项 + W-01 | **~57 min** | core 20s、static 0.8s、i18n 4s、bridge 36s、benchmark 6s、offscreen smoke 7min、打包/校验 ~1.5min ≈ **10–12 min** | 4 个 agent + lead；app agent 31min、QA 12min、core 25min、pack 25min；QA 重写 app 已写的 static/bridge 测试；多轮重复构建/打包；文档晚于打包→重打；口径/计数返工；大量长报告 |

**结论：慢的不是验证本身，而是流程：**

1. **Agent 过多 + 过度探索**：为并行而拆出 audit/workflow/pack/QA 等 3–4 个 agent；读大量文档、写 25–70 KB 报告和 1790 行脚本，turn 很长；真正编码时间不到 1/3。
2. **重复劳动**：app agent 已写 48 条静态哨兵 + 125 checks 探针，QA 又重写 static/bridge；core agent 已有探针，lead 又跑一遍；多份测试/报告重叠。
3. **没有代码冻结与单一构建/发布**：边写边打包，打包后改 README/release notes → zip 校验失败→重打；多个 build 目录、多个 agent 同时 build/benchmark → 锁 exe、计时被噪声打爆、反复复跑。
4. **全量实机测试进入日常循环**：72 场景可见窗口 smoke ~7–8 min 且弹窗干扰用户（中止/重跑）；offscreen 直到 v0.5.14 才用起来；`standard` 默认还跑非 Slow 可见 smoke。
5. **验收后置**：先实现→后补测试→再补 static/文档→最后发现文案/计数/版本不一致；release notes 先写后改。
6. **文档/测试基础设施膨胀**：每版重写 architecture/verification/research/审计附件；1790 行 selfcheck 本身成为维护负担；事实来源分散。
7. **工具调用与输出过大**：lead 手工串几十条命令、读长报告/长目录；等待/轮询；重复校验。
8. **没有时间盒和停止规则**：turns 没有硬上限；只有全部做完才交回；无 50% checkpoint。

## 2. 新流程目标（可量化）

- **小任务**（≤3 个 bug / 文案 / 页面小改）：**≤15 min** 从开工到可发布；lead/agent 关键路径 ≤8 min。
- **中等任务**（如 4 个 backlog 项中的 UI 修复批次 ≤10 项）：**≤25 min**。
- **大任务**（v0.5.14 规模 25 项/新功能）：**≤40 min**（v0.5.14 为 57 min）。
- **发布门禁**（代码冻结后、全自动 headless）：**≤12 min**，一次通过；**最多重打 1 次**（且由脚本自动处理，不靠手改）。
- **默认 0 弹窗**：日常、验收、发布门禁全部 headless/offscreen；真实窗口仅用户明确要求/离开电脑时。
- **Agent 数**：同时 ≤3 个队友（通常 1–2 个；lead 不算）；**禁止为可串行工作 spawned 4 个**；每个人最终报告 ≤30 行。
- **返工**：每个 lane 最多 1 轮失败重试；同一全量门禁最多跑 2 次。
- **无重复**：一个文件只有一个 writer；一个测试只归一个 owner；已由 lane 写的测试 QA 不再重写。

## 3. 新原则（强制的 12 条）

1. **记录先行**：用户说「记录/以后做/现在不做」→ 只写 `docs/BACKLOG.md`，不写产品代码。研究可做（只读、限时），但不改行为。
2. **先验收后写码**：开工 2 分钟内写清：范围 ID、明确不做项、验收命令/证据、写文件清单、owner、时间盒；写入 `_scratch/runs/<run-id>/plan.md`（≤40 行）。
3. **Lead 是唯一集成者**：只有 lead 能写 `build/`、`dist/`、docs、git commit/tag/push/release；agent 禁止打包/发布/提交/改文档（除非显式被分配 docs-only）。
4. **最多 3 个队友、按交付物分 lane**：不能按“审计/QA/文档/pack”拆成碎片并行；同一模块的多项修复交给同一个 lane。能由 lead 并行做的（文档骨架、基线构建、小脚本）不再单独 spawn。
5. **文件单一 writer**：run plan 里列出每个文件的 owner；重叠即拆/串行；agent 不得顺手改别人文件或共享测试。
6. **测试随修复同 lane 交付**：lane 自己写/改验收测试（红→绿）；QA 只 review/补盲区，不重写。测试只在一个独立文件/目标里，不被两层 agent 各写一遍。
7. **单一构建与单一门禁**：lead 在 `build` 只 build 一次；agent 需要编译用自己的 `build-<lane>`（禁止并发跑 benchmark/帧测）。门禁只跑一条 flow 命令，不手工串测试。
8. **Headless 默认**：静态/i18n/core/probe/bridge/benchmark 都是无窗口；QML smoke 一律 **offscreen**（`QT_QPA_PLATFORM=offscreen` + `QT_QUICK_BACKEND=software`，v0.5.14 实测 72 场景/508 checks 无窗口通过）。可见窗口 smoke 只在用户离开电脑且明确允许时，绝不在后台弹。
9. **分层验证，不全量重跑**：按改动类型只跑需要的层（见 §5）；全量 72 场景 smoke、全量 benchmark 只在 release gate 一次；小改只跑 `quick` + 相关 headless + 相关 offscreen 场景。
10. **代码冻结 → 文档一次写完 → 打包一次**：测试/代码绿了再写 release notes/CHANGELOG/README；文档定稿后才打包 + zip 校验；之后不再改文档/打包（由脚本保证）。
11. **时间盒与 50% checkpoint**：lane 上限 15/25 min；到 50% 报 3 行进度（做到哪、风险、ETA）；超时 lead 必须砍 scope/改用更简方案/接管，不允许无限等待；agent 超过 30 min 自动视为失败并停止。
12. **输出预算**：agent 最终报告 ≤30 行（改了什么/文件/测试数字/风险/下一步）；细节放日志，不写 20 KB 报告。每版文档 = release notes（≤120 行）+ CHANGELOG 条目 + README 亮点；只有契约/架构变化才动 architecture/verification/research。不主动生成审计/大型计划文档，除非用户要求。

## 4. 角色与时间盒（Agent Teams 的正确用法）

| 角色 | 数量 | 谁 | 主要工作 | 禁止 | 预算 |
|---|---|---|---|---|---|
| **Lead** | 1 | 根 agent | 记录/拆解/验收、写 run plan、唯一 build、集成、唯一 flow/release、文档、git/release、最终汇报 | 不把可串行的活丢给多个 agent；不重复 lane 的测试；不在代码冻结前写 release notes 数字 | 计划 2 min；集成/文档 5–8 min；发布 5–12 min |
| **Lane agent**（code+test） | 1–2 | 按模块（如 core / app+QML / 文案+打包） | 读局部审计条目→修代码→写该 lane 的测试→自测→≤30 行报告 | 不改 docs/tests 之外文件；不 build `build`；不跑 full smoke/benchmark/package；不 git；不改版本号 | 小 15 min / 大 25 min，硬上限 |
| **QA/Verifier** | 0–1（仅在跨模块/大改时） | 独立验证 | 读 run plan 验收项；**开始就写测试规格/失败用例**；lane 完成后跑一次独立验证；补盲区；不重写 lane 测试、不写产品代码 | 不改成产品逻辑（发现 bug 退回 lane）；不写长报告；不做开放式审计 | 12–15 min |
| **Docs** | 0–1（仅大版本/新功能） | 可在 release gate 期间并行 | 只改 docs/README/CHANGELOG 指定文件 | 不碰代码/测试/版本号；不发布 | 15 min |
| **Audit/Optimizer** | 仅在用户明确要求时 | 只读/实验 | 只读审计/单点优化；限时 15 min；写 ≤40 行结论 + 证据路径 | 不修 bug（除非同一任务批准）、不写产品代码、不跑 full | 15 min |

**Spawn 规则**：能 2 个 lane 并行就不开第 3 个；QA 可以由 lead 兼任（小改）。把一个 agent 当“全包工头”（读全库→实现→写测试→跑全量）比 4 个短工更快时，就直接用 1 个 lane。

## 5. 验证分层与改动路由（核心提速点）

| 层 | 命令/内容 | 何时必须跑 | 耗时预算 | 是否弹窗 |
|---|---|---|---|---|
| **L0 quick** | `scripts/selfcheck.ps1`：version/worktree/static181/i18n | 每次改动后；提交前 | **~5 s** / 210 checks | 否 |
| **L1 core/probe** | build + `witchfinder_tests`（2797）+ java probe + coverage probe | 改 `src/core/**`、搜索/GPU/密度/群系 | ~25–35 s（增量 build + tests） | 否 |
| **L1 benchmark** | `benchmarks/benchmark.ps1 -Quick`（60）；算法改时再加 dump/hits 对拍（`_scratch/opt-baseline` 或 `v0512-clean`） | 改 CPU/GPU/算法/缓存/预筛/搜索参数 | 6 s（对拍另计） | 否 |
| **L2 bridge** | `tests/test_bridge_probe.ps1`（11 场景/125 checks；增量约 14 s，新 build 约 36 s） | 改 QmlBridge / 日志 / 设置 / 状态 / 文案动态版本 / platform/GPU 状态 | 14–36 s | 否 |
| **L2 offscreen smoke** | `tests/test_ui_smoke.ps1`，设 offscreen 环境；`-Filter` 受影响场景，或 release 全量 72/508 | 改 QML 布局/文案/主题/导航/overlay/地图；release 全量 | 单场景 3–11 s；相关 3–6 场景 20–45 s；全量 **~7 min** | **否**（offscreen） |
| **L3 release gate** | 一条 `flow release`：全量 quick/core/probe/bridge/benchmark(按需)/offscreen smoke/package/zip/SHA/docs/i18n | 发布前一次 | **≤12 min**（后台） | **否** |
| **可选真机** | 真实窗口目视、鼠标/滚轮/DPI 抽查、帧探针（会置顶+移鼠标） | 用户明确要求或离开电脑时；不进入默认门禁 | 用户安排 | 是 |

**路由表（lead 开工时按 diff 选择，不多跑）**

| 改动 | 必跑 | 不必跑 |
|---|---|---|
| 只改 `docs/`、BACKLOG | quick + 链接/版本检查 | build/core/smoke |
| QML 文案/布局/主题/输入框（BUG-001/003/004 等） | quick → build → static → **相关 offscreen 3–6 场景**（输入/主题/更新/设置） | core/benchmark/全量 smoke（除 release） |
| QmlBridge / 日志 / 设置 / 状态 | quick → build → bridge probe → 相关 offscreen | benchmark（无算法） |
| core / 搜索 / GPU / 群系（含 B-001 世界类型） | quick → build → core/probe → benchmark + hits 对拍 → 相关 offscreen/全量 GPU；release 前全量 | 全量 smoke 日常 |
| 打包/benchmark/流程脚本 | quick + 对应脚本正/反例；release 时 zip verify | core/smoke（按需） |
| 发布 | **release gate 一次**（含全量 offscreen smoke） + 远端 SHA 核对 | 可见窗口 smoke（除非要人工抽查） |

**Offscreen smoke 环境（固定）**：`QT_QPA_PLATFORM=offscreen`、`QT_QUICK_BACKEND=software`、
`QT_PLUGIN_PATH=C:\Qt\6.11.2\msvc2022_64\plugins`、`PATH` 前置 `C:\Qt\6.11.2\msvc2022_64\bin`、
`QT_QPA_FONTDIR=C:\Windows\Fonts`。软件渲染像素与真窗口不同，只用于尺寸/非空/两两不同/内容/布局判定；
主观视觉抽查最多 release 后一次或用户要求时。

## 6. 一次任务的标准作业（Runbook）

```text
[0] Intake/Record (≤2 min) — lead
    ├─ 用户说“记录/以后做”→ 只更新 docs/BACKLOG.md，结束。
    └─ 要做 → 建 _scratch/runs/<id>/plan.md：ID、验收、不做、写文件、owner、时间盒；建 shared tasks（写范围）。
[1] 并行执行 (≤15–25 min) — 1–2 lanes（必要时 + QA）
    ├─ lane：先写/改 1–3 条验收测试（红）→ 最小修复 → 绿；自测只跑本 lane 快速层。
    ├─ lead：同一时间做基线 build / 流程脚本 / 文档骨架 / 验收命令，不空等。
    ├─ 50% checkpoint：每 lane 3 行状态（无需 lead 轮询；完成即报）；超时 lead 砍 scope。
    └─ QA（若启用）从开始写独立验收/盲区测试，完成后只做一次复核，不重写 lane 测试。
[2] 代码冻结 + 集成 (≤5–8 min) — lead
    ├─ lane 交回：≤30 行报告 + 改动文件 + 测试数字 + 风险。
    ├─ lead build 一次；跑 L0 + 受影响 L1/L2（一次命令）；失败 → 原 owner 修 → 只重跑失败层。
    ├─ 过 → 冻结代码；写 release notes/CHANGELOG/README；version bump；文档只写一次。
[3] Release gate (≤12 min，后台 headless，一次) — lead
    ├─ flow release：fresh build → quick → core/probe → bridge(按需) → benchmark(按需) →
    │  full offscreen smoke(72/508) → i18n → package → zip verify/SHA/docs → 解压版 i18n/5 场景。
    ├─ 绿 → commit/tag/push → gh release → 下载核 SHA → 更新 BACKLOG/fix 表。
    └─ 红 → 只修失败项；重跑失败层 + 重跑一次 gate；最多重打 1 次（自动，不手改 zip）。
[4] Closeout (≤3 min)
    └─ 精简最终汇报（≤20 行）+ 3 条 retrospective（哪里慢/下次改什么）；更新 goal/todo；不留下进程/QSettings 脏状态。
```

**Release gate 顺序固定**（避免 v0.5.14 的“打包后改文档”）：
`version/docs 完整性 → fresh build → quick → core/probes → bridge(按需) → benchmark(按需) → full offscreen smoke →
i18n(含 dist) → package（要求 release notes/README/CHANGELOG 已存在、exe 新鲜）→ zip verify/文档哈希 → 解压版 i18n/抽 5 场景 → SHA`。
只有全绿才 `git tag`/release。文档/版本没定稿 → gate 不会开始（version/docs 层先失败）。

## 7. Agent 任务单与报告模板（限长，强制）

**task brief（lead→lane，≤20 行）**：范围 ID（只读对应审计/backlog 小节，不读整库）；允许文件；禁止文件/操作；
验收命令/期望（含要写哪些测试）；时间盒；50% checkpoint 规则；最终报告格式。

**lane 最终报告（≤30 行，直接发消息，不写长 md）**：
```
结果：DONE / PARTIAL / BLOCKED（一句话）
改了：文件列表（≤8）；新/改测试名；新增 strings/key（若有）
验证：命令 → 通过数字（只贴摘要，不贴全文）；失败/重试（≤3 行）
风险/未决：≤5 条；需 lead 合流/跟进事项
```

**禁止**：25 KB 报告、全量目录列表、重复贴日志、无证据的“应该可以”、agent 自己改版本号/docs/git。

## 8. 强制与违规处理（「永远严格」的落地）

批准后立即落地：
1. 根目录 **`AGENTS.md`**（≤120 行，必须每次会话先读）：记录 §2–§6 的 MUST/NEVER + 一句「流程修改需用户批准」；任何 agent prompt 首句引用它。
2. **`docs/agent-workflow-v2.md` 标为已批准**；`docs/dev-workflow.md` 顶部指向 v2（selfcheck 细节保留）。
3. **唯一日常入口**：新增/收敛 `scripts/flow.ps1`（或把 selfcheck 收敛为 `quick/verify/release`），默认 **headless + offscreen**、change-scoped、缓存 bridge 构建；release 单命令 headless；`standard` 不再默认弹可见 smoke。旧的手工命令链只在排障时用。
4. Backlog 门禁：`docs/BACKLOG.md` 的 `Recorded` 项未经排期不改代码。
5. Lead 每轮开工先贴/写 plan 与验收；结束时写 3 条 retrospective；偏离流程必须说明原因。
6. **违规**：出现弹窗打扰用户、重复测试/重复打包、agent 超时未停、超写范围、不改验收报告就发布 → lead 立即停止该路径、回滚到门禁前、按流程重来；同一违规连续两次，下一轮必须先修流程再干活。
7. 用户可在任意任务直接覆盖流程（用户指令 > 本文）；流程变更由 lead 提案 + 用户批准，不自行放宽。

## 9. 批准后首批落地清单（等批准后执行，不是现在写产品）

- [ ] 写根 `AGENTS.md`（§3–§6 + 时间盒 + 报告预算 + 禁止项 + 违规）。
- [ ] 将本文状态从「待批准」改为「已批准（日期/用户）」。
- [ ] 新增 `scripts/flow.ps1`：`flow quick`（=selfcheck quick）、`flow verify`（自动按 diff 路由 headless：build+static/core/probe/bridge+按需 benchmark+offscreen 受影响 smoke）、`flow release`（offscreen 全量 smoke + package + zip verify + SHA；一次命令）。缓存 bridge 构建；默认 offscreen；不弹窗；输出摘要 + 日志。
- [ ] `scripts/selfcheck.ps1`：standard 默认不再弹窗 smoke（改为 opt-in/offscreen）；release 默认 offscreen；更新 help/docs 与 `dev-workflow.md` 顶部指向 v2。
- [ ] README 加「开发流程」链接；`docs/BACKLOG.md` 登记当前 5 项。
- [ ] 用下一个任务（建议 B-001 或 BUG-001..004 批次）试跑 v2，记录实际时间；目标：小改 ≤15 min、大改 ≤40 min、release gate ≤12 min、0 弹窗；如未达标，retrospective 调整流程（需用户批准）。

## 10. 与 v1 的取舍（明确不做什么）

- **不再**每次打开 4 个后台 agent；**不再**让 QA/audit 重新写已有测试；**不再**日常跑可见窗口全量 smoke；**不再**每次全量 benchmark/帧探针；**不再**每版重写 architecture/verification/research/审计附件（只有契约变化才写）。
- **仍然保留**：core oracle/hits 对拍、static 防回归、i18n 完整性、headless bridge 状态测试、offscreen 全量 smoke、benchmark/hits 对拍、package/zip/SHA 校验、算法结果不变证据、release notes/CHANGELOG；这些是质量底线，只是**移到正确的层级和时机**。
- **默认无弹窗**不是减少测试：v0.5.14 的 72 场景全量 smoke 已在 offscreen 下通过；off-screen 可后台跑、可重复、不打扰用户。
- **Agent Teams** 留给真正并行的独立交付物（如 core 与 app 两 lane；QA 只在跨模块时）；小任务 1 个 lane + lead，更快。

---

**批准方式**：回复「通过」/「批准 v2」即生效并按 §9 落地；如需调整，请指出要改的条款（例如时间盒、agent 数、offscreen 默认、文档预算、release gate 命令）。批准前不改现有 workflow/脚本。
