# OpenCL GPU 加速可行性 / 原型结果（Java native fast 档）

日期：2026-12-21。目标硬件：AMD Radeon RX 6750 GRE 10GB（gfx1031，18 compute units，
2.19 GHz，OpenCL 2.0 AMD-APP 3652.0，cl_khr_fp64，10.7 GB global，64 KB local，max WG 256）。
CPU：Ryzen 5 5600（6C/12T）。目标：GPU 参与 Java 搜索，尽量把**全图**耗时压到 1 分钟内。

## 1. 已完成的原型（scratch，尚未接入应用）

- `_scratch/ocl_proto/ocl_api.h`：OpenCL.dll 动态加载（不需要 OpenCL import lib / SDK）。
- `_scratch/ocl_proto/erosion_kernel.cl`：
  - 候选生成（JavaRandom LCG / `nextInt(24)`，完全复刻 candidateChunk）
  - erosion 单字段 climate（offset Noise ×2 + erosion 4 层 NormalNoise，全部用从 CPU
    `nz263_export_layers()` 导出的预计算 Perlin 表；double 坐标/floor，float 梯度）
  - `climate_gate`：erosion → 仅在 [0.50,1.30] 时计算完整 6 字段 climate
  - 内核通过 atomic counter / 可选 erosion/climate 输出缓冲回传
- 新增 CPU 导出接口 `nz263_export_layers()`（`noise263.c/h`）：导出任意 NormalNoise 的
  layers（perm/offset/freq/vf），为后续 GPU RTree/全 density 移植提供基础。
- `_scratch/ocl_proto/erosion_gpu.cpp` / `climate_gpu.cpp`：数值正确性与吞吐基准。

## 2. 数值正确性（GPU vs CPU，seed -143551518615525778）

| 项 | 结果 |
|---|---|
| 64×64 candidates，GPU erosion vs CPU `d263_erosion_get` | max abs diff **1.37e-6**，bad=0，cpuPass=280=gpuPass=280 |
| 64×64 climate 5 字段（temp/veg/cont/ero/ridge） | max abs diff 分别 1.25e-6 / 6.26e-7 / 1.49e-6 / 8.94e-7 / 7.90e-7 |
| erosion pass 计数 | 64×64 与更大网格 CPU/GPU 比率一致（约 6.7%） |

## 3. GPU 吞吐（RX 6750 GRE 10GB）

| 内核 | 样本 | 时间 | 吞吐 | 全图外推 |
|---|---:|---:|---:|---:|
| 只做 erosion gate（14 Perlin/candidate） | 16,777,216 cand | 0.030 s | **559 M cand/s** | **~24.6 s** |
| erosion gate → 6.74% 做完整 climate（默认选项） | 16,777,216 | 0.061 s | **277 M cand/s** | **~49.6 s** |
| 同上 + `-cl-fast-relaxed-math -cl-mad-enable` | 16,777,216 | 0.054 s | **313 M cand/s** | **~43.9 s** |

（全图 = 13,733,027,344 regions；以上为外推，未跑完整 GPU 全图。）

当前 CPU 对照：默认范围 0.648 s（12 线程）/ 3.389 s（单线程）；全图约 2.3 h。

## 4. 目标 <1 分钟的关键结论

- **仅 climate+erosion 两阶段已占 ~44–50 s 全图预算**（GPU 很忙、CPU 已不参与）。
  这已经接近 60 s，因此 RTree 群系分类、低 Y/final_get、baseheight 必须也搬到 GPU，
  或进一步削减 climate 工作量；否则 <1 分钟无法达成。
- 粗粒度层级跳过经实测不可行（fast 档也漏太多）：
  - 每 2×2 个候选取 1 个 coarse 样本（1/4 工作量）：R=1 只覆盖 **63.1%** 实际 qy14 swamp；
    R=2 覆盖 69.5%、扩展 25.5% 候选。
  - K=4/8 更差（R=1 覆盖 25%/10.8%，且 target 不在扩展集合内）。
  - 结论：qy14 swamp 在候选网格上很碎，不能用粗格 climate 采样安全跳过。
- 下一步必须优先做：

1. **GPU RTree**：导出 6 个 tree 的 nodes/params/steps/order（+264 的 distance +1），
   内核通用遍历；验证 6 tree 的 swamp id 与 CPU 完全一致。
2. **GPU 低 Y 过滤**：首选移植 `d263_final_get(center, maxY+8)` / 多 y 采样；或移植
   entrances/cheese 等 cave 代理（更轻但需重新标定阈值/召回）。没有这一步，全图仍有
   ~181M qy14 swamp 候选无法交给 CPU 做 726 µs 的 baseheight。
3. **集成**：OpenCL 动态加载、GPU 设备选择、GPU 开关真正生效、CPU 回退与进度/取消；
   分块流式（全图 13.7B 候选不能一次性产出/传输）与候选压缩（atomic/scan）。
4. **性能压榨**：fast-relaxed-math（已有 ~13%）、workgroup 调优、float 化可安全部分、
   cheap climate field early-exit（temp/veg/ridge 先行）等；目标是让完整 GPU 筛选
   ≤60 s；若最终仍 >60 s，将按实测报告，不虚报。

## 5. 当前状态

- 本轮为 GPU 设备探测、噪声导出、内核正确性与吞吐原型；**尚未接入应用运行路径**。
- 应用仍走 CPU 优化路径（0.65 s 默认范围），GPU 开关仍是预览状态。
- 后续 goal rounds：GPU RTree → GPU 低 Y → 流式集成 → 性能/验证/UI。


## 6. Round 2 进展：GPU RTree（精确遍历）与预算更新

- 新增 `biome_tree_export.{h,c}`（`biome263_export_tree`）：导出 6 个 RTree 的
  nodes/params/steps/order 以及 26.4 的 distance +1 标志；加入 `witchfinder_java263`。
