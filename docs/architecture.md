# 架构与目录约定（WitchFinder v0.3.2）

> **v0.5.14 审计 bug 修复（现行）**：CORE-01 zoom 6×6；CORE-02 outpost block 坐标；CORE-03 GPU 失败清理/重试
> （`WF_GPU_FAIL_RUNTIME_ONCE`）；CORE-04 原子 `liveHits`（可选 out-param）；CORE-06 `nextInt` 无溢出比较。
> APP：`gpuNotifyKey()/refreshGpuChanged()` 集中通知；`debugLog()/logSettingChange()` 真实 DEBUG；env/saved locale
> 在 initLogging/启动日志前加载；`GpuProbeGate`（有界等待 + detach）；`validRadiusForPlatform()`；`terminalWelcomeActive_`；
> `feedbackLogLines_` 与 entries 2000 同步；biomeLabel 102+unknown；Help/LowY 动态版本。
> 测试：core **2797**（+180）、static **181**（+37）、独立 headless `tests/bridge_probe`（11 场景/125 checks）、
> smoke +`smoke-73-settings-legacy-page2` / `smoke-74-activity-log-detailed`（72 场景/508 checks offscreen）。
> 打包 `package.ps1` 强制 release notes/版本/新鲜度/Seeds 防线；benchmark W-01 修复（60/60）。
> 详见 `docs/release-notes-v0.5.14.md` / `docs/bug-audit-v0.5.14-fixes.md`。
>
> **v0.5.13 两页 UI / Seeds 移除（现行）**：
> - 种子列表（多种子/批量筛选）**永久移除、不再开发**：`src/ui/qml/pages/SeedsPage.qml` 删除，
>   `Main.qml` 只保留 `searchComp`（SearchPage）与 `settingsComp`（SettingsPage）；侧栏 Repeater 2 项
>   （搜索工作台 / 设置），无 `tag` 预览徽标；`pageTitle` 2 项；`switchPage(index)` clamp 0..1，
>   旧 QA 钩子 `WITCHFINDER_PAGE=2` 兼容映射到设置页（新值为 `1`）；`initialPage` 仍由 `main.cpp` 注入。
> - 帮助文案「种子列表（批量筛选）已移除，不再开发；…」；i18n 648→594 条；QML placeholder marker 29→5。
> - 本轮 bug 审计只记录未修：`docs/bug-audit-v0.5.13.md`；自检打包流程见 `docs/dev-workflow.md` /
>   `scripts/selfcheck.ps1`。历史 release notes / ADR / archive 中的种子列表预览描述均为历史记录。
>
> **v0.5.12 CPU/GPU 算法（现行，结果不变）**：
> - CPU fast：`noise263.c` 镜像 perm(512)+等价 lerp+内联 floor + `nz263_get_xz_gate_h`（erosion
>   sound partial-sum 早退，B=1.10f；仅 fast tier）；`density263.c` `D263CornerVol`/`corner_vol263`
>   缓存每 (bx,bz) 角 spline+jagged；`java263_search.cpp` 动态 `workers×8` band（原子领取、合并排序、
>   取消/进度不变；`WF_CPU_BANDS=1..32`，默认 8）。exhaustive 路径与结果不变。
> - GPU fast：`perlin_get` 去死 wrap；`entrance_at` `ce2<=passThr` 早退；`dg_final_probe_pass`
>   复用 8-cell 角点检查 y≥probeY 全部列值+y0+8；`kBaseheightBatch=32768`；entrance 候选跨 chunk
>   写入同一 device buffer（`pairCap=min(grid,16,777,216)`、kernel guard、host overflow error），
>   仅循环后一次读回。`WF_GPU_BANDS=1`（默认）与 `WF_GPU_CHUNK` 保持不变；chunk 策略仍 2048/8192。
> - 基线/数字：详见 `docs/release-notes-v0.5.12.md`；hits/counts/逐位探针全部一致。
>
> **v0.5.11 活动栏 / 快捷半径 / GPU chunk（现行）**：
> - 活动栏 4 个 tab 均为真功能。反馈：`QmlBridge::addFeedback(level,msg)` → `feedbackEntries_`
>   （QVariantList `{level,time,message}`，上限 2000）+ `feedbackWarningCount/ErrorCount` + 可选
>   `feedbackLog` 文本；事件来自 start/pollJob/GPU probe/setLocale/resetPreferences/runCommand 等真实路径。
> - 日志：`src/app/log_bus.{h,cpp}`（纯 C++20、线程安全）Off/Brief/Detailed、10000 环 + dropped、
>   每日 `performance-YYYY-MM-DD.log`（AppLocalDataLocation/logs，保留 7 天）。QmlBridge 负责
>   `logging/enabled`、`logging/mode` 持久化、500 ms 节流 `logText` 重建（级别过滤）、`logCount/Dropped/File/Error`、
>   `setLogEnabled/clearLog/openLogFolder`；日志控制只在活动栏日志 tab，不占设置页。QA：`WITCHFINDER_LOG(_MODE)`。
> - Java 范围快捷 pill：`SearchPage.rangePresets`（局部 10000 / 附近 100000 / 较大 2000000 / 全图 30000000），
>   位于 `radiusField` 正下方，`visible: !page.isBedrock`，点击写 `backend.radius`；Bedrock 无此控件。
> - GPU chunk：`kChunk=2048` 用于长范围（UI 帧间隔 p95 25 ms vs 8192 的 100 ms）；`gxCount*gzCount<=250000000`
>   的短范围仍用 8192；`WF_GPU_CHUNK` 可覆盖（2 的幂 256..16384）。详见 `docs/release-notes-v0.5.11.md`。
>
> **v0.5.10 真实生成验证已取消**：`ValidateCandidateOverlay.qml` 已删除；SearchPage 不再有
> 「验证候选」按钮、`openValidate()`、`validateOverlay` 或 `openOverlay("validate")`；
> 结果表原「验证」列改名「精度」（精确/估算仅为预测档位，不代表已进游戏验证）；
> Help/LowY 明确「不做真实生成验证（官方 oracle），也不自动进入游戏验证」。官方 oracle 的
> 实验脚本/服务端世界仅在 `_scratch`，不属于产品。活动栏日志空态不再引用已删除的
> 「设置 → 日志」。详见 `docs/release-notes-v0.5.10.md`；下文（含 v0.3.2 及历史 v0.5.x）
> 中关于验证候选/真实生成验证规划中的描述均为历史记录。

> **现行补充（v0.5.9 设置页重做，优先于下文旧描述）**：设置页为 3 类 4 卡——通用（主题、语言）、
> 搜索与 GPU（GPU 开关/状态/失败重试/详情导航；线程摘要 + MoreOptions/工作台导航）、高级
> （恢复默认设置）。旧「关于本版本 / 当前搜索设置 / 日志与反馈 / 更新与版本」与规划占位/假开关已删除。
>
> **QSettings 归属（v0.5.9）**：设置页只写 `ui/theme`、`ui/language`、`search/threadSetting`
> （以及 Java 重置时后端写 `search/gpuEnabled`）。工作台 key（`search/platform`、`centerX/Z`、
> `radiusJava/Bedrock`、`bedrockSimDistance`、`lowYMin/Max`、`maxResults`、`javaSearchMode`、
> `ui/versionJava/Bedrock`）只由工作台写入，设置页与 `resetPreferences()` 不写、不清。
> `resetPreferences()` 为 `Q_INVOKABLE bool`：仅重置浅色主题、系统语言、自动线程；Java 发起一次
> 完整 GPU 检测（失败回退），Bedrock 保留 GPU 偏好；不调用 `resetSession()`/`persistScope()`，
> 不改变当前结果/阶段/日志/终端；运行/取消/GPU 检测中返回 false。导航用
> `Window.window.openOverlay("gpu"|"more")` 与 `Window.window.switchPage(0)` 复用 Main 的既有入口。
> 实现与测试见 `docs/release-notes-v0.5.9.md`；下文 v0.3.2 描述中与设置页/占位功能相关的旧信息
> 仅作历史参考。

> 适用版本：**WitchFinder v0.3.2 预览版**（`main`，2026-12-20；仅地图交互 / 采样缓存修复）。本文件描述当前实际实现，与
> [requirements.md](requirements.md)、[verification.md](verification.md) 配套；设计决策见 [docs/adr/](adr/)，版本 / 几何依据见
> [v0.3 研究](research/v0.3-versions-and-bedrock-mechanics.md)、[v0.3.1 研究](research/v0.3.1-precision-and-map-fixes.md) 与
> [v0.3.2 地图短注](research/v0.3.2-map-zoom-tiles.md)。
> v0.1（Qt Widgets）与 v0.2（QML 紫色界面）历史见 [CHANGELOG.md](../CHANGELOG.md)、[qa-report.md](qa-report.md) §1–§22。
> v0.3.0 QA 见第三部分（§23–§38，历史）；v0.3.1 QA 见第四部分（§39–§53，基线）；**v0.3.2 仅有 §54 静态 / 定向 / zip 补充**。

## 1. 产品边界

v0.3.2 在 v0.3.1 的结构上**仅重做 MapPanel 地图视角 / 瓦片缓存 / 框内文字**（搜索 / 精度 / 96 / 版本组不变）：

- **Java**：1.21+ 的 18 个正式版 → 7 个群系 / 噪声算法组（默认 **26.4**）；单种子低 Y 候选筛选（Y ≤ −40）。
  **精确档**：`26.3` / `26.2` / `1.21.6–26.1.2` / `1.21.5`（LowYSwampHut 2.0.3；26.3 沿用 btree262 属近似）；**近似档**：`26.4`（默认）/ `1.21.4` / `1.21–1.21.3`。
- **Bedrock**：0.14.0–26.71 → 17 组（默认 **26.60–26.71**）；单种子刷怪球壳覆盖搜索（单方案）；**1.16–1.17.41 / 1.18 / 1.19 且 D≥6**
  已精确建模 96 格水平限制（`1.20–1.21.44` 混合组的 1.20–1.20.41 子集未建模）。
