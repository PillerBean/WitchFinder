# AGENTS.md — WitchFinder 会话必读（强制）

> 生效：2026-12-27；已批准流程全文：`docs/agent-workflow-v2.md`（v2.1）；待办：`docs/BACKLOG.md`。
> 每次会话/每个 agent 开始前必须先读本文件；与本文冲突的旧习惯（尤其 `docs/dev-workflow.md` 的 v1 默认）
> 不再适用。流程修改只可由用户批准；**用户当前指令 > 本文件**。

## 用户的 5 条硬要求（最高优先级，直到用户改口）

1. **只测试一次**：除事先标注的「稳定性测试」（帧率/benchmark 重复、网络/更新检查等波动项）外，同一代码树只测试一次；
   通过后不再“稳妥重跑”。失败→修复→新树→只重跑失败层一次。`scripts/flow.ps1` 按内容树哈希缓存 PASS。
2. **后台静默、不弹窗**：一切开发/自检在后台，无可见窗口；QML smoke 必须 **offscreen + software**。
   绝不日常跑可见窗口 smoke / 帧探针 / 真实点击；只有用户明确要求或离开电脑时才可以。
3. **并行但负载均衡**：先做工作量估算；不得把绝大部分工作堆给一个 lane 而其它等待。任一 lane 预计 >15 min 必须拆分/分担；
   lane 间预计工时差 ≤50%；lead 不得空等，同时做基线/验收/文档骨架；50% checkpoint；超时立即重分配。
4. **只提交代码，不擅自打包/发布**：默认交付 = 改代码 + 必要测试/文档 + `git commit` + `git push`。
   **未经用户明确说“打包/发布/发版/tag/release”**：不跑 `scripts/package.ps1`、不生成/更新 `dist/` zip、不 bump 版本号、
   不打 tag、不跑 `gh release`、不改发布版 release notes/README 下载链接。用户明确要求时才走 `docs/agent-workflow-v2.md §8`。
5. **1.0.0 前只做快速自检**：不完整自检——只测本次改动相关功能，**省略未改动功能的测试**；不跑全量 72 场景 smoke、
   不全量 benchmark、不全量回归/帧探针。全量回归只在 **1.0.0** 或用户明确说“全量回归”时做。即使用户要求发布（1.0.0 前），
   仍按快速自检 + 包结构/版本/SHA 校验，不默认全量。

## 默认流程（详见 docs/agent-workflow-v2.md）

1. **记录不实现**：用户说“记录/以后做/现在不做”→ 只更新 `docs/BACKLOG.md`，不改产品代码。
2. **开工 2 分钟**：写 `_scratch/runs/<id>/plan.md`（≤40 行）：范围/不做/验收/写文件与 owner/工作量估算/时间盒；
   需要并行时建 shared task + 明确写范围。
3. **Lead 是唯一集成者**：只有 lead 写 `build/`、`dist/`、版本号、docs、git commit/push（用户明确要求时才 tag/release）、
   唯一运行 `scripts/flow.ps1`。agent 不得 commit、不得改版本/README/release notes、不得跑 package/全量/帧测。
4. **最多 1–2 个 lane（大改最多 3，含 QA）**；同一模块的多项修复归同一 lane；不能把同一测试文件给两个 agent；
   QA 只在跨模块/大改启用，开始就写验收测试、完成后只做一次复核、不重写 lane 测试。无并行价值时不 spawn。
5. **测试随修复**：lane 写 1–3 条验收测试（红→绿），只跑本 lane 相关快速测试一次；报告 ≤25 行（细节放日志，不写长 md）。
6. **代码冻结 → 一次 flow → commit/push**：
   - lead review `git diff`；运行 `powershell -NoProfile -ExecutionPolicy Bypass -File scripts\flow.ps1` **一次**（默认 change-scoped、headless、offscreen）；
   - 通过 → 写必要的简短 CHANGELOG/README 一句（不是发布说明）→ commit → push → 更新 BACKLOG 状态 → ≤20 行汇报；
   - 默认**不** bump 版本、不打包、不打 tag、不发布。只有用户明确要求才做发布步骤。
