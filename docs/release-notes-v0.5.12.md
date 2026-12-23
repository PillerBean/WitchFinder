# WitchFinder v0.5.12 — CPU / GPU 算法继续优化

发布日期：2026-12-23
上一版：v0.5.11

本版只优化搜索算法与调度，不改 UI / 结果语义 / GPU 硬契约 / 默认 chunk 策略。**hits 全部逐位对拍一致**
（GPU full −10 68 / −40 11；CPU default/r1M/r3M/r10M 1/1/1/12），GPU counts
`swamp / entrance / psl / base / gate / hits` 在 5 个负载上逐项不变，CPU fast 的噪声/final_chunk
二进制 dump SHA-256 完全一致。

## 1. 结果速览（本机 Ryzen 5 5600 6C/12T + RX 6750 GRE 10GB，Windows，`--version 6`，seed `-143551518615525778`）

| 负载 | v0.5.11 | **v0.5.12** | 变化 |
|---|---:|---:|---:|
| CPU default r262144 −10（best / median, 10 次） | 0.124 / 0.125 s | **0.091 / 0.108 s** | best **1.36×** / median 1.16× |
| CPU default r262144 −40（best / median） | 0.124 / 0.127 s | **0.082 / 0.107 s** | best **1.51×** / median 1.19× |
| CPU r1M −10 | 0.874 s（v0.5.8 记录） | **0.721 s**（median 0.758） | **1.21×** |
| CPU r3M −10 | ~7.96 s（同窗 before） | **6.321 s**（median 6.766） | **~1.26×** |
| CPU r10M −10 | 86.1 s（v0.5.8/0.5.11 记录；同窗 before 89.1 s） | **71.49 s** | **1.20×**（同窗 1.24×；12 hits 一致） |
| GPU full −10（同窗口 A/B） | 12.718 s | **11.900 s** | **−0.82 s（−6.4%）** |
| GPU full −40（同窗口 A/B） | 12.327 s | **11.551 s** | **−0.78 s（−6.3%）** |
| GPU r10M −10（同窗口 A/B） | 1.645 s | **1.548 s** | **−5.9%** |
| GPU r3M −10 / default −10 | 0.328 / 0.154 s | **0.324 / 0.153 s** | 噪声内（短搜索仍用 8192 chunk） |

> 数字口径：v0.5.11 列优先采用上一版发布记录/同窗口基线（标注“同窗 before”的为 GPU agent 同窗口交错
> A/B）。本机负载会影响绝对时间；v0.5.12 干净窗口复跑（`_scratch/v0512-clean`）为：CPU default −10
> 0.091/0.108、−40 0.082/0.107、r1M 0.721/0.758、r3M 6.321/6.766、r10M 71.49；GPU full −10
> 11.933、−40 11.572、r10M 1.540、r3M 0.332、default 0.157（best）。
> CPU full-map（约 13 分钟）本轮未重跑；按 r10M 的 1.20–1.24× 估算约 11 分钟级（v0.5.8 记录 802 s）。
> 需要更高 GPU 吞吐仍可 `WF_GPU_CHUNK=8192`（本版 full −10 best 11.244 s，仅归因；默认仍 2048 保流畅）。

## 2. CPU：5 项保留优化（逐位等价 / hits 对拍）

1. **erosion 部分和早退 gate**（`noise263.c` `nz263_get_xz_gate_h` + `density263.c`
   `d263_climate_erosion_gate` + `java263_predictor.cpp`）：
   - 逐 octave 累积 erosion，剩余层上界 `rem = Σ 2·|vf|·B`，`B = 1.10f`；由 gradient 凸组合推出
     universal max 1.0363538 + 6% 余量（另加 1e-3 浮点舍入）→ 可证明不会误拒/误接；
   - `upper < lo` 或 `lower > hi` 立即拒绝；区间完全落在 `[0.55f, 1.30f]` 时早接受（tree 只看 root
     阈值，等价于旧 `eroQ > 5499 && ero in [0.50,1.30]`）；
   - erosion Perlin 8 → 平均 **4.09**（−48.9%）；完整 gate 296→263 ns/cand；仅 fast tier 使用，
     exhaustive（lossless）不经过。
2. **Perlin 微优化**：`PNoise.perm` 256→512 镜像表（hash 查找免 `&0xFF`）；`flerp3` 改等价 pair-by-pair
   表达式树（降寄存器压力）。y0/z0/generic/vol/smeared 全路径一致；perlin 15.4→13.5 ns，
   climate_begin 232→177 ns。
3. **`d263_final_chunk` / `d263_final_col` 角缓存**：每个 (bx,bz) 角的 spline（climate + 3 spline）与
   `jagged`（`yScale==0`，与 y 无关）只算一次，49 个 y 复用。`final_chunk` 5.39→**2.62 ms**，
   `final_col` 0.34→0.168 ms；target `predictSwampHut` 44.6→**33.4 ms**（default 关键路径）。
