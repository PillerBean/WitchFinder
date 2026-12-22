# WitchFinder · 低 Y 女巫小屋查找器

面向 Minecraft **Java 版与基岩版**的离线 Windows 桌面工具：按版本精确筛选低 Y 沼泽女巫小屋、
求解 Bedrock 刷怪球壳最大覆盖，并支持真实群系上色地图、`/tp` 命令与 OpenCL GPU 加速。

Windows 10/11 x64 · C++20 · Qt 6.11.2 · CMake · OpenCL 2.0（动态加载，无需 SDK）

## 下载

- **[WitchFinder v0.5.4](https://github.com/PillerBean/WitchFinder/releases/tag/v0.5.4)** — `WitchFinder-v0.5.4-win64.zip`
  - SHA-256 见同目录 `WitchFinder-v0.5.4-win64.zip.sha256`
- 解压**整个目录**后双击 `WitchFinder.exe`；无需 JDK / Python / 安装器。
  请保留 Qt DLL、`WitchFinder\`（QML 元数据）、`i18n\` 与 `WitchFinderBedrock.dll`。

## v0.5.4 亮点

> **v0.5.4 GPU 再提速约 2.1×（结果集不变）**：全图 `Y 上限 −10` 从 **35.5 s → 16.2 s**
> （benchmark 36.0 s → **16.9 s**；hits 68 的坐标与 Y 和 v0.5.3 **完全相同**，11/11 refs 保留）；
> 全图 `Y 上限 −40` 36.5 s → **16.2 s**（hits 11）；默认范围 **0.18 s**；oracle 320 仍 **33/33**。
> 硬 GPU 契约、纯 GPU 收尾与无静默回退均保持不变。

### 这轮快在哪里

- **fast 预筛 float32 化**（保留 3D offset 语义）：`erosion → climate → swamp` 的坐标/Perlin 用
  float32 计算；strict PSL/RTree/density 收尾仍是逐位精确的 double/strict 内核，不受影响。
- **主机预转换 float32 气候表**：climate 的 `off` 预转 float32，`freq` 打包成 `(f, f2)`
  （`f2 = f * (float)NZ_INPUT_FACTOR`），省掉每 Perlin 的 double 载入/转换与每层乘法。
- **去掉多余的 32-band 分段**：那原是为 CPU 后处理重叠而设；纯 GPU 收尾后单次 GPU 扫描更省同步。
- **gate 先于 63 列 baseheight**：先算 chunk-centre baseheight → RTree gate → 只对 gate 通过者算
  63 列 footprint baseheight（全图 final baseheight 0.97 s → 0.62 s）。
- **边界补偿**：float32 对全图边缘极少数临界 swamp 候选会翻转；实测主要影响一条 ridge 上界临界
  命中（`ridge=3988`），对 ridge 中段上界加 **+20** 小裕量（约 0.002）后该命中恢复。默认范围
  58 个 entrance 候选与 double 版**完全一致**，11 refs 全部保留，oracle 320 仍 33/33。
- **fast 预筛的 lossy 边界**：全图 swamp 183,643,907 → **183,945,393**，entrance 657,173 → **658,082**；
  PSL/baseheight/RTree gate/63 列均值仍精确 GPU 收尾，最终 68 hits 与 v0.5.3 **逐项一致**。

> 实测命令：
> `build\bin\Release\witchfinder_tests.exe --benchmark --version 6 --seed -143551518615525778 --center-x 0 --center-z 0 --radius 30000000 --threads 12 --threshold -10 --gpu`

## v0.5.3 亮点 — 硬 GPU 契约 + 纯 GPU 收尾

> **v0.5.3 硬 GPU 策略**：选 GPU = 硬承诺。Java 原生精准档 fast 搜索的**预筛 + 收尾全部在 GPU 内完成**：
> 候选/entrance 预筛 → 精确 PSL≥56 → 精确 baseheight（density final_col + aquifer）→ 精确 RTree
> start gate → 63 列 footprint baseheight 均值收尾。**GPU 失败直接报错终止，不静默回退 CPU**；
> GPU 不可用/不支持的档位或大范围 Y>0 在开始前就禁用/阻止，不会搜索中降级。

### GPU 全程搜索（严格模式，无默认回退）

- **选 GPU 前先完整预检**：设备 + OpenCL context/queue + fast 预筛 + strict PSL/RTree + density
  收尾内核全部编译/加载成功才算可用。预检在后台进行（界面显示「GPU 检测中…」），失败则 GPU 开关
  禁用且有效关闭；`gpuEnabled` 不可在不可用/不支持/探测中/运行中被设为 true。
- **GPU 收尾链**（Java 原生精准档 fast，Y 上限 ≤ 0；任意合法范围到 30,000,000 全图）：
  `候选生成 → erosion → climate → swamp 决策树 → entrance(40..60) → 精确 PSL≥56 →
  exact baseheight（density final_col + aquifer）→ exact RTree start gate →
  63 列 footprint baseheight 均值（≈HPos）→ hits`。
- **覆盖**：`Y 上限 ≤ 0` 任意范围；`Y 上限 > 0` 仅小范围（≤20,000 区域，generic GPU 收尾）。
  GPU 与完全穷举档互斥且开始前阻止；Bedrock 目前仍 CPU-only、不使用 GPU 开关（后续单独处理）。
- **不静默回退**：GPU 预筛/PSL/baseheight/gate/收尾任一步失败 → `GpuFailure`，本次搜索失败、
  `searchUsesGpu` 保持 true、日志提示「未回退到 CPU」。GPU 失败后可用 CPU 的唯一方式是用户**主动**
  关闭 GPU 后重新搜索。
- **精度边界**：GPU 收尾用 63 列 `gate263_baseheight` 均值近似 exact HPos（全图 68 hits 中 63 个 Y
  完全相同、其余差 1–3；命中坐标集合 68/68 一致、0 误报）；GPU fast 档不计算 CPU-only
  early-risk flags。需要逐列 exact HPos / 风险标记时，请关闭 GPU 用 CPU 原生精准档。
- **首次启动**：完整预检会编译 fast/strict/density 程序（首次数秒至十余秒，写入
  `%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\` 后后续启动加载缓存）；预检在后台进行，
  不冻结窗口；预检完成前已保存的 GPU 偏好会阻止开始（显示「GPU 检测中…」）。
- GPU 开关默认偏好开启（fresh profile，`search/gpuEnabled`），但只在预检成功后生效；可在
  GPU 状态页 / 设置页 / 侧栏关闭。GPU 风扇只在搜索运行时旋转。

| 场景（RX 6750 GRE 10GB / Ryzen 5 5600） | CPU 12T | GPU 全程 |
|---|---:|---:|
| 默认范围 1,050,625 区域（threshold −10） | **0.314 s** | **0.18 s**（benchmark 含唤醒 0.85 s） |
| oracle 1,600 区域，Y≤320（generic GPU） | — | **0.11 s**（33/33 hits；benchmark 0.80 s） |
| 全图 13,733,027,344 区域，Y ≤ −40 | 约 57 min | **16.2 s**（hits 11，gate 81，benchmark 16.9 s） |
| 全图 13,733,027,344 区域，Y ≤ −10 | — | **16.2 s**（hits 68，gate 430，benchmark 16.9 s） |

> 全图 GPU 为纯 GPU 收尾（含 105k foot baseheight + 28k final baseheight）；首次预检/无缓存会额外变慢。
> 实测命令：
> `build\bin\Release\witchfinder_tests.exe --benchmark --version 6 --seed -143551518615525778 --center-x 0 --center-z 0 --radius 30000000 --threads 12 --threshold -10 --gpu`

### 全部 7 个 Java 版本组原生精确档

- 26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、26.4 均使用自研 native 引擎：
  逐版本真实 RTree / 群系门 + 共享精确地形 / carver / aquifer / 高度图 + exact start gate / HPos。
- 26.4 高度已 288,000/288,000 与 Oracle 一致；旧 era 仍有 1/288,000 列残余。
- **原生精准档（默认）**：GPU 全程或 CPU fast 预筛 + native exact 预测；候选发现是 **lossy**，可能漏候选。
- **完全穷举档**：枚举全部 placement candidate，仅用 lossless `gate263_precheck` 修枝；不保证速度但
  **不会漏候选**（CPU-only，带 ETA、>60s 确认与大范围保护）。
- 11 个公开参考点（26.2）exact 11/11；默认种子 target `(15008, −54, −2784)` 在 7 组一致。
- CPU 原生精准档的 early-structure / Beardifier 只提供保守 risk flags（`hposRisk()` / `--certified-only`），
  未逐列写回 HPos；stronghold 未 gate。GPU fast 档不计算这些 flags。结果请进游戏确认。

### 界面 / 国际化

- 真实 GPU 状态面板：设备名、完整预检状态（探测中 / 可用 / 不可用原因）、是否 GPU 全程搜索、
  当前档位是否支持 GPU 与明确的 GPU 失败提示；Settings / 侧栏 / Help 文案同步。
- Bedrock 刷怪球壳覆盖（17 组，96 格限制仅旧 3 组 D≥6 建模）、真实群系上色地图、
  可调中心 / 半径 / Y 范围 / 最大结果数、`/tp` 复制、完全穷举档保护与 ETA。
- 英文 / 繁体中文 682 条外部 `.qm` 翻译；主题切换、检查更新（GitHub Releases）。

## 快速开始

1. 解压 `WitchFinder-v0.5.4-win64.zip`，双击 `WitchFinder.exe`。
2. 默认 Java 26.4、种子 `-143551518615525778`、中心 0/0、半径 262144 → 命中 `(15008, −54, −2784)`，
   复制 `/tp 15008 -54 -2784`。
3. 在「设置 → 后端与 GPU」或侧栏确认 GPU 状态；全图搜索可将半径设为 `30000000`。
   GPU 不可用时开关禁用；搜索中 GPU 失败会报错且不会自动改用 CPU（可主动关 GPU 后用 CPU 重搜）。
4. Bedrock：平台选「基岩版」、版本 `26.60–26.71`、种子 `12345`、半径 30000、D=8 可得到覆盖方案。
5. 操作与界面说明：[docs/USAGE.md](docs/USAGE.md)。

## 准确性与边界（先读）

- **fast 档 lossy**：GPU / CPU 快速预筛不保证穷尽；已知公开参考点 / Oracle 范围已对拍，
  任意未知 seed 不能保证与穷举档完全一致。
- **GPU fast 预筛**：v0.5.4 的 float32 swamp 预筛是 lossy fast 档的一部分；默认范围 entrance 集与
  double 版一致，全图 counts 有约 0.16% 的临界差异，但 68 hits 坐标/Y 与 v0.5.3 完全相同、11/11 refs 保留。
- **GPU fast 收尾**：Y 使用 63 列 `gate263_baseheight` 均值近似 exact HPos（全图 68 命中中
  63 个 Y 完全相等、另 5 个差 1–3；命中坐标集合与 CPU exact 收尾 68/68 一致、0 误报）；
  GPU fast 档不计算 CPU-only early-risk flags。需要 exact HPos / flags 请关闭 GPU 用 CPU 原生精准档。
- **GPU 硬模式**：GPU 失败不会回退 CPU；GPU 不可用/不支持（完全穷举档、Y>0 大范围）在开始前阻止。
  `Y 上限 ≤ 0` 任意合法范围走 GPU 完整预筛+收尾；`Y 上限 > 0` 仅小范围（≤20,000 区域）。
- **exhaustive 档**：CPU-only，不适用于全图；完全穷举全图不可实际完成。
- **Beardifier / camp / trial 等**未逐列写回 HPos；flagged 候选不是 certified exact。
- **旧 era 1 列高度边界**：287,999/288,000 列一致；26.4 为 288,000/288,000。
- **Bedrock 覆盖**为球壳几何模型，不是 BDS oracle；1.20–1.20.41 子集 96 格限制未建模。
- 占位功能（种子列表批量筛选、农场规划、真实生成验证、范围预设档等）仍为预览 / 规划中。

## 验证摘要（v0.5.4）

| 检查 | 结果 |
|---|---|
| core 回归 | `witchfinder_tests.exe` **ALL TESTS PASSED（2533 checks）** |
| Java probe | `witchfinder_java263_probe --selftest` PASS |
| 公开参考点 / Oracle | 11/11 refs exact；3 个 fast-vs-exhaustive oracle 范围 identical（1 / 33 / 1） |
| GPU vs CPU | 默认范围 / Y≤0 / oracle 320（generic GPU 33/33）hits 一致；强制 GPU 失败不回落 CPU；GPU+穷举拒绝 |
| GPU 收尾对拍 | PSL 657,169/657,169 bitwise；final_col 1,744 列、baseheight 1,744 列、RTree 850→435 全 0 mismatch |
| float32 快筛 | 默认 13,976 swamp / 58 entrance（与 double 版 58/58 相同）；r3M 1,839,263 / 6,431；全图 183,945,393 / 658,082；oracle 33 |
| 全图计数 | Y≤−40：entrance 658,082 → PSL 106,324 → base 129 → gate 81 → hits 11；Y≤−10：→ base 859 → gate 430 → hits 68 |
| 全图结果集 | v0.5.4 与 v0.5.3 的 68 hits 坐标/Y **完全一致**（含 11/11 refs；v0.5.3 计数 183,643,907→657,173→105,552→850→435→68） |
| UI / i18n | UI static 112 PASS；i18n 25 PASS；GPU overlay / GPU 不可用 / completed smoke（32 checks, 4 scenarios）PASS |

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

- [docs/release-notes-v0.5.4.md](docs/release-notes-v0.5.4.md) — 本版发布说明（v0.5.0 说明见 `docs/release-notes-v0.5.0.md`）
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
