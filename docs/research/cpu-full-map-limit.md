# CPU 全图搜索极限评估（Java 原生精准档）

日期：2026-12-21。机器：AMD Ryzen 5 5600（6 核 / 12 逻辑线程，3.5 GHz 标称）；Windows。

> **状态说明**：本文件第 1–5 节是优化前的评估基线；**第 6 节是已落地的 round-7 实测结果**。
> 优化前 Java 原生路径单线程、`threads` 不生效，全图约 **80 小时**；优化后默认范围 **0.65 s（12 线程）**，
> 15.27M regions **9.25 s（1.65M regions/s）**，全图外推 **约 2.3 小时**。以下 1–5 节保留作对照。

## 1. 实测输入

| 项目 | 实测值 |
|---|---|
| 默认范围 | 1,050,625 regions；seed `-143551518615525778`，中心 0,0，半径 262,144，Y ≤ −40 |
| `--threads 1` | **22.371 s** |
| `--threads 12` | **20.883 s**（差异为噪声；没有并行加速） |
| 默认范围 fast prefilter 总耗时（scratch 计时） | **21.976 s / 1,050,625 candidates = 20.92 µs/candidate** |
| 其中：candidate 生成 | 0.009 s（8.7 ns/candidate，可忽略） |
| 其中：qy14 `gate263_climate` + 沼泽判定 | **11.886 s（11.31 µs/candidate）** |
| 其中：13,888 个 qy14 沼泽候选的 footprint-centre baseheight | **10.091 s（726.6 µs/候选）**；仅 1 个通过 `maxY+16` 代理 |
| 最终 exact 预测 | 仅 1 个候选 × ~13 ms ≈ 0.014 s |
| 旧 LowY 全图历史基准（已删除的第三方 phase-1，12 逻辑线程） | 234.74 s = **3.91 min**（仅作参考，不是本轮实测） |

CPU 利用率：Java 路径单线程 → 最多 1 个逻辑线程 ≈ 全机 12 逻辑线程的 **8.3%**。
`threads=12` 不改变时间，因为 `runSearch` 对 Java 直接早退到 `runJava263ExactSearch`，
后面的 worker 线程池只在 Bedrock 路径使用；native C 端口使用文件作用域全局状态
（`gate263` / `d263` / `aq263` / carver 等），当前不能安全并行调用。

## 2. 已测得的可落地算法优化（尚未实施）

只做两个局部改动，都保持“fast 档本就 lossy”的语义：

1. **分阶段 climate 早退**：先只算 `d263_erosion_get`（1.30 µs；样本 50,000 候选）；仅当 erosion 落在保留
   全部 sample swamp 的区间 `[0.550, 1.184]` 时才计算完整 6 字段 climate。实测：
   - 1.70 µs/candidate；通过 erosion 阶段 51,698/1,050,625 = 4.92%；
   - stage swamp 13,872（比完整采样少 16 个候选，即 0.12% 的 swamp 候选；fast 档 lossy）；
   - 仅这一项：默认范围 **21.98 s → ~11.9 s（1.85×）**（因为 baseheight 成为主瓶颈）。
2. **廉价低 Y 代理**：对 13,888 个 qy14 swamp 候选，先算一次 `d263_final_get(centerX, -40, centerZ)`
   （约 40 µs/点）；`<= 0` 的有 **1,122 个（8.08%）**，仍包含 target；只对这 1,122 个再算 726 µs 的
   footprint-centre baseheight。实测该阶段 1.34 s（原 10.09 s），11 个公开参考点在 y=−40 的
   final 值也全部为负（−0.03…−0.13），非低 Y 的 (0,0) 为 +0.01…+0.05。
   - 单独使用：默认范围 **21.98 s → ~13.2 s（1.66×）**。

两项组合的默认范围预算（1,050,625 regions）：

| 阶段 | 时间 |
|---|---:|
| candidate 生成 | 0.009 s |
| erosion → climate 分阶段 | 1.788 s |
| final_get(−40) → baseheight 低 Y 代理 | 1.34 s |
| 最终 exact（1 hit） | 0.014 s |
| **合计** | **~3.15 s（≈3.0 µs/candidate）** |

即 **~7×** 于当前 native fast；默认范围从 ~21 s 降到 ~3 s 量级。注意：这些是 scratch 微基准与
单 seed / 单 tree（26.3）上的结果；需要再做全 7 组与多 seed 的召回验证，且应保留完全穷举档原语义。

## 3. 全图时间模型

全图 `regionCount = 13,733,027,344`（约 1.05M 默认范围的 **13,071 倍**）。
并行假设：6 物理核约 5.5×、6C/12T 现实约 8×、12 逻辑线程理想 12×（本轮未实测并行版本，
因为当前 native 代码不可线程安全调用；只做模型）。