- **范围**：中心 X/Z + 正方形半边长 R；Java 上限 30,000,000、Bedrock 2,097,152；裁剪到 ±29,999,984；默认 (0,0)/R=262,144 → 1,050,625 区域。
- **地图（v0.3.2）**：矩形铺满地图卡内容区（世界比例不拉伸；圆仍正圆）；**固定 0.5–8 px/block、默认 1.0 局部视图**（不 fit 搜索范围）；
  **居中 / 聚焦 / 始终可平移**；**世界对齐 48 格瓦片 + 64-tile LRU**（约 14.7 万采样格）+ 120 ms 去抖；**框内无文字**（仅图标按钮 + Tooltip；图例在框外）；
  y=63 真实群系；叠加搜索框 / 网格 / Java 命中点 / Bedrock 覆盖球壳 / 覆盖小屋 / AFK 中心；D 行与 4..12 刻度对齐（v0.3.1）。
- **仍为占位 / 规划**：Java 农场规划、真实生成验证、更多世界类型 / 线程 / 最大结果数 / 范围预设 / 耗时预测、
  反馈 / 日志、GPU/OpenCL。占位不接后端、不生成结果、不伪造数据（ADR 0004 / README 功能状态表）。

| 层 | 负责 | 是否 Qt |
|---|---|---|
| `src/ui/qml/**` + `src/ui/qml_bridge.*` + `resource_monitor.*` + `i18n.*` | 外观、交互、会话展示、范围 / 版本输入、设置、终端、更新、资源采样 | 是 |
| `src/app/search_job.*` | 后台搜索线程、进度快照、取消、结果移交 | 否 |
| `src/core/**` | 模型 / 范围 / 版本表、Java / Bedrock 世界生成、覆盖求解、搜索 / 排序 / 取消、群系地图 / 调色板 | 否 |
| `src/core/worldgen/cubiomes_port/**` | Java cubiomes 移植子集（C++20 编译；MIT） | 否 |
| `src/core/worldgen/cubiomes_bedrock_port/**` | Bedrock 上游 cubiomes-bedrock（C11，38 文件原样 vendored；MIT） | 否 |
| `third_party/lowyswamphut/**` | v0.3.1 Java 精确档上游 LowYSwampHutFinderBase 2.0.3（C11，41 源文件 + README / LICENSE / VENDORED；MIT；`linguist-vendored`） | 否 |

## 2. 分层与依赖方向

```text
src/ui/qml/**        Qt Quick / QML：Main.qml、pages/、components/、Theme.qml、assets/icons*/
   │                 qsTranslate("WitchFinder", "…")；绑定 context property backend（QmlBridge）
   ▼
src/ui/qml_bridge.*  QML ↔ core 适配（Qt/C++）：版本 / 范围 / 会话、覆盖率 / 群系网格、终端、主题 / 语言、
src/ui/i18n.*        QSettings、更新、GPU 预览、biomeGrid 缓存桥接（QML 侧去抖 / 缓存）
   │                 + resource_monitor.*（CPU / GPU / RAM 采样）
   │                 唯一把 core 类型转成 QVariant / QML 属性的地方
   ▼
src/app/search_job.* 后台任务（无 Qt）：线程、取消、进度、结果
   ▼
src/core/**          模型 / 范围 / 版本表 / Java adapter / Bedrock adapter / biome map / spawn model /
   │                 coverage solver / search engine（全部 C++20，无 Qt）
   ├─ cubiomes_port/**            Java cubiomes 子集，.cpp 按 C++20 编译（独立源码树）
   ├─ cubiomes_bedrock_port/**    Bedrock 上游 C（原样 vendored） ──► WitchFinderBedrock.dll
                               （C11，独立 DLL；仅导出 8 个 wf_bedrock_*）
   └─ third_party/lowyswamphut/** Java 精确档上游 C（原样 vendored） ──► 静态 WitchFinderLowYSwampHut（仅 core）
```

强制规则：

- `src/core/**`、`src/app/**` 不 `#include <Q...>`、不用 Qt 类型或宏；`witchfinder_core` / `witchfinder_app` / 测试不链接 Qt。
- QML **不直接**调用 `runSearch`、`WorldGenAdapter`、cubiomes、覆盖求解或 core 头文件；只通过 `backend`（`QmlBridge`）的属性 /
  `Q_INVOKABLE` / 信号工作。`QmlBridge` 是 core 类型 ↔ QML 值的**唯一**转换点（`hits` / `coverage` / `legend` / `colors`）。
- 占位 / 预览的拦截在 `QmlBridge` / QML 层（`mode == 1` → `farmMode`；Bedrock 强制 mode 0；批量页不引用 `backend`；验证 / 农场列只读）。
- 用户可见文案走翻译源（中文源即 key）；`.qm` 运行期从外部 `i18n/` 加载。
- **Java 端口与 Bedrock 端口不能链接进同一二进制**：两者全局 C 符号同名；Bedrock 单独编译为 `WitchFinderBedrock.dll`，通过 C ABI
  （`cubiomes_bedrock_api.h`，只导出 `wf_bedrock_*`）调用。`reference/cubiomes` 不参与构建；`cubiomes_bedrock_port` 只读 vendored。
- 新代码 C++20；Bedrock 上游 C 保持 C11；`reference/**` 与 `cubiomes_bedrock_port/**` 在 `.gitattributes` 标 `linguist-vendored`
  （只影响语言统计，不影响 MIT 义务；ADR 0007）。

## 3. 目录结构

```text
CMakeLists.txt                       # v0.3.2 版本 bump；LowYSwampHut 静态库、Java 端口 .cpp、Bedrock DLL、core/app/tests、GUI
cmake/
  Bedrock.cmake                      # WitchFinderBedrock.dll（C11 SHARED；仅导出 wf_bedrock_*）
  LowYSwampHut.cmake                 # WitchFinderLowYSwampHut（C11 STATIC；LowYSwampHut 2.0.3；仅链入 core）
  QmlUi.cmake                        # Qt Quick 目标、QML 模块、图标、外部 i18n、post-build 复制
scripts/
  build.ps1 / package.ps1            # 构建 + 测试；打包（Bedrock DLL、QML 元数据、i18n、VC runtime、许可 / 文档）
  i18n_extract.py                    # QML + qml_bridge.cpp 源文案 → translations.json → 3 个 .ts（v0.3.2：633 条）
  i18n/translations.json             # 中文源 → en / zh_TW 全量对照
  github-actions-ci.yml.example      # 未启用（token 缺 workflow scope）；core + tests（含 2 个 CTest）
i18n/                                # zh_CN.ts / zh_TW.ts / en.ts（各 633 条）；构建 → 外部 .qm
src/
  main.cpp                           # QGuiApplication、引擎、retranslate、23 个 QA env 钩子、AMD 退出规避
  ui/
    qml/Main.qml, Theme.qml
    qml/pages/SearchPage.qml         # 版本 / 范围 / 平台模式 / D 滑块 / 精确档提示 / 结果（Java + Bedrock）/ 详情 / 地图卡
    qml/pages/SettingsPage.qml
    qml/components/                  # MapPanel（v0.3.2 局部视图 / 瓦片 LRU / 无框内文字）、ActivityDock、HardwareActivityPanel、Help/About/Update/Gpu/
                                     # LowYCondition/MoreOptions/Validate 弹层、App* 控件、ChatToast 等
    qml/assets/icons*/               # 浅色 / white / muted 图标 + brand mark
    qml_bridge.h/.cpp                # 会话、版本 / 范围、日志、终端、GPU 预览、更新、QSettings、biomeGrid（v0.3.2 legendAll）、coverage
                                     # v0.3.1：javaExact / javaPrecisionHint / versionOptions[].exact / 96 模型解析
    resource_monitor.h/.cpp          # Windows CPU / GPU(PDH) / RAM 采样
    i18n.h/.cpp                      # 外部 .qm 查找 / QTranslator / t()
  app/search_job.h/.cpp              # SearchJob（无 Qt）
  core/
    model/types.h/.cpp               # SearchConfig、BlockBounds、BedrockCoverage、校验、范围 / 区域、解析、tpCommand
    worldgen/
      version_registry.h/.cpp        # Java 7 组 + Bedrock 17 组；默认 / approximate / legacySpawn / mapping
      world_gen_adapter.h / world_gen_factory.cpp
      cubiomes_adapter.h/.cpp        # Java：版本 mc、结构位置、群系门、footprint 列 + early-stop、biomeAt
      bedrock_adapter.h/.cpp         # Bedrock：WitchFinderBedrock.dll 适配（每 worker 一个 handle）
      cubiomes_bedrock_api.h/.c      # 公共 C ABI + 包装；8 个 wf_bedrock_* 导出
      cubiomes_port/                 # Java cubiomes 子集（.cpp / 头 / 表；PORT_NOTES.md；MIT）
      cubiomes_bedrock_port/         # cubiomes-bedrock 上游 C 38 文件原样（VENDORED.md / TEST_VECTORS.md；MIT）
biome_map.h/.cpp               # sampleBiomeGrid：y=63 网格采样 + 图例（前 8）+ v0.3.2 legendAll（全量群系）
      biome_palette.h/.cpp           # biomeColor / biomeName（SlimeFinder 调色板来源）
    search/
      search_engine.h/.cpp           # runSearch：分段任务、扫描、Bedrock 覆盖阶段、取消、排序
      lowyswamphut_engine.h/.cpp     # v0.3.1 Java 精确档：LowYSwampHut 2.0.3 scan-session 适配 / 路由 / 进度 / 取消
      bedrock_mechanics.h/.cpp       # bedrockSpawnModel（24 / 44 / 54 / 128 + taxicab；v0.3.1 +96 标志）
      bedrock_coverage.h/.cpp        # findBestBedrockCoverage（簇、精确扫描 + 启发式、tie、取消；+96 圆盘 / cell 208 / 128M）
third_party/lowyswamphut/            # v0.3.1：LowYSwampHutFinderBase 2.0.3（17 .c + 24 .h/表 + README/LICENSE/VENDORED；MIT；-text linguist-vendored）
tests/                               # test_core.cpp（2479 checks）、bedrock_coverage_probe.cpp（134）、
                                     # i18n_probe/、test_i18n.ps1、test_ui_smoke.ps1（42 场景）、test_ui_static.ps1（51）
benchmarks/benchmark.ps1             # v0.3.1 场景（精确档 / 近似档 / no-hit / 缩放 / Bedrock D4·D8 / D8 r=30000；数字见 QA §39–§53）
docs/                                # USAGE / requirements / architecture / verification / qa-report / adr / research / images
licenses/                            # cubiomes-MIT / cubiomes-bedrock-MIT / lowyswamphut-MIT / Qt-LGPLv3 / GPLv3 / README
reference/cubiomes/                  # 只读 submodule @ d7321b4（不构建）
dist/                                # 本地打包（gitignore）
```

