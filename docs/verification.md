# 验证记录（WitchFinder v0.3.2）

> **v0.5.14 修复全部已知 bug（2026-12-23，全部无窗口验证）**：CORE-01~06 + APP-01~19 + W-01 全部修复；
> core **2797 PASS**（+180，ctest 3/3）、Java probe PASS、coverage 134 PASS、benchmark `-Quick` **60/60**
> （FullScaling 63/63）、i18n **25/726**、UI static **181 PASS**（+37）、headless bridge **11 场景/125 checks PASS**
> （QSettings/env/OpenCL cache 逐字节恢复）、offscreen 全量 smoke **72 场景/508 checks PASS**（无弹窗；
> `smoke-73` legacy PAGE2、`smoke-74` detailed DEBUG）、selfcheck quick **210** / standard **3267** / bridge 段 125、
> package fixture **27/27**、zip/SHA/文档/解压校验 **38 checks PASS**。
> 结果：CPU hits default/r1M/r10M 1/1/12、GPU default/r10M/full 1/12/68/11 逐行一致；GPU full raw swamp
> 183,945,393→**183,945,392**（CORE-06 正确性修复，下游不变）；CORE-01 修正 4 chunks/5 列高度（target oracle 不变）。
> 详见 [release-notes-v0.5.14.md](release-notes-v0.5.14.md) / [bug-audit-v0.5.14-fixes.md](bug-audit-v0.5.14-fixes.md)。
>
> **v0.5.13 种子列表页移除 + Bug 只读审计 + 自检打包流程（2026-12-23）**：
> - **种子列表永久移除**：`SeedsPage.qml` 删除、pages 仅 Search/Settings、侧栏 2 项、Help「已移除，不再开发」；
>   `WITCHFINDER_PAGE=1`→设置、旧 `=2` 实测 clamp→设置；QML 无 Seeds/种子列表/批量筛选 UI 引用；
>   `docs/images/screenshot-seeds.png` 删除；i18n 648→594；marker 29→5。core **2617**、probe PASS、
>   UI static **144**、i18n **25/594**；v0.5.13 定向 smoke **5 场景/38 checks**（build）与 workflow
>   4 场景/31 checks PASS；**全量 70 场景因避免弹窗干扰本轮未重跑**（v0.5.12 71/501 PASS；预期 494/70 待安静环境）。
> - **Bug 审计（未修）**：`docs/bug-audit-v0.5.13.md` + core/app 附件，25 项（P1×1、P2×5、P3×19）；
>   详细证据与复现物 `_scratch/bug-audit-v0513/`。最严重 CORE-01（zoom 5×5→6×6 OOB / 高度图 ±1）；
>   其余 P2：CORE-02/03/04、APP-01/02。本版未改这些逻辑，仅移除种子页及对应文案/测试/截图。
> - **自检打包流程**：`scripts/selfcheck.ps1` v1 + `docs/dev-workflow.md`；quick 实测约 4.6–5 s/173 checks，
>   standard 控制台约 27 s（core/coverage/java probe/i18n）+ 定向 smoke；release 预算 10–14 min；
>   含安静窗口、快停、zip/SHA/文档/解压版校验；完整记录见 `_scratch/selfcheck/`。
>
> **v0.5.12 CPU/GPU 算法继续优化（2026-12-23）**：core **2617 PASS**、Java probe PASS、UI static
> **144 PASS**（+3：CPU erosion gate/角缓存/动态 band、GPU probe/batch/全局 pairs 防回归）、i18n
> **25 PASS（648 条）**、最终 dist smoke **501 checks / 71 scenarios PASS**。
> CPU clean best：default −10 **0.091 s**（median 0.108；v0.5.11 0.124）、−40 **0.082 s**、r1M **0.721 s**、
> r3M **6.321 s**、r10M **71.49 s**（12 hits 一致；v0.5.8 记录 86.1 s）；CPU hits default/r1M/r3M/r10M
> 1/1/1/12 一致，noise/chunk/col 6.7MB dump SHA 一致；erosion gate 16.3M 候选 mismatch=0。
> GPU 同窗 A/B：full −10 **12.718→11.900 s（−6.4%）**、−40 **12.327→11.551 s（−6.3%）**、r10M
> **1.645→1.548 s（−5.9%）**；clean best full −10 11.933 / −40 11.572 / r10M 1.540 / r3M 0.332 /
> default 0.157；counts 五负载逐项不变、hits 68/11/12/1/1 一致；帧探针（默认 2048）avg 8.34–8.35 /
> p95 25 / p99 25 / >33ms 1 / >50ms 0（一轮 idle 1 帧 58 ms），hover avg8.35/p9525/>50ms0，搜索
> 11.97–12.06 s（v0.5.11 12.86–12.90 s）。详见 [release-notes-v0.5.12.md](release-notes-v0.5.12.md)。
>
> **v0.5.11 活动栏/快捷半径/GPU 帧率（2026-12-23）**：core **2617 PASS**（+28 LogBus：默认 Off、
> 目录失败显式报错、Brief/Detailed 过滤、每日文件、清空、10000 环+dropped）、probe PASS、UI static
> **141 PASS**（+活动栏真实反馈/日志绑定与真实事件、快捷半径值/顺序/位置/Java-only、GPU 自适应 chunk）、
> i18n **25 PASS（648 条）**、最终 dist smoke **501 checks / 71 scenarios PASS**（新增 GPU 失败反馈、
> 启用日志两个活动栏场景；stderr 空）。
> 实测：快捷半径点击 局部→10000 / 全图→30000000、Bedrock 无预设行；`WITCHFINDER_LOG=1` 实际落盘
> `performance-YYYY-MM-DD.log`；GPU 全图 −10 帧探针（窗置顶，含悬停取消按钮）**avg 8.37 ms / p95 25 /
> max 49 / >33 ms 2 / >50 ms 0**（旧 8192：p95 100 / >50 ms 119），CPU auto r4M avg 8.34 / p95 24 /
> >33 ms 0；benchmark full −10 **13.32 s** / −40 **12.95 s** / r10M **2.27 s** / r3M **0.336 s** /
> default best **0.155 s**，hits 68/11 对拍 OK。详见 [release-notes-v0.5.11.md](release-notes-v0.5.11.md)。
>
> **v0.5.10 移除真实生成验证占位（2026-12-22）**：core **2589 PASS**（未改核心）、Java probe PASS、
> UI static **137 PASS**（新增 `ValidateCandidateOverlay` 删除、无验证入口/钩子、SearchPage 列名
> 「精度」、Help/LowY 明示「不做真实生成验证」且无规划中验证文案、ActivityDock 无「设置 → 日志」
> 旧引用等断言；old planned-validation assertion removed）、i18n **25 PASS（605 条）**、最终 dist
> smoke **487 checks / 69 scenarios PASS**（移除 `smoke-16-overlay-validate`、`smoke-32-validate-en-min`）。
> 人工截图核对搜索结果/选中条/Help/LowY 无验证候选与「真实生成：未验证」残留。活动栏反馈/日志
> 真实实现仍未做，仅修正日志空态旧文案。详情见 [release-notes-v0.5.10.md](release-notes-v0.5.10.md)。
> 下文 v0.5.9 及更早记录中的验证候选/真实生成验证规划描述均已由 v0.5.10 取消，仅作历史。

