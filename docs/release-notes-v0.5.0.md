# WitchFinder v0.5.0 — OpenCL GPU 加速 + 全 7 组 Java 原生精确档

发布日期：2026-12-21（预览版）

本版在 v0.4.0 的 Java 26.3 原生引擎基础上，完成 **全部 7 个 Java 版本组的原生精确档**、
**OpenCL GPU 预筛接入** 与 **CPU/GPU 性能优化**：全图（13.73B 区域）从 v0.4.0 的
234.74 s 降到 **33.82 s**，默认范围 CPU 从 0.65 s 降到 **0.314 s**，并新增真实的 GPU 状态/开关面板。

## 下载

- `WitchFinder-v0.5.0-win64.zip`（Windows 10/11 x64 便携包，解压后双击 `WitchFinder.exe`）
- `WitchFinder-v0.5.0-win64.zip.sha256`

> 便携包需要保留整个目录：Qt DLL、`WitchFinder\` QML 元数据、`i18n\`、`WitchFinderBedrock.dll`。
> 无需 JDK / Python / 安装器；OpenCL 加速使用系统显卡驱动提供的 `OpenCL.dll`，不随包分发显卡驱动。

## 重点

### 1. OpenCL GPU 预筛（Java 原生精准档，Y 上限 ≤ −40）

- GPU 端（`src/core/gpu/java263_opencl.*`，内核内嵌于 `java263_opencl_kernel.hpp`）：
  候选生成 → erosion → climate → 9 叶 swamp 决策树 → 高 Y entrance 探针 → 候选压实；
  再用 CPU 做 PSL ≥ 56、footprint 中心 baseheight、精确 start gate / HPos。
- 只在 **Java 原生精准档（lossy fast 档）且 `lowYThreshold <= -40`** 时启用；Bedrock、完全穷举档、
  Y 上限 > −40、无可用 OpenCL / 内核失败时自动回退 CPU。GPU 开关默认开启（fresh profile），
  可在 GPU 状态页 / 设置页关闭；`search/gpuEnabled` 持久化。
- 32 个 gz band 做 GPU 扫描与 CPU 后处理流水重叠；CPU 后处理线程上限 8，避免和 GPU 抢 CPU。
- 内核二进制缓存：`%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\`（首次编译 ~1.7 s，
  后续新进程加载 ~0.65 s；同一进程重复搜索 ~0.06 s）。
- 目标机 **RX 6750 GRE 10GB / Ryzen 5 5600** 实测：
  - 全图 **13,733,027,344 区域 → 33.82 s**（hits=10，gatePasses=81，swamp=183,643,907）
  - 默认范围 1,050,625 区域：GPU 缓存后 **0.058 s**；新进程冷启动 1.71 s / 磁盘缓存后 0.647 s
  - 默认范围 CPU 12T：**0.314 s**（单线程 1.364 s）
  - 15,272,464 区域 CPU 12T：**3.80 s**（旧 9.25 s）→ CPU 全图约 57 min
- 与 CPU 对拍：默认范围 7 个 Java 版本组 GPU/CPU hits 一致；11/11 公开参考点 exact；
  2 个 `-40` oracle 范围一致；fast-math 与普通构建全图 swamp/entrance/gate/hit 计数一致。
  极端未知 seed 下 fast/GPU 预筛仍为 lossy 候选发现，不保证与穷举档逐个相同。

### 2. 全部 7 个 Java 版本组走 native 精确引擎

- 版本组：26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、26.4。
- 逐版本真实 RTree（26.3/26.4 19 叉，其余 6 叉）；26.4 高度已 288,000/288,000 与 Oracle 一致；
  仅旧 era 仍留 1/288,000 列高度边界。
- 原生精准档（默认）：fast 预筛（GPU 可用时用 GPU，否则 CPU）+ native exact gate / HPos；
  完全穷举档：逐 placement candidate 仅用 lossless precheck，CPU-only，带 ETA / 大范围保护。
- 11 个公开参考点（26.2）exact 11/11；默认范围 target `(15008, −54, −2784)` 7 组一致。

### 3. UI / 状态 / 国际化

- GPU 面板显示真实设备（如 `gfx1031`）、可用/不可用、当前/上次搜索是否使用 GPU 预筛；
  搜索完成日志提示「加速后端：OpenCL GPU 预筛 · CPU 精确收尾」或回退提示。
- GPU overlay 文案与布局更新；Settings 后端状态、侧栏硬件面板、Help 文案同步；
  新增 37 条英文 / 繁体中文翻译（共 681 条）。

## 验证（本版）

- `witchfinder_tests.exe`：**2521 checks PASS**（含 GPU fast vs CPU、回退、oracle、取消/进度）。
- `witchfinder_java263_probe --selftest`：PASS。
- UI static **102 PASS**；i18n **25 PASS**；dist 新包 GPU overlay/completed UI smoke 通过。
- 全图 / 默认范围 / oracle / 参考点数据见上；`-40` 两个 oracle 范围 fast=exhaustive=1。

## 已知边界（请先读）

- **精度档**：原生精准档的候选发现是 **lossy**（可能漏候选）；完全穷举档才保证不漏 placement candidate。
  两者共用同一精确预测器；Beardifier / camp / trial 等只做 conservative risk flag，未逐列写回 HPos，
  flagged 候选不是 certified exact；stronghold 未 gate；结果请进游戏确认。
- **GPU 加速范围**：仅 Java 原生精准档且 Y≤−40；GPU 预筛为 fast 档优化，**不是**穷举档的替代。
  全图 33.8 s 是目标机单次实测；更慢硬件、首次编译或无缓存会变慢。CPU 全图约 57 min，仍远慢于 GPU。
- **旧 era 1 列高度残余**：旧 era 高度 287,999/288,000；26.4 已 exact。
- **Bedrock**：覆盖为刷怪球壳几何模型（96 格限制仅 1.16–1.17.41 / 1.18 / 1.19 且 D≥6 已建模；
  1.20–1.20.41 子集未建模），不模拟真实刷怪与地形；非 BDS oracle。
- 其他占位功能（种子列表批量筛选、农场规划、真实生成验证、范围预设档等）仍为预览 / 规划中。

## 许可

原创代码 PolyForm Noncommercial 1.0.0；cubiomes / cubiomes-bedrock（MIT）、Qt 6、Khronos OpenCL
Headers（Apache-2.0，仅编译期头文件）等许可见 `THIRD_PARTY_NOTICES.md` 与 `licenses/`。