- OpenCL RTree：递归在 AMD OpenCL 上不可靠（结果几乎全 0）；改为显式栈的迭代遍历
  （每帧记录 pending child / ds），精确对应 CPU `resulting_node` 的 do/while 跳层、
  child 循环和 leaf/ds 更新。depth 采样固定 0（CPU 试验 200,704 候选：depth=0 对
  actual swamp 2645 个 lost=0、gained=11；用 depth0 作为 fast 档 lossy 保守近似）。
- 128×128 样本 × 6 tree 对拍（CPU depth0 swamp 228 个）：GPU 228 个，**lost=0, gained=0**
  （全部 6 个 tree）；说明 tree 表/distancePlus/迭代遍历正确。
- 吞吐（16,777,216 candidates，side=4096）：
  - tree 263：**0.374 s → 44.9 M cand/s**，swamp 224,287（1.34%）
  - tree 264：**0.420 s → 40.0 M cand/s**，swamp 224,316（1.34%）
  - 其中 climate+erosion 约 0.06 s，其余 ~0.31–0.36 s 是 6.74% stage1 候选的 RTree 遍历；
    每次 lookup 约 274 ns，全图 RTree 约 **4.3–4.6 min**。
- 新预算：仅 erosion（25 s）+ climate（25 s）+ RTree（~260–280 s）已 ~5.4 min；低 Y/final_get
  还未开始。**<1 min 目标仍未达成**，RTree 必须再降 ~10× 或改用更快的判别路径，并且低 Y 必须上 GPU。

### 下一轮重点

1. **RTree 加速**：
   - 候选路线 A：对 14 个 swamp 叶子框做 `minDist^2` 快速判别；统计：T=0 覆盖 96.58% actual、
     FP=0；T=1e6 覆盖 99.23%、FP=2.43%；纯框无法全覆盖（会漏 0.8–3.4% actual），但可用于
     快速放行 + 仅对不确定候选跑精确 RTree。
   - 候选路线 B：把 7594 个叶子框建成 kd-tree（最近邻 + 剪枝）替代 19 叉 RTree 遍历；
     需与 CPU RTree 的 swamp 标签逐一对拍（含 tie）。
   - 候选路线 C：用小决策树/分类器近似 RTree（需全 tree/多 seed 召回验证；fast 档 lossy）。
2. **GPU 低 Y**：port final_get(maxY+8) 或多 y / cave 代理；否则全图 181M qy14 swamp 仍无法
   交给 CPU（726 µs baseheight → 数十小时）。
3. 之后再谈流式集成与 GPU 开关生效。


## 7. Round 3 进展：RTree → 9 叶决策树 + 低 Y 代理搜索

### 7.1 RTree 替换为快速决策树（GPU fast 档 lossy）

- 用 500k 全图随机候选（6 tree RTree 标注；tree 间标签差异仅 5–6/500k）训练
  `DecisionTreeClassifier`，目标为 **6 tree swamp 标签并集**，swamp 权重 200。
- 结果：仅 **9 个叶子 / 17 节点 / depth 7**；训练集上 6 tree 均 recall 100%，FP 3–6/500k。
- 独立验证集（新随机流 300k 候选）：6 tree **FN=0**，FP=2–7/300k（~0.001–0.002%），
  recall = 100%（4013–4018/4013–4018）。
- 128×128 origin + 64×64 target 网格：GPU tree gate 与 CPU RTree swamp 数完全一致
  （228/228、68/68，lost=0 gained=0）。
- GPU `swamp_tree_gate` 吞吐：**276.12M cand/s**（16.78M / 0.061s；side=4096；与 climate-gate 相同）
  → 全图 swamp 筛选 **~49.7 s**（fast-math 可到 ~44 s）。
- 即：RTree 不再是瓶颈（原精确 RTree 40–45M/s → 5.4 min；决策树后 276M/s）。

### 7.2 低 Y GPU 代理：high-y Entrance + PSL

对默认范围全部 13,888 个 qy14 swamp 候选（CPU 计算），比较已知 11 参考点 + target：

- `d263_entrances_get`（每条 0.85 µs CPU）在 y=40,45,50,55,60 阈值取“已知 refs 最大值 + 0.005”：
  - 通过 **58 / 13,888（0.42% swamp）**；target 与 11 refs 全部通过；其中 actualLow=1（target）。
  - 扩展到 y=65..80：通过 43；仍全保留。
- 再加 `d263_psl_get >= 56`（refs minPSL=56）：
  - `entrances(y40..60) & PSL>=56` → **8 / 13,888**；
  - `entrances(y40..80) & PSL>=56` → **7 / 13,888**；target/refs 全部通过。
- 58 个 entrance 通过者再用 `final_get(-32)<=0` → 7 个；target 保留。
- PSL 可由 climate+entrance 特征的小决策树近似（256 叶训练拟合 recall 97.3% / precision 85%，
  ent5+分类树通过8 个，全部 refs/target 通过）；也可后续直接 port PSL。
- 全图预算（外推）：
  - GPU climate+swamp：**~44–50 s**；
  - GPU entrances（需 port 7 个 cave NormalNoise；CPU 成本仅 0.85 µs/点）；预计数秒；
  - entrance & PSL 通过者 ~8/1.05M → 全图 ~105k；CPU baseheight 0.726 ms/候选 ≈ 76 s 单线程，
    12 线程/5.2× 约 **15 s**（可与 GPU 流水重叠）；若 ent9+PSL 7 → ~92k → ~13 s。
  - 因此 **全图 <1 min 首次进入“可实现但需流式集成”的预算范围**（约 44 + 数 s + 15 s），
    仍需 port entrances、最终精确 HPos/exact 与端到端实测；目前尚未集成，不能宣称达标。

### 7.3 下一步

