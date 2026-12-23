# v0.5.14 — v0.5.13 审计缺陷修复状态（全部已修）

- 日期：2026-12-23；基线：v0.5.13 `eaaef4f`；对象：[v0.5.13 只读审计](bug-audit-v0.5.13.md)（CORE-01~06、APP-01~19、W-01）。
- **结论：25 项审计发现 + W-01 全部修复并加回归验证**（APP-18 为测试盲区，本轮补了 core + static + headless bridge probe + smoke 场景）。
- 详细实现/证据：`_scratch/fix-v0514/{core.md, app.md, pack.md, qa.md}`（scratch，不发布）；审计原始证据仍在 `_scratch/bug-audit-v0513/`。
- 结果集：CPU default/r1M/r10M、GPU default/r10M/full −10/−40 的 hits 与 v0.5.13 基线**逐行一致**（CPU 1/1/12；GPU 1/12/68/11）；唯一有意计数变化：CORE-06 修正 GPU `nextInt` UB 后全图 raw `swamp` `183,945,393→183,945,392`（−1，预筛中间计数；下游 entrance/psl/base/gate/hits 全不变）。

## 修复一览

| ID | 修复 | 回归/证据 |
|---|---|---|
| **CORE-01** P1 | `java263_zoom.c` `qb[5][5][2]→[6][6][2]`，循环 `<6`，修正 `[4cx−1,4cx+4]` 注释/索引 | 81×81：旧 32,175 越界/12,297 cells/3,306 chunks 错 → 新 vs 独立 6×6 参考 **diff=0**；高度新库与审计 fixed **6561/6561 相同**；旧→新仅 4 chunks/5 列 ±1（903,−163 (15,5) 62→63；941,−152 (0,3) 62→63；961,194 (14,7/8) 62→63；961,−201 (7,0) 63→62）；target oracle 高度不变；hits 不变；`testCore01Zoom6x6` + `testCore01HeightRegression` + probe 锚点 |
| **CORE-02** P2 | outpost 调用点改 `pillagerOutpostFrequency(seed, cx*16, cz*16)` | 5/5 对照候选 flags `0x0→0x40`、`hposRisk 0→1`；锚点 4931,−3291 gate1/hpos63/flags0x40；target 不受影响；hits 不变；`testCore02OutpostRisk` + probe 锚点 |
| **CORE-03** P2 | `ensureDevice/ensureRuntime` 失败不再缓存：清理半初始化 kernels/programs/queue/context/seed/tree/device，下次完整重试；成功路径仍缓存；新 QA `WF_GPU_FAIL_RUNTIME_ONCE=1` 一次性 runtime 注入故障 | `WF_GPU_DISABLE=1` 失败→清故障→runtime 注入失败→再 probe **available=1**→缓存成功→GPU 搜索 `usedGpu=1 hits=1`；`testCore03GpuRetry` |
| **CORE-04** P2 | `runJava263ExactSearch` 原子 `liveHits` 贯穿 CPU 单线程/并行/GPU host 收尾；`searchSwampHutExactVersion` 可选 `std::atomic<int>* liveHits=nullptr`（源码兼容） | r=1024 中段 `hits 0→1`（midWithHits=1）；default 中段 hits=1；并行 33 hits 渐进 `9→31→33`；maxResults=10 时 progress 仍 33；GPU 收尾后带真实 hits；`testCore04LiveHits` + `live_hits_probe_v2` |
| **CORE-05** P3 | 更新 `java263_predictor.h` thread-safety/`probeY=maxY+8` 注释、`java263_opencl.cpp` batch 32768=48MiB/4 launches、`height263.h`/`gate263.h` TLS 说法 | 注释静态哨兵（static） |
| **CORE-06** P3 | CPU `rng.c` 与 GPU `next_int`：`u-v+(bound-1)` → 无溢出 `(uint)u-(uint)v <= INT_MAX-(bound-1)`（Java 回绕等价） | 7 个高 u（0x7FFFFFF8..FF，bound5/22/24/26）+4 接受边界+14 正常向量；CPU 旧/新相同；**GPU 旧 UB 折成“首抽必过”**→全图 raw swamp −1、108 高 u grid cell/104 candidate 变化（r10M 11、default 0）；hits/counts 下游不变；`testCore06NextIntOverflow` + probe 锚点 |
| **APP-01** P2 | `gpuNotifyKey()` 集中快照 + `refreshGpuChanged()`；`resetSession`（涵盖 setPlatform/setJavaSearchMode/setMode 等）与 probe 起止/start/关闭全部走它；GpuOverlay/Hardware 的 `gpuNext/previewGpu` 额外依赖 `platform/javaSearchMode` | headless bridge `gpu-signals` 26 checks：7 种切换每步恰好 +1 emit，active/selectable 正确；10 emits 总计 |
| **APP-02** P2 | 真实 DEBUG 事件：`debugLog()` / `logSettingChange()` 早退 helper（Detailed 才构串）；GPU 提交/设备/架构/耗时、设置 13 类、搜索调度/区域/半径、25/50/75 里程碑、收尾、群系瓦片、更新检查、关闭 detach 等 30+ 调用 | bridge `env-log-detailed` 有 DEBUG、`env-log-brief` 无；`信息+` 隐藏 DEBUG、`全部` 包含；真实 app 日志 164 条 DEBUG；static 3 条 |
| **APP-03 / APP-19** P3 | 构造最前应用 env（valid > saved > system）再 `initLogging`/启动日志/首探针；`WITCHFINDER_LOCALE/LOG/LOG_MODE` 不再晚于 bridge 构造，main 只在未采纳时重试（不重复日志/切换）；沿用旧持久化语义 | `saved-locale-log` 13：首条精确英文启动行、文件含启动行+`GPU detection started`；`env-log-detailed`18 / `env-log-brief`14；真实 19:20 日志首行英文 |
| **APP-04** P3 | 所有裸中文 `LogBus` 消息包 `I18n::t` 并补三语；`start: buildConfig failed` 用已有本地化内部错误 | static 哨兵 0 个裸中文 LogBus；i18n 726 条；英文日志中英混排消除 |
| **APP-05** P3 | Help/LowY 性能句改 v0.5.12 实测（best 0.082 / median 0.107 s 12T；1T 0.336–0.358 s；机器相关）+ 当前机制（erosion gate、角缓存、动态 band、TLS）；删除 0.65/3.4 s/final_get | static 2 条（旧串禁止 + 新机制）；英文/繁中翻译 |
| **APP-06** P3 | Help：Java 快捷半径已可用；自定义范围预设档位未实装 | static 1 条 + i18n |
| **APP-07** P3 | Help：精确 Y ∈ [Y下限,Y上限]，默认 [−64,−40]，两栏可改，允许 −64..320 | static 1 条 |
| **APP-08** P3 | 更新检查：缺 tag_name / 网络错误（本地化通用原因 + 原始 errorString detail）/ HTTP n 全部 `I18n::t` | static 1 条 + 翻译 |
| **APP-09** P3 | `SearchPage.biomeLabel()` 覆盖 palette 全部 **102 canonical + unknown**；`name` 仍英文 canonical（图例聚合/排序/tile cache key 不动）；随 locale 重译 | 截图中文图例「海洋 深海 森林…」/英文/运行时切换；static 动态解析 102 case 全有 |
| **APP-10** P3 | 进度 follow=`contentY<=1`；日志 follow=`atYEnd || contentY+height>=contentHeight-1`；只监听 contentY；`Qt.callLater` 二次检查；tab 切换/展开按 follow 滚动；反馈逻辑未动 | static 1；QML 编译/offscreen；**真实滚轮注入未做**（QA 手测步骤已在报告） |
| **APP-11** P3 | `terminalWelcomeActive_` + `refreshTerminalWelcome()`（ctor/setLocale 成功/reset 语言成功）；任意非空命令后停用（clear 后不复活）；QML 只在 transcript 仍初始时替换 | bridge `welcome` 13 checks；offscreen en→zh 截图欢迎语变中文、已有输入保留旧欢迎 |
| **APP-12** P3 | `validRadiusForPlatform()`；setPlatform 读入另一平台半径时校验（空/abc/30000000/负数→回退 262144 并 persist；合法 Java 100000/5000000 与 center 保留） | bridge `radius-switch` 15 checks；static 1 |
| **APP-13** P3 | `rangeIssueText()` 去掉 gpuProbing；保留 gpuUnavailable/gpuUnsupportedY 红错；`startButtonText()` probing 显示「正在检测 GPU，请稍候。」 | 冷缓存 offscreen 截图：无红错、按钮/hint 正确；static 1 |
| **APP-14** P3 | `kFeedbackMaxEntries=2000`；`feedbackLogLines_` 与 entries 同步裁旧（O(1) 前缀；失败重建）；复制全部仅当前列表 | bridge `feedback-cap` 10：2105 条→entries2000/copy-all2000/warn2000/首#105/末#2104；混语言与 clear 一致；static 2 |
| **APP-15** P3 | 运行中 `seed` 返回「搜索进行中，暂时不能修改种子。」且不改值；空闲恢复；终端 blocked start 对齐 errorKind/反馈级别 | bridge `seed-running` 8；static 1 |
| **APP-16** P3 | 共享 `GpuProbeGate`（mutex+bridge 指针+abandoned+running）；worker 不捕获 `this`，queued invoke 带 generation；`shutdown()` abandon+≤120ms 有界等待→仍跑则 detach；析构 60ms 同样；已完成仍 join | 冷缓存 probe 8338ms；关窗探针 construct516+shutdown130+dtor0=647ms、进程墙钟781ms；真实 GUI 冷启动关窗 2813ms；不调 shutdown 直接析构 68–72ms、detach 3s 后无崩溃；bridge `probe-close`4/`probe-destroy`3 |
| **APP-17** P3 | `package.ps1`：当前 release notes + README/LICENSE/NOTICES/CHANGELOG/USAGE/images/licenses/ts/qm/QML/exe/DLL/qmldir 必需缺失即失败；`-SkipBuild` 校验 exe 内嵌 `kAppVersion`、exe/DLL/qm 新鲜度（stale 硬失败）；Seeds 图/QML/引用/zip 条目防线；先全部校验再动 dist | 隔离 fixture **27/27 PASS**（缺 release notes/文档/seeds/版本不符/stale 等反例；正例含 0.5.99 全流程）；真实 v0.5.14 打包通过 |
| **APP-18** P3 | 测试盲区：core +180 断言；static 144→**181**（+37 修复哨兵）；正式 headless **tests/bridge_probe**（11 场景/125 checks，独立 CMake，无窗口，备份恢复 QSettings/env/OpenCL cache）；smoke +2 场景（PAGE=2 legacy、detailed 日志）；selfcheck standard/release 自动跑 bridge probe | bridge 125/125（两 build）；static 181；selfcheck quick 210、standard 3267；offscreen smoke 见 §验证 |
| **W-01** P3 | `benchmarks/benchmark.ps1`：默认/缩放/tiny 期望 `−55→−54`；consistency **恢复 `--max-results 0`** → 重新验证完整 **33 hits**（不是降到10）；`-FullScaling` 另 3 处 −55 一并修 | `-Quick` **60/60 PASS**；完整 Repeat=3 60/60；`-Quick -FullScaling` 63/63；`-WithBenchmark` 恢复可用 |