> **v0.5.9 设置页重做（2026-12-22）**：core **2589 PASS**、Java probe PASS、UI static **134 PASS**
> （新增 3 类 4 卡、旧状态卡/假开关/占位清理、设置页不写工作台属性、reset 仅应用级语义、导航、
> 分类 hook 等断言）、i18n **25 PASS（626 条）**、最终 dist smoke **501 checks / 71 scenarios PASS**
> （新增 8 个设置页场景：正常 Search & GPU、GPU 失败/重试、高级、英文 1000×650、运行中禁用、
> 完全穷举仅 CPU、Bedrock 仅 CPU）。点击/QSettings 实测：Java 重置后 theme=light、language=zh_CN、
> threadSetting=0、gpuEnabled=true，seed/center/radius/lowYMax/结果保持；Bedrock 重置保留
> platform=1 与 gpuEnabled=false，仅重置主题/语言/线程。详情见 [release-notes-v0.5.9.md](release-notes-v0.5.9.md)。
> 下文全部为 v0.3.x 历史记录，其中设置页/占位功能/恢复默认的旧描述已由 v0.5.9 取代。

> 适用版本：**WitchFinder v0.3.2 预览版**（仅地图交互 / 采样缓存修复；2026-12-20）。**v0.3.2 做静态 / 定向地图 env 预检 / i18n / zip 复核**
> （`docs/qa-report.md` **§54**）；**core 2479 PASS 由 Lead 在 0.3.2 上复跑一次（4.2 s）**；**未重跑** probe / benchmark / 全量 52 场景。
> **§1–§11 的 2026-12-17 数字是 v0.3.1 基线 / 历史**，不是 v0.3.2 重测结果；
> v0.3.1 QA 见 §39–§53；第三部分（v0.3.0，§23–§38）与 §1–§22 保留为历史。
>
> **v0.3.2 验证范围（摘要）**：地图固定 0.5–8 px/block、默认 1.0 局部视图；`居中` / `focusHits` @1.0 / `focusCoverage` 约 128 格球壳；
> 平移始终可用（世界边境）；resize 保留比例；世界对齐 48 格瓦片 + 64-tile LRU（`legendAll` 聚合）；120 ms 去抖 / 旧图保留；
> 框内全文字移除（空态仅图标）；新 2 i18n key / 旧地图 key 清理；13 张图重拍。搜索 / 精度 / 96 / 版本组 / 结果**未改**（仅版本号 0.3.2 + 测试版本断言）。
> 详细见 §0、QA §54 与 ADR 0009。
> v0.3.1 仍是**近似模式**：默认 **26.4 仍为近似档**；26.3 虽走精确引擎但沿用 btree262，属近似；精确档不是官方游戏内实测；
> Bedrock 覆盖是水平球壳几何模型（大簇启发式、96 仅 3 组 D≥6 已建模、混合组子集未建模）。

## 0. v0.3.2 验证（仅地图；不重跑全量）

