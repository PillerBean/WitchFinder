# WitchFinder v0.5.13 — core / 搜索 / GPU 只读审计

> **v0.5.14 更新**：本报告 CORE-01~06 已全部修复；逐项状态/测试见 [bug-audit-v0.5.14-fixes.md](bug-audit-v0.5.14-fixes.md)。以下为 v0.5.13 审计快照（当时未修）。

审计对象：`src/core/**`（Java 搜索、CPU fast/exhaustive、GPU OpenCL、密度/群系/群系地图、Bedrock 覆盖），以及 `src/ui/qml_bridge.cpp` 中与搜索/GPU/取消/反馈/日志总线相关的边界。
基线：`a139e42`（v0.5.12）；审计时工作树另有 lead 的 v0.5.13 种子列表页清理（未涉及本文列出的 core 文件/行号）。
约束：**只读审计，未修任何 bug、未改 src/tests/docs/版本号、未做 git 操作**。所有复现物只写在 `_scratch/bug-audit-v0513/`；用于验证的修复版对象/二进制也只是该目录里的 scratch 副本。

## 结论速览

| ID | 严重度 | 置信度 | 位置 | 一句话 |
|---|---|---|---|---|
| CORE-01 | **P1** | 高（缺陷/高度图差异）；中（最终 hits 可见频率） | `src/core/worldgen/java263/java263_zoom.c:128,132-133,169` | BiomeManager fuzzy zoom 的角点表只有 5×5，实际需要 6×6：栈越界读 + y=62 swamp mask 错误；实测 4/6561 chunks 高度图 ±1 变化，fast 与 exhaustive 共用该高度图 |
| CORE-02 | **P2** | 高 | `src/core/worldgen/java263/java263_predictor.cpp:77-80,150-151` | 前哨站频率校验把 chunk 坐标当 block 坐标传入 helper（helper 再 `>>4`），保守风险标志 `kRiskOtherBeardCoarse` 漏报；实测 gate-pass 候选由 risk 0 变 0x40 |
| CORE-03 | **P2** | 高 | `src/core/gpu/java263_opencl.cpp:320,324,435,439`（`probe()` 907-919） | GPU 预检失败后 `deviceTried/tried` 永不重置：之后所有“重试 GPU 检测”/恢复默认/关开开关都直接返回旧错误，必须重启进程 |
| CORE-04 | **P2** | 高 | `src/core/search/java263_search.cpp:693,708,755,771-775`；`src/ui/qml_bridge.cpp:1286`；`src/ui/qml/pages/SearchPage.qml:436` | Java 搜索进行中 `SearchProgress.hits` 恒为 0（`progressAdapter` 读的是尚未赋值的局部 `result`）；`liveHits_`/进度日志/状态徽标全程显示 0，只在 completed 回调才跳到真实命中数 |
| CORE-05 | P3 | 高 | `src/core/worldgen/java263/java263_predictor.h:150-157`；`src/core/gpu/java263_opencl.cpp:68-73` | 文档/注释陈旧：仍称 native 搜索 “not thread-safe/file-scope state”；kBaseheightBatch 注释仍写 16384=24MiB / 7 chunks（现为 32768/48MiB → 约 4 chunks） |
| CORE-06 | P3（待复核/低置信） | 中 | `src/core/worldgen/java263/rng.c:219-224`；`src/core/gpu/java263_opencl_kernel.hpp:203-211` | `nextInt(24)` 拒绝采样式 `u - v + (bound - 1)` 存在有符号 int 溢出 UB（Java 依赖回绕）；全图理论约 51 次触发，未观察到实机错配，未列为已证实功能 bug |

> 最严重的两条：**CORE-01（越界 + 高度图错误）**、**CORE-02（风险标志漏报，已有当前/修复版对照）**。CORE-03/04 是已确定、可复现的运行时/反馈错误，CORE-01 的最终命中差异频率仍待更大范围评估。

---

## CORE-01 [P1][高] `java263_zoom_swamp_mask` 的 5×5 角点表越界读并算错 y=62 群系 mask

### 位置（当前真实行号）

