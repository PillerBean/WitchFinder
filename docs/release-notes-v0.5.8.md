# WitchFinder v0.5.8 — CPU fast 最高约 9×、GPU 全图 11.1–11.5 s

发布日期：2026-12-22
上一版：v0.5.7

本版**只做 CPU / GPU 搜索算法优化**，不改界面、设置页、版本策略或结果定义。目标是在保持
`v0.5.7` 结果（全图 Y≤−10 **68 hits**、Y≤−40 **11 hits** 的坐标与 Y；11/11 refs、target、
Oracle；GPU 硬契约/逐位精确收尾）不变的前提下压缩耗时。

> 结果：**GPU 全图 −29%～−32%（16.2 s → 11.1–11.5 s）**；**CPU fast 默认范围 −10 约 4.5×
> （0.569 → 0.126 s）、−40 约 2.4×（0.296 → 0.125 s）、r=1M −10 约 8.6×（7.59 → 0.878 s）**。

## 1. CPU fast 路径（Java 原生精准档）

### 1.1 单次分阶段 climate gate（最大收益）

旧 `fastSwampClimatePass` 依次调用 `d263_erosion_get / temperature_get / ridges_get /
continents_get`；但每个 `d263_*_get` 内部都会跑一遍完整 `climate263`——**每次都重算
offset（2 次，每次 3 层）+ temperature(2) + vegetation(2) + continentalness(9) +
erosion(4) + ridge(3)**，即每个候选至少 208 次 Perlin，且大部分是在算马上会被丢弃的字段。

- 新增 staged API（`density263.h`）：`d263_climate_pos` + `d263_climate_begin()` 一次算出
  shift；(x,z) 的每个字段按需懒计算并记忆化：`ero → temp → ridge → cont`。
  值/阈值/顺序与旧路径完全一致（`climate263(MODE_GET)` 也复用同一路径；`MODE_VOL` 不动）。
- 每候选最少评估降到 offset 12 层 + erosion 8 层；survivor 才继续 temp 4 / ridge 6 / cont 18。
  - 默认范围 funnel：1,050,625 regions → **13,935 climate-pass → 58 entrance-pass → 7–10 PSL-pass
    → 1 baseY-pass → 1 hit**。
- **noise263 热路径**：
  - `get_nz` 的线性 `strcmp` 改为 TLS 256-slot FNV hash 查找缓存（内容校验；未知 id 仍走原
    线性扫描 + stderr 路径；`nz263_init` 换 seed 重建时清空）。
  - 新增 `nz263_handle` / `nz263_generation` 与 `nz263_get_xz_h`（y=0）、`nz263_get_xy_h`（z=0）：
    解析一次噪声句柄，y=0 的 Perlin 预计算 `fy/ry/ay/g1*ry/g2*rz`，两次 perlin 调用更省。
    **注意 offset 的第二次是转置坐标** `(bz*0.25, bx*0.25, 0)`（y 不是 0），必须走 z=0 特化；
    第一版误用 y=0 特化被 tests 立即抓到，已修正。
  - `GRAD` 改 float 表；热路径 `__forceinline`；记忆化 getters 复用 `d263_climate_pos` 字段。
- 逐位验证：staged vs 旧 climate 公式 20,000 坐标 ×5 字段 0 mismatch；xz 特化 1.2M 次 /
  宽坐标 140k 次 / z=0 50k 次 0 mismatch；新增 core 回归 9 点 ×5 字段逐位相等（见 §3）。

### 1.2 `maxY ≤ 0` 统一使用 GPU 同款 entrance + PSL 代理（消除 −10 热点）

旧 CPU fast 只在 `maxY ≤ −40` 用 entrance(y=40..60) + PSL≥56；`-10`（以及 `-40 < maxY ≤ 0`）
走 `d263_final_get(fbx, maxY+8, fbz)` 廉价探针。后者每次对非对齐坐标要算 **8 个
`final_inner263(MODE_VOL)` 角 + 三线性插值**（≈12 µs），默认范围有 1,469 个 climate-pass
候选进入它，占 −10 路径的主要时间。

