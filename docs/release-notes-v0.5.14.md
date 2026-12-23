# WitchFinder v0.5.14 — 修复全部已知 bug（v0.5.13 审计 25 项 + W-01）

发布日期：2026-12-23
上一版：v0.5.13

本版是 bugfix 版：**修复 v0.5.13 只读审计的全部 25 项发现（CORE-01~06、APP-01~19）以及 workflow 实测的 W-01**，
并为它们补齐 core / static / headless bridge / offscreen smoke 回归。完整逐项修复状态与证据：
[bug-audit-v0.5.14-fixes.md](bug-audit-v0.5.14-fixes.md)；原始审计见 [bug-audit-v0.5.13.md](bug-audit-v0.5.13.md)。

**结果集不变**：CPU default/r1M/r10M（hits 1/1/12）与 GPU default/r10M/full −10/−40（1/12/68/11）的 `--dump`
行与 v0.5.13 基线逐行一致；11 refs / 5 oracle HPos / target hash 不变。唯一有意计数变化：CORE-06 修复 GPU
`nextInt` 的有符号溢出 UB 后，全图 raw `swamp` `183,945,393→183,945,392`（−1，预筛中间计数；下游
entrance/psl/base/gate/hits 全不变）。

## 1. CORE 修复（CORE-01~06）

- **CORE-01 [P1] zoom 5×5→6×6 越界/高度图**：`java263_zoom.c` 角点表扩为 `[6][6][2]`、循环 `<6`、修正
  `[4cx−1,4cx+4]` 注释/索引。81×81：旧 32,175 次越界 / 12,297 cells / 3,306 chunks 错 → 新与独立 6×6
  参考 **diff=0**；高度与审计 fixed **6561/6561 相同**；旧→新仅 4 chunks / 5 列 ±1：
  903,−163 (15,5) 62→63；941,−152 (0,3) 62→63；961,−194 (14,7/8) 62→63；961,−201 (7,0) 63→62；
  target oracle 高度不变，hits 不变。
- **CORE-02 [P2] outpost 频率坐标**：调用点改 `pillagerOutpostFrequency(seed, cx*16, cz*16)`；
  5/5 对照候选 `flags 0x0→0x40`、`hposRisk 0→1`（锚点 4931,−3291 gate1/hpos63/flags0x40）；hits 不变。
- **CORE-03 [P2] GPU 预检失败可真正重试**：`ensureDevice/ensureRuntime` 失败不再永久缓存；清理半初始化的
  kernels/programs/queue/context/seed/tree/device；下次完整重试；成功仍缓存。新 QA-only
  `WF_GPU_FAIL_RUNTIME_ONCE=1` 一次性注入 runtime 失败：`WF_GPU_DISABLE=1` 失败 → 清故障 → runtime 失败 →
  再 probe **available=1** → 缓存成功 → GPU 搜索 `usedGpu=1 hits=1`。
- **CORE-04 [P2] Java 进行中 hits 实时**：原子 `liveHits` 贯穿 CPU 单线程/并行/GPU host 收尾；可选
  `std::atomic<int>* liveHits=nullptr` 保持源码兼容；progress 读原子而非尚未赋值的 `result`。
  r=1024 中段 `hits 0→1`；default 中段 hits=1；并行 33 hits 渐进 `9→31→33`；maxResults=10 时 progress
  仍为总数 33；GPU 在收尾后上报真实 hits（不伪造 gate 前的未知数）。
- **CORE-05 [P3] 陈旧注释**：thread-safety/TLS、32768=48MiB / 4 launches、probeY=maxY+8 等更新。
- **CORE-06 [P3] `nextInt` 溢出 UB**：CPU `rng.c` 与 GPU `next_int` 改为无溢出等价判定
  `(uint)u-(uint)v <= INT_MAX-(bound-1)`（Java 回绕语义）。7 个高 u +4 边界 +14 正常向量；CPU 无变化；
  GPU 旧 UB 曾把高 u 折成“首抽必过”→ 修正后 raw swamp −1、108 grid cells/104 candidates 变化（r10M 11、
  default 0），hits/counts 下游不变。

## 2. APP 修复（APP-01~19）

- **APP-01 [P2]** `gpuChanged` 改为集中快照比较 `gpuNotifyKey()/refreshGpuChanged()`，覆盖
  setPlatform/setJavaSearchMode/setMode/resetSession/start/probe 起止/setGpuEnabled/shutdown；GpuOverlay /
  HardwareActivityPanel 的 gpuNext/previewGpu 额外依赖 platform/javaSearchMode。bridge `gpu-signals` 26 checks：
  7 种切换每步恰好 +1 emit，active/selectable 正确。