7. **时间盒**：lane 小 10 / 中 15 / 硬上限 20 min；lead 计划 ≤2 min、集成 ≤5 min、汇报 ≤2 min；50% checkpoint；
   超时或 ETA 超过上限 → 立即拆分/接管，不允许其它 agent 空闲等。
8. **输出预算**：agent 报告 ≤25 行；不写 20 KB 报告/全量目录/长日志；不主动做审计或大型计划文档（除非用户要求）。
9. **环境**：不遗留进程；不改用户真实 QSettings/OpenCL cache（测试需隔离/备份恢复）；不留下未预期改动/未跟踪垃圾；
   `git status` 只含预期文件。**不弹窗**。

## 验证入口（1.0.0 前唯一默认）

- `scripts/flow.ps1`（默认无参数）：内容树哈希；命中上次 PASS → 直接返回（不重跑）；否则 quick + 仅按改动路由：
  - docs/脚本 → quick（~5 s）；
  - `src/ui/**`/`src/main.cpp` → build + 相关 **offscreen** smoke 1–8 场景（按改动映射）；QmlBridge/日志/设置/状态改 → `tests/test_bridge_probe.ps1`；
  - `src/core/**` → build + core tests + java/coverage probes；算法相关 → `benchmark.ps1 -Quick` + 必要对拍；
  - 世界类型 / GPU 搜索 / SearchPage/bridge 相关改动 → 另跑 headless `witchfinder_worldtype_probe`（GPU fast Large/Single/Amplified + CPU parity；flow 自动）；
  - `-DryRun` 只看路由；`-Filter` 显式加 smoke 场景；`-Force` 仅在用户要求重测/稳定性重测时用。
- **不要**默认运行：`selfcheck.ps1 -Level standard/release` 全量路径、全量 72 场景 smoke、帧探针、全量 benchmark、未改动区域测试。
- 全量回归只在 1.0.0 或用户明确要求；可见窗口 smoke / 帧探针只在用户明确要求或离开电脑时。
- offscreen 环境固定：`QT_QPA_PLATFORM=offscreen`、`QT_QUICK_BACKEND=software`、`QT_PLUGIN_PATH=C:\Qt\6.11.2\msvc2022_64\plugins`、
  `PATH` 前置 `C:\Qt\6.11.2\msvc2022_64\bin`、`QT_QPA_FONTDIR=C:\Windows\Fonts`。

## 禁止（违反即停，回退到门禁前重来）

- 擅自 `scripts\package.ps1` / zip / tag / push tag / gh release / bump 版本 / 改发布版 release notes 或 README 下载链接。
- 日常或后台运行可见窗口 smoke / 帧探针 / 真实点击（用户未要求）；频繁弹窗。
- 同一代码树重复跑通过项 / “再确认一次” / 默认全量 smoke/benchmark/回归（1.0.0 前）。
- 把大块工作给一个 lane 而其它空闲等待；lead 空等不干活。
- agent 改 docs/测试 owner 外文件、跑 `build`/package/全量、git 提交、联网发布。
- 未记录验收就开工；未跑 flow 就提交；未经验证就声称通过；长报告/无证据“应该可以”。
- 把 `docs/BACKLOG.md` 的 `Recorded` 项擅自实现（现在不实现，需用户排期）。

## 违规处理

出现弹窗打扰用户、重复测试/打包、超时未停、超写范围、擅自发布、测试造假/未跑声称通过 → lead 立即停止该路径、回退到门禁前，
按流程重来并在汇报中说明原因；同一违规连续两次 → 下一轮先修流程（提案需用户批准）再干活。任何流程调整由 lead 提案、用户批准，
不自行放宽。