- `src/core/worldgen/java263/java263_zoom.c:122-171`
  - `:125` 注释本身写错：“Block x in [16cx,16cx+15] -> parent quart x in [4cx-1,4cx+3]”
  - `:128` `int qb[5][5][2];`
  - `:132-133` `for (iz = 0; iz < 5; iz++) for (ix = 0; ix < 5; ix++)`
  - `:169` `id = qb[bx - qx0][bz - qz0][by - 15];`
- 消费方：`src/core/worldgen/java263/height263.c:101-104` → `surface263.c:20-40`（`surface263_material_swamp` 用该 mask 决定 y=62 是否铺水）。

### 触发条件 / 根因

对 block x ∈ [16cx, 16cx+15]：`ax = x - 2`，`px = floorDiv4(ax)` 可取 `4cx-1 .. 4cx+3`，而 zoom 的八个角点是 `px` 与 `px+1`，所以 quart x 实际范围是 **`4cx-1 .. 4cx+4`（6 个值）**，z 同理；`qb` 只有 5×5。

当块的最近角点选中 `px+1`（`4cx+4`）或 `pz+1`（`4cz+4`）时，`bx-qx0` / `bz-qz0` 等于 5，`qb[5][...]` 或 `qb[...][5]` 越界；最坏 `qb[5][5]` 读出数组末端之外约 10 个 int。读到的栈上垃圾若碰巧为 6 会被当成 swamp；更常见的是得到非 swamp，使真正 swamp 的边界格被误判为 non-swamp。

**可复现扫描（参考种子 `-143551518615525778` / u64 `18303192555094025838`，26.3）**：
`_scratch/bug-audit-v0513/zoom_audit.exe` 对比当前函数与“仅把 `qb` 改为 `[6][6]`、循环改为 `<6`”的副本 `java263_zoom_fixed.c`：

```
TOTAL chunks=6561 cells=1679616 oobCornerCells=32175 chunksWithOob=6053 diffCells=12297 chunksWithDiff=3306 trueSwampCells=1026962 chunksWithSwamp=4311
```

- 扫描范围：中心 `(938,-174)`，±40 chunks（81×81）。
- 32,175 个格点选到越界角点（占 1,679,616 cells 的 1.9%）；6,053/6,561 chunks 至少有一次越界选择。
- 3,306/6,561 chunks（50.4%）的 256-cell swamp mask 与 6×6 版本不同，共 12,297 cells。
- 例：`chunk 908,-214: oobCornerCells=7 diff=7 (trueSwamp=256) ... gotSwamp=249`。

**高度图确实随之改变**：把 scratch 的 `java263_zoom_fixed.obj` 作为 `java263_zoom.obj` 的替代链接（其余对象完全来自当前库），对同一 81×81 chunks 跑 `java263_eval_chunk(..., use_carver=1)`（`heights_scan_omp_*.exe`，6561 chunks 全跑）：

```
current=6561 fixed=6561 diffs=8 (Compare-Object 行数；即 4 个 chunk 的 FNV 不同)
```

具体列差（`h_dump_current/fixed`，x,z,current→fixed）：

| chunk | 列 (x,z) | current | fixed |
|---|---|---:|---:|
| 903,-163 | (15,5) | 62 | **63** |
| 941,-152 | (0,3) | 62 | **63** |
| 961,-194 | (14,7),(14,8) | 62 | **63** |
| 961,-201 | (7,0) | 63 | **62** |

（当前版既会少水也会多水；例如 `(7,0)` 的差异来自相邻 chunk 边界 mask 差异经 3×3 流体传播影响。）

### 影响

- **未定义行为**：每 chunks 都可能越界读取 `int qb[5][5][2]` 之外的栈内存，读取值影响结果（不是确定可预测的）。
- y=62 water source / surface 材质错误；进而 3×3 流体传播使高度图出现 ±1 差异。`height263` 同时服务 **fast 与 exhaustive**（`predictSwampHutTree` 的 HPos 均值），因此不是“GPU fast 档已知 lossy”可接受的差异；`certifiedOnly` 也使用同一高度。
- 实际命中差异：本次在 ±4096 chunks 的 65,565 个 placement candidate、以及 11 个公开参考点上，`eval_current` vs `eval_fixed` 的 gate/HPos **未观察到不同**；因此“会让用户看到的命中改变”的频率待更大范围确认。但高度图已经确定错误，且 HPos 只在少数候选上采样，全图 13.4M 候选下存在命中/排序变化的现实可能。