| 方案 | 单线程 | 6 物理核（5.5×） | 6C/12T（8×） | 12 线程理想（12×） |
|---|---:|---:|---:|---:|
| 当前 native fast（20.92 µs/candidate） | **79.8 h**（3.3 天） | 14.5 h | 10.0 h | 6.65 h |
| 仅分阶段 climate（11.33 µs） | 43.2 h | 7.9 h | 5.4 h | 3.6 h |
| 仅低 Y 代理（12.61 µs） | 48.1 h | 8.8 h | 6.0 h | 4.0 h |
| **分阶段 climate + 低 Y 代理（3.0 µs）** | **11.4 h** | **2.1 h** | **1.43 h** | 0.95 h |
| 旧 LowY 级 tiered 预筛（历史实测参考） | — | — | **~3.9 min**（旧引擎 12 线程） | — |
| 只做 candidate 生成（下界） | 119.5 s | 21.7 s | 14.9 s | 10.0 s |

### 如何读这张表

- **只把线程数用起来**（修复线程安全、分片并行，不改算法）：全图现实 **~10–15 小时**；理想 12 线程 6.7 h。
  这解释了为什么“只把 CPU 拉满”仍不是好体验。
- **可落地的 native 算法优化 + 并行**：全图现实 **~1.5–2 小时**（6C/12T）；这已经是把当前 native
  climate 全量采样架构压到较合理的水平。
- **理论极限（仍完整枚举候选、CPU-only）**：
  - 单候选至少一次 candidate RNG：全图下界约 **120 s 单核 / 10–22 s（12 线程）**；加上最便宜的
    过滤仍至少要几十秒。
  - 旧 LowY 的全图 3.91 min（12 线程）证明：用 **tiered/预计算早退**把每候选 CPU 成本压到
    ~205 ns/core（约当前 20.9 µs 的 1/100）时，全图可到 **~4 分钟** 量级。这是“保留逐候选用廉价
    必要/近似过滤”的现实 CPU 极限参考。
  - 要把全图压到 **秒级**，必须跳过大量候选（粗粒度气候/群系层级、空间索引或 GPU）；CPU 单靠
    逐候选扫描做不到。且任何 lossy 粗筛都必须接受漏候选风险并做召回验证。
- **完全穷举档不做全图**：lossless `gate263_precheck` 实测 0.81 ms/candidate → 全图单线程
  **~3,090 小时（128.7 天）**；6C/12T 现实 ~16 天、12 线程理想 ~10.7 天。全图只能以 fast/lossy
  档为目标。

## 4. 建议的下一步顺序

1. **先做线程安全并行**：把 gate263/d263/aq263/carver 的可变全局状态改为 per-thread 或
   thread_local；按 gx 行动态分片；每线程独立 ctx；只读 RTree/表共享。预期 6 物理核 5–6×。
2. **分阶段 erosion → climate**：先验证 7 个 tree 的 swamp erosion 保留区间与漏召回，再上 fast 档。
3. **final_get(−40) 低 Y 代理**：全 tree / 多 seed 的召回验证；保留 target/11 参考点；必要时多采样一个 y。
4. 如要接近旧 LowY 级 **~5–10 分钟**：需要把 climate 的 erosion 早退进一步做成 tiered/预计算
   查表，而不是每候选跑完整噪声；这是一次较大的 native 重构。
5. 只有确认需要“全图秒级”时，才评估粗粒度层级跳过（lossy 设计）或 GPU；不要用“拉满 CPU”
   的期待掩盖候选枚举下界。

## 5. 数据来源

- `witchfinder_tests --benchmark`（默认范围，threads 1 / 12）。
- `_scratch/actual_fast_profile.cpp`：candidate 生成、qy14 全采样、baseheight 分段计时；
  erosion 分阶段实验。
- `_scratch/climate_stage_bench.cpp`：6 个 climate getter 单次成本、swamp/非 swamp erosion 分布。
- `_scratch/lowy_proxy_probe.cpp` / `lowy_proxy_full.cpp`：final_get(−40) 代理值与通过率。
- 旧 LowY 全图 234.74 s 来自本仓历史 README / CHANGELOG（旧引擎已删除，本轮没有重跑）。


## 6. 实施结果（2026-12-21，round 7 已落地）

本轮已实施并验证：

- 所有 java263 可变全局改为 `WF_J263_TLS`（`wf_tls.h`；Windows 下 `__declspec(thread)`），
  d263/noise/aquifer/carver/surface/spread/gate 状态逐线程隔离；每 worker 一个 `java263_ctx`。