4. **内联 floor**（SSE2 下 `floor()` 为 CRT 调用）：`|x|<2^31` 用 `(int)` 截断+比较实现精确 floor，
   超界回退 `floor()`；offset gate 206→197 ns/cand。
5. **动态 band 调度**（`java263_search.cpp`）：gx 行切 `workers×8` 个连续 band，worker 用原子计数器
   领取；每 band 仍是一次完整 `searchSwampHutExactVersion`；结果按 worker 合并后按
   `(hpos,x0,z0)` 排序（确定性不变）；progress/cancel 语义保持。`WF_CPU_BANDS=1..32` 可覆盖
   （默认 8；`1` 恢复旧的 1-band/worker 静态分片）。default 不均衡度 2.09→~1.3。
   - 分项归因（agent 同窗）：只内联 floor / +角缓存 / +早退 / +perm-lerp / +动态调度；
     1T：default 0.415→0.336–0.358 s，r1M 5.979→5.250 s。

### CPU 正确性

- `witchfinder_tests.exe` **2617 PASS**（未加/未改测试；含 fast vs exhaustive oracle 3/3 identical、
  11/11 refs、6 个 tree 版本、thread 1/4/12 一致、cancel≈0.001s、throwing callback、exhaustive lossless）；
  对 default/r1M/r3M/r10M 的 fast 搜索：hits **1/1/1/12 全部一致**（r10M 12 行逐条相同）。
- 逐位探针：noise 5 入口 hash 前后一致（generic+planes `2e39f6900f040e2d`、vol `e068a113283eee17`、
  getters `dff3fdbfd1d5288d`）；`d263_final_chunk×17 + final_col×14 + final_get` 的 6,706,176 B dump
  SHA-256 完全一致（`A392D124…FF99`）。
- erosion gate：default 1,048,655 候选 `exactPass=gatePass=51651`、`earlyAccept=51315`、**mismatch=0**；
  r1M 15,258,422 候选模拟 B∈{0.90…1.10}：`falseReject=0 falseAccept=0`（观测 max|perlin|=1.0149）；
  `0.55f<=ero<=1.30f` ⇔ 旧判据 对 16.3M 候选逐一一致。
- 动态调度：default t1/4/12、r1M t4/12 命中一致；多 band 总和/边界/排序/取消语义经测试。
- `witchfinder_java263_probe --selftest` PASS。

### CPU 否定 / 未做

- 跨候选 SIMD（offset 仍占 gate ~66%）是下一个大杠杆（预计 r10M 可到 40–50 s 级），本轮未做（需重写
  noise 4/8-lane + runtime dispatch，风险/工作量过大）；aquifer/carver 未动；exhaustive gate 未动。
- erosion 早退阈值采用**可证明** B=1.10（比 GPU 的 B=0.95 保守，少省 ~4% erosion Perlin，换取严格性）。
- 逐 term 检查比逐 octave 慢（272.7 vs 263.2 ns/cand），保留逐 octave。

## 3. GPU：4 项保留优化（不改 chunk 策略 / 不改结果）

1. **entrance 优化**：`perlin_get` 删除死 wrap 选择链（±30M 世界边界内最大 entrance 坐标 <1e6 ≪
   halfWrap 16.78M，恒等）；`entrance_at` 在 `ce2 <= passThr` 时直接返回（`min(ce2,ent2)`，必过）。
   debug `screenEntrance` 1.47→~1.35 s（去掉 D 的阻塞读后该 debug 字段只含 enqueue，实际 entrance 与
   swamp 重叠；见 §4）。
2. **更强、免费的 low-Y probe**（`dg_final_probe_pass`）：复用已算的 8 个 cell 角点，按与
   `dg_fill_col` 相同的 `value += step` 累加顺序，多检查同一 y-cell 内 `y>=probeY` 的全部列值 + `y0+8`
   （sound：base≤maxY+17 ⇒ 所有 y≥probeY 的 density≤0；逐位相同）。probe time 仍 ~0.018 s；
   probePass −10 14,123→**13,496**（−4.4%）、−40 10,339→**5,972**（−42%）；footBH −10 0.21→0.19 s、
   −40 0.16→0.11 s。
3. **`kBaseheightBatch` 16384→32768**：27,090 列的 63-footprint 收尾从 2 launch→1；finalBH
   0.64→**0.57 s**（−10）/ 0.30 s（−40）；48 MiB device buffer，10GB 卡余量充足。新增 `gpu-bh`
   分段 debug（仅 `WF_GPU_DEBUG`）。
4. **entrance 候选跨 chunk 追加到同一 device buffer**：全局 atomic + `pairCap=min(grid,16,777,216)`
   + kernel 内 `pos<pairCap` 越界 guard + host 末尾 `totalEnt>pairCap` 明确报错（不截断）；
   full-map 每 chunk 的 `pairCount`+`pairs` 两次阻塞读（3364 次）→ 循环后 1 次；
   rawScreen 11.83→**11.09 s**，readPairs ~0.121→0.007 s。
   - 队列仍 in-order、每 chunk 仍读 swampCount；确定性：full −10 两次独立进程 68 行一致，
     −40 两次 11 行一致；候选顺序变化不影响计数/最终排序。
   - **帧率回归**（见 §4）：保留。