| 项 | v0.3.2 结果 |
|---|---|
| 核心 / probe / benchmark / 全量 52 场景 | **core 2479 PASS**（Lead 复跑一次，4.2 s）；**probe / benchmark / 全量 52 场景未重跑**（旧 134 / 60 / 368 为 v0.3.1 基线） |
| UI 静态 | **95 checks PASS**（`v032-ui-static-final.log`；新增 0.5–8、`居中`、tile/cache 64、`legendAll`、无框内文字等；旧 fit / 读数 / 框内文字断言移除） |
| 定向地图验证 | **QA 定向 env 预检：8 场景 / 59 checks 全 PASS**（53–60；11:53:34 build）；**最终 zip 解压目录再跑：8 场景 59 checks + 10 targeted checks PASS**（`v032-map-targeted-final.log`）与 **2 场景 17 checks PASS**（`v032-dist-smoke.log`）；UI 代理交互定向（8 次启动 + reset）：min **0.5** / max **8**（按钮暗 + no-op）、AFK≈0.69–0.72 完整球壳、**平移往返地图区 0 像素差**、1000×650、EN `Center` 复位一致、stderr 空；重入整窗 hash 仅信息（294/372 px ≈0.03% 渲染时序；地图区 53=0 px / 54=10 px 脉冲） |
| i18n | **633 条** × 3（v0.3.1 642；新增 `居中` + 居中 tooltip 2 key、移除旧地图文字 key）；QML **727** calls / C++ **59** calls；missing 0 / unused 0；`.qm` en **133,757** / zh_CN **89,213** / zh_TW **89,289** B；打包前 24/25（仅 dist 旧 642-key `.qm`）→ **重打包后 25/25 PASS**（`v032-i18n-afterzip.log`；QA §54） |
| 地图 | 源码审阅 + 定向验证：`viewScale` 0.5–8（默认 1.0）；`resetView` / `focusHits` @1.0 / `focusCoverage`；`panByPixels` 恒定可用；`handleResize` 不改 scale/center；world tile 48 cells / 64 LRU / 120 ms；框内无文字；图例框外。**无 CUA 真实输入级**（聚焦 / 滚轮 / 拖动 / 居中） |
| 截图 / 打包 | 13 张同名重拍（11:57–11:59，1280×860；局部视图 / 无框内文字；main 26.4 / java-exact 26.3 / english EN 26.3 / 96 1.18）；最终 zip `WitchFinder-v0.3.2-win64.zip`（**12:01:04 / 40,156,923 B**）独立解压 8 场景 59 + 2 场景 17 checks；zip hash 以 QA §54 与发布附件为准（不写进 README / CHANGELOG）；`dist` 与仓库打包内文档 SHA-256 一致 |
| 结论 | 静态 95 / 定向 env 8 场景 59 checks / i18n 633 通过；core 2479 PASS（Lead 复跑）；残余见 QA §54；v0.3.1 的无阻断 / 建议发布结论只适用于 v0.3.1（§1）。 |

> v0.3.2 候选 exe：**11:54:06 / 4,803,584 B / SHA-256 `F2692F6CF5143EFDFFD54F4265ADDB80FDBB4B7289377E02A75D877284B115C3`**（含 4 处 Help/LowY/Settings/About 版本号更新）；
> 截图 / 定向验证 / zip 以 Lead 最终通知与 QA §54 为准。

## 1. 结论摘要（v0.3.1 基线；2026-12-17）