### 修复方向（未实施）

1. `int qb[6][6][2]`，两个循环改为 `< 6`；`qx0/qz0` 仍是 `4cx-1/4cz-1`，索引 `bx-qx0`、`bz-qz0` 合法范围 0..5。
2. 加断言/测试：对选定 chunk 比较 `java263_zoom_swamp_mask` 与 6×6 参考实现（至少覆盖边缘 `lx=15`/`lz=15` 且实际 swamp 的 chunk），并增加参考种子高度 hash 回归。
3. 修正 `java263_zoom.c:125` 的错误注释。

### 是否已知/文档提及

未在任何 docs、README、CHANGELOG、测试中发现提及；README 的 675/675 chunk 高度 oracle 是 target/pair3/pair2 区域，未覆盖本次 4 个差异 chunk，因此不与既有 oracle 矛盾。不是已接受的 lossy 设计。

### 复现命令（scratch 内）

```powershell
# 1) OOB 与 mask 差异（±40 chunks）
.\_scratch\bug-audit-v0513\zoom_audit.exe 18303192555094025838 938 -174 40

# 2) 高度图 FNV 对照（并行版；fixed 链接的是 scratch 的 6x6 副本）
.\_scratch\bug-audit-v0513\heights_scan_omp_current.exe 18303192555094025838 938 -174 40 > ...
.\_scratch\bug-audit-v0513\heights_scan_omp_fixed.exe   18303192555094025838 938 -174 40 > ...

# 3) 单 chunk 列级 diff
.\_scratch\bug-audit-v0513\h_dump_current.exe 18303192555094025838 903 -163
.\_scratch\bug-audit-v0513\h_dump_fixed.exe   18303192555094025838 903 -163
```

产物：`zoom_scan_938_-174.txt`、`heights_omp_current_r40.txt`、`heights_omp_fixed_r40.txt`、`hcur_*`/`hfix_*`、`zoom_audit.cpp`、`java263_zoom_fixed.c`、`heights_scan_omp.cpp`。

---

## CORE-02 [P2][高] 前哨站频率校验把 chunk 当 block 传参，保守的 outpost 风险标志漏报

### 位置（当前真实行号）

- `src/core/worldgen/java263/java263_predictor.cpp:77-86`：`pillagerOutpostFrequency(seed, source_x, source_z)` 注释与实现明确期望 **block 坐标**：`const int cx = source_x >> 4, cz = source_z >> 4;`
- `:148-151`：调用点传的是循环变量 `cx, cz`（chunk 坐标，和 `isRandomSpreadChunk` 同一变量）：
  `if (isRandomSpreadChunk(seed, cx, cz, 32, 8, 165745296) && pillagerOutpostFrequency(seed, cx, cz))`
- 结果进入 `kRiskOtherBeardCoarse`（`:155`）；`HutPrediction::hposRisk()` 在 `java263_predictor.h:78-82`。

### 触发条件 / 根因

outpost 的 placement 是 `spacing=32, separation=8, salt=165745296`；placement 命中后还须 `legacy_type_1` 频率（`nextInt(5)==0`）。调用方传 chunk 坐标，helper 又 `>>4`，等价于用 `floor(chunk/16)` 做频率随机，得到完全不同的结果：

- 既有 **false negative**：真实 outpost 频率通过却漏标 `kRiskOtherBeardCoarse`；
- 也有 false positive（粗粒度 over-approx 本身允许，但 false negative 违反“conservative”契约）。

### 复现证据

`outpost_freq_repro.py`（JavaRandom 先验证：Python 实现的 `isRandomSpread` 与产品 `swampHutPlacementCandidateChunk` 的 65,565 个候选 **65,565/65,565** 一致）：

```
JavaRandom validation: candidate chunks matched = 65565/65565
candidate (4931,-3291): isPlacement=True
outpost chunk (4931,-3293): isPlacement=True freq(block coords, intended)=True freq(chunk coords, current call site)=False
200x200 chunk area: actual outposts=11, missed by current call=7, extra flagged=5
```

