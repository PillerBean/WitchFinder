# WitchFinder v0.5.3 — 硬 GPU 策略 + 纯 GPU 收尾

发布日期：2026-12-22（预览版）

v0.5.3 是一次结构性修正，不再采用“GPU 预筛 + CPU 收尾、失败再回退 CPU”的混合策略：

1. **GPU 是硬承诺**：选 GPU 后整条 Java 原生精准档 fast 搜索（预筛 + 收尾）都在 GPU 内完成；
   任何 GPU/OpenCL 错误直接失败，不静默回退 CPU，也不在搜索中改后端。
2. **GPU 不可用/不支持时，开始前就阻止**：完整 OpenCL 预检（设备 + context + 全部内核）通过后
   GPU 开关才可选；不可用则开关禁用并置为关闭；不支持的配置（完全穷举档、GPU + 大范围 Y>0）
   在开始前阻止并显示原因。
3. **GPU 收尾**：GPU 精确 PSL 过滤 → GPU 精确 baseheight（density final_col + aquifer）→
   GPU 精确 RTree start gate → GPU 63 列 footprint baseheight 均值作为 HPos 收尾，输出最终 hits。
   不再把 PSL / baseheight / start gate / HPos / final_get 交给 CPU 逐候选处理。

## 下载

- `WitchFinder-v0.5.3-win64.zip`（Windows 10/11 x64 便携包）
- `WitchFinder-v0.5.3-win64.zip.sha256`

## 1. 硬 GPU 策略（无静默回退）

- `SearchError` 新增 `GpuUnavailable` / `GpuFailure`；GPU 请求失败（预检失败、预筛/PSL/
  baseheight/gate 失败、异常）直接使本次搜索 `failed`，**不再调用 `searchNativeParallel`**。
- `QmlBridge` 启动时在后台做**完整 OpenCL 预检**（fast prefilter + strict PSL/RTree + density
  finalizer 全部编译/加载成功才算可用）；预检期间显示「GPU 检测中…」，已保存的 GPU 偏好会阻止
  开始直到预检结束；预检失败 → GPU 开关禁用且有效关闭（不静默走 CPU）。
- `gpuEnabled` 只能在 `gpuSelectable`（预检通过 + Java 原生精准档 + 非穷举 + 非 farm 模式）
  时打开；`setGpuEnabled(true)` 在不可用/不支持/探测中/运行中被拒绝；运行中不可切换。
- GPU + 完全穷举档 → 开始前 `gpuUnsupportedMode`；不再在 `buildConfig()` 中把 `gpuAccel` 悄悄清 0。
- GPU + `Y 上限 > 0` 且范围 > 20,000 区域 → 开始前 `gpuUnsupportedY`。`Y 上限 ≤ 0` 任意范围
  （含 30,000,000 全图）走 GPU 完整入口；`Y 上限 > 0` 的小范围（如 320-oracle 的 1,600 区域）
  走 generic GPU 收尾路径。
- `searchUsesGpu` 在 start 时按所选模式固定，完成后不再用 `outcome.usedGpu` 翻转；GPU 失败时
  界面保持 GPU 模式并显示「GPU 搜索失败：未回退到 CPU」。
- 文案/日志移除“自动回退 CPU”：GPU 模式成功记「OpenCL GPU 全程搜索（预筛 + 收尾）」；
  GPU 失败记明确错误并建议检查 GPU 状态或**主动**关 GPU 后再用 CPU 搜索。
- Bedrock 按你的要求暂不深入：Bedrock 仍是 CPU-only；GPU 开关在 Bedrock 不参与（不显示 GPU 已开启），
  也不阻止 Bedrock 搜索。GPU 失败不会影响 Bedrock 后续显式 CPU 搜索。

## 2. 纯 GPU 收尾（Java 原生精准档 fast）

完整运行链（以 Y 上限 −10、全图为例）：

1. OpenCL 预筛：候选生成 → erosion → climate → swamp 决策树 → entrance(y=40..60) 低 Y 预筛
   → 657,173 个 entrance 候选（原 183,643,907 swamp）。
2. **GPU 精确 PSL≥56**（strict OpenCL：全表 spline，逐位与 CPU `d263_psl_get` 一致）：
   657,169 快照 → 105,552（5.8 ms）。
3. **GPU 精确 baseheight**（strict density final_col + aquifer263 + 384-y 循环）：
   105,552 个 footprint 中心列 → 850 个 `start_y ≤ maxY+16`；
   每个 baseheight 与 CPU `gate263_baseheight` **逐位一致**（1712 列验证 0 mismatch）。
4. 850 个幸存者：GPU 再算 chunk-centre baseheight + 63 列 footprint baseheight
   （54,400 列）→ GPU 精确 RTree gate（850 → 435，0 mismatch）→ 63 列 baseheight 均值作为
   `meanBase` 收尾。
5. GPU 收尾命中的 `meanBase ∈ [minY, maxY]` 过滤 → **68 hits（HPos −54..−10）**。

精度说明（有意公开的 fast-tier 收尾近似）：