1. port `d263_entrances_get`（7 个 NormalNoise；cave_entrance / spaghetti 系列）到 OpenCL，
   与 CPU 值逐点对拍；benchmark entrances×5–9 的吞吐。
2. 低 Y 规则/PSL 分类树在 6 tree、多 seed、已知 refs 与 Oracle 范围的召回验证；必要时保留
   `final_get` 作为更精确回退。
3. 流式管线：GPU 分块输出 swamp→entrance/PSL 通过候选；CPU 线程并做 baseheight+exact；
   集成 app（GPU 开关、进度、取消、CPU fallback）。
4. 最后再做端到端全图实测（目标 <60s；若 >60s，按实测报告）。


## 8. 生产接入完成：OpenCL GPU 预筛已进入 Java 原生精准档

### 8.1 实现结构

- `src/core/gpu/java263_opencl.{h,cpp}`：动态加载 `OpenCL.dll`（不需要 import lib/SDK；
  `third_party/opencl/CL` 仅 compile-time 头文件），启动缓存 context/program/kernel，
  每次 seed 导出 climate(6 noise) + cave(7 noise) 的 NormalNoise 层并上传。
- `src/core/gpu/java263_opencl_kernel.hpp`：精简生产内核：
  1. `swamp_indices`：candidateChunk → erosion gate [0.50,1.30] → 6 字段 climate →
     9 叶/17 节点 swamp 决策树（6 tree union 训练）→ 压实 swamp 候选 index。
  2. `entrance_dense_collect`：稠密处理压实后的 swamp 候选（消除 1.34% 分支的 warp
     发散），计算 footprint 中心的 entrance(y=40,45,50,55,60)，阈值 = 11 refs 最大值+0.005，
     压实 entrance 通过者 (cx,cz)。内核使用 `-cl-fast-relaxed-math -cl-mad-enable`。
- `src/core/search/java263_search.cpp::searchNativeGpu`：
  - 全图/大范围按 16 个 gz band 运行 GPU 扫描；band i 的 CPU 后处理（PSL≥56 →
    baseheight≤maxY+16 → `predictSwampHutWithContext` 精确 start gate/HPos）与 band i+1 的
    GPU 扫描重叠（8-band/4-band 对比后选 16-band；小范围单 band）。
  - CPU 后处理每线程独立 `java263_ctx`；hits 汇总排序与 CPU 路径一致；取消在 band 与
    候选间轮询。
- 接入条件（fast 档 lossy prefilter，语义与原 CPU fast 档一致）：
  `config.gpuAccel && javaSearchMode==0 && lowYThreshold <= -40`。
  Bedrock、完全穷举档（javaSearchMode=1）、Y 上限 > -40 一律保持原 CPU 路径。
- 失败回退：无 OpenCL/platform/GPU、内核编译失败、buffer/cl 错误 → `gpuOk=false`，
  `runJava263ExactSearch` 自动调用原 `searchNativeParallel` CPU 路径（`WF_GPU_DISABLE=1`
  可在测试中强制模拟不可用）。
- `SearchConfig::gpuAccel` 新字段；`SearchOutcome::usedGpu` 报告实际后端。
- QmlBridge：`gpuAvailable/gpuProbing/searchUsesGpu/gpuDeviceName` 变为真实值；
  `search/gpuEnabled` 默认开启（fresh profile），关闭则纯 CPU；`buildConfig()` 在
  Java fast & Y≤-40 时传 `gpuAccel`；进度/完成日志提示 “OpenCL GPU 预筛 · CPU 精确收尾”
  或 “GPU 预筛不可用，已自动回退 CPU 多线程搜索”。GPU overlay / Settings / 侧栏 /
  Help 文案已更新；新增 37 条 en/zh_TW 翻译。
- GPU 目标配置：Java 26.4（versionId 6）/ 原生精准档 / Y≤-40 / 12 线程；另对全部 7 个
  Java 版本组做了默认范围 CPU vs GPU hits 对拍。

### 8.2 端到端实测（RX 6750 GRE 10GB，Ryzen 5 5600 12T，Windows）

| 场景 | CPU | GPU 首次（含内核编译） | GPU 缓存后 |
|---|---:|---:|---:|
| 默认范围 1,050,625 区域 | 0.614 s | 1.733 s | **0.060 s（约 10×）** |
| 全图 13,733,027,344 区域 | 约 2.3 h（外推） | — | **56.814 s** |

全图 56.814s 的分段（此前独立运行）：GPU screen ~55.9s（climate+swamp ~48.4s + dense
entrance ~3.3s + chunk/band 开销），CPU post ~12.6s 与 GPU 重叠，尾部约 1.6s；不重叠时为
70.4s（48.4s screen + 12.6s CPU post + 首段缓冲）。全图计数：swamp=183,643,907，
entrance=657,173，gatePasses=81，hits=11（显示 maxResults 截断为 10）。
`-cl-fast-relaxed-math` 与普通构建在全图上的 swamp/entrance/gate/hit 计数完全一致；
64×64 与 128×128 对拍 maxdiff≤2.6e-6。

### 8.3 验证清单

- core：**2529 PASS**（新增 `testGpuFastPath`：GPU vs CPU oracle/default range hits 完全
  一致、`usedGpu` 正确、高 Y/穷举档 CPU 回退；无 GPU 环境下回退分支）。
- 11/11 公开参考点（version 1，r=0）：CPU fast 与 GPU fast 均精确命中（Y 一致）。
- oracle 范围 `(15008,-2784) r=4096/-40`、`r=10239/-40`：GPU hits=1 与 CPU 一致；
  `threshold=320` 因 Y>-40 自动回退 CPU（33 hits 测试保持原语义）。
- 7 个版本组默认范围：GPU hits=1 与 CPU 一致；-54/-55 阈值 hits 一致；-30/-39/-55
  不满足 GPU 条件时均 CPU 回退且结果一致。
