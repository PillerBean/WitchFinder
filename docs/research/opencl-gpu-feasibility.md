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
