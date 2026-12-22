# WitchFinder v0.5.10 — 取消并移除「真实生成验证」占位；结果表改为「精度」

发布日期：2026-12-22
上一版：v0.5.9

**决策：不再提供「真实生成验证（官方 oracle）」功能。** 官方 oracle 的本质是启动 Mojang 官方服务端、用脚本 `forceload` + 解析 region NBT 的 `structures.starts` 来确认 `swamp_hut` 实际生成；它无法脱离“开官方游戏/服务端”这一原理。经过 PoC 评估后，决定把未实装的「验证候选」入口从产品中移除，而不是继续保留规划中入口或把它包装成原生复核。本版只做移除与文案/测试/文档清理，不改搜索算法、结果集或性能。

## 1. 移除的入口与文案

- 删除 `src/ui/qml/components/ValidateCandidateOverlay.qml` 整文件。
- `SearchPage.qml`：
  - 选中详情条移除 Java 的「验证候选」按钮；`openValidate()`、`validateOverlay`、`openOverlay("validate")` 分支全部删除。
  - 结果表列名由「验证」改为 **「精度」**；`精确` / `估算` pill 保留，仅表示预测档位，不代表已进游戏验证。
  - 选中摘要移除「真实生成：未验证（规划中）」；空选中提示改为「选择一行以查看候选详情」。
- `Main.qml`：`openOverlay` 不再接受 `"validate"`（只保留 help/about/update/gpu/more/lowY）。
- `HelpOverlay.qml`：快速开始第④步移除「验证候选」入口说明；当前版本说明改为「本工具是离线筛选辅助，不做真实生成验证（官方 oracle）；结果请进游戏确认」。
- `LowYConditionOverlay.qml`：
  - 「不包含什么 / 规划中（精确档）」→「不包含什么（精确档）」，删除「真实生成验证仍规划中」行；明确「本工具不做真实生成验证（官方 oracle），也不自动进入游戏验证；结果表『精度』列仅表示预测档位」。
  - 删除仅作未来预留的近似档「规划中（当前不参与筛选）」小节（其中只有真实生成验证）。
  - Bedrock「不包含什么 / 规划中」→「不包含什么」，真实生成验证改为「本工具不做」；可建农场评分仍为规划中。
- QA：移除 `WITCHFINDER_OVERLAY=validate` 的 smoke 场景 `smoke-16-overlay-validate` 与英文窄窗 `smoke-32-validate-en-min`；静态断言改为防回归（见 §3）。

## 2. 顺手修正

- 活动栏日志占位空态不再指向 v0.5.9 已删除的「设置 → 日志」；改为「日志未启用。当前版本不写入日志文件，日志落盘功能仍在规划中。」
- 关于/更新、页面版本号、帮助与低 Y 条件文案更新到 v0.5.10。
- 活动栏的反馈/日志真实实现仍按已确认方案留待后续，本版不实施（只有上述一行文案修正）。

## 3. 测试与验证

- `witchfinder_tests.exe`：**ALL TESTS PASSED（2589 checks）**（核心未改）；Java probe `--selftest` PASS。
- `tests/test_ui_static.ps1`：**137 PASS**：
  - 移除 `ValidateCandidateOverlay` 的 planned 断言，新增：文件已删除、QML 无 `ValidateCandidate/openValidate/openOverlay("validate")/验证候选/验证入口/开始验证/未验证（规划中）`、SearchPage 无 `真实生成` 且列名为「精度」、Help/LowY 明确「不做真实生成验证」且无规划中验证文案、ActivityDock 无「设置 → 日志」旧引用。
  - 剩余 preview/planned 标记 31 处（阈值从 40 调整为 30；不补新占位凑数）。
- `tests/test_i18n.ps1`：**25 PASS（605 条）**（v0.5.9 的 626 → 605：删除验证弹层/验证文案相关 key，新增取消边界与「精度」文案，三语补齐）。
- `tests/test_ui_smoke.ps1`（dist）：**487 checks / 69 scenarios PASS**（原 71 场景移除 validate 的 2 个；其余全部通过，69 张截图两两不同、stderr 全空）。
- 人工截图核对：搜索结果/选中条已无「验证候选」与「真实生成：未验证」，结果列显示「精度」；Help 第④步无验证入口；LowY 条件精确档/Bedrock 文案为「不做真实生成验证」；无布局回归。
- 历史 `_scratch` 中的官方服务端验证实验不进入产品、不随包发布；本版不包含任何官方 oracle / 游戏内验证后端或入口。

## 4. 仍然保留的占位/边界

- 种子列表批量筛选（预览）、范围预设档位、可建农场评分（含平台 / 挂机安全点）、反馈面板与日志落盘/活动栏 tab、减少动画、其他世界类型等仍未实装（设置页已无这些占位；活动栏反馈/日志 tab 仍为占位）。
- 「精度」列只表示原生精确档/估算档的预测口径；原生精确档与完全穷举档仍不是官方游戏内实测，不保证游戏内一定生成；请进游戏确认。
- 历史版本发布说明、ADR、QA 报告中关于「真实生成验证规划中」的描述属于当时记录；自 v0.5.10 起该功能已取消，不应再视为路线项。

## 5. 文档

- 新增本发布说明；`README.md`、`docs/USAGE.md`、`CHANGELOG.md` 更新；`docs/architecture.md` / `docs/verification.md` 顶部补充 v0.5.10 说明。
- 版本：`CMakeLists.txt`、`kAppVersion`、当前版本文案与测试断言 → **0.5.10**。