### GPU 正确性

- counts 5 负载逐项不变：
  - full −10：`183,945,393 / 658,082 / 106,324 / 859 / 430 / 68`
  - full −40：same first four + `129 / 81 / 11`
  - r10M：`20,441,109 / 73,224 / 11,775 / 97 / 53 / 12`
  - r3M：`1,839,263 / 6,431 / 1,071 / 8 / 3 / 1`
  - default：`13,976 / 58 / 8 / 1 / 1 / 1`
- hits：full −10 68 行、−40 11 行 vs `_scratch/opt-baseline` **missing=0 extra=0**；r10M 12、r3M 1、
  default 1 与改前逐行一致；`--dump` 由 lead 干净复跑再对拍。
- `witchfinder_tests.exe` **2617 PASS**、`witchfinder_java263_probe --selftest` PASS（GPU agent build 与
  lead 合流后均复跑）。

### GPU 否定 / 未保留

- **y=0 / z=0 Perlin 表特化**：host 预计算 ay/az 有 1 ulp 差，改 kernel 内算 ay/az 后 r3M 全量逐位
  对拍 0 mismatch、counts/hash 一致，但 swamp 0.096→0.096（表 load 抵消 ALU）→ 未进生产（仅 scratch）。
- **erosion 每 Perlin 早退**：counts 一致，但负载下无可信计时差异，且单 Perlin `B=0.95` 非已证界 →
  未保留。
- full-map 仍主要受 `screenSwamp` 支配（去掉 D 的 sync 后约 11.1 s 的 swamp+entrance 重叠时间）；
  8192 chunk 仍快约 0.65 s，但为帧率默认保持 2048。

## 4. 帧率回归（默认 chunk 策略不变）

v0.5.12 去掉 per-chunk pair 阻塞读后，用与 v0.5.11 相同的 1280×860、窗口置顶、搜索运行期
`frameSwapped` 探针复测（全图 −10，默认 chunk 2048）：

| 探针 | v0.5.11 | **v0.5.12（两轮）** |
|---|---|---|
| idle（光标移开）avg / p95 / p99 / max | 8.37 / 25 / 25 / 49 ms | **8.34–8.35 / 25 / 25 / 49–58 ms** |
| idle >33 ms / >50 ms | 2 / 0 | **1 / 0–1**（一轮 1 帧 58 ms 抖动） |
| hover 取消按钮（amber 动画）avg / p95 / max | 8.37 / 25 / 49 ms | **8.35 / 25 / 49–50 ms** |
| hover >33 ms / >50 ms | 2 / 0 | **1 / 0** |
| fps | 119.5 | **119.7–119.8** |
| 搜索总耗时（frame probe） | 12.86–12.90 s | **11.97–12.06 s** |

结论：**D 保留**；p95/最大帧间隔与 v0.5.11 同级，默认 2048 的流畅度目标保持，搜索本身更快约 0.8 s。
默认 chunk 策略：长范围 2048；≤250M 网格单元（默认/r1M/r3M）仍 8192；`WF_GPU_CHUNK` 可覆盖。

## 5. 验证汇总

| 项 | 结果 |
|---|---|
| core | **2617 PASS**（v0.5.11 同数，未新增测试；CPU/GPU 新算法覆盖既有 oracle/hits/tests） |
| Java probe | **PASS** |
| UI static | **144 PASS**（137→141 v0.5.11；v0.5.12 +3 条 CPU/GPU 算法防回归断言） |
| i18n | **25 PASS（648 条）**（无新增 UI 文案；版本字符串 v0.5.12） |
| dist smoke | **501 checks / 71 scenarios PASS**（UI 仅版本文案变化；最终 zip 上重跑） |
| 算法对拍 | CPU hits default/r1M/r3M/r10M 1/1/1/12 一致；GPU full 68/11、r10M 12、r3M 1、default 1 一致；CPU 逐位 dump 一致；GPU counts 五负载逐项一致 |
| 人工/探针 | clean benchmark（上表）；frame probe（上表）；`gpu-bh` 归因；`WF_CPU_BANDS` 1/4/8 对比 |

## 6. 报告与复现

- CPU 报告：`_scratch/cpu-opt-v0512/report.md`（`final-cpu.diff`、before/after 原始序列、逐位探针）。
- GPU 报告：`_scratch/gpu-opt-v0512/report.md`（同窗 A/B、counts 表、`state_probe2.patch` 回退快照）。
- 干净复跑输出：`_scratch/v0512-clean/`；hits 对拍脚本 `_scratch/v0512_hitsdiff2.py`；帧探针
  `_scratch/frame_v0511_probe.ps1`（沿用 v0.5.11 探针）。
- 仍保留的调参开关：`WF_CPU_BANDS`（默认 8；1=旧静态）、`WF_GPU_CHUNK`（默认自适应）、
  `WF_GPU_BANDS`（默认 1）；均为 QA/归因用，不改变默认结果。