- CPU fast 现在对所有 **`maxY ≤ 0`** 使用 `swampHutFootprintCenter → fastLowYEntrancePass
  (y=40..60) → d263_psl_get ≥ 56 → footprint-centre baseY ≤ maxY+16`；
  `maxY > 0` 保留原 `final_get` 通用路径。**这与 GPU 自 v0.5.2 起 `useEntranceFilter =
  maxY ≤ 0` 的代理完全一致**，让 −10 与 −40 都只剩 58 个 entrance 候选（默认范围）。
- 这是 fast 档的 lossy 代理（exhaustive 不动）；召回验证：
  - **68/68 full-map GPU −10 hits** 在各自 ±8192 的 CPU fast 窗口内全部找到；
  - 10/10 代表 hit 窗口 fast == exhaustive（lossless precheck）；target 窗口 ±10239
    thr −10/−30/−40 均 fast=exhaustive=1；
  - **r=10M** CPU vs GPU：hits 集 12/12 一致；唯一 Y 差为 −19 vs −20（既有 GPU
    baseheight 均值近似，非本次引入）；
  - 11/11 public refs 保持。

### 1.3 CPU 结果（本机 Ryzen 5 5600 12T，`--version 6 --seed -143551518615525778`）

| 负载（t12） | v0.5.7 best | **v0.5.8 best** | 加速 |
|---|---:|---:|---:|
| 默认 r=262144，−40 | 0.296 s | **0.125 s** | **2.4×** |
| 默认 r=262144，−10 | 0.569 s | **0.126 s** | **4.5×** |
| r=1,000,000，−10 | 7.59–7.83 s | **0.878 s** | **8.6×** |
| r=1,000,000，−40 | —（同量级） | **0.851 s** | — |
| 默认，−10，单线程 | ~1.834 s | **0.400 s** | **4.6×** |
| r=10,000,000，−10 | —（旧 r1M 线性外推 ~760 s） | **86.1 s** | ~9× |
| **全图 30M，−10** | 旧 12T 外推 ~1.9 h | **801.98 s ≈ 13 min 22 s** | ~8.5× |

剩余瓶颈：climate gate ≈84%（1T default 0.398 s 中 ≈0.32 s；~20.9 Perlin/候选 ×~15 ns）；
CPU 端 static gx 行分片未做动态负载均衡（不在本轮 CPU 改动范围）。`maxY>0` 仍走旧代理。

## 2. GPU fast 路径（OpenCL，RX 6750 GRE 10GB）

### 2.1 float4 梯度表 + chunk 8192 + 清理 host 二次方复制

- `GRAD[16][3]`（`__constant int`）→ **`__constant float4 GRAD4[16]`**；`grad_dot` 表达式顺序
  不变（±1/0、`g.x*x + g.y*y` 再 `+ g.z*z`）。逐位相同：swamp/entrance/PSL/base/gate/hits 全
  不变；r10M swamp 1.33→1.06–1.07 s；full `screenSwamp` 12.11→**9.68 s**（−20%），
  `screenEntrance` 1.13→**0.88 s**。float 标量表与当前等价；**算术 select 梯度版更慢（回退）**。
- `kChunk` 4096 → **8192**：full total 12.99→12.57 s（entrance 1.04→0.88 s，readPairs
  0.124→0.039 s），r10M 1.59→1.58 s，default/r3M 更快或持平；`WF_GPU_CHUNK`（256..16384 的
  2 次幂）保留作 QA/调参。
- 修复 `out.candidates.reserve(size + nEnt)` 每 chunk 精确扩容导致的**二次方** vector 复制
  （全图约复制 2 GB）：改几何增长；readPairs 0.766→0.121 s，`rawScreen` −0.58 s。候选 buffer
  按实际范围 `min(chunk,gxCount)*min(chunk,gzCount)` 分配。