| 验证项 | 结果（2026-12-17 晚；最终见 QA §39–§53） |
|---|---|
| 核心 `witchfinder_tests` | **2479 checks PASS（4.24 s）**（+736；原 1743 全保留）、exit 0；v0.3.1 新增 `testLowyExactPrecisionTier` 等 + 96 等（§2–§3） |
| CTest | **2/2**：`witchfinder_core_tests` 4.19 s + `witchfinder_bedrock_coverage_probe` 5.73 s = **9.93 s**；probe **134 checks PASS**（72 + 62） |
| Java 精确档 | 26.2 上 11 参考点 **11/11**；4 支持组（26.3 / 26.2 / 1.21.6–26.1.2 / 1.21.5）默认范围均 1 hit `(15008, −54, −2784)`；26.4 fallback 仍 `(15008, −55, −2784)`（§2） |
| Java 近似档 | 26.4 11 点 exact **8/11**、within1 **10/11**、within10 **11/11**、#11 **−9**；`123456789` 0 命中；与 v0.3.0 相同（原 1743 保留） |
| Java 精确档性能 | 默认 1,050,625 区域 12T（QA benchmark 60 checks）：best **0.144 s** / median **0.155 s** vs 近似 median **1.574 s** → 约 **10×**；1/4/12 线程一致；最终 QA §39–§53 为准 |
| Bedrock 96 模型 | `1.16–1.17.41` / `1.18` / `1.19` 且 D≥6：额外 `(chunkNW+7 − AFK)² ≤ 96²`；19 定向 case、pre12050 **615** random + chunk-edge **120** 对独立穷举 **0 mismatch**；单调性 120 / 0 violations / 9 strictly reduced；probe 134（§3） |
| Bedrock 基线 | 默认 26.60 / D=4 结果不变：seed 12345 → 8,110 huts、覆盖 1、AFK (−262144,142678)；D=8 覆盖 2、AFK (−79984,−12000)；r=30,000 D=8：99 huts、覆盖 1、AFK (−4896,−29888)；huts 84/149/111/133/172（5 seeds）不变 |
| 地图 / 缩放 | 矩形铺满、统一 px/block、fit 感知 0.5–8 px/block、适配完整范围、`−` 最小缩放禁用、读数相对 fit、D 行 / 刻度；源码审阅 + UI 代理交互脚本 / 截图；QA §39–§53 目检（§4） |
| 版本 / 范围 | 24 组（7 Java + 17 Bedrock）不变；默认 Java 26.4 / Bedrock 26.60–26.71；默认 1,050,625 区域；边界 / 裁剪 / 区域数 v0.3.0 回归保留（§5） |
| i18n | **642 条** × 3（597 → 642，净 +45；`en` "Exact Y"、`zh_TW` "精確 Y"）；QML 751 calls / C++ 59 calls / 唯一 642；`test_i18n.ps1` **25/25**（重打包后）；重打包前 24/25 仅 dist 旧 597 `.qm` |
| UI 静态 / UI env smoke | **73 checks PASS**；**52/52 场景 / 368 checks 全 PASS**（wall 344.1 s；52 PNG 两两不同）；v0.3.1 13 张截图（11 同名重拍 + `screenshot-java-exact.png` + `screenshot-bedrock-96.png`） |
| 打包 | 最终 zip / 解压复跑 / hash 见 QA §39–§53 与发布附件（不写进 README / CHANGELOG）；QA 结论：无阻断缺陷、**建议发布 v0.3.1** |
| 阻断性缺陷 / 发布建议 | **QA 结论：无阻断缺陷，建议发布 v0.3.1**（残余风险见 §8 与 QA §39–§53）。v0.3.0 历史结论见 §9。 |

## 2. Java 精确档（LowYSwampHutFinderBase 2.0.3）

**来源**：`third_party/lowyswamphut/`（44 文件；17 `.c` + 24 `.h`/表 + README / LICENSE / VENDORED）原样 vendored；
`M33Galaxy/LowYSwampHutFinderBase` @ `89df28b501c5adc7e9d62cbb2d593acee7caf427`（2.0.3；MIT，Copyright (c) 2026 M33Galaxy, SunnySlopes；
`licenses/lowyswamphut-MIT.txt` 与 port LICENSE 同 SHA-256 `3F822B14…19F8B`）；`.gitattributes` `third_party/lowyswamphut/** -text linguist-vendored`；
`cmake/LowYSwampHut.cmake` → 静态 C11 `WitchFinderLowYSwampHut`，只链入 `witchfinder_core`，不链入 `WitchFinderBedrock.dll`。

- **映射**：`lowyExactSupported` 仅 Java 0=26.3、1=26.2、2=1.21.6–26.1.2、3=1.21.5；4/5/6 与全部 Bedrock id 为 false。
  0/1 → `pre_26_2=0, mc_1_18_2=0`（`V26_2_26_3`, `biome_tree_262.h`）；2/3 → `pre_26_2=1, mc_1_18_2=0`（`V1_19_TO_26_1`, `biome_tree_215.h`）。
  **26.3 无独立上游分支（共用 btree262）→ 属近似**；26.4 上游不支持（ice caves / MC-262252）；1.18.2 分支不映射；精确档仅 Normal 世界。
- **11 参考点（26.2 / id 1，逐点 `runSearch` 端到端）**：**11/11**；Y 与方向全部一致，Y = `[−54,−54,−43,−43,−44,−47,−46,−53,−47,−53,−43]`
  （公开 `M33Galaxy/LowYSwampHut` README §4.2；方向 / footprint 见 README 表）。近似档同表为 8/11（`#11 −9`）。
- **默认范围**（seed `-143551518615525778`，中心 0/0、R=262,144、1,050,625 区域）：ids 0,1,2,3 均 1 hit `(15008, −54, −2784)`（Y −54）；
  id 6（26.4）fallback 1 hit `(15008, −55, −2784)`；`26.3` 仍标近似（btree262）。
- **测试覆盖**：`testLowyExactPrecisionTier` 等（v0.3.1 总计 +736 checks；含 96 等新增）：支持 / 不支持映射；不支持 id 直调精确入口 → `InvalidConfiguration`；11 点；4 组默认范围；
  26.4 fallback；1/4 线程一致（`sameHits=1`）；预取消 / 中途取消（`cancel→wait≈0.003 s`、processed<total、cancelled）；回调抛异常 → `InternalError`；
  边界过滤；非法配置；`processed == totalRegions` 等。
- **精确含义**：阶段 1 完整 check（气候门 / 洞穴梯子 / 大陆性 / 含水层 floodedness）；阶段 2 精确 footprint 平均高度（63 列、7×9 / 9×7、
  `MOTION_BLOCKING_NO_LEAVES`、整数截断）+ 雕刻层（Cave + Canyon）+ 灌水 + 真实 swamp 群系门；上游分层验证，无官方游戏内 / 无头服务端对拍；
  上游阶段 1 的洞穴梯子 / floodedness 是 Java 产品启发式的逐位复现；1.18.2 / 1.19.2 carver 配置未本地验证（沿用 26.1.2 配置）。