- UI static **102 PASS**；i18n **25 PASS**（681 消息，37 条新增中英繁）；
  UI smoke（dist 新包，initial/done-known/settings/overlay-gpu）**32 checks PASS**，
  GPU overlay 截图检查（卡片高度 740，避免内容裁切）。
- dist 已重新打包（`dist/WitchFinder` + zip）。

### 8.4 边界与后续可选优化

- 全图 <1min 达标基于当前目标机（RX 6750 GRE）实测 56.8s，余量约 3s；更慢 GPU/CPU
  可能超过 60s（仍远快于 CPU 2.3h）。首次搜索 1.7s 内核编译成本对短搜索不划算（小范围
  CPU 更快）；可后续做磁盘 kernel binary cache 或 warm-start。
- GPU 只加速 Java 原生精准档 Y≤-40 的 fast 预筛；穷举档/Bedrock/更高 Y 仍 CPU。
- GPU fast 预筛是 lossy（沿用 fast 档语义）；公开 refs/oracle 已对拍，但任意 seed 不保证
  与穷举逐个相同。
- CPU 后处理主要成本是 baseheight（约 90k 全图候选）；后续可用更紧的 GPU 代理或 GPU
  baseheight 进一步降低，但当前已满足 1 分钟目标。


## 9. 后续优化（2026-12-21 晚）：全图 56.8 s → 33.8 s，CPU 默认 0.614 s → 0.314 s

目标不变：CPU/GPU 两条路径都压耗时；所有公开 refs / oracle / full-map 计数保持。

### 9.1 GPU 内核优化

1. **swamp 决策树改为等价条件重排**（精确等价，无召回损失）：
   - 9 叶 union 树实际只使用 erosion / temperature / ridge / continentalness（vegetation、depth 从未使用）。
   - 用 2M/20M 样本实测各字段拒绝率后，把判定代数重排为
     `ero>0.54995 → temp∈[-4499,2000] → ridge∈{≤-9328, -4000..4000, ≥9354} → cont≥-1100`。
     Perlin 工作量：默认范围 51,746 个 erosion 通过者中，temp 51,746、ridge 30,432、cont 13,951；
     相比节点顺序（cont 51,746 → temp 32,064 → ridge 18,900）Perlin 评估量约 **减半**。
   - 默认范围 swamp=13,951、全图 swamp=183,643,907 与改动前逐项一致。
2. **erosion 分层早退**：erosion 4 层权重 0.717/0.358/0.090/0.045；20M 样本测得
   |perlin|max≈1.012、|层贡献|max≈1.273/0.631/0.155/0.072。采用保守 B=0.95（|层贡献|≤2|v|B，
   约7%裕量）：部分和 + 剩余上界仍在门限外→拒绝；区间已完全落在 [0.55,1.30]→提前接受（只对
   root 门限有用）。全图计数保持不变。
3. **entrance 提前退出**：稠密 entrance 内核按 y=40→45→50→55→60 顺序，任一阈值失败立即返回。
   约 95% swamp 候选在 y=40 就被拒绝，不再计算剩余 y 的 7 个 NormalNoise。
4. **workgroup 调优**：swamp_indices local 16×16 → **4×8**（268M 区域基准 0.967→0.891 s）。
5. **CPU 后处理线程上限 8** + **32 个 gz band**：GPU 阶段与 CPU 后处理重叠时，12 线程的 CPU
   后处理会拖慢 GPU；上限 8 线程使全图 rawScreen 从 50s 级降至 ~33s，CPU 尾部仍 <0.5s。
6. **OpenCL 编译结果磁盘缓存**：`%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\<key>.bin`
   （key = kernel 源码/构建选项/设备 vendor,name,driver,OpenCL C version hash；加载后仍
   `clBuildProgram`）。默认范围首进程 1.71s → 后续进程 **0.647s**（缓存文件 ~45 KB）。

### 9.2 CPU fast 路径优化

- CPU fast 档（prefilterMode=2）改为与 GPU 相同的 union-tree 条件（erosion→temp→ridge→cont），
  不再调用完整 `gate263_climate` + RTree；仍是 lossy fast 档，exhaustive 档不变。
- `lowYThreshold <= -40` 时，CPU fast 低 Y 代理改为与 GPU 相同的
  **entrance(y=40..60) + PSL≥56**（原先 `final_get` ~40µs + baseheight；现在只对 entrance
  通过的极少数候选做 PSL/baseheight），11 个公开 refs 与 -40 oracle 全部保留。
- 实测（Ryzen 5 5600，12 threads）：
  - 默认范围 1,050,625 区域：**0.614 s → 0.314 s**（单线程 3.389→1.364 s）。
  - 15,272,464 区域（r=1,000,000）：**9.25 s → 3.80 s**（4.02M regions/s）。
  - CPU 全图外推约 2.3 h → **约 57 min**（仍远慢于 GPU）。
- 回归：`fast vs exhaustive oracle` 3 个范围全部 identical（1/33/1）；11/11 参考点 exact；
  core **2521 PASS**（含 GPU fast vs CPU、回退测试）。

### 9.3 最终实测（RX 6750 GRE 10GB / Ryzen 5 5600）

| 场景 | 优化前（v0.4.0 首版 GPU） | 本轮优化后 |
|---|---:|---:|
| 全图 13.73B 区域（GPU, threads=12） | 56.814 s | **33.82 s** |
| 默认 1,050,625 区域 GPU 缓存后 | 0.060 s | **0.058 s** |
| 默认范围 CPU 12T | 0.614 s | **0.314 s** |
| 15.27M 区域 CPU 12T | 9.25 s | **3.80 s** |
| 默认范围 GPU 首次（含编译） | 1.73 s | 1.71 s（新进程）；磁盘缓存后 0.647 s |