- `searchNativeParallel()`：按 gx 行带分片，线程数 = min(hardware_concurrency(), 24, regions, config.threads)；
  小范围（<512 regions）单线程回退；主线程串行回调进度；20ms 轮询取消；worker 异常汇总重抛。
- fast 档：erosion 单字段早退（`d263_erosion_get` in [0.50, 1.30]）→ 完整 climate → qy14 swamp →
  `final_get(footprintCentre, maxY+8) <= 0` → footprint-centre baseheight ≤ maxY+16 → exact。
- tests：core **2516 PASS**（~23 s；包含 threads 1/4/12 的 33-hit 一致性、并行 exhaustive Oracle、
  cancel-before-start/mid-run、throwing callback；Oracle 3 范围 fast=exhaustive 集合一致），
  probe selftest PASS，UI static **102 PASS**，i18n **25 PASS**，UI smoke initial/done-known 18 checks PASS。
- 性能（实测）：
  - 默认范围 1,050,625 regions：threads=1 **3.389 s**；threads=12 **0.648 s**（相对优化前 20.9–22.4 s：
    单线程 **~6.2×**，12 线程 **~32×**）。
  - 半径 1,000,000（15,272,464 regions）：threads=12 **9.25 s**，**1.65M regions/s**。
  - 外推全图 13,733,027,344 regions：**~8,320 s ≈ 2.3 h**（12 线程）；单线程按 3.4 s/1.05M → ~12.4 h。
  - 并发效率：5.2×（12 逻辑线程 / 6 物理核，SMT 收益有限）；实测 CPU 活跃约 5.2 核，
    约全机 43%（不再是 1 核）。
  - 并行 exhaustive：1600-region 范围 0.65 s（单线程约 2.4 s），估计 ~3.5×；UI ETA 已改为按
    0.9 ms/候选 ÷3.5 估计，默认范围需确认（约 4–5 分钟），hard guard 6,000,000 regions（约 30 分钟）。
- 仍未达到旧 LowY 级 ~4 分钟全图：当前 ~2.3 h，差距在 erosion 全量噪声与 final_get/baseheight 的成本；
  下一阶段若要继续压：tiered/预计算 erosion、低 Y 代理进一步降采、或 coarse hierarchical skip。

## 7. v0.5.8：CPU fast 默认 0.569→0.126 s、r1M 7.59→0.878 s、全图从小时级到分钟级

- **单次分阶段 climate gate**：旧 `fastSwampClimatePass` 4 个 wrapper 每次都调用完整
  `climate263`（offset×2 + temp2 + veg2 + cont9 + ero4 + ridge3 = 52 层/次，每候选≥208
  Perlin，且大多字段随后被丢弃）。新增 `d263_climate_pos` + `d263_climate_begin` + 懒计算/
  记忆化 getters：offset 一次，字段按 ero→temp→ridge→cont 顺序按需（≈20 Perlin/候选），
  字段值/阈值/顺序与旧版逐位一致；`climate263(MODE_GET)` 复用同路径，MODE_VOL 不动。
- **noise263 热点**：`get_nz` 线性 strcmp → TLS 256-slot FNV hash 查找缓存；`nz263_handle`/
  `nz263_generation`；y=0（`nz263_get_xz_h`）与 z=0（`nz263_get_xy_h`）Perlin 特化
  （offset 第二项是转置 `(bz*0.25,bx*0.25,0)`，必须 z=0 特化）；float GRAD 表、forceinline。
  逐位验证 20k 坐标×5 字段、xz 1.2M、宽坐标 140k、z0 50k → 0 mismatch；target 字段 bits
  一致。PNoise 内存约 +280 B/层（12 线程 g_nz TLS ~84 MB 虚拟）。
- **`maxY≤0` 统一 GPU 同款 entrance+PSL 代理**：旧 −10 分支对 climate-pass 后 1,469 个候选
  做 `d263_final_get(fbx, maxY+8, fbz)`（非对齐→8 个 final_inner VOL 角 + 插值 ≈12 µs）；
  现与 GPU 一致走 entrance(y40..60)+PSL≥56+baseY（default 只剩 58 个 entrance 候选 →
  7–10 PSL → 1 baseY → target）。funnel：1,050,625 → 13,935 climate → 58 entrance →
  7–10 PSL → 1 baseY → 1 hit。lossy 只用于 fast；exhaustive 不变。
- **最终数字**（Ryzen5 5600 12T，t12，seed -143551518615525778）：
  - default −40 0.296→**0.125 s**（2.4×）；default −10 0.569→**0.126 s**（4.5×）；
  - r1M −10 7.59–7.83→**0.878 s**（8.6×）；r1M −40 **0.851 s**；
  - default −10 1T 1.834→**0.400 s**（4.6×）；r10M −10 **86.1 s**；
  - **全图 30M −10 t12 实测 801.98 s（13 min 22 s，17.12M regions/s）**，hits=68；与 GPU 68 hits
    的坐标集合 0 缺失 / 0 多余；5 个 Y 为 CPU exact HPos，与 GPU 均值 HPos 差 1–3（既有）。
    v0.5.7 r1M 7.59 s×900≈1.9 h → 约 8.5× 提速。