- 真正 exact HPos 是 9 块 chunk 的 carver/surface/spread 后 63 列地形高度均值；GPU 快速收尾使用
  **63 列 `gate263_baseheight` 均值**（不含 carver/surface/spread 的列顶高度）。
- 全图 435 个 gate 通过者：370/435 `meanBase == exact HPos`，其余多在 ±1–3；68 个命中中
  **63/68 Y 完全相同，另 5 个差 1–3**；但用 meanBase 过滤得到 **68/68 hit recall、0 false positive**，
  命中坐标集合与 CPU exact 收尾一致（target + 11 refs 全部保留且 Y 一致）。
- 如需要逐列 exact HPos 和 early-risk flags，请关闭 GPU 使用 CPU 原生精准档；GPU 快速档不计算
  CPU-only early-structure risk flags（`earlyRiskFlags = 0`、`hposRisk = false`）。
- CPU 只做主机编排：footprint 框/中心计算（LCG）、列坐标组装、整型均值/过滤、排序/截断、
  进度/日志/UI；不做逐候选 PSL/baseheight/gate/HPos/final_get 计算。

## 3. GPU 覆盖范围

- Java 原生精准档（fast）+ GPU：
  - `Y 上限 ≤ 0`：任意合法范围（默认到全图 30,000,000）。
  - `Y 上限 > 0`：小范围（区域数 ≤ 20,000）可用 generic GPU 路径；大范围在开始前阻止并提示。
  - 版本：全部 7 个 Java 版本组（RTree gate 全部 6 棵树验证 0 mismatch）。
- 完全穷举档 / Bedrock / farm 模式 / 无可用 GPU：GPU 不参与；Java 穷举档与 GPU 互斥并在开始前阻止。
- 若当前选择的 GPU 配置开始前不被支持（大范围 Y>0 / 穷举档），不会悄悄改用 CPU，而是给出原因并
  由你决定改范围/档位或主动关闭 GPU。

## 4. 验证（本版）

- core：`witchfinder_tests.exe` **ALL TESTS PASSED（2533 checks）**；新增 GPU 硬门禁 / 强制 GPU 失败无回退 /
  PSL/baseheight/gate 端到端；默认范围、Y≤0、Y>0 oracle 320 33/33、7 版本默认范围对拍。
- strict OpenCL 原型对拍：PSL 657,169/657,169 bitwise；spline roots 0/74/103 各 1,000,735 点
  bitwise；RTree 6 树随机 gate 0 mismatch；density final_get 600 点、final_col 1712 列、
  baseheight 1712 列全部 0 mismatch；850 base 候选 gate 435 vs CPU 435、0 mismatch。
- UI static **112 PASS**；i18n **25 PASS**（682 条）；smoke **32 checks / 4 scenarios PASS**（含 GPU
  overlay、`WF_GPU_DISABLE=1` GPU 不可用、completed-known）；probe selftest PASS。
- 性能（RX 6750 GRE / Ryzen 5 5600，干净环境、缓存后）：
  - 默认范围：CPU 0.314 s；GPU 全程 **0.164 s**（benchmark 含唤醒 0.76 s；entrance 58 → PSL 8 → base 1 → gate 1 → hit 1）。
  - 全图 `Y 上限 −40`：GPU 全程 **36.49 s**（benchmark 37.14 s；PSL 105,552 → base 127 → gate 81 → hits 11）。
  - 全图 `Y 上限 −10`：GPU 全程 **35.45 s**（benchmark 36.05 s；PSL 105,552 → base 850 → gate 435 → hits 68）；
    finalizer GPU 部分：PSL 0.013 s、foot baseheight 1.334 s、final baseheight 0.966 s、gate 0.005 s。
  - Y>0 oracle `r=10239, threshold=320`：**33/33 hits**，GPU 全程 0.09 s（benchmark 0.71 s）。
  - 注：多次实测受并发 GPU 占用影响会有 35–61 s 波动；上面为干净环境结果。
- 首次启动完整预检需编译 strict/density OpenCL 程序（约20秒量级，写入二进制缓存后后续启动仅加载）；
  预检在后台进行，界面显示「GPU 检测中…」不冻结。

## 5. 已知边界

- GPU fast 档候选发现仍为 lossy；GPU 收尾的 Y 为 63 列 baseheight 均值近似（见上）。
- GPU fast 档不计算 early-risk flags；exact HPos/风险标记请用 GPU 关闭的 CPU 原生精准档。
- Y 上限 > 0 大范围 GPU 被阻止（generic GPU 收尾需对每个 swamp 候选做 63 列 baseheight）；
  请用 Y ≤ 0 或关闭 GPU 使用 CPU generic 搜索。
- 完全穷举档 CPU-only；Bedrock 覆盖为球壳模型；其他旧边界（旧 era 1 列、stronghold 未 gate、
  Beardifier 等）同前。
- 同线程切换 seed 时 `noise263` 的 BlendedNoise 缓存原未失效（`g_blended_ready` 未清零）；本版修复，
  CPU / GPU 第二次换 seed 的 blended/baseheight 现均逐位一致。