- **APP-02 [P2]** 真实 DEBUG 事件：`debugLog()/logSettingChange()` 早退 helper（仅 Detailed 构串）；GPU 提交/
  设备/架构/耗时、设置 13 类、搜索调度/区域/半径、25/50/75 里程碑、收尾、群系瓦片、更新、关闭 detach
  等 30+ 调用；Brief 隐藏、信息+ 隐藏、全部包含；真实日志出现 164 条 DEBUG。
- **APP-03 / APP-19** 构造最前应用 `WITCHFINDER_LOCALE/LOG/LOG_MODE`，saved locale（env > saved > system）
  在 initLogging/启动日志/首探针前加载；main 只在未采纳时重试，不重复日志/切换。saved=en 时首条日志为
  英文启动行 + `GPU detection started`；`WITCHFINDER_LOG=1` 能捕获启动/探针行。
- **APP-04** 所有裸中文 LogBus 包 `I18n::t` 并补三语；static 哨兵 0 个裸中文 LogBus。
- **APP-05/06/07** Help/LowY 性能句更新为 v0.5.12 实测（best 0.082 / median 0.107 s 12T；1T 0.336–0.358 s；
  机器相关）+ 当前机制；删除 0.65/3.4 s/final_get；Help 改「快捷半径已可用；自定义范围预设档位未实装」；
  Y 说明改为「精确 Y∈[Y下限,Y上限]，默认 [−64,−40]，可改，允许 −64..320」；版本号改用动态
  `Qt.application.version`。
- **APP-08** 更新检查：缺 tag_name / 网络错误（本地化原因 + 原始 detail）/ HTTP n 全部 i18n。
- **APP-09** `biomeLabel()` 覆盖 palette 全部 **102 canonical + unknown**，保留英文 canonical id（图例聚合/
  排序/tile cache 不变），随 locale 重译；中英截图与运行时切换验证。
- **APP-10** 进度 follow=`contentY<=1`；日志 follow=`atYEnd || contentY+height>=contentHeight-1`；只监听
  contentY，`Qt.callLater` 二次检查；tab 切换/展开按 follow 滚动。**真实滚轮注入未做**（headless 限制）。
- **APP-11** `terminalWelcomeActive_` + `refreshTerminalWelcome()`；运行时切语言欢迎语重译；已有输入后保留
  旧欢迎；`clear` 后不复活；`WITCHFINDER_LOCALE` 下也正确。
- **APP-12** `validRadiusForPlatform()`：切平台读入半径校验（空/abc/超上限/负数→回退 262144 并 persist；
  合法 Java 半径/center 保留）。
- **APP-13** `rangeIssueText()` 去除 gpuProbing 红错（保留 gpuUnavailable/gpuUnsupportedY）；`startButtonText()`
  探测中显示「正在检测 GPU，请稍候。」；冷缓存截图验证。
- **APP-14** `feedbackLogLines_` 与 entries 同步 2000 条封顶（O(1) 前缀/失败重建）；复制全部只含当前列表。
- **APP-15** 运行中 `seed` 返回「搜索进行中，暂时不能修改种子。」且不改值；空闲恢复；终端 blocked start
  对齐 errorKind/反馈级别。
- **APP-16** 共享 `GpuProbeGate`（mutex + bridge 指针 + abandoned + running）；worker 不捕获 `this`，queued
  invoke 带 generation；`shutdown()` abandon + ≤120ms 有界等待 → 仍跑则 detach；析构 60ms 同样；已完成仍
  join。冷缓存 probe 8338ms 时关窗探针 647ms/进程墙钟 781ms；真实 GUI 冷启动关窗 2813ms；不调 shutdown
  直接析构 68–72ms，detach 3s 后无崩溃。
- **APP-17** `package.ps1` 严格校验：当前 release notes/README/LICENSE/NOTICES/CHANGELOG/USAGE/images/
  licenses/ts/qm/QML/exe/DLL/qmldir 缺失即失败；`-SkipBuild` 校验 exe 内嵌 kAppVersion、exe/DLL/qm 新鲜度
  （stale 硬失败）；Seeds 图/QML/引用/zip 条目防线；全部校验后才动 dist。隔离 fixture **27/27 PASS**。