## 新测试/验证数字（v0.5.14）

| 项 | 结果 |
|---|---|
| core | **2797 checks PASS**（2617+180，ctest 3/3）；probe selftest PASS；coverage probe 134 PASS |
| benchmark | `-Quick` **60/60**；full repeat3 **60/60**；`-Quick -FullScaling` **63/63** |
| i18n | **25 checks / 726 条**（三语；新增 132 net：7 改写 + 29 debug/错误/终端 + 103 群系） |
| UI static | **181/181 PASS**（旧144全保留 +37 修复哨兵） |
| headless bridge probe | **11 场景 / 125 checks PASS**（gpu-signals26、env-log-detailed18、env-log-brief14、saved-locale-log13、welcome13、radius-switch15、feedback-cap10、seed-running8、probe-time1、probe-close4、probe-destroy3） |
| smoke | 新 `smoke-73-settings-legacy-page2`（PAGE=2+cat1+en）、`smoke-74-activity-log-detailed`（真实 DEBUG）；定向 6 场景 offscreen 45 checks PASS；**全量 offscreen 72 场景**见下（无弹窗） |
| selfcheck | `quick` **PASS 210 checks / ~5.2 s**；`standard -SkipBuild -NoSmoke` **PASS 3267 checks / 1m07s**（含 bridge 125、core2797、coverage134、java）；新增 `-SkipBridgeProbe`/`-SkipProbe`；release 文档门禁动态版本；`-WithBenchmark` 可用 |
| package fixture | **27/27 PASS**（APP-17）；zip 校验见 release notes |

