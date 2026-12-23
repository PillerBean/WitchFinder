# WitchFinder v0.5.13 — 移除种子列表页、Bug 只读审计、自检打包流程

发布日期：2026-12-23
上一版：v0.5.12

本版**没有算法或搜索功能新增**。三件事：
1. **移除种子列表（多种子/批量筛选）页，永久不再开发**；
2. 独立只读 **bug 排查**（只记录，**不修**）；
3. **自检 + 打包流程**整理为分层脚本与文档，把全量实机矩阵移出日常循环。

## 1. 种子列表页永久移除

- 删除 `src/ui/qml/pages/SeedsPage.qml`；同时从 build / dist / QML 模块 qmldir 中清掉旧副本。
- `Main.qml`：移除 `seedsComp`；工作区只剩 **搜索工作台 / 设置** 两页；侧栏 Repeater 2 项、无预览 tag；
  `pageTitle` 2 项；`switchPage(index)` clamp 0..1，`index===0 ? searchComp : settingsComp`。
- **QA 钩子**：`WITCHFINDER_PAGE=0` 搜索（默认）、`=1` 设置；旧值 `=2` 仍兼容（clamp 到设置页）。
  已实测 `PAGE=1` 与 `PAGE=2` 都落到设置页、无 SeedsPage 入口。
- Help 文案改为「种子列表（批量筛选）已移除，不再开发；…」；其余旧文案（APP-05~07）未修，见 §2。
- i18n：648→**594 条**（移除 SeedsPage 的 54 条，新增 1 条 Help 文案，旧 key 自动裁剪）；三语补齐；
`i18n` 测试 **25 checks / 594 条**（原 25 checks 不变；Seeds 场景 i18n 由源 key 裁剪覆盖）。
- QML placeholder/preview marker：29→**5**（SeedsPage 自身带大量预览/规划标记；静态阈值 28→4）。
- 文档/截图：`docs/images/screenshot-seeds.png` 删除；README / USAGE / architecture / verification 更新为 2 页；
  历史 release notes / CHANGELOG / archive / QA 记录保留（历史记录不代表当前功能）。
- 批量筛选、导入 TXT、导出 CSV、多种子搜索**不再规划**；单种子搜索仍在搜索工作台；
  没有把批量功能改塞进搜索页，也没有保留任何占位入口。
- 测试：static **144 PASS**（移除 3 条 Seeds 断言、新增 3 条：SeedsPage 文件/引用删除、只有 Search/Settings 两页 +
  legacy PAGE=2 clamp、Help 已移除声明）；smoke 移除 `smoke-08-seeds-page`、Settings 场景 `PAGE=2→1`
  （预期 494 checks / 70 场景）；**v0.5.13 全量 70 场景未重跑**——为避免继续弹窗干扰用户，只跑了定向
  5 场景/38 checks（build）与 workflow 4 场景/31 checks（含搜索页/设置页/两页导航）全部 PASS；
  v0.5.12 全量 71 场景/501 checks PASS；全量 70/494 待安静环境复跑。core **2617** 未变；i18n 594 条。

## 2. Bug 只读审计（未修复）

见 **[bug-audit-v0.5.13.md](bug-audit-v0.5.13.md)**（含 [core 附件](bug-audit-v0.5.13-core.md)、
[app 附件](bug-audit-v0.5.13-app.md)）；证据/复现物在 `_scratch/bug-audit-v0513/`。

- 两组独立只读审计：core/GPU/CPU/调度 与 UI/QmlBridge/日志/i18n/打包；**25 项发现：P1×1、P2×5、P3×19**；
  另有 workflow 实测补充 **W-01**：官方 `benchmarks/benchmark.ps1` 期望值过时（−55 vs −54、33 vs 10 hits），
  **8/60 FAIL**（≤v0.5.12 起 pre-existing，未修；`-WithBenchmark` 暂不可用，算法轮用 CLI/opt-harness）。
- **本版除种子页移除相关入口/文案清理外没有修任何 bug**（未改 core、bridge、日志、设置等逻辑）。
- 最严重：**CORE-01 [P1]** `java263_zoom.c` 的 5×5 角点表实际需要 6×6 → 栈越界读 + y=62 swamp mask 错误；
  81×81 chunks 中 3,306 chunks mask 差、4 chunks 高度图 ±1；fast/exhaustive 共用该高度图。
  已证实缺陷；最终 hit 可见频率待评估（65,565 candidates / 11 refs 未观察到 HPos 变化）。
- **P2**：CORE-02 前哨站频率坐标错位（risk 漏报）、CORE-03 GPU 预检失败后 `tried` 不重置（重试无效）、
  CORE-04 Java 搜索进行中 hits 恒 0（进度显示错误）、APP-01 切平台/搜索档不发 `gpuChanged`（侧栏/GpuOverlay 旧后端）、
  APP-02 日志「详细/全部」无真实 DEBUG 事件（空控件）。
- **P3** 摘要：英文 UI 启动日志仍中文（APP-03/04）、Help/LowY 旧性能数字与「仅 Y≤−40」（APP-05/07）、
  Help「范围预设仍规划」（APP-06）、更新错误未本地化（APP-08）、图例英文（APP-09）、自动跟随硬编码（APP-10）、
  终端欢迎语不重译（APP-11）、切平台半径未校验（APP-12）、GPU 检测红错（APP-13）、`feedbackLog_` 不封顶（APP-14）、
  运行中 `seed` 命令假成功（APP-15）、关闭 join 探针（APP-16）、打包/测试盲区（APP-17/18/19）、陈旧注释（CORE-05）、
  `nextInt` 溢出待复核（CORE-06）。