- **APP-18** 测试盲区：core +180；static **144→181**；正式 headless `tests/bridge_probe`（11 场景/125 checks；
  独立 CMake，不弹窗；备份恢复 QSettings/env/OpenCL cache）；smoke +2 场景；selfcheck standard/release
  自动跑 bridge probe。
- **W-01** `benchmarks/benchmark.ps1` 期望值：默认/缩放/tiny −55→−54；consistency **恢复 `--max-results 0`**
  以重新验证完整 **33 hits**（不是降到 10）；`-FullScaling` 3 处 −55 一并修；`-Quick` **60/60**、full
  repeat3 **60/60**、`-Quick -FullScaling` **63/63**；`-WithBenchmark` 恢复可用。

## 3. 验证（v0.5.14，全部无弹窗）

| 项 | 结果 |
|---|---|
| core / probes | **2797 checks PASS**（2617+180，ctest 3/3）；Java probe PASS；coverage probe 134 PASS |
| benchmark | `-Quick` **60/60**；full repeat3 **60/60**；`-Quick -FullScaling` **63/63** |
| i18n | **25 checks / 726 条**（+132 net：7 改写文案 +29 debug/错误/终端 +103 群系标签；三语补齐） |
| UI static | **181/181 PASS**（旧 144 全保留 +37 修复哨兵） |
| headless bridge probe | **11 场景 / 125 checks PASS**（gpu-signals26、env-log-detailed18、env-log-brief14、saved-locale-log13、welcome13、radius-switch15、feedback-cap10、seed-running8、probe-time1、probe-close4、probe-destroy3）；QSettings/OpenCL cache 运行前后逐字节恢复 |
| UI smoke | 新 `smoke-73-settings-legacy-page2`（PAGE=2+cat1+en）、`smoke-74-activity-log-detailed`（真实 DEBUG）；**全量 72 场景/508 checks 通过 offscreen（无窗口）**（1280×860 软件渲染截图两两不同、stderr 空；详见下） |
| selfcheck | `quick` **PASS 210 checks / ~5.2 s**；`standard -SkipBuild -NoSmoke` **PASS 3267 checks / 1m07s**（含 bridge 125、core2797、coverage134、java）；`release` 见下；`-WithBenchmark` 已可用 |
| package | APP-17 fixture 27/27；zip/SHA/文档/逐文件哈希/解压校验通过（38 checks） |
| 结果 | hits 全对拍一致；GPU full −10 raw swamp 183,945,392（−1，CORE-06 修复）；CPU 不变 |

> 全量 smoke 用 `QT_QPA_PLATFORM=offscreen` + `QT_QUICK_BACKEND=software` 运行，**不弹出任何窗口**；
> 软件渲染截图与有窗口渲染在像素上可能不同（尺寸/布局/内容检查有效），发布前安静窗口仍建议偶尔做一次
> 真实窗口目视抽查。结果见 `_scratch/offscreen-v0514-full/`（或本次运行目录）。

## 4. 已知边界/取舍（均不阻塞发布）

- **CORE-01**：修正 4 chunks/5 列高度；不在既有 675-chunk oracle 覆盖内；±4096 chunks 的 65,565 candidates
  与所有 tested hits 未见变化；CPU full-map（13min）未重跑。极低概率 hit 变化不能完全排除，但缺陷必须修。
- **CORE-06**：GPU raw swamp −1 属正确行为变化；下游结果不变。
- **APP-10**：无真实滚轮注入测试；逻辑/编译/静态/offscreen 验证。
- **APP-16**：OpenCL 编译不可取消；关窗放弃等待并 detach 后台线程，进程退出会终止仍在编译的 worker
  （不保证驱动立即回收）；被丢弃 probe 不写 gpuEnabled，下次重探；同步阻塞 ≤130ms。
- **APP-08**：无真实断网/HTTP 错误注入；代码/翻译/static 验证。
- `tests/bridge_probe` 的 GPU 场景需本机 OpenCL GPU；无 GPU 用 `selfcheck -SkipBridgeProbe`。
- 新增 QA 开关：`WF_GPU_FAIL_RUNTIME_ONCE=1`（一次性 runtime 失败注入，仅测试）。
- `package.ps1 -SkipBuild` 现在硬失败于 stale 构建，请先 rebuild；`selfcheck` 会自动 build。
- 完整逐项证据：`_scratch/fix-v0514/{core.md,app.md,pack.md,qa.md}`（scratch）；`docs/bug-audit-v0.5.14-fixes.md`。