全图计数保持：swamp 183,643,907 → entrance 657,173 → PSL 105,552 → base 127 →
gatePasses 81 → hits 11（显示 10）。全图 rawScreen 33.36s + CPU 尾部 ~0.46s。

## 10. v0.5.1 修复：GPU 启用条件扩展到所有 Y 上限

- 问题：v0.5.0 只在 `lowYThreshold <= -40` 时把 `gpuAccel` 传给搜索；Y 上限设为 −10 等值时，
  GPU 开关虽开启但实际走 CPU（界面仍显示“GPU 预筛已就绪”，容易误判）。
- 修复：Java 原生精准档（fast 档）启用 GPU 时，任意 Y 上限均使用 OpenCL 候选预筛。
  - Y 上限 ≤ −40：沿用 entrance(y=40..60) 低 Y 预筛 + CPU PSL≥56/baseheight（结果与 v0.5.0 一致）。
  - Y 上限 > −40：`entrance_dense_collect` 新增 `applyEntrance=0` 模式，跳过 entrance 探针，
    直接输出全部 qy14 swamp 候选；CPU 沿用 `final_get(probeY)` + baseheight 低 Y 代理。
  - Bedrock / 完全穷举档仍 CPU-only；无 OpenCL / 内核失败自动回退。
- 验证：默认范围 threshold −30 / −10：GPU 实际运行（pipeline 调试计数 entrance=swamp=13951，
  final_get 代理后 hits=1）；High-Y oracle（中心 0/0, r=10239, threshold 320）GPU fast 结果
  **33/33 hits**，与 exhaustive 一致。`testGpuFastPath` 已加入上述断言。
- 侧栏 GPU 风扇计时器改为仅 `running` 时启动；搜索前/完成后静止。空态、主界面说明文案同步精简。

## 11. v0.5.2：Y≤0 完整 GPU 低 Y 预筛 + 界面再精简

- `searchNativeGpu` 的 `useEntranceFilter` 从 `maxY <= -40` 扩到 `maxY <= 0`：
  - Y 上限 −10 / −30 等现在也走 `erosion → climate → swamp 树 → entrance(y=40..60) → 压实`，
    CPU 仅做 PSL≥56、baseheight、精确 start gate/HPos，不再把成批 swamp 候选交给 CPU 做
    final_get/baseheight（v0.5.1 在 −10 下 r=30M 会长时间 CPU 收尾）。
  - 全图 r=30,000,000 / Y 上限 −10 实测 **35.08 s / 68 hits**（HPos −54..−10；
    swamp 183,643,907 → entrance 657,173 → PSL 105,552 → base 850 → gatePasses 435）；
    说明 entrance 代理也保留了全图的中间高度命中（不仅是 −40 以下）。
  - r=3,000,000 / −10：**2.41 s**（v0.5.1 generic 模式为 38.9 s），entrance 6,423 → PSL 1,068 →
    base 8 → gatePasses 3 → hits=1（target）；r=10239 / −10 = 0 hits（CPU 同）。
  - Y 上限 > 0（如 320 oracle，含 HPos 63..80 地表命中）仍用 generic GPU 预筛 + CPU
    final_get/baseheight，保持 33/33。
- 真实 GUI（v0.5.2, radius1,000,000, Y 上限−10）stderr：`gpu-pipeline: total=1.71s
  scanned=15,272,464 swamp=204,302 entrance=700 psl=111 base=5 hits=1`。
- UI：删除版本下方精度提示框、有效范围摘要框；低 Y 卡片改为「搜索档」仅保留两档切换，
  移除阈值展示块、条件说明/清空结果按钮。

## 12. v0.5.3：严格 GPU 契约 + 纯 GPU 收尾

- **不再有 GPU→CPU 回退**：`searchNativeGpu` 的 `gpuOk=false` 不再调用 `searchNativeParallel`；
  `SearchError::GpuUnavailable` / `GpuFailure` 直接使本轮失败。`QmlBridge` 异步完整预检
  （fast + strict PSL/RTree + density 全部编译成功才 `gpuAvailable`），预检中已保存 GPU 偏好
  阻断开始；`gpuSelectable` / `gpuActive` / `gpuProbeError` 统一状态；GPU+穷举与大范围 Y>0
  在开始前阻止。`searchUsesGpu` 启动后固定，不按 `outcome.usedGpu` 翻转。
- **纯 GPU 收尾链路**：预筛 → 精确 PSL≥56（strict）→ 精确 footprint-centre baseheight
  （density final_col + aquifer263）→ base≤maxY+16 → chunk-centre baseheight 得 start_y →
  精确 RTree gate → 63 列 footprint baseheight 均值 ≈HPos → hits。
- **对拍**：PSL 657,169/657,169 bitwise；final_col 1744 列、baseheight 1744 列、
  final_get 600 点 0 mismatch；RTree 6 树随机 gate 0 mismatch；全图 850 base →435 gate →68 hits
  与 CPU exact 收尾一致。63 列 baseheight 均值：435 中 370 exact；68 hits 中 63 exact、
  5 个差 1–3；68/68 命中坐标一致、0 FP。
- **性能**（干净环境缓存后）：全图 Y≤−10 **35.45 s**（benchmark 36.05 s；rawScreen 33.10 s，
  PSL 0.013 s，foot baseheight 1.334 s，final baseheight 0.966 s，gate 0.005 s）；全图 Y≤−40
  36.49 s（hits 11）；默认范围 0.164 s；oracle320 0.09 s（33/33）。
- **GPU 编译**：strict program 1.3 s、density program ~5.3 s（首次；缓存后加载）；
  两套 strict 程序（fast-math 不能用于 PSL/density/gate）。