- 审计已排除：CPU erosion gate（B=1.10 数值验证成立）、GPU wrap 删除安全、动态 band 合并/取消、GPU 全局
  entrance buffer/probe 越界/截断；GPU fast lossy、exhaustive CPU-only、GPU 失败不静默回退等已接受契约。
- 排期建议（未实施）：先修 CORE-01 → CORE-02/03/04/APP-01/02；再文案/i18n、体验/边界、工程批。
  每项在附件含真实行号、触发、证据、建议方向、置信度。**本轮不修是遵循用户指示，不代表认为无需处理。**

## 3. 自检 / 打包流程：减少实机测试

见 **[dev-workflow.md](dev-workflow.md)** 与 **`scripts/selfcheck.ps1`**（PowerShell 5.1；约 1,790 行，自包含）。

```
改代码 → quick（秒级）→ 改哪测哪的 standard（分钟级）→ 发布前 release（10–14 分钟，一次）
```

- `-Level quick`（默认）：版本一致 → 工作树基本检查 → UI static 144 → i18n（源/ts/lrelease/probe/qm），
  **不构建、不启动 GUI**；实测 **4.6–5 s / 173 checks**。
- `-Level standard`：quick 静态 → 增量 build → i18n → core 2617 → Bedrock coverage probe 134 → Java probe → 定向 smoke
  （默认非 Slow，或 `-Filter` 正则；`-SkipBuild` 复用当前 build）；实测控制台部分 **~27 s**，加非 Slow smoke 约 **3–4 min**。
  `-WithFrameProbe` / `-WithBenchmark` 为 opt-in（安静窗口、默认不跑）；帧探针阈值 avg≤12 ms / p95≤45 ms /
  >50ms≤3 / frames≥200（本机参考机 v0.5.12：avg 8.35 / p95 25 / >50ms 0）。
- `-Level release`：上述 + 全量 smoke → 备份旧 zip → `package.ps1 -SkipBuild -SkipTests` → zip/SHA/文档/exe/逐文件哈希
  → 解压版 i18n → 从 zip 动态抽 5 场景 smoke；文档门禁要求 `release-notes-v<ver>.md` 存在且 README/CHANGELOG 提到当前版本。
  预算 **10–14 min**（不含可选帧探针/benchmark）。
- 不硬编码场景数/checks/页码/版本：从 CMakeLists/types.h、脚本汇总行、退出码、`ui-smoke-results.json` 动态解析；
  `-OutDir` 默认 `_scratch\selfcheck\<时间戳>-<level>`，日志 `logs\NN-stage.log`、`summary.txt`、`selfcheck.json`；
  失败即停、退出码 1；`%TEMP%` lock 防并发；等 `WitchFinder.exe`/probe 退出；frame 探针备份/恢复 QSettings 树。
- 自动化取代的人工：退出码/stderr/stdout、PNG 尺寸与体积、两两 SHA 不同、env 矩阵、全量/定向/解压版 smoke、
  core/oracle/probe、static 防回归、i18n 字节级新鲜度、zip 内容/哈希、帧探针分位数、benchmark/hits 对拍。
- **仍保留人工**：主观视觉、首次干净真机/驱动、真实鼠标键盘交互、游戏内确认。详细路由/安静窗口/盲区/后续改进见文档。
- 已知边界（来自审计）：smoke 全是 `RESET_SETTINGS=1`（不测持久化/已保存语言）、env-only（不测运行中点击/状态转移）、
  文案陈旧仍过 static、无 golden 图 diff、帧探针阈值是本机参考机；APP-18/19 已记录，待补测试。
- 本版交付：`scripts/selfcheck.ps1` v1 + `docs/dev-workflow.md`；`quick` / `standard` 控制台路径与 zip 校验由
  workflow agent 实测，构建+定向 smoke 由 lead 在清理残留进程后验证；完整 release 路径见本次发布执行记录/`_scratch/selfcheck`。

## 4. 验证汇总（v0.5.13）

| 项 | 结果 |
|---|---|
| core / probe | **2617 PASS**（仅 `kAppVersion` 断言；无算法变动）/ Java probe PASS / Bedrock coverage probe 134 PASS |
| UI static | **144 PASS**（Seeds 3 条替换为 3 条移除/两页断言；marker 5） |
| i18n | **25 PASS / 594 条**（三语、placeholder、lrelease、dist qm 新鲜、exe 不内嵌长翻译） |
| dist smoke | v0.5.12 全量 **501 checks / 71 scenarios PASS**；v0.5.13 定向 **5 场景/38 checks**（build 截图/退出码/stderr）+ workflow **4 场景/31 checks** PASS；**v0.5.13 全量 70 场景未重跑**（避免弹窗干扰；预期 494/70，待安静环境） |
| 种子页移除 | 文件/pages 仅 Search+Settings/qmldir 无 SeedsPage；侧栏 2 项；`PAGE=1` 与旧 `PAGE=2` 实测都到设置；无 种子列表/批量筛选 UI 引用 |
| 审计/workflow | 25 项只读发现 + W-01 benchmark 陈旧期望（均未修）；`scripts/selfcheck.ps1` v1 + `docs/dev-workflow.md` + `docs/bug-audit-v0.5.13*.md`；发布流程实测见 `_scratch/selfcheck/` |
| 打包 | `WitchFinder-v0.5.13-win64.zip` + `.sha256`；含新 release notes、audit、dev-workflow、无 `screenshot-seeds.png`/SeedsPage |
