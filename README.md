# WitchFinder · 低 Y 女巫小屋查找器

面向 Minecraft **Java 版与基岩版**的离线 Windows 桌面工具：按版本精确筛选低 Y 沼泽女巫小屋、
求解 Bedrock 刷怪球壳最大覆盖，并支持真实群系上色地图、`/tp` 命令与 OpenCL GPU 加速。

Windows 10/11 x64 · C++20 · Qt 6.11.2 · CMake · OpenCL 2.0（动态加载，无需 SDK）

## 下载

- **[WitchFinder v0.5.2](https://github.com/PillerBean/WitchFinder/releases/tag/v0.5.2)** — `WitchFinder-v0.5.2-win64.zip`
  - SHA-256 见同目录 `WitchFinder-v0.5.2-win64.zip.sha256`
- 解压**整个目录**后双击 `WitchFinder.exe`；无需 JDK / Python / 安装器。
  请保留 Qt DLL、`WitchFinder\`（QML 元数据）、`i18n\` 与 `WitchFinderBedrock.dll`。

## v0.5.2 亮点

> **v0.5.2 修复**：GPU 开关对 Java 原生精准档的所有 Y 上限生效；**Y ≤ 0 由 GPU 完成完整低 Y
> 预筛**（含 entrance），不再在 −10 等设置下把大量 final_get/baseheight 交给 CPU；更高 Y 由
> GPU 预筛 swamp 候选、CPU 收尾。GPU 风扇只在搜索运行时转动；主界面移除红框内的精度提示与
> 范围摘要，并把黄框「低 Y 筛选」简化为「搜索档」两档切换（详情在帮助/条件说明中）。
> 复现你的设置：`radius=30,000,000, Y 上限=−10` 全图 GPU 实测 **35.08 s / 68 hits**（HPos −54..−10）。

### OpenCL GPU 预筛 + 全图 33.8 秒

- Java 原生精准档（默认）开启 GPU 时，自动用 OpenCL 做候选预筛（Y 上限 ≤ 0 完成含
  entrance 的完整低 Y 预筛；Y 上限 > 0 返回 all swamp 候选，再由 CPU 做 final_get/baseheight）：
  `候选生成 → erosion → climate → 9 叶 swamp 决策树 → 高 Y entrance 探针 → 候选压实`，
  再由 CPU 做 `PSL ≥ 56 → footprint 中心 baseheight → 精确 start gate / HPos`。
- 32 个 gz band 让 GPU 扫描与 CPU 后处理流水重叠；GPU 筛选使用 4×8 workgroup，
  swamp 判定按噪声成本重排并做 erosion 分层早退 / entrance 早退。
- Bedrock、完全穷举档，或没有可用 OpenCL / 内核失败时自动回退 CPU。
  GPU 开关默认开启（fresh profile，`search/gpuEnabled`），可在 GPU 状态页 / 设置页关闭。
- 首次内核编译结果写入 `%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\`；首次搜索约 1.7 s，
  新进程命中缓存约 0.65 s，同一进程后续搜索约 0.06 s。

| 场景（RX 6750 GRE 10GB / Ryzen 5 5600） | CPU 12T | GPU |
|---|---:|---:|
| 默认范围 1,050,625 区域 | **0.314 s**（单线程 1.364 s） | **0.058 s** 缓存后（首次冷启动 1.71 s） |
| 15,272,464 区域 | **3.80 s**（旧 9.25 s） | — |
| 全图 13,733,027,344 区域 | 外推约 57 min | **33.82 s**（hits=10，gatePasses=81） |

> 全图 33.8 s 为目标机单次实测；更慢的 GPU / CPU、首次编译或无缓存会变慢。
> 实测命令：
> `build\bin\Release\witchfinder_tests.exe --benchmark --version 6 --seed -143551518615525778 --center-x 0 --center-z 0 --radius 30000000 --threads 12 --threshold -40 --gpu`

### 全部 7 个 Java 版本组原生精确档

- 26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、26.4 均使用自研 native 引擎：
  逐版本真实 RTree / 群系门 + 共享精确地形 / carver / aquifer / 高度图 + exact start gate / HPos。
- 26.4 高度已 288,000/288,000 与 Oracle 一致；旧 era 仍有 1/288,000 列残余。
- **原生精准档（默认）**：GPU/CPU fast 预筛 + native exact 预测；候选发现是 **lossy**，可能漏候选。
- **完全穷举档**：枚举全部 placement candidate，仅用 lossless `gate263_precheck` 修枝；不保证速度但
  **不会漏候选**（CPU-only，带 ETA、>60s 确认与大范围保护）。
- 11 个公开参考点（26.2）exact 11/11；默认种子 target `(15008, −54, −2784)` 在 7 组一致。
- early-structure / Beardifier 只提供保守 risk flags（`hposRisk()` / `--certified-only`），
  未逐列写回 HPos；stronghold 未 gate。结果请进游戏确认。

### 界面 / 国际化

- 真实 GPU 状态面板：设备名、可用性、当前 / 上次搜索是否使用 GPU 预筛，以及搜索日志中的
  加速后端 / 自动回退提示；Settings / 侧栏 / Help 文案同步。
- Bedrock 刷怪球壳覆盖（17 组，96 格限制仅旧 3 组 D≥6 建模）、真实群系上色地图、
  可调中心 / 半径 / Y 范围 / 最大结果数、`/tp` 复制、完全穷举档保护与 ETA。
- 英文 / 繁体中文 681 条外部 `.qm` 翻译；主题切换、检查更新（GitHub Releases）。

## 快速开始

1. 解压 `WitchFinder-v0.5.2-win64.zip`，双击 `WitchFinder.exe`。
2. 默认 Java 26.4、种子 `-143551518615525778`、中心 0/0、半径 262144 → 命中 `(15008, −54, −2784)`，
   复制 `/tp 15008 -54 -2784`。
3. 在「设置 → 后端与 GPU」或侧栏确认 GPU 状态；全图搜索可将半径设为 `30000000`。
   若 GPU 不可用会自动回退 CPU。
4. Bedrock：平台选「基岩版」、版本 `26.60–26.71`、种子 `12345`、半径 30000、D=8 可得到覆盖方案。
5. 操作与界面说明：[docs/USAGE.md](docs/USAGE.md)。

## 准确性与边界（先读）

- **fast 档 lossy**：GPU / CPU 快速预筛不保证穷尽；已知公开参考点 / Oracle 范围已对拍，
  任意未知 seed 不能保证与穷举档完全一致。
- **exhaustive 档**：CPU-only，不适用于全图；完全穷举全图不可实际完成。
- **Beardifier / camp / trial 等**未逐列写回 HPos；flagged 候选不是 certified exact。
- **旧 era 1 列高度边界**：287,999/288,000 列一致；26.4 为 288,000/288,000。
- **Bedrock 覆盖**为球壳几何模型，不是 BDS oracle；1.20–1.20.41 子集 96 格限制未建模。
- 占位功能（种子列表批量筛选、农场规划、真实生成验证、范围预设档等）仍为预览 / 规划中。

## 验证摘要（v0.5.2）

| 检查 | 结果 |
|---|---|
| core 回归 | `witchfinder_tests.exe` **ALL TESTS PASSED（2525 checks）** |
| Java probe | `witchfinder_java263_probe --selftest` PASS |
| 公开参考点 / Oracle | 11/11 refs exact；3 个 fast-vs-exhaustive oracle 范围 identical（1 / 33 / 1） |
| GPU vs CPU | 7 个版本默认范围 hits 一致；oracle `-40` 范围一致；回退 / 高 Y / 穷举档测试通过 |
| 全图计数 | swamp 183,643,907 → entrance 657,173 → PSL 105,552 → base 127 → gatePasses 81 → hits 11 |
| UI / i18n | UI static 102 PASS；i18n 25 PASS；GPU overlay/completed smoke PASS |

研究文档：[opencl-gpu-feasibility.md](docs/research/opencl-gpu-feasibility.md)、
[cpu-full-map-limit.md](docs/research/cpu-full-map-limit.md)、
[java-versions-oracle-reuse.md](docs/research/java-versions-oracle-reuse.md)。

## 构建（Windows）

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH=C:\Qt\6.11.2\msvc2022_64
cmake --build build --config Release --parallel
build\bin\Release\witchfinder_tests.exe
powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
```

产物：`dist\WitchFinder\`、`dist\WitchFinder-v<version>-win64.zip` 与 `.sha256`（版本取自 `CMakeLists.txt`）。
构建需要 MSVC（VS 2026）、CMake、Qt 6.11.2 `msvc2022_64`；运行时 OpenCL 通过系统 `OpenCL.dll`
动态加载（编译期只用到 `third_party/opencl/CL` 头文件，无需安装 OpenCL SDK）。

## 文档

- [docs/release-notes-v0.5.2.md](docs/release-notes-v0.5.2.md) — 本版发布说明（v0.5.0 说明见 `docs/release-notes-v0.5.0.md`）
- [CHANGELOG.md](CHANGELOG.md) — 完整变更历史
- [docs/USAGE.md](docs/USAGE.md) — 使用教程
- [docs/research/README.md](docs/research/README.md) — 研究 / 验证索引
- [src/core/worldgen/java263/README.md](src/core/worldgen/java263/README.md) — native Java 模块说明
- [GitHub Wiki](https://github.com/PillerBean/WitchFinder/wiki) — 首页、精度边界、构建与 FAQ

## 许可与致谢

原创代码 **PolyForm Noncommercial License 1.0.0**（[LICENSE](LICENSE)），Copyright 2026 PillerBean (Guodong)。
第三方：cubiomes（MIT，Java 群系 / RTree 表与参考）、cubiomes-bedrock（MIT，独立 DLL）、
Qt 6（LGPLv3/GPLv3/商业）、Khronos OpenCL Headers（Apache-2.0，仅编译期）、SlimeFinder（UI/调色板改编）。
完整声明：[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)、[licenses/](licenses/)。