- **性能**（QA benchmark 60 checks）：默认范围 12T best **0.144 s** / median **0.155 s**；精确 no-hit best 0.111 / median 0.122 s；近似档 best 1.455 / median **1.574 s**
  （≈10×）；core 测试中 4 个支持组约 0.118–0.130 s；1/4/12 线程结果一致。耗时仅本机参考（同机有并行任务、未绑核）。
- **UI / 文案**：`javaExact` / `javaPrecisionHint` / `versionOptions[].exact`；顶部徽标「第三方精确档」/「近似估算」、版本下方精度提示框（精确档：LowYSwampHut 2.0.3 +
  btree262 例外；近似档：暂无引擎 + 支持列表）；低 Y 卡 hint /「精确 Y 门槛」/ criteria；结果表「小屋精确坐标 (X / 精确 Y / Z)」、徽标「精确」/「估算」、
  `验证` 列「精确」/「估算」、选中详情「精确 Y」、空态「没有找到精确 Y ≤ …」、地图胶囊「精确 Y」、`/tp`、开始日志「精确档 LowYSwampHut · 精确 Y ≤」；
  Help「Java 精度档（v0.3.1）」、LowY 精确 4 节 / 近似保留、MoreOptions / Settings 动态、About v0.3.1。**「精确」徽标 ≠ 已进游戏验证**。
- **未验证 / 风险**：无官方 oracle；26.3 近似；仅 4 组 / 普通世界；上游 26.4 未支持；阶段 1 启发式；carver 配置历史版本；无 CUA 真正点击输入级回归
  （UI 代理手写交互脚本 + env 钩子 + 截图 / 静态审阅）。

## 3. Bedrock pre-1.20.50 96 格模型（MCPE-102197）

- **依据**：Mojira MCPE-102197（*Mob spawn range doesn't extend past ~96 blocks horizontally*；1.16.100.57–1.20.41，1.20.50 修复）+ Wiki +
  SlimeFinder Bedrock 研究；详见 `docs/research/v0.3.1-precision-and-map-fixes.md` §2。
- **规则**：仅 `1.16–1.17.41`（idx 7）/ `1.18`（8）/ `1.19`（9）整组、**D≥6**、非 legacy：在 `24² ≤ d² ≤ Rout²`（Rout=128）与
  `chunk taxicab ≤ D−1` 之外，还要求 `(ccx−cx)² + (ccz−cz)² ≤ 96²`，`ccx=floorDiv(hx,16)*16+7, ccz=floorDiv(hz,16)*16+7`
  （hut chunk NW 中心 block）；含端点。D=4/5、legacy、现代 26.x 不受影响；`1.20–1.21.44`（idx 10）保持现代模型，**1.20–1.20.41 子集仍未建模**。
- **求解器**：`pre12050HorizontalLimit` 进入 `BedrockSpawnModel`；覆盖谓词、单小屋 x 扫描、精确列扫描域（环 ∪ 96 圆盘）、候选（96 环 / 交点 / 方边 /
  taxicab 吸附）、聚类 / upper-bound cell **208**（origin 对最大轴距 207）、covered 重算 / tie；`exactScanWorkBudget = 128,000,000`；大簇仍启发式。
- **probe 134 checks（`build-coverage/probe-v031.log`；原 72 全保留 + 62 新）**：
  - `bedrockSpawnModel` 解析：D=4/5/6/8/12、legacy、clamp、D=5 flag 忽略、D≥6 flag on、helper 仅 idx 7/8/9；
  - 定向 **53/53**：v0.3 的 34 + **19 个 MCPE-102197** case（96 含 / 97 不含 ±x / ±z、+7 vs +8 双向、taxicab 允许但 96 排除、modern 同中心仍覆盖、
    远对 2→1、D6/D5/D4/legacy flag 等）；
  - **pre12050 随机 brute force**：300 小 + 60 中 + 15 larger = 375；固定 D=8 200 小 + 40 中 = 240 → **615**；chunk-edge origins（offset 0/1/7/8/14/15）**120**；
    对独立穷举 **0 mismatch**；heuristic-only 同；dense/wide/mid heuristic-vs-exact 0 mismatch；
  - **单调性**：120 随机旧版 cases，**0 violations**（pre count ≤ 同模型无 96 的 count），**9 strictly reduced** → 更准、不再高估；
  - 确定性：重复 / 反转 / 打乱一致；取消：预取消空 / mid-run 部分一致 / prompt；合成 timing（pre12050 dense 10k 约 138 ms；见 `build-coverage/README.md`）。
- **默认不变**：26.60 / D=4 不走 96 → 8,110 huts、覆盖 1、AFK (−262144,142678)；现代 D=8 基线不变。受影响组 D≥6 覆盖可能下降（预期，更准）；
  96 仍无 BDS oracle / 真实游戏实测；`1.20–1.20.41` 子集 / D=5 / 1.16.100 前 / legacy / 大簇 / Y / 洞穴 / 真实刷怪未建模。