- 结果：r10M swamp 1.06–1.07 s；full rawScreen 14.26→**10.60 s**。

### 2.2 Sound final-density probe（PSL 后、baseheight 前）——footBH 1.32→0.20 s

旧流程对 PSL 通过的 **106,324** 个候选都算 384 层完整 `density_final_col + density_baseheight`
（footBH 1.33 s），但最终只有 **859（−10）/ 129（−40）** 个通过 low-Y 过滤。

- 新增 `density_final_probe` kernel + `finalDensityProbe()` API（`java263_opencl.h`）：
  对每个 (cx,cz) 算 footprint centre，**只采样一个 y = maxY + 17** 的 exact 单点列值
  `dg_final_col_y()`（逐操作复刻 `density_final_col` 单 y 值：同角点 mode=1、同 xz lerp、
  同 8 步 y 累加 → **逐位相同**）。
- **为什么 sound（无需 epsilon）**：low-Y 过滤 `startY = base−1 ≤ maxY+16` ⇔ `base ≤ maxY+17`；
  `base` 是最高非 AIR 的 y+1。若 base ≤ maxY+17，则 y=maxY+17 必为 AIR ⇒ 该 y 的
  column density ≤ 0（`dg_compute_substance` 在 density>0 时必返 SOLID）。因此
  `d ≤ 0` 的 probe 放行集是 baseheight 通过集的**超集**，不会改变任何 base/gate/hit。
- 实测：−10 probe 106,324→**14,123**（⊇ 最终 base 859）；−40 →**10,339**（⊇ base 129）。
  `footBH` 1.32→**0.20–0.21 s**；base/gate/hits 逐位不变。probe 自身仅 0.018 s。
- 仅 GPU `useEntranceFilter` 路径（Y≤0）调用；`Y>0` 通用路径不动；strict 收尾函数未改。

### 2.3 GPU 结果（全图 13,733,027,344 regions，t12，`--gpu --max-results 0`）

| 场景 | v0.5.7 best | **v0.5.8 best** | 变化 |
|---|---:|---:|---:|
| 全图 −10（68 hits） | 16.213 s | **11.466 s** | **−29.3%（1.41×）** |
| 全图 −40（11 hits） | 16.19 s | **11.083 s** | **−31.5%（1.46×）** |
| r=10M −10（12 hits） | 1.875 s | **1.507 s** | −20% |
| r=3M −10（1 hit） | 0.333 s | **0.333 s** | 持平 |
| 默认 r=262144 −10 | 0.18 s | **0.154 s** | 略快 |

全图 −10 分段（缓存后）：`total=11.47 s`；`rawScreen=10.60 s`（`screenSwamp=9.68`、
`screenEntrance=0.88`）、`PSL=0.010`、`probe=0.018`、`footBH=0.209`、`finalBH=0.640`、
`gate=0.002`。全图 −40：`total=11.08 s`、`footBH=0.166`、`finalBH=0.293`。
计数：`swamp=183,945,393 entrance=658,082 psl=106,324 base=859 gate=430 hits=68`（−10）；
`base=129 gate=81 hits=11`（−40）——与 v0.5.7 **逐项一致**；68/11 个 `hit` 行与基线 dump
**diff 为空**。

### 2.4 否定 / 回退实验（记录备查）

- **atomics**：去掉 `atomic_inc` 的计时变体 r10M swamp 1.08–1.13 vs 1.06–1.07 → 183.9M 次
  单计数器原子并非瓶颈，不做 local 聚合/压实。
- **local size**：4×8 最优（1.15）；8×8 1.16、4×16 1.17、1×64 1.29 → 保持 4×8。
- **offset noise 固定 3 层展开**：1.06–1.10 vs 1.06–1.07，无收益，已回退。
- **CPU 对齐单点 `final_get` 代理**：只过 63/68 hits（不采用）。
- CPU 去 wrap263 分支：bit-exact 但无收益，回退；z=0 特化收益小但 bit-exact，保留。
- GPU 算术 select 梯度版：r10M 1.52 s（比当前慢 ~14%），回退。

