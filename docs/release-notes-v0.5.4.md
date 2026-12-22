# WitchFinder v0.5.4 — GPU 再提速约 2.1×（float32 快筛 + 预转换表 + 收尾重排）

发布日期：2026-12-22
上一版：v0.5.3

这一版只做 GPU 性能优化，**硬 GPU 契约、纯 GPU 收尾、无静默 CPU 回退、Y>0 大范围阻止、Bedrock
CPU-only 等规则全部保持不变**；`hits` 结果集与 v0.5.3 完全相同。

## 实测（RX 6750 GRE 10GB / Ryzen 5 5600，缓存后）

| 场景 | v0.5.3 | **v0.5.4** |
|---|---:|---:|
| 全图 13.73B 区域，Y≤−10（hits 68） | 35.45 s（benchmark 36.05 s） | **16.21 s（benchmark 16.90 s）** |
| 全图 13.73B 区域，Y≤−40（hits 11） | 36.49 s（benchmark 37.14 s） | **16.19 s（benchmark 16.92 s）** |
| 默认范围 1,050,625 区域，threshold −10 | 0.164 s（benchmark 0.76 s） | **0.18 s（benchmark 0.85 s）** |
| oracle 1,600 区域，Y≤320 | 0.09 s（33/33；benchmark 0.71 s） | **0.11 s（33/33；benchmark 0.80 s）** |

全图 Y≤−10 的阶段耗时（WF_GPU_DEBUG）：

- `screenSwamp` **31.51 s → 12.18 s**（约 2.6×）
- `screenEntrance` 1.09 s → 1.15 s
- `pslSec` 0.013 → 0.015 s；`footBH` 1.334 → 1.374 s；`finalBH` 0.966 → **0.615 s**；`gateSec` 0.005 → 0.003 s
- `rawScreen` 33.10 s → **14.20 s**；`total` 35.45 s → **16.21 s**

## 改了什么

### 1. fast 预筛 float32 化（保留 3D offset 语义）

- `erosion → temperature → ridge → continentalness → swamp` 的坐标与 Perlin 用 float32 计算；
  `perlin3_get` / `nz3_get` 是新的 float32 路径，原 double `perlin_get`/`nz_get` 仍供 entrance 与
  strict 收尾使用。strict PSL≥56、RTree gate、density final_col/aquifer/baseheight 完全未动，仍逐位精确。
- **关键修正**：`erosion_gate_lazy` 的 `szf` offset noise 是 **3D 调用**（`y = bx*0.25`，不是 0）。
  保留该 3D 语义后，默认范围 entrance 与 double 版 58/58 完全一致，target `(15008,−54,−2784)` 保留；
  若误做成 2D，会改掉 5.3% 候选并丢 target。
- 结果（已验证）：默认范围 swamp 13,951 → 13,976，entrance 58 → 58（集合完全相同）；r3M swamp
  1,836,325 → 1,839,263、entrance 6,423 → 6,431；全图 swamp 183,643,907 → 183,945,393、
  entrance 657,173 → 658,082；oracle 320 仍 33/33 且 swamp/entrance digest 与 double 版一致。

### 2. 主机端预转换 float32 气候表 + 打包 (f, f2)

- `buildNoiseBuffers` 把 climate 的 `off` 预转 float32；`freq` 打包成 `(f, f2)` float 对，
  其中 `f2 = f * (float)NZ_INPUT_FACTOR`（与原来 kernel 内对 f32 的表达式完全相同）。
- kernel 不再每 Perlin 读 3 个 double + 3 次转换，也不再每层转换 freq 与计算 f2。
- 该优化**逐位等值**：r3M float表 vs double表均为 1,839,263 / 6,431 / hash 相同；默认 13,976 / 58；
  oracle 33 相同。r3M 单独测得 swamp 0.158 → **0.121 s**（−23.4%，5/5 轮）；全图 screenSwamp
  15.9 → **12.18 s**。

### 3. 收尾与主机侧小优化

- **去掉 32-band 分段**：原为 GPU 扫描 / CPU 后处理重叠而设；纯 GPU 收尾后 32 次 `screen` 调用只
  增加重复 setup 与同步。现在默认单次 GPU 扫描（`WF_GPU_BANDS` 仍可调）。
- **gate 先于 63 列 baseheight**：先对 baseheight 幸存者算 chunk-centre baseheight → RTree gate →
  只对 gate 通过者算 63 列 footprint baseheight（全图从 54,400 列降到约 28,255 列），final baseheight
  0.966 → **0.615 s**。
- 计数清零写入改非阻塞（同队列顺序保证正确）；新增 `WF_GPU_DEBUG` 的 `screenSwamp` /
  `screenEntrance` 分段耗时。

### 4. float32 临界边界的补偿

- 全图边缘的极少数 swamp 候选在 float32 下会翻转。对照 v0.5.3 的 68 hits，唯一丢失的是
  `(-17653456, −21, 29836368)`：ridge = 0.3988542（3988），距中段上界 4000 仅 12/10000。
- 对 ridge 中段**上界**加 **+20** 小裕量（4000 → 4020）后该命中恢复；上界放宽只增加很少候选
  （全图 entrance 657,008 → 658,082；默认范围 entrance 仍 58/58 与 double 版一致）。
- 最终全图 Y≤−10：swamp 183,945,393 → entrance 658,082 → PSL 106,324 → base 859 → gate 430
  → **hits 68**；68 个命中的坐标与 Y 与 v0.5.3 **逐项完全相同**，11/11 公开 refs 保留；oracle 320 仍 33/33。
- 全图 Y≤−40：entrance 658,082 → PSL 106,324 → base 129 → gate 81 → **hits 11**（refs 全部保留）。
- 说明：float32 是 **lossy fast 档**的一部分；其他未知 seed 的 fast 预筛本来就不能保证与 double fast /
  穷举档逐候选一致。需要逐列 exact HPos / early-risk flags 时仍应关闭 GPU 用 CPU 原生精准档。

## 测试

- `witchfinder_tests.exe`：**ALL TESTS PASSED（2533 checks）**（含强制 GPU 失败不回落 CPU、
  no-GPU 拒绝、GPU+穷举拒绝、高 Y oracle 33/33、默认/Y≤0 GPU-CPU 对拍）。
- `tests/test_ui_static.ps1`：**112 PASS**；`tests/test_i18n.ps1`：**25 PASS**（682 条）；
  `tests/test_ui_smoke.ps1`：**32 checks / 4 scenarios PASS**（初始、GPU overlay、GPU 不可用、
  completed-known）；`witchfinder_java263_probe --selftest` PASS。
- 全图对拍：68 hits 坐标/Y 与 v0.5.3 `--dump` 结果 0 diff；11/11 refs 保留；默认 target Y=−54。

## 未变 / 已知边界

- GPU 失败仍直接报错（`GpuFailure`），不回退 CPU；GPU 不可用/穷举档/大范围 Y>0 仍在开始前阻止。
- GPU fast 的 Y 仍是 63 列 `gate263_baseheight` 均值近似 exact HPos（68 hits 中 63 个 Y 精确、
  5 个差 1–3），且不计算 CPU-only early-risk flags。
- 未做 carver/surface/spread 后的 exact HPos 逐列计算（如需请关闭 GPU 用 CPU 精准档）。
- Bedrock 仍 CPU-only、未参与 GPU；本轮未改 Bedrock 行为。
- 其他旧边界同 v0.5.3。