**当前 vs 修复版直接对照**：`java263_predictor_fixed.cpp` 仅把 `:151` 改为 `pillagerOutpostFrequency(seed, cx * 16, cz * 16)`，其余代码相同（scratch 副本；链接后覆盖库中的 predictor 对象）。`risk_probe_current/fixed.exe` 在参考种子 26.3 上：

| candidate (chunk) | gate | HPos | current early_flags / hposRisk | fixed early_flags / hposRisk |
|---|---:|---:|---|---|
| 4931,-3291 | 1 | 63 | 0x0 / 0 | **0x40 / 1** |
| -1151,-1326 | 1 | 63 | 0x0 / 0 | **0x40 / 1** |
| 2822,-312 | 1 | 63 | 0x0 / 0 | **0x40 / 1** |
| -1041,-27 | 1 | 63 | 0x0 / 0 | **0x40 / 1** |
| 2422,398 | 1 | 65 | 0x0 / 0 | **0x40 / 1** |

例：`4931,-3291` 是 placement candidate 且 gate=1，真实 outpost 位于 `4931,-3293`（相差 2 chunks，频次为 true）；当前 `predictSwampHutVersion` 给出 `risk=0x0, hposRisk=0`，修复后为 `0x40, hposRisk=1`。

### 影响

- `kRiskOtherBeardCoarse` / `hposRisk` 漏报：`SearchHit.earlyRiskFlags` 与 `SearchHit.hposRisk` 错误为 0；`certifiedOnly` 会把本应被排除的候选当成 certified；未来 UI 若按 `hposRisk` 标“精确/有风险”会显示错误。
- **当前主 UI 未渲染这两个字段**（`qml_bridge.cpp:1373-1374` 只写入 QVariantMap，QML 无引用），且 `runJava263ExactSearch` 生产路径固定 `certifiedOnly=false`（`java263_search.cpp:758`）。因此当前线上用户可见影响有限，故标 P2 而非 P1；但 core 契约“conservative over-approximate”已被破坏。

### 修复方向（未实施）

- 调用点传 block 坐标：`pillagerOutpostFrequency(seed, cx * 16, cz * 16)`；或让 helper 明确接收 chunk 坐标并删除内部 `>>4`，但须统一命名/注释/测试。
- 增加 outpost 频率回归：至少覆盖真实 outpost 且在 ±6 内的 gate-pass candidate（可用 `4931,-3291` 这类对照）。
- 若只想修当前可见行为，也建议同时确认 `hposRisk` 是否应在 QML 展示，避免“风险字段无人消费”的隐性契约。

### 是否已知

未见于 docs/README/tests；README `:100` 明确写 `pillager_outposts ±6 chunks` 是 coarse risk 来源之一，所以该漏报与文档承诺直接冲突。

### 复现命令

```powershell
python _scratch\bug-audit-v0513\outpost_freq_repro.py
.\_scratch\bug-audit-v0513\risk_probe_current.exe 18303192555094025838 4931 -3291 -1151 -1326 2822 -312 -1041 -27 2422 398
.\_scratch\bug-audit-v0513\risk_probe_fixed.exe   18303192555094025838 4931 -3291 -1151 -1326 2822 -312 -1041 -27 2422 398
```

产物：`outpost_freq_repro.py/.txt`、`java263_predictor_fixed.cpp`、`risk_probe.cpp`、`risk_probe_current.txt`、`risk_probe_fixed.txt`。

---

## CORE-03 [P2][高] GPU 预检失败被进程级缓存：“重试 GPU 检测”不会真正重试

### 位置（当前真实行号）

- `src/core/gpu/java263_opencl.cpp:185-187`：`Runtime::deviceTried`、`deviceReady`、`tried`、`ready`
- `:318-329` `ensureDevice()`：`if (rt.deviceTried) { if (!rt.deviceReady) *err = rt.error; return rt.deviceReady; }`；`:324` 置 `deviceTried = true`；失败路径不重置。
- `:433-439` `ensureRuntime()`：`if (rt.tried) { if (!rt.ready) *err = rt.error; return rt.ready; }`；`:439` 置 `tried = true`；失败路径不重置。
- `:907-919` `probe()`：每次 UI 检测都走这两个函数。
- 触发点：`src/ui/qml_bridge.cpp:1747-1770 startGpuDetection()` → `probe()` → `:1765-1769` 排队 `finishGpuProbe`；`finishGpuProbe` `:1773-1809` 失败时 `gpuEnabled_=false`；`setGpuEnabled(true)` `:1811-1830` 再次走同一检测；USAGE `:21,:50-51,:182,:233-235` 与 release-notes v0.5.7/0.5.9 均承诺“重试 GPU 检测/开关可反复重试”。