## 4. 地图 / 缩放 / D 行 / UI（v0.3.2 地图重写；其余为 v0.3.1 基线）

- **v0.3.2 源码口径**（`MapPanel.qml`，最终快照）：`viewScale` 默认 **1.0**、`minViewScale=0.5`、`maxViewScale=8.0`；`viewCenterX/Z`；
  `plotX=0, plotY=4, plotW=width, plotH=height−8`；`aspect`；`curSpanZ=plotH/viewScale`、`curSpanX=curSpanZ*aspect`；`pxPerBlock=viewScale`；**无 fitScale / fitSpanZ / atFit**。
  `resetView()`（「居中」）：scale 1.0；Java 选中（否则首个）命中；Bedrock 有方案时 AFK；否则搜索中心；`focusHits()` 同上 @1.0；
  `focusCoverage()` → `clamp(plotH/max(2×outer×1.7, 420), 0.5, 8)`、居中 AFK；`zoomBy`（滚轮 ×1.25 / 按钮 ×1.45，绝对限）；`panByPixels` 始终可用；
  `clampView` ±29,999,984；`handleResize` 只 clamp + 重采样，**不改 viewScale / center**；`atMinScale/atMaxScale` → 按钮 opacity 0.62 / 点击无操作 / Tooltip 仍在。
- **v0.3.2 瓦片 / 缓存**：`tileCells=48`、`cellBlocksFor(scale)`（`cell*scale ≥ 3.5`；0.5→8、1→4、2→2、4/8→1）；world tile 对齐 `floor(view/tileBlocks)`；
  `tileCache` / `tileLru`（>64 淘汰）/ `tileFailed`；`biomeCacheCount` / `biomeFetches` / `biomeCacheHits`；`biomeTimer.interval=120`（去抖、旧图保留）；
  `legendAll` 汇总为 `biomeLegend` 前 8；seed / platform / version 变更 `resetBiome` 清空。`biome_map` 增 `legendAll`（全量群系）并 `QmlBridge::biomeGrid` 输出。
- **v0.3.2 框内无文字**：删除种子条 / X·Z 刻度 / 缩放读数 / 底部信息 / 无命中 pill / `AFK` / `#N` / 空态文字（仅中央图标）；顶栏（标题 / 版本 / 色点 / 居中）、
  图例（框外）、图标按钮（聚焦 / `+` / `−`，Tooltip）、搜索框 / 网格 / 原点 / 球壳 / 标记 / 扫描线 / 四角括号保留。
- **v0.3.2 验证**：UI 静态 95 / 定向 env 预检 8 场景 59 checks / 定向截图（`tests/test_map_v032.ps1`、QA §54）；不重跑 52 场景；**无 CUA 真实输入级**
  （滚轮 / 按钮 / 拖动 / 居中 / 滑块）；13 张同名截图目检；窗口 resize 保留比例仅定向 / 源码验证。
- **D 行**：`SearchPage` 左侧「模拟距离 D」/ 右侧「= N」；4..12 九刻度用 `simTickX()` 对齐 Slider 柄心（4 左端、8 居中、12 右端）；当前值高亮；
  legacy「旧版忽略 D」保留；不再显示「范围 4–12」或重复 D。
- **UI 精确档**：`javaExact` / `javaPrecisionHint` / `versionOptions[].exact`；徽标、提示框、低 Y 卡、表头、徽标、详情、空态、地图胶囊（`javaExact` 属性）、
  `/tp`、开始日志、Help / LOWY / MoreOptions / Settings / About 条件化；26.3 例外提示；「精确」≠ 官方实测。
- **验证方式**：v0.3.2 定向地图脚本 + env `WITCHFINDER_*` 钩子 + 截图 + 源码审阅；**CUA 不可用 → 无真实系统鼠标键盘 / 剪贴板 OS 读取的自动化回归**；
  v0.3.1 基线（§39–§53）为 52 场景 smoke / 344.1 s / 368 checks，**v0.3.2 未重跑**；v0.3.2 结果见 QA §54（95 / 59 / 633）；13 图同名重拍。

## 5. 范围 / 版本 / 既有回归（v0.3.0 基线保留）

- 版本 / 范围 / 24 组 / 默认 1,050,625 区域 / 边界含入（R=100 vs 99）/ 世界边境裁剪 / 区域推导：v0.3.0 §25–§26 回归保留，v0.3.1 核心测试继续通过。
- Java 近似档 11 点 8/10/11、#11 −9、`123456789` 0 命中、`earlyStopAbove` 0 mismatch、33-hit patch、早退等价性：v0.3.0 §27 回归保留（原 1743 全保留）。
- Bedrock 结构原点 +8（salt 14357617 / 32 / 24）、群系门（swamp / swamp_hills；排除 mangrove_swamp）、gate 向量 / 窗口 huts（84/149/111/133/172）、
  seed 12345 默认 D4/D8、r=30,000：v0.3.0 §28–§30 回归保留；v0.3.1 96 只在受影响三组 D≥6 生效。