- CPU 只做主机编排（footprint RNG/列坐标、整型均值/过滤、排序、显示）；
  GPU fast 档不计算 CPU-only early-risk flags，exact HPos/flags 用 GPU off 的 CPU 精准档。

## 13. v0.5.4：GPU 快筛 16.2 s（float32 + 预转换表 + 收尾重排）

### 13.1 瓶颈与实验结论

全图 v0.5.3：`screenSwamp=31.51 s`（87%）主导，`screenEntrance=1.09 s`，收尾约 2.4 s。
在 `_scratch/gpu_f32` / `_scratch/gpu_micro` 做独立 harness 实验：

| 方案 | r3M swamp | 结论 |
|---|---:|---|
| 原 double 快筛 | 0.31 s | 基线 |
| P2D（y=0 2D 特化）/ no-wrap+floor | 0.29–0.33 s | 无实质提速；no-wrap 可证不触发但仅 −7% |
| r_split（double 降模 + split float 相位） | 0.266 s | 1.17×；entrance 集精确但收益小 |
| a_f32（float32 坐标/Perlin，保留 3D offset） | 0.155 s | **2.0×**；默认 entrance 58/58 相同；全图 19.0 s wall |
| a_f32 + 主机 float 表 `(f,f2)` | **0.121 s** | 再 −23%；逐位等价于 float 表前 |
| chunk 8192/16384 | 0.354/0.457 s | 更慢；4096 最优 |
| erosion 早退/更紧 B | — | 每线程平均 2.14 层，但 warp 级 ~3.8–4.0 层；no_early 只慢 3.5%；B=0.90 不安全 |
| entrance 重排 / ce 早退 | — | y40 占 90.6% probe；安全早退仅覆盖 2.97% → ≤0.02 s，放弃 |

### 13.2 float32 关键点

- **3D offset 语义**：`szf = 4*nz(offset, bz*0.25, bx*0.25, 0)` 的 y 不是 0；第一版 2D 化后
  target 与 5.3% 候选改变。保留 3D 后默认范围 entrance 与 double 版 58/58 完全一致。
- float32 使全图边缘极少数临界候选翻转：对照 v0.5.3 的 68 hits，唯一丢失的是
  `(-17653456, -21, 29836368)`（ridge=3988，距中段上界 4000 仅 12/10000）；对 ridge 中段上界
  加 +20 后恢复。最终全图 68 hits 的坐标/Y 与 v0.5.3 **0 diff**；11/11 refs 保留；oracle 320 仍 33/33。
- 计数：默认 13,976 swamp / 58 entrance；r3M 1,839,263 / 6,431；全图 183,945,393 / 658,082；
  PSL 106,324 → base 859 → gate 430 → hits 68（Y≤−40：base 129 → gate 81 → hits 11）。
- strict 阶段（PSL/RTree/density）完全未动，仍为逐位精确内核。

### 13.3 收尾/主机侧

- 去掉 32-band 分段（原用于 CPU 后处理重叠）；默认单次 GPU 扫描。
- gate 先于 63 列：先 chunk-centre baseheight → gate → 只对 gate 通过者算 63 列 footprint baseheight。
- 计数零写非阻塞；`WF_GPU_DEBUG` 新增 `screenSwamp` / `screenEntrance` 分段耗时。
- 最终（RX 6750 GRE / Ryzen 5 5600，缓存后）：全图 Y≤−10 `total=16.21 s`，`rawScreen=14.20 s`
  （`screenSwamp=12.18 s`、`screenEntrance=1.15 s`），PSL 0.015、footBH 1.374、finalBH 0.615、
  gate 0.003；benchmark 16.90 s（v0.5.3 35.45/36.05 → **2.1×**）。Y≤−40：16.19 s（benchmark 16.92 s）。
  默认 0.18 s；oracle 320 0.11 s（33/33）。首次预检需编译 fast/strict/density，之后走缓存。

## 14. v0.5.5：硬件面板 / 搜索按钮动画（参考 SlimeFinder HTML 提案）

- 参考：SlimeFinder `docs/ui/hardware-activity-preview.html`（GPU 风扇 / CPU 升温热浪 / 模式切换）与
  `docs/ui/search-button-proposal.html`（determinate 整块填充 + sheen、悬停取消、取消中、空结果过渡）。
- **不照搬的前提**：SlimeFinder 的 GPU 阶段读不到百分比，因此按钮用 indeterminate「静态背景 + 已用时」；
  WitchFinder CPU/GPU 都有真实 `processed/total`（GPU 扫描/收尾阶段也回报真实区域进度），所以
  WitchFinder 搜索按钮继续保持 **determinate 真实百分比 + 整块填充**，不引入假进度/无进度降级。
- 搜索按钮实现：`progressClip`（真实进度宽度，`clip:true`）内放整条按钮宽度的水平渐变 + 70% 宽度
  sheen（13 档拖尾 alpha 到前缘硬切；`NumberAnimation on x` 1.35 s 循环、`Easing.InQuad`）；QML
  `Gradient` 必须显式 `orientation: Gradient.Horizontal`（默认竖直会把 sheen 显示成底部亮带，已修正）。
  悬停/取消中/取消中扫光分别为 2 s/1.6 s；空结果由 `emptyResult = phase completed && !running &&
  rowCount == 0 && errorKind empty` 派生，`emptyEnterAnim`（光晕）/`emptyContentAnim`（图标/文字）由
  `onEmptyResultChanged` 触发；取消/失败不进入；`QmlBridge::resetSession` 在参数改变时把 phase 设回
  idle，因此红色态自动清除；点击红色按钮仍走 `backend.start()`。