## 4. 构建目标与编译设置

| 目标 | 类型 / 语言 | 说明 |
|---|---|---|
| `witchfinder_cubiomes_port` | 静态库，**C++20** | Java 端口 8 个 `.cpp`（biomes / biomenoise / generator / layers / noise / terrainnoise / sin / xrms）；`/W0 /fp:precise`（非 MSVC `-O2 -ffp-contract=off -w`）；`extern "C"` 头 |
| `WitchFinderBedrock` | **共享库**（`WitchFinderBedrock.dll`），**C11** | `cmake/Bedrock.cmake`：`cubiomes_bedrock_api.c` + 38 个 vendored 上游 C（含 `cave.c`）；`WF_BEDROCK_API` 只导出 8 个 `wf_bedrock_*`；MSVC `/W0 /fp:precise /utf-8`、`WINDOWS_EXPORT_ALL_SYMBOLS OFF`；非 MSVC hidden / `-fwrapv -ffp-contract=off`；输出 `bin` |
| `WitchFinderLowYSwampHut` | **静态库**，**C11**（v0.3.1） | `cmake/LowYSwampHut.cmake`：17 个 vendored LowYSwampHut 2.0.3 `.c`（+24 头 / 表）；MSVC `/W0 /fp:precise /source-charset:utf-8`，非 MSVC `-O2 -w -ffp-contract=off`；只链入 `witchfinder_core`，不链入 Bedrock DLL |
| `witchfinder_core` | 静态库，C++20 | `types.cpp`、`version_registry.cpp`、`cubiomes_adapter.cpp`、`bedrock_adapter.cpp`、`lowyswamphut_engine.cpp`（v0.3.1）、`world_gen_factory.cpp`、`biome_palette.cpp`、`biome_map.cpp`、`bedrock_mechanics.cpp`、`bedrock_coverage.cpp`、`search_engine.cpp`；链接 Java port + **`WitchFinderLowYSwampHut`** + `WitchFinderBedrock` + Threads；`/W4 /utf-8 /fp:precise` |
| `witchfinder_app` | 静态库，C++20 | `src/app/search_job.cpp`；链接 core |
| `witchfinder_tests` | 控制台 exe | `tests/test_core.cpp`（v0.3.1：2479 checks）；CTest `witchfinder_core_tests`；不链接 Qt；Bedrock DLL 复制到 exe 旁；静态链接 LowYSwampHut |
| `witchfinder_coverage_probe` | 控制台 exe | `tests/bedrock_coverage_probe.cpp`；CTest `witchfinder_bedrock_coverage_probe`；链接 core；Bedrock DLL 复制 |
| `WitchFinderApp` → `WitchFinder.exe` | WIN32 GUI exe | `main.cpp`、`qml_bridge.*`、`i18n.*`、`resource_monitor.*`、`resources/app.rc`；链接 app + Qt Quick / QuickControls2 / QuickLayouts / Svg / Network / Gui；Windows 下 `pdh`；Bedrock DLL 由 `witchfinder_bedrock_copy_dll` 复制 |
| `witchfinder_i18n` | 自定义目标 | `lrelease` `i18n/*.ts` → `build/i18n/*.qm`；复制到 exe 旁 `i18n/` |

- `project(WitchFinder VERSION 0.3.1)`；`CMAKE_C_STANDARD 11`、`CMAKE_CXX_STANDARD 20`；CMake ≥ 3.21（实测 4.3.1）；选项
  `WITCHFINDER_BUILD_GUI` / `WITCHFINDER_BUILD_TESTS`。
- Qt：`find_package(Qt6 6.7 REQUIRED COMPONENTS Quick QuickControls2 QuickLayouts Svg Network LinguistTools)`；验证环境 Qt 6.11.2
  `msvc2022_64`、VS 18 2026（cl 19.51.36257）、Windows 11 x64；Windows 10/11 为支持目标。