- 边界 / 错误 / 取消 / SearchJob / 占用：v0.3.0 §27 回归保留；v0.3.1 精确档另含预取消 / 中途取消 / 回调异常 / 非法配置。
- **未变**：`validateSearchConfig`、`effectiveSearchBounds`、`computeRegionBounds`、区域数、`/tp`、QSettings 键、环境钩子 23 个、终端 9 命令。

## 6. 性能（v0.3.1）

| 项 | v0.3.1 实测（QA benchmark 60 checks） |
|---|---|
| Java 精确档默认范围（1,050,625 区域，12T） | best **0.144 s** / median **0.155 s**；精确 no-hit best 0.111 / median 0.122 s；4 支持组 core 内约 0.118–0.130 s |
| Java 近似档 26.4 默认（12T） | best 1.455 / median **1.574 s**（v0.3.0 1.499 s）；no-hit best 1.480 / median 1.530 s；精确档 ≈ **10×** 快 |
| Java 线程 / tiny / 早退 | 160k 区域 1/4/12T = 1.484 / 0.447 / 0.241 s；33-hit patch 0.033 / 0.011 / 0.012 s；1/4/12 一致；早退 0 mismatch；tiny 0.001–0.002 s |
| Bedrock 默认范围 D4/D8 | **0.773 / 0.794 s**；r=30,000 D8 0.016 s；96（1.18 / r=30,000 / D8）0.013 s、149 huts、覆盖 1、AFK (−17129,12087)；D5 对照 (−4848,−29888)；现代 1.21.60 不变 |
| 96 求解 | probe pre12050 dense 10k ≈ 138 ms；96 域 / cell 208 通常不慢于 modern；合成非任意保证 |
| 测试耗时 | core **4.24 s**（2479 checks）；probe **5.73 s**（134 checks）；CTest `core 4.19 s + probe 5.73 s = 9.93 s`；benchmark **60 checks / 14.9 s**；UI smoke **344.1 s** |

同机有并行构建 / 截图、未绑核，仅本机参考；v0.3.0 与 v0.3.1 默认区域数相同（1,050,625），精确 / 近似对比以同一范围计。

## 7. i18n / UI / 打包（最终 QA §39–§53）

- **i18n**：源文案 597 → **642 条** × 3（净 +45；含 round-2 文案补齐与旧 key 清理；en "Exact Y" / zh_TW "精確 Y"）；QML 751 calls / C++ 59 calls / 唯一 642；
  `i18n/*.ts` 各 642、`translations.json` 642；missing / unused 0；QML 32 + C++ 22 占位全匹配；`.qm` 20:58:18（en 134,915 B / zh_CN 90,017 B / zh_TW 90,093 B）；
  `test_i18n.ps1` **25/25**（重打包后；重打包前 24/25 仅 dist 仍 597 `.qm`）；exe 不内嵌 `.qm`。v0.3.0 基线 597 / 25 checks。
- **UI 静态 / env smoke**：v0.3.1 UI 静态 **73 checks**、UI env smoke **52/52 场景 / 368 checks 全 PASS**，wall **344.1 s**（`v031-ui-static-run3.log` / `v031-ui-smoke-final*.log`）；
  52 张 PNG 两两不同（48×1280×860 + 4×1000×650；147,519–347,685 B）；13 张最终截图均 1280×860 并已目检（main / java-exact / bedrock-96 / english 的
  26.3 精确档与 96 示例与文档一致）；v0.3.0 基线 51 / 42 场景 / 298 checks；
  最终候选 exe 20:58:17（4,891,136 B；SHA-256 `5202768B8AC82D0A498B9CCD2E45E2E30963ECA5329EC8ADB88F80983DD940B9`）；最终 zip / 解压复跑 / 文件数 / hashes 见 QA §39–§53 与发布附件。
- **文档 / 打包一致性**：README / CHANGELOG / USAGE / 许可 / 13 图 / `licenses/lowyswamphut-MIT.txt` / THIRD_PARTY_NOTICES 等与 `dist\WitchFinder` / zip
  一致性以 QA §39–§53 核验为准；zip 大小 / SHA-256 不写进 README / CHANGELOG（只在 QA / 发布附件）。

## 8. 已知限制 / 未验证（v0.3.1）

**Java**：默认 26.4 仍近似（无官方 26.4 oracle；11 点 8/11、#11 −9）；26.3 走精确引擎但沿用 btree262，属近似；精确档仅 4 组 + Normal；
精确档非官方游戏内实测 / 真实结构生成，不保证生成 / 找全；上游阶段 1 洞穴梯子 / floodedness 为启发式复现；1.18.2 / 1.19.2 carver 未本地验证；
26.4 / 1.21.4 / 1.21–1.21.3 精确化待上游 / 自研；无 CUA 真实输入级回归。

**Bedrock**：96 仅 3 组 D≥6 已建模；`1.20–1.21.44` 的 1.20–1.20.41 子集仍未建模；D=5 口径冲突；legacy 24–54 粗近似；1.16.100 前近似 + 旧 gate；
大簇启发式不保证最优（128M 预算；cell 208）；无 BDS oracle / 真实 AFK 实测；+8 锚点；忽略 Y / 洞穴 / 地表名额 / 亮度 / 真实刷怪 / 农场产出；
±1 格整数化；96 圆盘边界取整按实现口径（+7）。