### 触发条件与影响

**首次** `probe()` 在任何阶段失败（无可用设备、驱动尚未就绪、上下文/队列/内核构建失败、临时 OpenCL 错误等）后，`rt.deviceTried` 或 `rt.tried` 保持 true 且对应 ready=false。此后：

- 点击 GPU 开关、“重试 GPU 检测”、`resetPreferences()` 的 Java 重新检测，都会在 `ensureDevice`/`ensureRuntime` 入口直接返回旧错误，**不再尝试任何 OpenCL 调用**；
- 即使失败原因随后消失（例如驱动就绪、eGPU 接入、临时构建错误消失），本进程内也无法恢复，只能重启应用。
- 预检失败后 `finishGpuProbe` 把 `gpuEnabled_` 设为 false 并保存，因此 UI 确实显示失败/保持 CPU，但“重试”按钮是空操作（仅重复显示同一条旧错误）。

### 复现证据

`gpu_retry_probe.cpp` 用 `WF_GPU_DISABLE=1` 制造首次失败，然后在同一进程把它改回 `0` 再调用 `probe()`（验证状态缓存，不需要 GPU）：

```
probe#1 (WF_GPU_DISABLE=1): available=0 error=GPU disabled by WF_GPU_DISABLE
probe#2 (WF_GPU_DISABLE=0): available=0 error=GPU disabled by WF_GPU_DISABLE
```

`probe#2` 没有重新读取环境/重新初始化，返回的仍是第一次的 `rt.error` 和 `deviceReady=false`。真实 OpenCL 构建失败走的是同一 `tried`/`ready` 分支；`ensureRuntime` 在 `:445-505` 创建 context/queue/program/kernels 的每个失败路径都会返回 false 并保留 `tried=true`。

### 修复方向（未实施）

- 首次失败时重置 `tried`/`deviceTried`（并清理已创建的 context/queue/program/kernel），或在 `probe()`/UI 重试路径提供显式 `resetRuntime()`，让下一次检测重新走设备/构建检查；
- 若需区分“确定不可用”和“暂时失败”，把永久错误单独缓存，临时/构建类错误允许重试；
- 增加测试：首次失败后清除故障、再次 `probe()` 应重新尝试（不能只断言第二次仍失败）。

### 是否已知

未见文档/测试列为已知限制；相反，USAGE 与 release notes 明确说“可重试/可反复重试”，属于契约实现不一致。**不是**“硬 GPU 模式失败不回退 CPU”这一已接受契约；这里只影响预检失败后的再次检测。

---

## CORE-04 [P2][高] Java 搜索进行中命中数恒为 0（`liveHits`/进度日志/状态徽标误导）

### 位置（当前真实行号）

- `src/core/search/java263_search.cpp:693`：`java263::ExactSearchResult result;`（默认空）
- `:699-711` `progressAdapter`：`p.hits = static_cast<int>(result.hits.size());`（`:708`）
- `:733-737` GPU 路径 `result = searchNativeGpu(...)`；`:755-760` CPU 路径 `result = searchNativeParallel(...)` —— **都是调用完成后才把结果赋给 `result`**
- `:770-776` 遍历 `result.hits` 生成 `outcome.hits`；`:784-786` 才写最终 `outcome.progress.hits = totalHits`
- `src/core/search/search_engine.cpp` 的 `runJava263ExactSearch` 入口先 `outcome.progress.hits = 0`（`:641`）
- `src/ui/qml_bridge.cpp:1283-1286`：`const SearchProgress p = job_.progress(); liveHits_ = p.hits;`
- `src/ui/qml/pages/SearchPage.qml:436`：运行中徽标 `return (backend.running ? backend.liveHits : page.hitCount) + " 个"`；`:399`、`:243` 的进度文案也用 `liveHits`；`qml_bridge.cpp:1313/1320` 的 25/50/75% 进度日志同样用 `liveHits_`。