- **正确性**：core **2589 checks PASS**（+54 staged-climate 逐位断言）；68/68 full-map GPU
  −10 hits 在 ±8192 CPU fast 窗口找到；10/10 代表窗口 fast==exhaustive；target ±10239
  −10/−30/−40 fast=exhaustive=1；r10M CPU vs GPU hits 12/12 一致（1 个既有 HPos 均值
  Y 差 1）；11 refs / Oracle / threads 1/4/12 一致。对齐单点 final_get 只过 63/68 hits，
  不采用；no-wrap 无收益回退；z=0 特化 bit-exact 保留。
- 剩余瓶颈：climate gate≈84%（~320 ns/cand；offset12 层 + erosion8 层必算）；静态 gx 行分片
  未做动态负载均衡（r1M 12T 有效并行 ~5×，SMT）；`maxY>0` 通用路径仍用旧 final_get 探针。
- 日志：`_scratch/cpu-opt/report.md`、`_scratch/opt-results/`（scratch，不发布）。

## 8. v0.5.12：CPU fast 再提速 1.2–1.5×（default 0.124→0.091 s、r10M 86.1→71.5 s）

5 项保留改动（全部逐位等价 / hits 对拍）：

1. **erosion 可证明部分和早退**：`nz263_get_xz_gate_h` + `d263_climate_erosion_gate`；逐 octave
   累积，`rem=Σ2·|vf|·B`，`B=1.10f`（gradient 凸组合 universal max 1.03635 + 6% 余量 + 1e-3）；
   拒绝/早接受区间 `[0.55,1.30]` 与旧 `eroQ>5499` 判据等价（16.3M 候选 mismatch=0）。
   erosion Perlin 8→平均 **4.09**（−48.9%）；完整 gate 296→263 ns/cand；仅 fast tier。
2. **Perlin 微优化**：`PNoise.perm` 256→512 镜像表（免 `&0xFF`）、`flerp3` 等价 pair-by-pair 树；
   y0/z0/generic/vol/smeared 全路径一致；perlin 15.4→13.5 ns、climate_begin 232→177 ns。
3. **`d263_final_chunk` / `d263_final_col` 角缓存**：每 (bx,bz) 角 spline+jagged 只算一次，49 个
   y 复用；final_chunk 5.39→**2.62 ms**、final_col 0.34→0.168 ms、target finalize
   44.59→**33.39 ms**；6.7MB 二进制 dump SHA-256 完全一致（`A392D124…FF99`）。
4. **内联 floor**（SSE2 下 floor 是 CRT 调用）：|x|<2^31 截断+比较精确 floor，超界回退；
   offset gate 206→197 ns/cand。
5. **动态 band 调度**（`java263_search.cpp`）：`workers×8` 个连续 gx band，原子领取；
   每 band 仍完整 `searchSwampHutExactVersion`；合并后统一按 `(hpos,x0,z0)` 排序；progress/cancel
   语义保持；`WF_CPU_BANDS=1..32`（默认 8，1=旧静态）。default 不均衡度 2.09→~1.3。

clean 复跑（Ryzen 5 5600 12T，`--version 6 --max-results 0 --dump --threads 12`，best/median）：
default −10 **0.091/0.108 s**（v0.5.11 0.124/0.125）、−40 **0.082/0.107 s**（0.124/0.127）、
r1M **0.721/0.758 s**（v0.5.8 0.874/0.963）、r3M **6.321/6.766 s**（同窗 before ~7.96）、
r10M **71.49 s**（v0.5.8 86.1 s；同窗 before 89.1 s；12 hits 完全一致）。1T：default 0.415→0.336–0.358 s、
r1M 5.979→5.250 s。core **2617 PASS**、probe PASS；hits default/r1M/r3M/r10M 1/1/1/12 一致；
noise 5 入口 hash 一致；threads 1/4/12 一致。CPU full-map 未重跑（估算 ~11 分钟级）。

剩余：offset（ShiftA+ShiftB）仍占 gate ~66%；跨候选 4/8-lane SIMD 是下一个大杠杆（预计 r10M
可到 40–50 s 级，本轮未做；需保持 float 运算顺序/无 FMA + runtime dispatch）；finalize 仍吃
default 关键路径（aquifer/carver ~21 ms/32 ms）；exhaustive gate 未动。
报告：`_scratch/cpu-opt-v0512/report.md`。