**地图 / UI**：矩形 / fit 缩放 / 刻度浮层为视觉实现；可能遮挡局部群系色；y=63 地图与 Bedrock gate y≈316 可不同；0.14–0.16 / 26.60–26.65 / 26.40 等组内近似；
无 CUA 真实鼠标键盘（UI 代理手写交互 + env + 截图 / 静态）；English 最小窗 / 高 DPI / 4K 未完整验证；恢复默认设置文案仍滞后（实际清结果 / 重置平台 / 版本 / 范围 / D；
运行中忽略但可能弹 toast）；取消 totalHuts 不保留；更新检查无超时 / 仅实测 404；终端 seed 提示；exe 无 VERSIONINFO；AMD 规避非根治；PS7 / 干净 VM / 代码签名未测；
CI 未启用；版本状态时间敏感。

## 9. 历史：v0.3.0 / v0.2 / v0.1 QA 摘要

- **v0.3.0**（§23–§38）：core 1743 checks / CTest 2/2（probe 72）；Java 26.4 近似 11 点 8/10/11；24 版本组；默认 1,050,625；
  benchmark 45（Java median 1.499 s、no-hit 1.550、Bedrock D4 0.657 s / D8 0.686 s）；i18n 597×3 / 25 checks；UI 静态 51 / UI smoke 42 场景 298 checks；
  最终 zip 1,438 文件 / 独立解压 12 场景 87 checks；建议发布 v0.3.0。v0.3.1 只在其上改进，回归全保留。
- **v0.2**（§12–§22）：QML 紫色界面 / 3 语 468 / 33 场景 235 checks / 静态 45 / 核心 392–400 / Java median 4.834 s；AMD 规避、B8 修复。
- **v0.1**（§1–§11）：核心 394 项断言；11 点 8/10/11；默认 5.121 s；3×39 key；发布前修整 F1–F5。
- 完整历史见 `docs/qa-report.md`；v0.3.1 不修改历史数字。

## 10. 复现命令（Windows PowerShell 5.1）

```powershell
$cmake = 'D:\Visual Studio\Visual Studio\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\cmake.exe'
$ctest = 'D:\Visual Studio\Visual Studio\Common7\IDE\CommonExtensions\Microsoft\CMake\CMake\bin\ctest.exe'
# 1) 独立核心 + 探针 + CTest（无 Qt；构建 LowYSwampHut 静态库与 Bedrock DLL）
& $cmake -S . -B build-qa -G "Visual Studio 18 2026" -A x64 `
    -DCMAKE_BUILD_TYPE=Release -DWITCHFINDER_BUILD_GUI=OFF -DWITCHFINDER_BUILD_TESTS=ON
& $cmake --build build-qa --config Release --parallel
.\build-qa\bin\Release\witchfinder_tests.exe          # ALL TESTS PASSED (2479 checks)
& $ctest --test-dir build-qa -C Release --output-on-failure
# 2) i18n（642 条 ×3）
.\tests\test_i18n.ps1
# 3) benchmark / static / env smoke（最终数字见 QA §39–§53）
.\benchmarks\benchmark.ps1 -JsonPath .\build-qa\benchmark-results-v031.json
robocopy .\build\bin\Release .\build-qa\app-snapshot /MIR /NFL /NDL /NJH /NJS /NP
.\tests\test_ui_static.ps1
.\tests\test_ui_smoke.ps1 -OutDir .\build-qa\ui-shots-v031
```

探针构建可参考 `build-coverage/README.md`（standalone / integrated；`probe-v031.log` 134 checks）。截图 / 冒烟仍可用 23 个 `WITCHFINDER_*` env钩子与
`WITCHFINDER_RESET_SETTINGS=1`（恢复工厂默认：浅色、系统语言、Java、26.4、中心 0/0、半径 262,144、D=4）；精确档场景用 `VERSION=26.2` / `VERSION=26.3`；
96 场景用 `PLATFORM=bedrock`、`VERSION=1.18`、`SIM_DISTANCE=8`。QA 细节 / 命令见 QA §39–§53 与 `build-coverage/README.md`。

## 11. 参考与许可

- 版本 / 机制：Mojang manifest（2026-12-17）、Minecraft Wiki、Mojira MCPE-79359 / MCPE-95568 / **MCPE-102197**、SlimeFinder Bedrock 研究；
  `docs/research/v0.3-versions-and-bedrock-mechanics.md` / `v0.3.1-precision-and-map-fixes.md`。
- 世界生成：cubiomes（MIT；Java 近似）；cubiomes-bedrock（MIT；Bedrock DLL）；**LowYSwampHutFinderBase 2.0.3**（MIT；M33Galaxy / SunnySlopes；
  `third_party/lowyswamphut/`）；`THIRD_PARTY_NOTICES.md`、`licenses/README.md`。
- 界面 / 调色板：SlimeFinder（PN 1.0.0；UI / 调色板 / 地图缩放限参考）；原创代码 PN 1.0.0；Qt 6.11.2（LGPLv3 / GPLv3 / 商业）。