- **QML 模块**：`qt_add_qml_module(... URI WitchFinder VERSION 1.0 NO_IMPORT_SCAN ...)`；QML 编入 exe 资源；`build/WitchFinder/`
  元数据复制到 exe 旁 `WitchFinder/`；`engine.loadFromModule("WitchFinder","Main")`。**分发包必须带 `WitchFinder\`。**
- **Bedrock DLL**：缺失 / 版本不匹配 → `makeWorldGen` 返回 nullptr，Bedrock 搜索 failed、`biomeGrid` 返回错误（地图紫色回退）；
  Java 搜索不依赖该 DLL。`WitchFinderBedrock.dll` 必须与 exe 同目录（构建 / 打包脚本负责复制）。
- **LowYSwampHut 静态库**：链入 `witchfinder_core`，随 exe / 测试静态链接；无额外运行时依赖（非 MSVC 需 `m`）；精确档失败 / 配置错误走
  `InvalidConfiguration` / `InternalError`；不影响 Bedrock DLL / 近似档。
- **图标资源**：`qt_add_resources` 以 `/icons`、`/icons-white`、`/icons-muted` 编入；`resources/app.ico` / `app.rc`。
- **i18n**：`i18n/*.ts` → `lrelease` → `build/i18n/*.qm` → 复制 exe 旁 `i18n/`；`.qm` 不嵌入 exe。
- **脚本**：`build.ps1`（探测 CMake / VS 2026·2022·2019 / Qt；`-NoGui`、`-SkipTests`、`-QtPrefix`、`-BuildDir`、`-Generator`）；
  `package.ps1`（复制 exe + **`WitchFinderBedrock.dll`** + `WitchFinder\` + `i18n\*.qm` + windeployqt + VC runtime + licenses + 文档；
  输出 `dist\WitchFinder\`、`dist\WitchFinder-v0.3.2-win64.zip`）。Windows PowerShell 5.1 验证；PS7 未实测。
- **CI 尚未启用**：`scripts/github-actions-ci.yml.example` 仍为示例（token 缺 `workflow` scope）；配置会构建 core + tests（含 LowYSwampHut 静态库）+ 两个 CTest
  （需要 Bedrock DLL，随构建生成），不含 Qt GUI / QML / 打包。

## 5. 版本注册表（`version_registry.*`）

`VersionInfo { id, platform, label, approximate, legacySpawn, javaMc, bedrockIndex }`；`allVersions()` / `findVersion(id)` /
`defaultVersionId(platform)` / `versionsForPlatform(platform)` / `versionForBedrockIndex(index)`。

- **Java 7 组**（id 6,0,1,2,3,4,5，新→旧）：`26.4`（`MC_26_4`）、`26.3`（`MC_26_3`）、`26.2`（`MC_26_2`）、`1.21.6–26.1.2`（`MC_26_1`）、
  `1.21.5`（`MC_1_21_5`）、`1.21.4`（`MC_1_21_4`）、`1.21–1.21.3`（`MC_1_21_3`）；**默认 id 6（26.4）**；`WorldGenSettings` 默认 6；
  `makeCubiomesWorldGen(seed)` 也使用 `MC_26_4`。26.4.1 不在表中。
- **Bedrock 17 组**（id 100–116，新→旧；`bedrockIndex` 16→0）：`26.60–26.71`、`26.40–26.52`、`26.30–26.35`、`26.20–26.23`、
  `1.21.60–26.13`、`1.21.50–1.21.51`、`1.20–1.21.44`、`1.19`、`1.18`、`1.16–1.17.41`、`1.14`、`1.7–1.13`、`1.4–1.6`、`1.2`、`1.1`、
  `1.0`、`0.14–0.16`；**默认 id 100**；`approximate=true` 仅 0.14–0.16；`legacySpawn=true` **仅 1.14 及更早**（ids 110–116）。
- `versionOptions()` 返回 `{id,label,approximate,legacySpawn}`（新→旧，按当前平台）；UI 显示 `approximate` 为「· 近似」。
  `setVersionId` 校验平台归属、运行中忽略、变更 → `resetSession` + `persistScope`；`setPlatform` 切换默认版本（Java 26.4 / Bedrock 26.60–26.71）
  并恢复该平台上次半径；`validateSearchConfig` 校验 versionId 存在且属于平台。
- **版本事实**（2026-12-17 复核）：Java 最新正式版 26.4（2026-12-08）；Bedrock 最新 26.71（2026-12-15）；26.66 不存在。
  DLL 内部历史 enum 名（如 `WF_BEDROCK_26_60_26_66`）只是稳定的二进制索引标识，**不显示给用户**；用户可见 label 以 registry 为准。
- `makeWorldGen(WorldGenSettings{seed, platform, versionId, bedrockSimDistance})`：Java → `CubiomesWorldGen(seed, version.javaMc)`；
  Bedrock → `makeBedrockWorldGen(seed, versionId)`（DLL `bedrockIndex`）；未知 / 跨平台返回 nullptr。

## 6. `SearchConfig`、范围与区域推导

`SearchConfig`：`seed`、`platform`、`versionId`（默认 6）、`centerX` / `centerZ`（int64，默认 0/0）、`radius`（int64 半边长，默认
`kDefaultRadius=262144`）、`lowYThreshold`（Java，默认 −40）、`threads`（0=自动）、`bedrockSimDistance`（默认 `kDefaultBedrockSimDistance=4`）。

- 常量（`types.h`）：`kWorldBorder=29999984`；`kJavaMaxRadius=30000000`；`kBedrockMaxRadius=2097152`；`kDefaultRadius=262144`；
  `kDefaultBedrockSimDistance=4`；`kMinBedrockSimDistance=4`、`kMaxBedrockSimDistance=12`。
- `effectiveSearchBounds(config)`：中心须在 ±border 内、radius ≥ 0；`[max(cx−R,−B), min(cx+R,B)] × [max(cz−R,−B), min(cz+R,B)]`，**含端点**；
  无效返回空 `BlockBounds`。`computeRegionBounds` 用 `floorDiv(coord,512)`（负数向负无穷）；`countRegions` 为区域数乘积
  （int64）；`regionCount(config)` 基于有效范围。
- 默认：中心 (0,0)、R=262,144 → [−262,144, 262,144]²（宽 524,289）、区域 −512…512 × −512…512、**1,050,625**。
  其它例子：Java 输入上限 30,000,000（中心 0）→ 被裁剪到 ±29,999,984 → **13,733,027,344** 区域；Java 上限 + 角落中心 → 3,433,374,025；
  Bedrock 上限 2,097,152（中心 0）→ 67,125,249；中心 (29,999,984,−29,999,984)/R=100 → 1×1；中心 (29,998,984,0)/R=5000 → 240；
  中心 (15008,−2784)/R=0 → 1 区域。
- `validateSearchConfig` 拒绝：未知 platform / 未知或跨平台 versionId；中心超出 ±29,999,984；`radius<0`；Java `radius>30,000,000`；
  Bedrock `radius>2,097,152`；空范围；`lowYThreshold∉[−64,320]`；`threads<0`；`bedrockSimDistance∉[4,12]`。`simDistanceForConfig` 夹到 4..12。
- **候选过滤**：`runSearch` 对每个区域先算 `structurePosition`；若原点不在有效方块范围 → 只计 `processed`，**不查询群系 / 地形**。
  因此 `processed == 总区域数`，`totalRegions == regionCount(config)`。
- QML 侧（`QmlBridge`）：`centerX` / `centerZ` / `radius` 为文本；`parseHumanInt` 接受整数并移除 `,` `_` 空白；`scopeBounds()` 用
  `effectiveSearchBounds`；`rangeChanged` 驱动 `searchMinX/MaxX/MinZ/MaxZ`、`searchWidth/Height`、`regionMin/Max*`、`regionCount`、`blockExtent`、
  `gridColumns`、`scopeSummary`、`radiusClipped`、`radiusMax`。`startBlockReason` 新增 `invalidCenter` / `centerOutOfRange` / `invalidRadius` /
  `radiusTooLarge` / `emptyScope` / `invalidVersion`；`emptySeed` / `invalidSeed` / `running` / `farmMode` 保留。修改种子 / 平台 / 版本 / 模式 /
  中心 / 半径 / D 都 `resetSession()`（v0.3 `setSeed` 总是清会话）。

## 7. Java 世界生成：精确档与近似档

### 7.1 自动路由与精确档（`lowyswamphut_engine.*`，v0.3.1）

- `lowyExactSupported(versionId)`：仅 Java **0=26.3、1=26.2、2=1.21.6–26.1.2、3=1.21.5** 为 true；4=1.21.4、5=1.21–1.21.3、6=26.4 与所有 Bedrock id 为 false。
  `runSearch()` 在 `validateSearchConfig` 后按此谓词自动路由到 `runLowyExactSearch()`；不支持的 id 直接调用精确入口返回 `InvalidConfiguration`。
- **上游映射**（`fillPhase1Opts`）：0/1 → `pre_26_2=0, mc_1_18_2=0`（`V26_2_26_3`，`biome_tree_262.h`）；2/3 → `pre_26_2=1, mc_1_18_2=0`
  （`V1_19_TO_26_1`，`biome_tree_215.h`）。**26.3 无独立上游分支 → 沿用 btree262，文档 / UI 标近似**；26.4 上游不支持（ice caves / MC-262252）→ 保持近似；
  上游 1.18.2 分支（`mc_1_18_2`）不使用；仅普通世界（Normal）。
- **调用链**：`lysh_scan_session_open(seed, &opts, phase1Height, 0, threads)` → 按 Z 带（`bands = min(256, totalZ)`；`bandZ = ceil(totalZ/bands)`）
  调 `lysh_scan_session_band(session, regionMinX, regionMaxX+1, z, zEnd, threshold, &grade)` → 平铺 `lysh_hut_grade`（12 ints/hit：hutX/hutZ/rx/rz/dir/avg_y/flooded/ok/...）
  → 仅 `ok` 且原点在有效方块范围内收 `SearchHit{avg_y, x, z}`；动态扩容 hit buffer（初始 64 slots，最大 1,000,000；band 内 `accepted>capacity` 时重试）。
  `phase1Height = max(lowYThreshold, -50)`（上游 cave ladder / phase1 语义；阈值 320 等测试值原样传）。
- **精确档计算**：C 内核（LowYSwampHut 2.0.3）做阶段 1 完整检查（气候门 / 洞穴梯子 / 大陆性 / 含水层 floodedness）+ 阶段 2 精确 footprint 63 列高度
  （7×9 / 9×7，`MOTION_BLOCKING_NO_LEAVES`，整数截断）+ 雕刻层（Cave + Canyon）+ 灌水判定 + 真实 swamp 群系门；WitchFinder 不做额外群系 / 地形重检。
  `SearchHit::approxY` 字段精确档下承载精确 `avg_y`；按 `(Y,x,z)` 排序；原点过滤 / `totalRegions` / `processed` 与近似档一致。
- **进度 / 取消 / 异常**：回调在本线程串行（初始、每带、最终，不重叠）；取消在会话前 / 带间检查（带中途不打断）；预取消不打开 session；
  回调抛异常 → `InternalError`（非 cancelled）；`std::bad_alloc` / 其它 C++ 异常 → `InternalError`；C 会话失败 → `failed`。
  取消保留已处理带的 hits / processed（与近似档「保留已得命中」一致）。
- **构建 / 隔离**：`cmake/LowYSwampHut.cmake` 编译 17 个 vendored `.c` 为 C11 静态库 `WitchFinderLowYSwampHut`；仅链入 core；`/fp:precise`
  （非 MSVC `-ffp-contract=off`）、`/source-charset:utf-8`（上游 UTF-8 中文注释）；不启用 AVX2 / LTO / fast-math。
- **测试**（`testLowyExactPrecisionTier` 等；v0.3.1 总计 +736 checks，含 96 / SearchJob 等）：支持 / 不支持映射；26.2 上 11 参考点 11/11；4 支持组默认范围 `(15008, −54, −2784)`；
  26.4 fallback `(15008, −55, −2784)`；1/4/12 线程一致；预取消 / 中途取消 / 回调异常 / 非法配置；边界过滤。

### 7.2 近似档（cubiomes 等效移植）

`WorldGenAdapter`（`world_gen_adapter.h`）：`structurePosition`、`isViableSwampHut`、`estimateFrameY(x,z,earlyStopAbove)`、`biomeAt(x,y,z)`；
`WorldGenSettings{seed, platform, versionId, bedrockSimDistance}`；`makeWorldGen` 工厂。

- `CubiomesWorldGen(seed, javaMc)`：`setupGenerator(mc, 0)` + `applySeed(DIM_OVERWORLD)`；`mc` 来自版本组（`MC_26_4` / `MC_26_3` / … / `MC_1_21_3`）。
  每个 worker 独立构造一个 adapter，不共享生成状态。
- **结构位置**：salt 14357620、spacing 32、separation 24；`swampHutPosition` 独立移植 LCG + 取模；原点为区域候选 chunk 的 block 角
  （`chunk<<4`）。Java 1.18+ Swamp_Hut config 在 1.21–26.4 未变。
- **群系门**：候选 chunk 中心 quart `(chunkX*4+2, 319>>2, chunkZ*4+2)` 用 26.x 多噪声群系采样；仅 `swamp` 通过（不含红树林沼泽）。
- **朝向 / footprint**：`setLargeFeatureSeed(seed,chunkX,chunkZ).nextInt(4)` 等效；南 / 北（0/2）→ 7×9；东 / 西（1/3）→ 9×7；63 列。
- **v0.3 `estimateFrameY`（已优化，结果不变）**：
  1. 惰性 `setupTerrainNoise` + `initTerrainNoise`（只画地图的 adapter 不初始化地形）；
  2. 对 footprint 内每个方块坐标，按 1:4 噪声单元 `(floorDiv(w,4))` 找到最多 4 个单元，调用 `sampleNoiseColumn` 只取 `y ∈ [0,48]`（49 值），
     以与旧路径相同的 `generateColumn` 参数（`kColYMin=0`、`kColYMax=48`、`kCellHeight=8`、`INTERP_1_18`、`kWorldMinY=-64`）逐列插值 —
     **不再生成 4 个完整 chunk**（旧路径读 1,024 列，新路径只算覆盖的 4×4 单元 + 63 列）；
  3. 求和 `sum`（int64）；`earlyStopAbove` 非 `INT_MAX` 时，若 `sum + remaining×(−64)` 仍使 `(minFinal/63) > earlyStopAbove`，立即返回
     `earlyStopAbove+1`（非命中，无需精确均值）；**命中仍完整算出精确值**；
  4. 返回 `sum/63`（向零取整）。
  等价性：`test_core` 锁定 11 点 early==exact；命中精确；非命中返回 −39（> −40）；扫描窗口 10 个 swamp 候选（1 hit / 9 early）与 20,000 区域
  探测（6 组各 265 候选 / 1 hit / 264 early）**0 mismatch**；`early(320)==exact` 全部候选；33-hit patch 与旧结果一致。**精度未变**。
- **`biomeAt`**：block → quart `floorDiv(block,4)`，`sampleBiomeNoise`；地图 y=63（quart y=15）用同一 1:4 群系。
- **近似档 11 点**（26.4 与 26.3 旧参考一致；公开参考 `M33Galaxy/LowYSwampHut`）：exact 8/11、within1 10/11、within10 11/11、#11 −9；
  已知种子 `(15008, −55, −2784)`；`123456789` 0；其他近似组同方法、精度可能不同。无官方 26.4 oracle、无真实生成对拍、不含 carver / 含水层 / 真实 piece。
  近似档只服务 26.4（默认）/ 1.21.4 / 1.21–1.21.3；精确档的 11/11 与 `−54` 不适用于本路径。

## 8. Bedrock 世界生成、球壳与覆盖求解

### 8.1 cubiomes-bedrock / DLL / adapter

- 上游 C 原样 vendored（38 文件；`VENDORED.md` 记 SHA-256；来源 / commit 见 THIRD_PARTY_NOTICES）；`WitchFinderBedrock.dll` C11，导出
  `wf_bedrock_version_supported / version_mc / biome_name / create / destroy / structure_pos / is_viable_swamp_hut / biome_at` 共 8 个；
  `WF_BEDROCK_API_VERSION 1`；头文件不包含 cubiomes 头；返回字符串为 DLL 内静态字面量；同一 `WfBedrockGen*` 非线程安全（每 worker 一个句柄；
  RNG 线程局部）；版本 enum 值 = 主程序 `bedrockIndex` 0..16（旧→新）。
- `bedrock_adapter.cpp`：`makeBedrockWorldGen(seed, versionId)` → 校验 `wf_bedrock_version_supported` → `BedrockWorldGen`
  （构造时 `wf_bedrock_create` + 兼容性检查）；`structurePosition` / `isViableSwampHut` / `biomeAt` 调 DLL；`estimateFrameY` 未使用（Bedrock 无低 Y）。
  `bedrockRuntimeAvailable()` 检查 DLL 两端版本；DLL 缺失 / 不兼容 → 工厂返回 nullptr（搜索 failed，地图 fallback）。
- `cubiomes_bedrock_api.c` 的版本映射：0=0.14–0.16→MC_1_0 proxy、1=1.0、2=1.1、3=1.2→MC_1_2、4=1.4–1.6→MC_1_4、5=1.7–1.13→MC_1_7、
  6=1.14→MC_1_14、7=1.16–1.17.41→MC_1_16、8=1.18→MC_1_18、9=1.19→MC_1_19、10=1.20–1.21.44→MC_1_20、11=1.21.50–1.21.51→MC_1_21_50、
  12=1.21.60–26.13→MC_1_21_60、13=26.20–26.23→MC_26_20、14=26.30–26.35→MC_26_30、15=26.40–26.52→MC_26_40、16=26.60–26.71→MC_26_60。
  头文件 / C 源中的 enum 名称与注释沿用上游旧标签（不显示给用户）；**用户可见版本标签以 registry 为准**。
- **结构原点**：`getStructurePos(Swamp_Hut)` = **chunk 中心 +8**（`x%16==8, z%16==8`）；salt 14357617 / region 32 / chunkRange 24；跨版本不变。
- **群系门**：`isViableFeatureBiome` 仅 `swamp` / `swamp_hills`（排除 `mangrove_swamp`）；≤1.14 / 0.14–0.16：旧层 block 采样；
  1.15–1.17.41：1:4 采样；≥1.18：1:4 y=79（≈ block 316）三维群系。门随群系版本组变化（1.19 红树林等）。门不是 BDS oracle；
  与地图 y=63 可不同。

### 8.2 刷怪球壳模型（`bedrock_mechanics.*`）

`bedrockSpawnModel(legacySpawn, simDistance, pre12050HorizontalLimit=false)` → `{innerRadius=24, outerRadius, chunkTaxicabLimit, legacySpawn, simDistance, pre12050HorizontalLimit}`：

| 版本（registry） | D | outerRadius | chunkTaxicabLimit |
|---|---:|---:|---:|
| `legacySpawn=true`（1.14 及更早，含 0.14–0.16） | 任意（忽略） | 54 | 0 |
| 现代（1.16–1.17.41 起） | 4（默认） | 44 | 0 |
| 现代 | 5–12 | 128 | D−1 |
| **1.16–1.17.41 / 1.18 / 1.19**（idx 7/8/9） | **6–12** | 128 | D−1 + **96 格水平条件** |

`simDistanceForConfig` 夹到 4..12；`bedrockGroupUsesPre12050HorizontalLimit(index)` 仅 idx 7/8/9；`QmlBridge::resolveBedrockSpawnModel` 与
`search_engine` 在调用 `bedrockSpawnModel` 时传入。`pre12050HorizontalLimit` 只在非 legacy 且 D≥6 时生效（D=4/5 强制 false）。
96 规则（MCPE-102197）：额外 `(ccx−cx)² + (ccz−cz)² ≤ 96²`，`ccx=floorDiv(hx,16)*16+7, ccz=floorDiv(hz,16)*16+7`（hut chunk NW 中心 block），
与 24–128 球壳 + taxicab ≤ D−1 同时成立；`1.20–1.21.44`（idx 10）传 false（现代模型；1.20–1.20.41 子集未建模）。
`bedrockSpawnHint`：idx 7–9 且 D≥6 追加「chunk 中心(+7) 距玩家 ≤96 格限制已建模」；idx 10 且 D≥6 追加「1.20.50 前 D≥6 的 96 格限制未建模」；
idx 7 另加「1.16.100 前为近似」；legacy 显示忽略 D。注意 `bedrock_mechanics.h` 旧注释「<1.18 legacy」已被 v0.3.1 更新；
**以 registry `legacySpawn` 为准**（1.16–1.17.41 为现代模型，含 1.16.100 前旧半径近似）。

### 8.3 覆盖定义与求解（`bedrock_coverage.*`）

- 候选 AFK 中心 `c=(cx,cz)`：整数 block，必须在有效方块 bounds 内（含端点）。覆盖：
  `24² ≤ (hx−cx)²+(hz−cz)² ≤ Rout²` 且（`L>0` 时）`|floorDiv(hx,16)−floorDiv(cx,16)| + |floorDiv(hz,16)−floorDiv(cz,16)| ≤ L`；
  启用 96 时再加 `(ccx−cx)²+(ccz−cz)² ≤ 96²`（cc 见 8.2）。边界含入；整数平方；每原点只计一次（重复输入去重但仍计入 `totalHuts`）；
  `huts` = 覆盖原点（按 `(x,z)` 升序）。
- `BedrockCoverage { valid, count, centerX, centerZ, huts, totalHuts, innerRadius, outerRadius, simDistance, chunkTaxicabLimit, legacySpawn }`；
  `valid = count>0`；无方案时 `count=0`、`huts` 空、`centerX/Z = bounds.minX/minZ`（无有效 bounds 为 0,0）；只输出**一个方案**。
- **求解**（`findBestBedrockCoverage`）：
  - 簇：原点 Chebyshev 距离 ≤ `2×Rout` 连通；启用 96 时聚类 / upper-bound cell = `min(2×Rout, 208)`（两座被同中心覆盖的 chunk NW 中心
    每轴最多相距 192，origin 在 chunk 内再加 15 slack → 最大轴距 207；cell 208 安全）。簇按大小降序、`firstHut (x,z)` 升序访问；
  - 单小屋簇：`findFirstFeasibleCenterForSingleHut` 精确 O(Rout)（96 时与 96 圆盘求交）；
  - 小 / 中簇：精确列扫描（`exactScanWorkBudget = 128,000,000` 工作单元，跨簇共享；96 时扫描域 = 环 ∪ 96 圆盘）；大簇：确定性候选
    （小屋环、圆交点、中点、chunk / taxicab 边界、方框候选、**96 环 / 交点 / 方边 / taxicab 吸附**、局部 hill-climb / window / focus）→ 局部细化；
    **大簇不保证全局最优**；
  - 并列：覆盖数最大、仅严格更大才替换 → 保留确定性遍历首见者（簇顺序 → 精确扫描 x 升序 / z 升序 → 启发式候选升序 → 局部细化）；
    输入顺序无关；**不是全局字典序最小中心之类的强承诺**；
  - 取消：周期轮询；返回部分最佳（`cancelled` 标志 / out flag），调用方丢弃；`totalHuts` 在取消结果中不保留（`progress.hits` 保留）；
  - 预算 / 质量由 `tests/bedrock_coverage_probe.cpp`（**134 checks**，v0.3 72 全保留 + 62 新增：19 定向 96 case、pre12050 615 cases、
    chunk-edge 120、单调性 120 / 9 strictly reduced、tie / brute force / 启发式 vs 精确 / 合成性能 / 取消）与 `test_core`
    （单 / 多小屋、18 边界、tie、线程一致、runSearch 管线）验证。

### 8.4 Bedrock 在 `runSearch` 中的管线

1. 扫描阶段：worker 对每个区域算原点（范围外跳过）→ `isViableSwampHut` → 通过的 `BedrockHut` 按 worker 收集；`hitCount` = 小屋数；
   `processed` 按区域计。
2. 扫描完成（未取消 / 未失败）：合并并按 `(x,z)` 排序 → `totalHuts`；`SearchProgress.coveragePhase=true`、`hits` = 小屋数、`completed=false`；
   `model = bedrockSpawnModel(version->legacySpawn, D, version->bedrockIndex ∈ [7,9])`；调 `findBestBedrockCoverage(huts, bounds, model, cancel)`；
   若取消 → `cancelled`（丢弃结果）；否则写 `outcome.coverage`（`totalHuts`、
   `huts` 排序）。
3. 最终：`outcome.progress.hits`（Bedrock）= 小屋数；`coveragePhase = !cancelled && !failed`；`completed = !failed && !cancelled && processed≥total`；
   错误 / 取消语义与 Java 一致（取消保留已扫到的计数，但不生成方案）。
4. `QmlBridge::pollJob`：Bedrock 在 coveragePhase 时 `progress_=1.0`、`phase_="coverage"`、追加「区域扫描完成：找到 %1 座沼泽小屋 ·
   正在计算覆盖最多的小屋组合…」；完成后 `coverageToVariant(outcome.coverage)` → `coverage` 属性（`huts` 附 `dist`；`totalHuts` 等）。
   Java 路径不变（排序 / hits / detail）。

## 9. 搜索执行与并发（`search_engine.*`）

- **精确档短路（v0.3.1）**：`runSearch` 先 `validateSearchConfig`；若 `platform == Java && lowyExactSupported(versionId)` → 直接
  `runLowyExactSearch(config, cancelRequested, onProgress)`（C 内核自己开线程；不走下面的 work plan / worker 线程）。其余配置（近似档 / Bedrock）走以下路径。
- 近似档 / Bedrock `runSearch`：`validateSearchConfig` → `VersionInfo` 校验 → `effectiveSearchBounds` → `makeWorkPlan`（区域 min/max、`segmentsPerRow =
  ceil(cols/1024)`、`totalRegions`）→ `resolvedThreadCount`（0=全部逻辑核心，最多 `totalRegions` 或 threads）→ worker 线程动态领取
  **(行, 段)** task（`kRegionsPerTask=1024`）；每 worker `makeWorldGen(...)` 一个 adapter（失败 → `workerFailed` / abort）。
- 每区域：结构位置 → 有效范围外跳过（processed）→ 群系门 →（Java）`estimateFrameY(..., threshold)` ≤ 阈值才收 hit；（Bedrock）收集 hut；
  `processed` +1；行内 / 任务边界检查取消。
- 进度：近似 / Bedrock 路径 `condition_variable::wait_for(100 ms)` 协调循环 + 最后 worker notify；精确档按 Z 带回调（初始 / 每带 / 最终，
  最多 256 带；不重叠）；`snapshotProgress`；回调异常 → failed / abort；线程创建异常安全；`processed` / `hits` 原子；`elapsed` wall-clock；
  `completed` 仅无错、未取消、processed≥total。
- 取消：`cancelRequested` 原子；每区域前 / 任务边界；保留已找到（Java hits）；Bedrock 取消丢弃覆盖方案；`SearchJob` 取消 / 重启 / 析构
  join 语义与 v0.2 相同。
- 结果确定性：Java 全序 `(Y,x,z)`（精确档精确 Y / 近似档估算 Y）；Bedrock huts 按 `(x,z)`、覆盖方案由输入集合 + 模型唯一确定
  （96 模式亦然；启发式遍历顺序固定）；线程数与调度不改变结果（1/4/12 线程一致：精确档 / 近似档 / Bedrock）；`elapsed` 不参与。
- `SearchJob`（`src/app/search_job.*`）未变：`start(config)` / `requestCancel` / `progress` / `takeOutcome` / `wait` / 析构取消。
  `QmlBridge` 80 ms 轮询，不注册跨线程回调。
- 错误：`InvalidConfiguration`（校验 / version 平台失败）、`InternalError`（worker / 初始化 / 回调异常）；`SearchError::InitializationFailed`
  仍为预留（不产生）。

## 10. Qt / QML 表现层

### 10.1 启动（`src/main.cpp`）

`QGuiApplication`（org `PillerBean`、app `WitchFinder`、version `0.3.1`）→ `QQuickStyle::Basic` → `I18n::initialize()` →
`WITCHFINDER_RESET_SETTINGS`（可选清 QSettings）→ 构造 `QmlBridge` → 读环境钩子（主题 / 语言 / 平台 / 模式 / 版本 / 中心 / 半径 / D / 种子）→
`QQmlApplicationEngine` → **`localeChanged → QQmlEngine::retranslate`** → `backend` context + 启动属性（initialPage / Activity / ActivityTab /
Overlay / Width / Height）→ `loadFromModule("WitchFinder","Main")` → 图标 → 可选 `AUTOSTART` / `LOCALE_AFTER` / `CHECK_UPDATES` / `SHOT` →
`aboutToQuit → shutdown()` → `app.exec()` → **AMD 退出规避**（若 `GetModuleHandleW(L"amdihk64.dll")` 非空 → `fflush` + `TerminateProcess(rc)`；
非根因修复，见 ADR 0004 / README 限制）。

**23 个 QA / 截图环境变量**（均非用户功能；`WITCHFINDER_*`）：旧 17 个沿用（`DARK`、`LOCALE`、`PLATFORM`、`MODE`、`SEED`、`PAGE`、`ACTIVITY`、
`ACTIVITY_TAB`、`OVERLAY`、`WIDTH`、`HEIGHT`、`AUTOSTART`、`CHECK_UPDATES`、`LOCALE_AFTER`、`LOCALE_AFTER_MS`、`SHOT`、`SHOT_DELAY`）
+ 新增 **`RESET_SETTINGS`、`VERSION`、`CENTER_X`、`CENTER_Z`、`RADIUS`、`SIM_DISTANCE`**（共 23）。`VERSION` 接受 label 或范围首段
（如 `26.4`、`26.60`、`1.21.5`），按 `normalizedVersionLabel` 匹配当前平台。

### 10.2 `QmlBridge`

- **输入 / 范围**：`seed`、`platform`、`versionId`、`versionOptions`、`versionLabel`（`version` alias）、`mode`、`threshold`、`centerX/Z`、`radius`、
  `radiusMax`、`radiusClipped`、`scopeSummary`、`searchMinX/MaxX/MinZ/MaxZ`、`searchWidth/Height`、`searchCenterX/Z`、`regionMinX/MaxX/MinZ/MaxZ`、
  `regionCount`、`blockExtent`、`gridColumns`、`bedrockSimDistance`、`bedrockSpawnHint`、`isBedrock`、`supportsLowY`、`threadCount`、`hardwareThreads`；
  **v0.3.1**：`javaExact`（Java 精确档）、`javaPrecisionHint`（精确档细节 / 暂无引擎 + 支持列表）、`versionOptions[].exact`。
- **会话**：`running`、`cancelling`、`phase`（`idle`/`running`/`cancelling`/`coverage`/`completed`/`cancelled`/`failed`）、`canStart`、
  `startBlockReason`（`running`/`invalidVersion`/`emptySeed`/`invalidSeed`/`invalidCenter`/`centerOutOfRange`/`invalidRadius`/`radiusTooLarge`/
  `emptyScope`/`farmMode`）、`errorKind`（`invalidSeed`/`internal`/`translation`）、`progress`、`processed`、`total`、`liveHits`、`elapsedSeconds`、
  `resultCount`、`hits`（Java）、`coverage`（Bedrock）、`searchRunning`。
- **活动 / 外观 / 更新 / GPU**：`progressLog`、`feedbackLog`/`logText`（空）、`terminalBuffer`；`dark`、`locale`、`locales`；`updateState` 等；
  `gpuEnabled`（仅预览）、`gpuAvailable`/`searchUsesGpu`/`gpuProbing` 恒 false、资源读数。
- **方法**：`start`、`cancel`、`clearResults`、`clearError`、`setLocale`、`toggleTheme`、`resetPreferences`、`copyText`、`openUrl`、
  `checkForUpdates`、`openReleasesPage`、`runCommand`、`completeCommand`、`biomeGrid`、`shutdown`。
- `start()`：`startBlockReason` 非空 → 种子错误时设 `errorKind=invalidSeed`，其余只返回（不启动）；`buildConfig`（解析 / 校验 / 版本平台）；
  `resetSession()`；`lastSearchedSeed`；置 running；写开始日志（Java 近似档：版本 / 中心 / 半径 / 估算 Y ≤ 阈值；精确档追加「精确档 LowYSwampHut · 精确 Y ≤」；
  Bedrock 含版本 / 中心 / 半径 / 球壳 / D，0.14–0.16 加近似提示）；96 hint 经 `bedrockSpawnHint`；`resolveBedrockSpawnModel` 用于 coverage / hint。
  `job_.start(config)`；失败 → failed / internal；80 ms 轮询。
- `pollJob`：见 §8.4 / §9；`setSeed`（总是 `resetSession` + 校验错误）、`setPlatform`（保存旧半径、读新平台半径、切默认版本、Bedrock 强制 mode 0）、
  `setVersionId` / `setCenterX/Z` / `setRadius` / `setBedrockSimDistance`（运行中忽略，变更 reset + persist）；`setMode`（Bedrock 强制 0）。
- **`biomeGrid(x0,z0,x1,z1,cols,rows)`**：校验 cols/rows 1..256、范围 clamp 到 ±29,999,984、seed / version 合法性；调 `sampleBiomeGrid`；
  返回 `{ok, colors:[ARGB int], cols, rows, x0..z1, legend:[{id,name,color,cells}], legendAll:[…全量…], sampleY:63, key, error}`；
  v0.3.2 起 `legendAll` 供地图按可见瓦片聚合 top8（`legend` 仍为单 grid 前 8）；`key` 仍用于单 grid 缓存，但 MapPanel 改用世界对齐瓦片键。
- **`coverageToVariant`**：默认 map（idle 也带球壳参数；96 模型经 `resolveBedrockSpawnModel`）；有效 / totalHuts>0 时填 `valid`、`count`、`centerX/Z`、`totalHuts`、`inner/outerRadius`、
  `chunkLimit`、`simDistance`、`legacySpawn`；`huts` 仅 `valid` 时填 `{x,z,dist}`；`huts` 顺序为 `(x,z)` 升序（界面显示 `dist`）。
- **`resetPreferences()` 实际行为**：运行中直接返回（无操作）；否则浅色 + GPU 预览关 + 平台 Java + 默认版本 + 模式 0 + 中心 0/0 + 半径 262,144 +
  D=4 + `resetSession()`（清结果）+ persist + 系统语言；**与设置页「不影响当前搜索结果」文案不符（已知）**。
- **QSettings 键**：`ui/theme`、`ui/language`、`preview/gpuEnabled`、`search/platform`、`search/centerX`、`search/centerZ`、
  `search/radiusJava`、`search/radiusBedrock`、`search/bedrockSimDistance`、`ui/versionJava`、`ui/versionBedrock`。`loadScope()` 启动时修复损坏 /
  越界值并回退默认；`persistScope()` 每次输入变更写入。

### 10.3 页面 / 组件（v0.3.1 现状）

- **SearchPage**（2595 行）：`versionChoices` 由 `versionOptions` 生成（近似后缀）；`activeHits` 仅 Java `mode=0`；`covHuts` / `covValid` /
  `totalHuts` / `rowCount` 支持 Bedrock；`tpOfRow`（Bedrock `/tp x ~ z`）/ `tpAfk`；`copyRow` / `copyAfkCenter`；选中同步 / 地图聚焦
  （`focusHits` / `focusCoverage`）；`rangeIssueText` / `centerInvalid` / `radiusInvalid`；`actionHint` / `runningLabel` / `resultsHint` /
  `countPillText` / `mapEmptyHint` / `emptyTitle/Sub` / `selectionSummary` / `coverageShellLine` / `spawnHintText` 等 v0.3 文案。
  - 搜索设置卡：平台分段 → 版本下拉（`AppComboBox`）→ **精度提示框**（v0.3.1：`javaExact` / `javaPrecisionHint`；exact 品牌底、approx 琥珀底）→ 种子 →
    Java 模式分段 / Bedrock「球壳覆盖」+ 规则 + **「模拟距离 D」/「= N」行 + D 滑块**（4–12，步进 1；4..12 刻度按 `simTickX()` 对齐柄心；hint `bedrockSpawnHint`）→ 更多选项。
  - 搜索范围卡：中心 X/Z、半径 R、单位「格」、上限提示 / 恢复默认；有效范围摘要（中心 / 半径 / 区域数、方块范围、大小 / 区域数、区域范围）；
  越界裁剪提示；范围错误 / 无效提示；定义说明；超上限半径显示半径超上限错误、范围无效、开始禁用（smoke-41 实拍无并存告警；
  空种子空态先显示裁剪提示）。
  - 结果卡：Java 表（排名 / 坐标 X·Y·Z / 距中心 / 验证 / 农场 / `/tp`；v0.3.1 精确档表头「小屋精确坐标 (X / 精确 Y / Z)」、徽标「精确」、
    近似档「估算 / 估算 Y」）；Bedrock 覆盖卡（覆盖 N 座 / 范围内共扫到 N 座沼泽小屋 /
    建议 AFK 中心 + 复制 `/tp` / 球壳行）与 Bedrock 表（排名 / 覆盖小屋坐标 X·Z / 距 AFK / `/tp`）；选中详情条（Java 估算/群系/验证规划中/农场未接入；
    Bedrock 已选 #N · X · Z · 距 AFK 中心 N 格 · 球壳 a–b 格）；「验证候选」仅 Java；空态 / 取消 / 失败 / 无覆盖 / 基岩版待覆盖说明。
- **MapPanel（v0.3.2 局部视图 / 瓦片 LRU 重写）**：`viewScale`（默认 1.0；固定 `minViewScale=0.5`、`maxViewScale=8.0`）；`viewCenterX/Z`；
  `plotX=0, plotY=4, plotW=width, plotH=height−8`；`aspect`；`curSpanZ=plotH/viewScale`、`curSpanX=curSpanZ*aspect`；`pxPerBlock=viewScale`；
  `atMinScale/atMaxScale` → 按钮变暗 + 无操作（**无 `atFit` / `fitScale` / `fitSpanZ` / `focusRect`**）。
  `resetView()`（顶栏「居中」）：`viewScale=1.0`；Java 选中（否则首个）命中；Bedrock 有方案时 AFK；否则搜索中心；`focusHits()` 同上 @1.0；
  `focusCoverage()` → `viewScale=clamp(plotH/max(2×outer×1.7, 420), 0.5, 8)`、居中 AFK。`zoomBy`（×1.25 滚轮 / ×1.45 按钮；纯绝对限）、
  `panByPixels`（始终可用）、`clampView`（±29,999,984）、`handleResize`（只 clamp + 重采样，不改 viewScale / center）。
  **瓦片**：`tileCells=48`；`cellBlocksFor(scale)`（`cell*scale ≥ 3.5`：0.5→8、1→4、2→2、4/8→1）；按 world tile 对齐取 48×48 采样格；`tileCache` / `tileLru`（**>64 淘汰**）/
  `tileFailed`；`biomeCacheCount` / `biomeFetches` / `biomeCacheHits`；`scheduleBiome` 120 ms 去抖、旧图保留；`legendAll` 聚合到 `biomeLegend` 前 8；
  seed / platform / version 变更 `resetBiome`（清空）。**框内文字全部删除**（无种子条 / 刻度 / 读数 / 信息条 / pill / `AFK` / `#N`；空态仅图标；`javaExact` 的信息胶囊移除，Y 标注见结果表）；
  保留顶栏（SearchPage：标题 / 版本 / 色点 / 「居中」）、图标按钮（聚焦 / `+` / `−`，Tooltip）、图例（框外下方，高度 ≥320）。
- **Main.qml / ActivityDock / HardwareActivityPanel / SettingsPage / overlays**：主题、侧栏、顶栏、终端、更新、GPU、资源采样沿用；
  `SettingsPage` 的搜索 / 模型说明按平台 / 版本 / 范围实时值，并展示 v0.3.1 开放状态（含「Java 精确档（部分版本） · 可用」、结果说明精确 / 近似 / 几何）；
  `AboutOverlay` v0.3.2 文案（多版本 / 精确档 / Bedrock / 地图 / 许可）；`HelpOverlay` 四步 + 「当前版本（v0.3.2）提供什么」+「Java 精度档（v0.3.2）」；`LowYConditionOverlay`
  按平台 / 精确档显示 Java 条件（精确 4 节 / 近似保留）或 Bedrock 规则（96 更新）；`MoreOptionsOverlay` 平台 / 版本 / 范围已开放、精度模式动态、其余规划中；
  `ValidateCandidateOverlay` 仍 Java 低 Y 规划；`UpdateOverlay` / `GpuOverlay` 基本沿用；`SeedsPage` 已于 v0.5.13 移除。
- **状态机**：`phase` 增加 `coverage`（Bedrock 扫描完成 → 求解覆盖）；`runningLabel` 在 coverage 显示「正在计算最佳覆盖方案…」；
  `actionHint` 完成态：Java「搜索完成 · 命中 N 条 · 用时 mm:ss」；Bedrock「搜索完成 · 覆盖 N 座小屋 · 用时 mm:ss」/「搜索完成 · 未找到可覆盖方案 · 用时 mm:ss」；
  取消：Java「已停止 · 保留 N 条结果」；Bedrock「已停止 · 未生成覆盖方案」；Bedrock 无覆盖：`totalHuts<=0` →「范围内没有找到沼泽小屋。」；
  `totalHuts>0` 但无方案 →「没有找到可覆盖的沼泽小屋。」并提示「范围内共扫到 N 座…」。`phase="completed"` + `valid=false` 不会显示 AFK 中心。

### 10.4 终端 / 更新 / GPU / AMD

- 终端 9 命令不变；`status` 按平台输出（Java「阶段：… · 平台 Java 26.4 · 结果 N 条 · 用时 s」；Bedrock「… 平台 Bedrock 26.60–26.71 ·
  覆盖 N 座 / 小屋 M 座 · 用时 s」；运行中 Bedrock 显示「已找到小屋 N 座」）；`start` 的错误分支新增中心 / 半径 / 版本无效原因；
  `seed` 运行中仍只读（已知提示小瑕疵）；`clear` 清结果 + 终端；`theme` / `language` 不变。
- 更新检查（`QNetworkAccessManager`、GitHub Releases only、只有用户点击、404→noRelease、无自动下载 / 后台轮询）不变；无显式超时（限制）。
- GPU 预览 / 资源采样不变（搜索仍 CPU）；`gpuEnabled` 与 `biomeGrid` / 覆盖 / 地图无关。
- AMD 退出规避（`GetModuleHandleW(L"amdihk64.dll")` → `fflush` + `TerminateProcess(rc)`）保留；非根因修复；不写 100% 稳定。
- 关闭 / 析构：`Main.qml onClosing → backend.shutdown()`、`aboutToQuit → shutdown`、`QmlBridge` / `SearchJob` 析构取消并 join；
  Bedrock 覆盖阶段取消也会被轮询（`findBestBedrockCoverage` 的 cancel）。

## 11. 外部 i18n 与源文案管线

- 源文案 **633 条**（v0.3.2；中文源为 key；QML `qsTranslate("WitchFinder","…")` + `qml_bridge.cpp` `I18n::t("…")` 去重后；以 `i18n/*.ts` 与
  `scripts/i18n_extract.py` 为准；QML / C++ 分解不硬编码）。v0.2 468；v0.3.0 597；v0.3.1 **642**（精确档 / 96 / 地图修复 / MapPanel `精确 Y`）；
  v0.3.2 删除旧框内文字 / 提示等 key、新增 `居中` + 居中 Tooltip 2 key → **633**（以 Lead extract / QA §54 为准）。
- 管线：`scripts/i18n_extract.py` 扫描 QML + bridge → `scripts/i18n/translations.json`（中文源 → en / zh_TW）→ `--inventory` 列缺失 →
  `--build` 校验 en / zh_TW 完整 + `%1..%n` 占位符一致 → `i18n/{zh_CN,zh_TW,en}.ts`（zh_CN = 源，zh_TW / en 全量）→ CMake
  `Qt6::lrelease` → `build/i18n/*.qm` → 复制 exe 旁 `i18n/`（不嵌入 exe）。
- 运行期：`I18n` 外部加载（exe 目录 + 向上 5 层 `i18n/` + cwd `i18n/`；系统语言映射 / 回退 en）；`QmlBridge::setLocale` →
  `QTranslator` + `localeChanged` → `main.cpp` 的 `QQmlEngine::retranslate()` 整窗重译；失败保留当前语言并提示，QML 回滚；`ui/language` 保存。
- `biome_palette` 的群系英文名（canonical）与颜色不是 UI 文案，不走翻译；`version_registry` 的版本 label 是数字 / 范围，不翻译；UI 动态拼接保留。
- QA：v0.3.1 基线（§39–§53）`test_i18n.ps1` 642 条 × 3、**25/25**（重打包后）；v0.3.2（§54）i18n 重提取 / 翻译 / 探针重跑（633 条；打包后 25/25）
  （probe / benchmark / 52 场景不重跑；core 2479 由 Lead 在 0.3.2 复跑一次）；`test_i18n.ps1` 检查 literal 覆盖、key 集合、zh_CN==源、占位符 / `.arg()`、en 无 CJK、lrelease、外部 `.qm`、exe 不内嵌。

## 12. 可复现性、构建与打包（摘要）

- **版本状态**：所有版本表事实以 2026-12-17 官方 manifest / Wiki 为准；时间敏感，发布后复核。**默认 / 版本切换 / 范围**由 QSettings 持久化，
  初始状态取决于本机保存值；QA 用 `WITCHFINDER_RESET_SETTINGS=1` 恢复工厂默认。
- **范围 / 结果确定性**：Java 全序 `(Y,x,z)`；Bedrock huts `(x,z)` + 确定性覆盖求解（簇 / 候选遍历顺序固定；96 模型同样确定；输入顺序无关）；
  `elapsed` 不参与；早退与精确一致；线程数不影响结果（1/4/12 一致；精确档 / 近似档均测）。
- **工具链 / 浮点**：Windows 11 x64、VS 18 2026（cl 19.51.36257）、CMake 4.3.1、Qt 6.11.2 msvc2022_64；`/fp:precise`（port 非 MSVC
  `-ffp-contract=off`）；Bedrock 上游 `/fp:precise`；LowYSwampHut `/fp:precise` + `/source-charset:utf-8`（非 MSVC `-ffp-contract=off`）；
  换编译器 / FP / 驱动不保证逐位一致；QML 渲染 / GPU 驱动可能影响观感、不影响搜索数据。
- **环境差异**：QSettings、系统语言、地图渲染 / 字体 / DPI、系统 GPU/RAM 采样、AMD 驱动、GitHub Release 状态；QA 环境 Ryzen 5 5600 / 12 线程。
- **未实现**：搜索快照 JSON、结构化日志、结果哈希、失败案例库、任务队列 / 批量；无导出 / 历史；无 CLI。
- **打包**：`scripts/package.ps1` → `dist\WitchFinder\` + `dist\WitchFinder-v0.3.2-win64.zip`；内容含 exe、**`WitchFinderBedrock.dll`**、`WitchFinder\`、
  `i18n\*.qm`、Qt QML / 插件 / Qt6*.dll、VC runtime、licenses（含 `lowyswamphut-MIT.txt`）、README/LICENSE/CHANGELOG/THIRD_PARTY_NOTICES/docs/USAGE.md、
  `docs\images\`（13 张）；LowYSwampHut 已静态链入 exe，不分发源码 / 单独 DLL。
  **zip 的具体大小 / SHA-256 以 QA §54（v0.3.2）与发布附件为准**（README / CHANGELOG 不硬编码）；独立解压验证 / 文档一致性以 QA §54 为准；v0.3.1 历史见 §39–§53。
- **CI**：`scripts/github-actions-ci.yml.example` 未启用；若启用会构建 core + tests + LowYSwampHut 静态库 + Bedrock DLL + 2 个 CTest，无 GUI。当前以本地构建 / QA 为准；
  PowerShell 5.1 验证；PS7 未实测。

## 13. 性能与 QA 状态

- **v0.3.2 变化（仅地图）**：固定 0.5–8 px/block（默认 1.0）局部视图、`居中`、`focusHits` @1.0、`focusCoverage` 约 128 格球壳入镜；世界对齐 48 格瓦片 +
  64-tile LRU（约 14.7 万采样格，`legendAll` 聚合）；120 ms 去抖 / 旧图保留；框内全部文字删除（空态仅图标；图例 / 顶栏保留）；`biomeGrid.legendAll`；
  i18n 633 条；版本 0.3.2；QA §54：UI 静态 **95**、定向 env 预检 **8 场景 59 checks**、i18n 25/25、zip；**core 2479 PASS（Lead 复跑）**；**未重跑** probe / benchmark / 全量 52 场景（v0.3.1 数字是基线）。
- v0.3.1 的核心变化（基线）：Java 精确档（LowYSwampHut 2.0.3；4 组自动；11/11；median 0.155 s）；Bedrock 96 格精确建模（3 组 D≥6；cell 208；128M 预算）；
  地图矩形 / fit 感知 0.5–8 px/block 缩放 / 48–128 网格 / D 行刻度；v0.3 既有：近似档早退、任务分段（1024 regions/task）、覆盖求解、
  Bedrock DLL 独立加载。
- **v0.3.1 QA / benchmark 基线（60 checks；QA §39–§53）**：
  - Java 精确档默认 1,050,625 区域 12T：best **0.144 s** / median **0.155 s**；精确 no-hit best 0.111 / median 0.122 s；近似档 26.4 best **1.455 s** / median **1.574 s**
    （约 **10×**）；近似 no-hit best 1.480 / median 1.530 s；160,000 区域 1/4/12T = **1.484 / 0.447 / 0.241 s**；33-hit patch 0.033 / 0.011 / 0.012 s；
    tiny 0.001–0.002 s；1/4/12 线程一致；26.4 fallback Y −55；精确 11/11、默认 Y −54。
  - Bedrock D4 默认 **0.773 s**、D8 0.794 s、r=30,000 D8 0.016 s（默认值不变）；96：1.18 / r=30,000 / D8 = **149 huts / 覆盖 1 / AFK (−17129,12087) / 0.013 s**；
    D5 对照 AFK (−4848,−29888)（不施加 96）；现代 1.21.60 D8 = 99 huts / AFK (−4896,−29888)（不变）。
  - core **2479 checks**；probe **134 checks**（96：615 + 120 对拍 0 mismatch；单调性 120 / 0 / 9）；CTest 2/2；UI 静态 **73 checks**；
    UI env smoke **52 场景 / 368 checks 全 PASS**；i18n 642 条、**25/25**；benchmark 60 checks；dist 见 QA §39–§53。96 对默认 26.60 / D=4 无影响；受影响三组 D≥6 覆盖可能下降。
- **v0.3.0 QA §30（45 checks；同机有并行构建 / 截图，未绑核，仅本机参考；历史）**：
  - Java 26.4 默认 1,050,625 区域 12T：**1.418 / 1.503 / 1.499 s**（best 1.418、median **1.499 s**；v0.2 4.834 s → 约 **3.2×**），
    no-hit 1.401–1.553 s（median 1.550）；160,000 区域 1/4/12T = 1.412 / 0.414 / 0.222 s；1,600 区域 33-hit patch 0.034 / 0.011 / 0.010 s；
    tiny 0.001–0.002 s；
  - Bedrock D=4 默认（seed 12345、`1.21.60–26.13`）**0.657 s**（≈1.60 M 区域/s）、8,110 huts、覆盖 1、AFK (−262144,142678)；D=8 0.686 s（≈1.53 M 区域/s）、覆盖 2、
    AFK (−79984,−12000)；D=8 r=30,000（13,924 区域）0.015 s、99 huts、覆盖 1、AFK (−4896,−29888)。
- **v0.3.0 QA 结果（§23–§38；历史）**：core **1743 checks**、CTest **2/2**（core 1.52 s + coverage probe 2.87 s / 72 checks，总 4.40 s）；Java 26.4 11 点 8/10/11；24 版本组；
  默认 1,050,625 区域；Bedrock 向量 / 覆盖 / tie / 取消；早退 0 mismatch；i18n 597 条（`test_i18n.ps1` **25/25 checks 全 PASS**，dist `.qm` 已同步）；静态 **51 checks**；
  UI env smoke **42 场景 / 298 checks 全 PASS**（stderr 空、截图两两不同；最终 build）；QA 独立解压最终 zip → 12 场景 / 87 checks 全 PASS（zip 大小 / SHA-256 见 QA §34 与发布附件）；
  **QA 结论：建议发布 v0.3.0**（覆盖范围内无应用逻辑级阻断缺陷）。
- **v0.3.1 残余风险 / 未覆盖**：默认 26.4 仍近似（无 oracle；#11 −9）；26.3 沿用 btree262 近似；精确档仅 4 组 + 普通世界、非官方游戏内实测；
  Bedrock 大簇启发式 / legacy 近似 / 混合组 1.20–1.20.41 子集 96 未建模 / D=5 冲突 / 组内近似 / y=63 地图 vs y≈316 门 / +8 锚点 / 忽略 Y；
  恢复默认设置文案滞后；取消 totalHuts；更新检查无超时 / 仅 404；终端 seed 提示；exe 无 VERSIONINFO；AMD 退出期规避（非根治）；
  CUA 不可用 → 无真实输入级回归（UI 代理手写交互脚本 / env 钩子 / 静态）；PS7 / 4K / 干净 VM / 代码签名未测；版本时间敏感。
  详见 QA §39–§53、README 限制与 verification §8。

## 14. 演进方向

- **Java 精确化**：26.4 / 1.21.4 / 1.21–1.21.3 精确引擎（等上游或自研）；26.3 独立树；1.18.2 / 1.19.2 carver；官方 oracle / 真实生成；其它世界类型。
- **Bedrock 准确性**：BDS oracle（结构 / gate / 实际生成 / 覆盖 / AFK）；混合组 1.20–1.20.41 子集 96 / 拆组；1.16 era 细分；D=5 实测；大簇最优性 / 更优求解；
  Y / 洞穴 / 地表名额 / 农场效率。
- **接入占位**：批量种子与导入导出、农场评分 / 覆盖率 / AFK 安全点、真实生成验证、日志 / 反馈、范围预设 / 线程 / 最大结果数。
- **工程**：覆盖求解优化（96 域 / cell 208 / 128M）、OpenCL / GPU 评估（准确性里程碑后）、真实鼠标键盘自动化回归、i18n 母语审校、恢复默认文案 /
  取消 totalHuts / 更新超时 / 终端 seed / VERSIONINFO 小项清理、CI 启用（workflow scope）、26.4.1 / 27.0 / 新 Bedrock enum 跟踪、
  GitHub 语言统计核对（预期 C++ 为主）。
- ADR：[0001](adr/0001-cubiomes-algorithm-port.md)、[0002](adr/0002-msvc-qt6-build.md)、[0003](adr/0003-external-i18n-and-ui-isolation.md)、
  [0004](adr/0004-qml-purple-ui-and-placeholders.md)（v0.1/v0.2，v0.3 延续 / 修订）、[0005](adr/0005-multi-version-range-and-biome-map.md)、
  [0006](adr/0006-bedrock-coverage-and-dll-isolation.md)、[0007](adr/0007-cpp-primary-and-port-language.md)、
  [0008](adr/0008-v031-exact-tier-and-pre12050-limit.md)（v0.3.1：精确档 + 96 模型）、
  [0009](adr/0009-v032-local-map-tiles-cache.md)（v0.3.2：局部视图 / 世界对齐瓦片 + LRU / 框内无文字）。