### 触发条件与影响

任何 Java 搜索（CPU fast / CPU exhaustive / GPU fast）只要命中数 >0：

- `searchNativeParallel` / `searchNativeGpu` 在返回前只通过 `progressAdapter` 报告 **processed**；`progressAdapter` 读取的 `result` 此时仍是调用前的空对象 → 所有 in-flight 回调 `p.hits == 0`；
- 结束后 `outcome.progress.hits = totalHits`，`SearchJob::progress()` 最后才把命中数交给 UI；
- 因此搜索运行期间 UI 的“已找到 N 条/命中 N 条”与 25/50/75% 进度日志始终显示 0，直到完成才突然变为真实总数。长搜索（CPU exhaustive、r10M、GPU full map 约 12s）期间这是持续的错误反馈。结果列表/最终计数本身正确（完成回调后会显示真实数）。
- 注意 `maxResults` 截断：最终 `outcome.progress.hits` 是截断前 `totalHits`（`:785-789` 先赋值再 resize），所以完成后的 liveHits 是总命中数，显示前 N/共 M 一致；问题只在 in-flight。

### 复现证据

`live_hits_probe.cpp` 用公开 `runSearch`（参考种子，26.4，中心 15008,-2784，r=1024，命中 1 条）记录所有 progress 事件：

```
event 1: processed=0/25 hits=0 completed=0 cancelled=0
event 2: processed=25/25 hits=0 completed=0 cancelled=0
event 3: processed=25/25 hits=1 completed=1 cancelled=0
SUMMARY events=3 midEvents=2 midWithHits=0 maxMidHits=0 outcomeHits=1 progressHits=1
```

即 **所有未完成回调 hits=0，只有 completed 回调才带 hits=1**。如将半径增大，in-flight 事件更多，问题更明显；与 `searchNativeParallel` 的合并逻辑（`java263_search.cpp:194-202` 在 join 后才合并 `parts`）一致。

### 修复方向（未实施）

- 让 worker 侧把命中数通过原子计数/线程安全进度结构上报（`searchNativeParallel`/GPU 的 `result.hits` 不能在返回前被 adapter 读到）；或在 `progressAdapter` 中显式回传已发现 hits 的共享计数，而不是读尚未赋值的 `result`。
- 增加覆盖：搜索产生 ≥1 hit 时，所有中间 `SearchProgress` 事件的 hits 单调不减，且最终等于总命中数；Bedrock 的 liveHits 已走原子 `hitCount`（`search_engine.cpp:113,184,310`），可作为对照。

### 是否已知

未见文档/测试提及；`types.h:109` 只写 `Java hits (threshold)`，UI 明确把 `liveHits` 当作运行中实时计数使用。不是已知 lossy 契约。

---

## CORE-05 [P3][高] core 注释/文档陈旧（非功能 bug，按任务要求列出）

1. **`src/core/worldgen/java263/java263_predictor.h:150-157`**
   - 原文：“It is CPU-bound: ... **Not thread-safe with itself (the C port uses file-scope state).**”
   - 现状：`src/core/worldgen/java263/wf_tls.h:1-16` 已把所有可变全局改成 TLS；`searchNativeParallel`（`java263_search.cpp:113-150`）正是从多个 worker 并发调用 `searchSwampHutExactVersion`，且 1/4/12 线程测试一致。该注释会误导 API 调用方以为不能并发调用。
   - 建议：改为“每个线程有独立 TLS 状态；可并发，但每线程首次调用会建自己的 noise/density 状态”，并核对 `searchSwampHutExact` 注释。
2. **`src/core/gpu/java263_opencl.cpp:68-73`**
   - 原文仍写：“`16384 columns = 24 MiB` … Full-map runs have ~105k PSL survivors, **batched into 7 chunks**. v0.5.12: 32768 (48 MiB) …”
   - 现状：`constexpr std::size_t kBaseheightBatch = 32768;`（`:73`）；105k survivors / 32768 → `ceil(105000/32768)=4` launches，且 16384 的旧尺寸已不是当前 batch。注释内部自相矛盾。
   - 建议：改成“32768 columns = 48 MiB；~105k PSL survivors batched into 4 chunks”，并把历史说明移到 CHANGELOG。