## 3. 正确性与验证

- `witchfinder_tests.exe`：**ALL TESTS PASSED（2589 checks）**（原 2535 + 新增 54 条 staged
  climate 逐位等价断言：9 坐标 ×5 字段 + memo 一致性）。11/11 refs、target、Oracle
  1/33/1、GPU fast-vs-CPU、GPU 强制失败不回退、GPU+穷举 CPU-only 全过。
- **GPU full-map counts + 68/11 hits**：与 v0.5.7 基线 dump 逐行 diff 为空（`--max-results 0`）。
- **CPU 召回**：68/68 full-map GPU −10 hits 在各自 ±8192 CPU fast 窗口内找到；10/10 代表
  hit 窗口 fast==exhaustive；target 窗口 ±10239 thr −10/−30/−40 fast=exhaustive=1；
  r=10M CPU vs GPU hits 12/12 一致（1 个已知 HPos 均值 Y 差）。
- **CPU full-map −10 实测（t12，r=30,000,000）**：**801.98 s（13 min 22 s，17.12M regions/s，
  hits=68，completed）**；68 个 hit 的 **坐标集合与 GPU 68 hits 完全一致（0 缺失 / 0 多余）**；
  其中 5 个 Y 为 CPU exact HPos，与 GPU mean-HPos 有 1–3 的既有差（−27 vs −24、−20 vs −19、
  −15 vs −14/−15、−11 vs −12），与 v0.5.4 记录的 5 个差异一致。对应旧 v0.5.7 的 r1M 7.59 s ×
  900 ≈ 1.9 h → 现约 13.4 min。
- Java probe `--selftest` PASS；UI static **124 PASS**（UI 未改）；i18n **25 PASS（664 条）**；
  最终 dist UI smoke **445 checks / 63 scenarios PASS**（UI 未改；最终仍复跑）。
- `WF_GPU_DEBUG` 增加 `gpu-screen-detail:` / `gpu-bh:` 细分计时（不影响正常输出）；
  新增 `WF_GPU_CHUNK` QA 开关。

## 4. 已知边界

- CPU fast 的 `maxY≤0` entrance+PSL 与 GPU 的 lossy fast 代理一致；它不保证任意 seed 与
  完全穷举一致（fast 档本来就 lossy）。exhaustive 档未改，仍 lossless precheck。
- GPU fast 的 Y 仍为 63 列 baseheight 均值近似 HPos（既有差异：r10M 有 1 个 hit Y 差 1；
  68 hits 中 5 个 CPU 精确 Y 与 GPU 约值差 1–3），但坐标集合与 hit 数不变。
- r3M 及更小范围主要耗时转向 finalBH / 固定 kernel 开销；本版已让 full map 与 r10M
  明显下降，小范围至少不退化（default best 0.18→0.154 s）。
- 未改设置页重做方案（仍待批准）；未改版本/UI/规则策略，仅版本号 0.5.8。

## 5. 文件与验证记录

- 改动：`src/core/worldgen/java263/{density263.c,density263.h,noise263.c,noise263.h,
  java263_predictor.cpp}`、`src/core/gpu/{java263_opencl_kernel.hpp,java263_opencl.cpp,
  java263_opencl.h,java263_density_kernel.hpp}`、`src/core/search/java263_search.cpp`、
  `tests/test_core.cpp`、版本文件/当前版本文案、i18n 版本键。
- 实验原始日志：`_scratch/cpu-opt/`、`_scratch/gpu-opt/`、`_scratch/opt-results/`
  （scratch，不进发布包；含 `cpu-full-m10.txt`）。基准工具：`tests/test_core.cpp --benchmark`。