### 结果变化与已知边界

- **hits 不变**：CPU default/r1M/r10M（1/1/12）、GPU default/r10M/full −10（68）/−40（11）全部与 v0.5.13 及 `_scratch/v0512-clean/` 逐行一致；11 refs、5 oracle HPos、target hash 不变。
- **CORE-01**：4 chunks 高度 ±1 已修正；它们不在既有 675-chunk oracle 覆盖；本轮在 ±4096 chunks 的 65,565 candidates 未见 hit/HPos 变化；CPU full-map 13min 未跑（r10M 已跑），极低概率的 hit 变化无法完全排除，但缺陷修复优先。
- **CORE-06**：GPU 全图 raw swamp −1（预筛中间计数），下游 counts/hits 同；这是修正此前 UB 后的正确行为。
- **APP-10**：没有真实滚轮注入测试（headless 限制）；逻辑/编译/静态 + 建议手测步骤在 `qa.md`。
- **APP-16**：OpenCL 编译不可取消，关闭时放弃等待并 detach 后台线程（进程退出会终止仍在编译的 worker，不保证驱动立刻回收；不写 gpuEnabled，下次重探）；同步阻塞 ≤130ms。
- **APP-08**：未做真实断网/HTTP 错误注入；代码/翻译/static 验证。
- bridge probe 的 gpu-signals/probe-* 需要本机 OpenCL GPU；无 GPU 环境用 `-SkipBridgeProbe`。
- 新增 QA 开关：`WF_GPU_FAIL_RUNTIME_ONCE=1`（一次性 runtime 失败注入，仅 CORE-03 测试）；`WF_GPU_FAIL_ONCE` 等旧调试钩子不变。
- 打包脚本现在要求 release notes 存在、exe 版本一致且不旧于源码；`-SkipBuild` 打包前请确保已 rebuild。