3. 相关但较低置信：`java263_predictor.h:110-114` 说 `swampHutFootprintCenterLowYQuick` 的 `probeY` “normally the configured Y maximum”，但 generic fast 路径实际传 `maxY + 8`（`java263_predictor.cpp:517`）；“normally” 含糊，建议明确是 `maxY + 8`。
4. 测试盲区（不是文档陈旧，但属于“文档声称被覆盖”与实际的差距）：`tests/java263_probe.cpp` 的 `--zoom-mask` 仅导出、没有 oracle 断言；`tests/test_core.cpp`/probe 没有 outpost frequency 用例，也没有 in-flight `SearchProgress.hits` 断言。因此本报告 CORE-01/02/04 均未被现有 2617 测试/144 静态检查捕获。

---

## CORE-06 [P3 / 待复核，低置信] `nextInt(24)` 拒绝采样条件的有符号溢出 UB

- `src/core/worldgen/java263/rng.c:219-224`（CPU）：`int u = ...; v = u % bound; if (u - v + (bound - 1) >= 0) break;`
- `src/core/gpu/java263_opencl_kernel.hpp:203-211`（GPU `next_int`）同样表达式。
- `bound` 在 `candidateChunk` 中固定为 24（`java263_predictor.cpp:60`；GPU `swamp_indices` 的 `next_int(&st, 24)`）。当 `u >= 2147483640`（8/2^31 的概率）时 `u - v + 23` 超过 `INT_MAX`，在 C/C++/OpenCL 是有符号溢出 UB；Java 语义依赖回绕（回绕为负 → 重抽）。
- 理论触发量：全图网格 `13.7e9` 次候选 × `8/2^31` ≈ 51 次/全图；当前构建未观察到 CPU/GPU 候选计数不一致，属于“依赖实现回绕”的潜在 UB，标为待复核、低置信，不建议在未复现前当已证实功能 bug。
- 建议方向：用无符号比较 `(uint32_t)u - (uint32_t)v <= (uint32_t)INT_MAX - (bound - 1)`，或 Java 的 `(u - v) + (bound - 1)` 在 64 位计算；GPU kernel 同步改。加一个直接覆盖 `u` 高值的单测。

---

## 已排除 / 已确认不是 bug（节省 lead 复核时间）

- **CPU erosion gate `nz263_get_xz_gate_h` + B=1.10**：数值最大化（独立验证 worst-case convex bound）得到 universal max ≈ **1.0363538**（与注释一致；B=1.10 有 >6% 余量）；`rem` 逐 octave 扣减、`1e-3` 浮点余量、lo=0.55f/hi=1.30f 与旧 `ero in [0.50,1.30] && (long)(ero*10000)>5499` 的等价性逐项检查成立；`r==2` 早接受只在 fast gate 用，后续没有对同一 `d263_climate_pos` 再用 `ero` 的路径（`d263_climate_erosion_gate` 仅 `fastSwampClimatePass` 调用）。**未发现 soundness bug**。
- **GPU perlin wrap 删除**（`java263_opencl_kernel.hpp:33-38`）：按气候/入口/洞穴各 noise 的最大 `|coord*freq|` 粗算，最大约 3.82M（offset）与 0.95M（entrance/spaghetti roughness），< halfWrap 16,777,216；在 ±30M 世界边界内不会进入 wrap 分支。未发现 bug。
- **v0.5.12 动态 band 调度**（`java263_search.cpp:91-100,113-144`）：band 划分 `[gxCount*b/bandCount, gxCount*(b+1)/bandCount)` 完整且不重叠；`done[w]` 是各 worker 已完成 band 的 `part.processed` 累加，和不会超过 totalGrid；取消时未完成 band 的 partial processed 仍计入且无重复；主线程 `min(sumDone,totalGrid)` 单调；`parts` 仅在 `active==0`/join 后读取。未发现竞态/进度 bug。
- **GPU 全局 entrance pair buffer**（`java263_opencl.cpp:973-1124`、`java263_opencl_kernel.hpp:388-442`）：in-order queue 下 `pairCount` 只初始化一次并跨 chunk 累加；`pairCap=min(totalGrid,16M)`；kernel `pos<pairCap` 写 guard；host 在最终 readback 后 `totalEnt>pairCap` 报错不截断；`psl_filter_pairs`/probe/baseheight 的 buffer 大小与计数检查一致。未发现 v0.5.12 引入的越界/截断。
- **GPU stronger low-Y probe**（`java263_density_kernel.hpp:1096-1159`）：`base<=maxY+17` ⇒ 所有 y>=probeY 的 density<=0（即使 aquifer pressure 可使 density<=0 仍 SOLID，但 `density>0 ⇒ SOLID` 的逆否方向成立）；probe 额外检查的 y 都在 >=probeY 且 <=319；`dg_col_parts`/`dg_fill_col` 累加顺序、y0+8 的 `v1` 与下一 cell `v0` 一致。未发现 soundness bug。
- **GPU fast 档 lossy、exhaustive CPU-only、no GPU fallback、GPU generic Y>0 小范围限制**：均为文档化契约，不列为 bug。
- **`WF_CPU_BANDS` / `WF_GPU_BANDS` / `WF_GPU_CHUNK` 环境变量**：仅 QA/调优覆盖，不改变默认；未发现默认路径问题。
- **Bedrock coverage / cubiomes / biome map**：本轮做了边界、步长、取消与整数范围抽查，未形成可复现 finding；`bedrock_coverage.h` 的 heuristic-not-proven-optimal 已明确声明，不算 bug。

