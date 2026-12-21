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