- 硬件面板：`fanSpin = (running && searchUsesGpu) || gpuSelfTest`，空闲叶片 alpha0.32、运行 32°/帧、
  `onPreviewGpuChanged` 进入 GPU 空闲时 0.9 s 自检；CPU `cpuColor` 在 2.2 s 内紫→`Theme.amberBright`，
  核心 1.8 s 脉动，`heatCanvas` 3 条 2.6 s 周期错峰上升淡出（1 s 延迟、1.2 s 渐显）。标题去掉
  Behavior on color（绑定 cpuColor 的 2200 ms 渐变本身已平滑，额外 400 ms Behavior 在持续变化的
  绑定上会明显滞后），确保标题与图标/CPU 标签同步变金。
- 测试：UI static **118 PASS**（+6 动画断言）；动画重点 smoke **53 checks/7 scenarios PASS**
  （`smoke-02-running` 改为全图 30M/3.5 s 运行中；新增 `smoke-02b-cpu-running`，`WF_GPU_DISABLE=1`
  的 r=1M CPU 运行 3.2 s 捕获热浪）；i18n25 PASS（683 条）；core2533 PASS。

## 15. v0.5.6：运行中进度条左侧圆角修复（Canvas 圆角 clip）

- 问题：v0.5.5 的进度层用 `Item { clip: true }` 包住整宽水平渐变 + sheen；Qt Quick 的 clip 只按
  矩形边界裁剪，不遵循 `Rectangle.radius`，所以运行中填充盖住 actionBar 左侧圆角，左侧两角变直角
  （空闲/悬停取消/取消中/空结果使用圆角 Rectangle，未受影响）。截图采样：圆角外(249,750) 像素在
  v0.5.5 运行中是填充色；修复后为页面背景。
- 修复：`progressCanvas` 用 Canvas 2D 路径裁剪：左端 `r=10` 圆角；右端在 `w=progress*width` 平切；
  `w<=2r` 画胶囊；`frac>=0.9995` 画四角圆角；填充 (brand700→brand500) 与 13 段 sheen
  （`createLinearGradient(sheenX,0,sheenX+0.7*width,0)`，1.35 s `Easing.InQuad` 循环）共用同一
  `ctx.clip()`。每帧重绘只在运行/进度变化时发生（`onPaint` 源 367×50）；`darkMode` 变化也重绘。
- 复核：33.05% 时左圆角可见、sheen 在进度边界内硬切、右侧平切；100.00% 四角圆角与按钮一致；
  stderr 无 QML/Canvas 警告。新增静态断言（UI static119=118+1）；smoke53/7、i18n25/683、core2533
  均保持通过。版本 v0.5.6。

## 16. v0.5.8：GPU 全图 16.2 s → 11.1–11.5 s（float4 梯度、chunk 8192、sound probe）

- **float4 梯度表**：`__constant int GRAD[16][3]` → `__constant float4 GRAD4[16]`，
  `grad_dot` 表达式顺序不变；`screenSwamp` 12.11→9.68 s（r10M 1.33→1.06 s），
  `screenEntrance` 1.13→0.88 s；counts/hits 逐位不变。算术 select 梯度版更慢（回退）。
- **host/chunk**：`kChunk` 4096→8192（`WF_GPU_CHUNK` 可调 256..16384）；候选 vector
  `reserve(size+nEnt)` 每次精确扩容导致全图约 2 GB 二次方复制 → 几何增长（readPairs
  0.766→0.121 s），rawScreen −0.58 s；候选 buffer 按实际 range 大小分配。
- **sound final-density probe**：PSL 后新增 `density_final_probe`，对 footprint centre
  只采样 `probeY=maxY+17` 的 exact 单点列值（`dg_final_col_y` 逐位复刻 `dg_final_col`）。
  low-Y 过滤 `base≤maxY+17` ⇒ y=maxY+17 为 AIR ⇒ density≤0（density>0 必 SOLID），
  故 `d<=0` 是 baseheight 通过集的超集、无需 epsilon。106,324→14,123（−10）/10,339（−40），
  `footBH` 1.32→0.20 s、probe 0.018 s；base=859/129、gate=430/81、hits=68/11 逐项不变。
- **最终全图**（RX 6750 GRE / Ryzen5 5600，缓存后，t12，`--max-results 0`）：
  −10 **11.466 s**（16.213→，−29.3%；rawScreen10.60、screenSwamp9.68、entrance0.88、
  PSL0.010、probe0.018、footBH0.209、finalBH0.640、gate0.002）；−40 **11.083 s**
  （16.19→，−31.5%；footBH0.166、finalBH0.293）。r10M 1.875→1.507 s；r3M 0.333 s 持平；
  default best 0.18→0.154 s。全图 counts 与 68/11 `hit` 行对 v0.5.7 dump diff 为空。
- **回退/否定**：去 atomic 变体 1.08–1.13 vs 1.06–1.07 s（atomics≈0）；local 4×8 最优；
  offset 三层展开无收益；算术 select/float 标量表梯度无收益。
- 剩余瓶颈：screenSwamp 9.68 s 占 84%（offset 噪声≈44% Perlin 调用，指令/访存吞吐受限）；
  finalBH0.64 s、entrance0.88 s、footBH0.20 s。可选继续点：多 y probe 再压 14,123→~859
  （最多省 ~0.15 s）、baseheightColumns 每 call ~0.1 s 固定开销、nz3_get counts 专化。
- 日志：`_scratch/gpu-opt/report.md`、`_scratch/opt-results/`（scratch，不发布）。

## 17. v0.5.11：GPU 搜索帧率（chunk 自适应；2048 vs 8192）

- **现象**：v0.5.8 的 chunk=8192 把全图总耗时压到 11.47 s，但 1280×860 窗口置顶后帧探针
  （`WITCHFINDER_FRAME_LOG`，仅搜索运行中 `frameSwapped`）显示 avg 27.7 ms、p95 100 ms、
  >33 ms 137 帧、>50 ms 119 帧、约 36 fps；按钮/进度动画明显掉帧。CPU 搜索同机 avg 8.34 ms /
  p95 24 ms，排除 CPU 线程争抢。