---

## 复现物与证据文件（均在 `_scratch/bug-audit-v0513/`）

| 文件 | 用途 |
|---|---|
| `zoom_audit.cpp/.exe`、`zoom_scan_938_-174.txt` | CORE-01：5×5 vs 6×6 mask 差异、越界角点计数 |
| `java263_zoom_fixed.c/.obj` | scratch 6×6 修复副本（未应用于 repo） |
| `heights_scan_omp.cpp`、`heights_scan_omp_current/fixed.exe`、`heights_omp_current_r40.txt`、`heights_omp_fixed_r40.txt` | CORE-01：81×81 chunk 高度 FNV 对照 |
| `h_dump.cpp/.exe`、`hcur_*.txt`、`hfix_*.txt` | CORE-01：4 个差异 chunk 的列级高度 |
| `impact_scan.cpp/.exe`、`impact_scan_r15.txt` | CORE-01：哪些 mask 差异可能影响 y=62 water source |
| `outpost_freq_repro.py/.txt` | CORE-02：JavaRandom 验证 + outpost 漏报统计 |
| `java263_predictor_fixed.cpp`、`risk_probe.cpp`、`risk_probe_current/fixed.exe/.txt` | CORE-02：当前 vs 只修 outpost 调用后的 risk flags |
| `gpu_retry_probe.cpp/.exe/.txt` | CORE-03：`deviceTried/tried` 粘性失败 |
| `live_hits_probe.cpp/.exe/.txt` | CORE-04：in-flight `SearchProgress.hits` 恒 0 |
| `zoom_only.cpp`、`cand_scan.cpp`、`cand_eval.cpp` 等 | 辅助验证（候选枚举、zoom mask hash） |

未修改任何仓库源文件；编译产生的根目录 `.obj` 已清理（`git status` 仅剩 lead 自己的 v0.5.13 变更与另一个审计 agent 的 `app.md`）。

## 局限

- 未重跑完整 2617 core 测试与 GPU 实机测试；跑过 `witchfinder_java263_probe --selftest`（PASS）与上述 scratch 对照。GPU sticky 复现使用 `WF_GPU_DISABLE` 注入首次失败，不依赖具体显卡。
- CORE-01 的 6×6 参考实现只改 `qb` 维度/循环；其正确性由“块坐标范围 [4cx-1,4cx+4]”的数学推导与现有高度 oracle（target/pair 区域 0 diff）支持；尚未用官方游戏实测做全图规模 oracle。
- CORE-02 的 impact 受当前 QML 未消费 `hposRisk`/生产 `certifiedOnly=false` 限制；若 lead 决定在 v0.5.13 之外启用 `certifiedOnly` 或展示风险字段，应视为会立即暴露的 P1。
- CORE-06 仅为 UB 代码审查，未构造触发用例；标“待复核/低置信”。