- **根因**：`screenSwampHutCandidates` 外层每 chunk 一次 blocking dispatch/readback；
  8192 chunk 约 44 ms（全图 225 chunks），2048 chunk 约 3 ms（3364 chunks），后者让合成器在
  dispatch 间隙拿到 GPU。8192 下 `screenSwamp` 9.79 s / 225 chunks；2048 下 9.98 s / 3364 chunks，
  `screenEntrance` 0.93→1.49 s，总 11.68→12.79 s（+1.1 s）。
- **帧探针（全图 −10，2048，窗口置顶）**：avg 8.37 ms / p95 25 ms / p99 25 ms / max 49 ms /
  >33 ms 2 / >50 ms 0 / fps≈119.5（1544 帧）；鼠标悬停「取消」按钮（amber 取消层 + 扫光动画）
  avg 8.37 / p95 25 / max 49 / >50 ms 0。旧 8192：avg 27.7 / p95 100 / max 109 / >50 ms 119。
- **实现**：`kChunk` 默认 2048；`gxCount*gzCount <= 250000000` 的短范围（默认/r1M/r3M）仍用
  8192（r3M 0.336 s、default best 0.155 s 保持）；`WF_GPU_CHUNK` 可覆盖（2 的幂 256..16384）。
- **benchmark（v0.5.11 自适应）**：全图 −10 **13.322 s**（hits 68）、−40 **12.952 s**（hits 11）、
  r10M **2.266 s**（12 hits）、r3M 0.336 s、default best 0.155 s；hits 对拍 OK。
  `WF_GPU_CHUNK=8192` 仍可重获约 11.7 s / 1.5 s 最大吞吐，但帧率回落到 ~36 fps。
- 取舍：全图 −10 比 v0.5.8 慢 1.85 s（+16%）换取 >50 ms 帧 119→0；CPU 路径不变。

## 18. v0.5.12：GPU 算法继续优化（同窗 full −10 −6.4%、−40 −6.3%、r10M −5.9%）

- **entrance（A）**：`perlin_get` 的 double wrap 选择链在 ±30M 世界边界内恒等（entrance 坐标
  <1e6 ≪ halfWrap 16.78M）→ 删除；`entrance_at` 在 `ce2<=thr` 时直接返回（返回 min(ce2,ent2)，
  必过；~3% probe）。debug `screenEntrance` 1.47→~1.35 s（D 后该字段只含 enqueue，见下）。
- **更强免费 low-Y probe（B）**：`dg_final_probe_pass` 复用已算 8-cell 角点，按与 `dg_fill_col` 相同
  `value+=step` 顺序检查同一 y-cell 内 y≥probeY 的全部列值 + y0+8；sound（base≤maxY+17 ⇒ 所有
  y≥probeY 样本 density≤0）。probePass −10 14,123→13,496（yc=7 只多查 y0+8），−40
  10,339→5,972（−42%）；probeSec 仍 0.018–0.019；footBH −10 0.211→0.190、−40 0.16→0.11。
  base/gate/hits/probeIn 逐项不变。
- **baseheight batch（C）**：`kBaseheightBatch` 16384→32768（48 MiB finalCol buffer）；foot63
  27,090 列 2→1 launch，finalBH 0.64→0.57 s（−10）/0.30 s 持平（−40）。`gpu-bh` debug 显示
  `Finish` 占 100%：此前的 ~0.1 s 是 GPU 低占用尾延迟，非 host。
- **全局 entrance pairs（D）**：候选跨 chunk append 到同一 device buffer（全局 atomic；
  `pairCap=min(grid,16,777,216)`、kernel `pos<pairCap` guard、host `totalEnt>pairCap` 报错），
  去掉每 chunk 的 pairCount+pairs 阻塞读（full 3364→1）；rawScreen 11.83→11.09 s、readPairs
  0.121→0.007 s；`screenSwamp` debug 现包含 entrance 重叠时间，`screenEntrance` 仅 host enqueue。
  队列仍 in-order；每 chunk 仍读 swampCount；两次独立进程 hits 一致；counts 同基线。
- **同窗 A/B（v0.5.11 exe vs v0.5.12 exe，best）**：full −10 12.718→**11.900 s**（−6.4%）、
  full −40 12.327→**11.551 s**（−6.3%）、r10M 1.645→**1.548 s**（−5.9%）、r3M 0.328→0.324、
  default 0.154→0.153。lead clean 复跑 best：full −10 11.933、−40 11.572、r10M 1.540、r3M 0.332、
  default 0.157；`--dump` hits 68/11 vs 基线 diff 为空，r10M/r3M/default 逐行一致。
  `WF_GPU_CHUNK=8192`（仅归因）after full −10 11.244 s；默认 2048 的 frame pacing 代价 ~0.65 s。
- **帧率回归（lead，默认 2048，1280×860 置顶）**：两轮 idle avg 8.34–8.35 ms / p95 25 / p99 25 /
  max 49–58 / >33ms 1 / >50ms 0–1；hover 取消按钮 avg 8.35 / p95 25 / max 49–50 / >50ms 0；
  fps 119.7–119.8；搜索 11.97–12.06 s（v0.5.11 12.86–12.90）。p95 与 v0.5.11 同级，D 保留。
- **否定**：y0/z0 表特化（host 预计算 ay/az 有 1 ulp；改 kernel 内算后 r3M 全量逐位一致但 swamp
  0.096→0.096，表 load 抵消 ALU）未进生产；erosion 每 perlin 早退（counts 一致但无差异、B=0.95
  非已证界）未保留。剩余 main 瓶颈仍是 screenSwamp（含 entrance 重叠约 11.1 s）。
- 报告：`_scratch/gpu-opt-v0512/report.md`；`state_probe2.patch` 为不含 D 的回退快照。
