# WitchFinder · 低 Y 女巫小屋查找器

面向 Minecraft **Java 版与基岩版**的离线 Windows 桌面工具：查找低 Y 沼泽女巫小屋、做 Bedrock 刷怪球壳最大覆盖，
并以 **Java 26.3 字节码级 native exact 引擎**做精确地形 / start gate / HPos 预测。

[![Release](https://img.shields.io/github/v/release/PillerBean/WitchFinder)](https://github.com/PillerBean/WitchFinder/releases/latest)
[![License](https://img.shields.io/badge/license-PolyForm%20Noncommercial%201.0.0-blue)](LICENSE)
Windows 10/11 x64 · C++20 · Qt 6.11.2 · CMake

## 下载

- **[WitchFinder v0.4.0](https://github.com/PillerBean/WitchFinder/releases/tag/v0.4.0)** — `WitchFinder-v0.4.0-win64.zip`
  （SHA256：`C604C16B781EDB79B2972496722D402BC2E0C7531F8589023BFE3B60F9E7FA04`）
- 解压**整个目录**后双击 `WitchFinder.exe`；无需 JDK / Python / 安装器。请勿只移动 exe（需保留 Qt DLL 与 `WitchFinder\`、`i18n\`、`WitchFinderBedrock.dll`）。

## v0.4.0 亮点：Java 26.3 native exact

- **自研 26.3 精确链路**（`src/core/worldgen/java263/`）：float32 噪声 / 密度、两阶段 carver、column/chunk Aquifer、
  Material + BiomeManager zoom、跨 chunk water spread → 生成期高度图；`gate263` + 19 叉 RTree + `getBaseHeight`。
- **精确预测**：`predictSwampHut` → start_y、朝向、63 列 HPos、BB、spawn box；`searchSwampHutExact` 可直接枚举候选；
  `evaluateEarlyRisk` 给出 camp/trial/ruined/mineshaft/other-Beardifier 风险位与 `hposRisk()` 认证。
- **Oracle 回归**：三块 tick-freeze 区域 **675 chunk × 256 列 0 diff**；gate 353/353；baseheight 343/343；
  HPos/BB 6/6；mineshaft piece 29/29；225 chunk risk flags 与独立 early263 研究线全量一致。
- **接入搜索**：`runSearch` 的 26.3 小范围走完整 exact 枚举；默认大范围 = 旧 phase1 候选发现 + native exact
  HPos/risk 重算（hybrid）。全图（world border，13.73B regions，12 逻辑核）实测 **234.74 s / 11 hits**。
- 详细研究、逐层证据与边界：[v0.3.3-java-26.3-reverse-engineering.md](docs/research/v0.3.3-java-26.3-reverse-engineering.md) §10–§12；
  模块说明：[src/core/worldgen/java263/README.md](src/core/worldgen/java263/README.md)。

> **精度边界（务必先读）**
>
> - **Java 低 Y 搜索现为 native-only 两档（all 7 groups / all ranges）**：
>   - **原生精准档（默认，lossy 候选发现）**：native qy14 climate 嗅探 + 实际 footprint 中心 baseheight
>     预筛，再跑 native exact gate/HPos。快，但**候选发现不保证穷尽**（可能漏候选）；默认范围约 0.65 s（12 线程）/3.4 s 单线程（TLS 并行 + erosion 早退 + final_get 低 Y 代理）。
>   - **完全穷举档（无损，慢）**：枚举全部 placement candidate，仅用 lossless `gate263_precheck` 修枝。
>     **不会漏候选**，但默认范围需分钟级；全图不可实际完成。
> - 两档共享同一 native exact 预测器；HPos 为精确 footprint 平均值（含 carver/aquifer/true-biome gate + 版本 RTree）。
>   已移除 LowYSwampHut 2.0.3 引擎；cubiomes 仅保留 Java 群系地图与 RTree 数据表用途。
> - **Beardifier / camp / trial 等未逐列写回 HPos**：它们是保守 risk flag（`hposRisk()` / `--certified-only`），
>   flagged 候选不应称为 certified exact；stronghold 未 gate。仍须进游戏确认。
> - **旧 era 1 列边界**：旧 era 高度 287,999/288,000（唯一列 far x=2010,z=−1993 col43）；26.4 已 288,000/288,000 exact。
> - Bedrock 模型、96 格限制与 17 个版本组沿用 v0.3.x（3 组旧版本 D≥6 已建模 96 格；1.20–1.20.41 子集未建模）。
> - 本项目是**离线筛选工具**，不是官方生成验证；`/tp` 仅为文本命令。

## 开发线状态（`main`，尚未打包 / 发布）

> 下面这些是 v0.4.0 之后的未发布改动；**当前下载的 v0.4.0 不含**。发布前以 `CHANGELOG.md` 的
> `[Unreleased]` 为准。

- **RTree/gate + early risk 已覆盖全部 7 个 Java 组**：26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、
  1.21–1.21.3、26.4；逐版本真实 RTree（26.2/1.21.x 6 叉，26.3/26.4 19 叉）与 full-world early starts
  对拍（camp/trial/ruined/mineshaft/village 等；26.4 含 abandoned_camp_forest）。
- **搜索路由（goal round 3）**：**全部 7 组、全部范围的 Java 低 Y 搜索均已改走 native**，不再使用
  LowY/cubiomes 候选发现：原生精准档 = native qy14 climate 嗅探 + 实际 footprint 中心 baseheight
  （lossy，草稿标签“候选发现不保证穷尽”）；完全穷举档 = 逐 placement candidate + 仅 lossless precheck。
  全部 7 组 target HPos −54；7 组 × 11 公开参考点 trueY **77/77**。默认范围 ~0.65 s（12 线程）/3.4 s 单线程（优化前 17.6–22 s，旧 LowY 0.13 s）；
  进度/取消已接；完全穷举档有 ETA、>60s 需打开确认开关、>600 万区域守卫阻止；默认范围需确认（约 4–5 分钟，12 线程）。
- **fast vs exhaustive Oracle 对照（goal round 6）**：target r=4096（289 区域）1/1、origin r=10239 highY（1600 区域）33/33、target r=10239（1681 区域）1/1；fast 与完全穷举命中集合逐项一致（含 risk），exhaustive 分别 0.61/2.43/2.16 s。完全穷举档新增 ETA（按 0.9 ms/候选估算）、>60 s 确认开关、>2,000,000 区域守卫。
- **CPU 优化落地（2026-12-21 round 7）**：native Java 状态全部 thread_local + TLS 并行；fast 档新增 erosion 单字段早退与 final_get 低 Y 代理；默认范围 **21.9 s → 0.65 s（12 线程）/3.4 s（单线程）**，半径 1M（15.27M regions）**9.25 s = 1.65M regions/s** → 全图约 **2.3 h**（此前 ~80 h 单线程）；core 2516 PASS（parallel/Oracle/取消回归）。详见 docs/research/cpu-full-map-limit.md。
- **LowY 引擎已彻底移除（goal round 5）**：删除 `third_party/lowyswamphut/`、`cmake/LowYSwampHut.cmake`、
  `lowyswamphut_engine.{h,cpp}`、`refineJava263LowyHits` 及其构建目标/测试；core tests 2684 PASS。
- **高度图跨版本实证**：26.2 / 1.21.3 / 1.21.4 / 1.21.5 / 26.1.2 的 5 区 1125 chunk 高度 287,999/288,000
  与 26.3 C 相同（唯一差 1 列，旧 era 69 / 26.3 68）；26.4 为 **288,000/288,000 0 diff**（26.4 `Mth.sin/cos` +0.5 舍入修复）。
- **剩余边界**：仅旧 era 仍差 **1 / 288,000** 列高度（26.4 已 288,000/288,000 exact；`Mth.sin/cos` +0.5、density upscale 3 chunk 逐位、carver mask 对拍全部闭环）；**UI 精度文案 / i18n 已统一为「原生精确档」**（7 组）；下一次 Release 待做。
  详细证据：[java-versions-oracle-reuse.md](docs/research/java-versions-oracle-reuse.md)、
  [java-remaining-versions-plan.md](docs/research/java-remaining-versions-plan.md)。

![WitchFinder 主界面（v0.3.2 界面截图；v0.4.0 仅版本号与 26.3 精度口径变化）](docs/images/screenshot-main.png)

## 快速开始

1. 下载并解压 `WitchFinder-v0.4.0-win64.zip`，双击 `WitchFinder.exe`。
2. **默认 Java 26.4 近似档示例**：种子 `-143551518615525778`、中心 0/0、半径 262144 → 1 条命中
   `(15008, -2784)`，估算 Y `-55`，`/tp 15008 -55 -2784`。
3. **Java 26.3 精确档示例**：版本改为 `26.3` → 同一命中 Y **−54**；`/tp 15008 -54 -2784`。
4. **Bedrock 示例**：平台选「基岩版」、版本 `26.60–26.71`、种子 `12345`、半径 30000、模拟距离 D=8 → 覆盖方案。
5. 地图、精度档、`/tp`、终端与设置的完整操作：[docs/USAGE.md](docs/USAGE.md)（v0.3.2 界面说明；v0.4.0 仅版本与 26.3 口径更新）。

**两个版本组速览**

| | Java | Bedrock |
|---|---|---|
| 版本组 | 7 组（1.21–26.4） | 17 组（0.14.0–26.71） |
| 默认 | 26.4（近似） | 26.60–26.71 |
| 精确档 | **26.3 native exact**（小范围完整 exact / 大范围 hybrid）；26.2、1.21.6–26.1.2、1.21.5 第三方精确档 | 96 格限制仅 1.16–1.17.41 / 1.18 / 1.19 且 D≥6 |
| 近似档 | 26.4、1.21.4、1.21–1.21.3 | 其余覆盖为几何模型（非游戏内实测） |

## 文档 / Wiki

- **[GitHub Wiki](https://github.com/PillerBean/WitchFinder/wiki)** — 首页、精度边界、构建与发布、FAQ。
- [docs/release-notes-v0.4.0.md](docs/release-notes-v0.4.0.md) — 本版发布说明
- [CHANGELOG.md](CHANGELOG.md) — 版本变更历史
- [docs/research/README.md](docs/research/README.md) — 版本 / 几何 / 26.3 逆向完整研究索引
- [src/core/worldgen/java263/README.md](src/core/worldgen/java263/README.md) — 26.3 native 模块 API 与验证
- [docs/architecture.md](docs/architecture.md) · [docs/verification.md](docs/verification.md) · [docs/USAGE.md](docs/USAGE.md)
- [docs/archive/README-full-2026-12-20.md](docs/archive/README-full-2026-12-20.md) — v0.3.2 时代完整长版 README（历史/细节）

## 验证摘要（v0.4.0）

| 检查 | 结果 |
|---|---|
| 26.3 地形生成期高度图 | **675/675 chunk × 256 列 0 diff**（3 个 tick-freeze 区域；carver-on；target 区 carver-off 也 0） |
| start gate / getBaseHeight | **353/353** / **343/343** |
| HPos / BB / spawn / 朝向 | **6/6** 完整小屋；`witchfinder_java263_probe --selftest` PASS |
| mineshaft piece 几何 | **29/29** oracle BB 多重集一致 |
| early-risk flags | 225 chunk 与 early263 全量一致（camp/trial/ruined 0；ms_chunk 59；ms_fp 47；other_beard 84） |
| 全图 CPU hybrid | **234.74 s**（3.91 min）、13.73B regions、11 hits、58.5M regions/s |
| 构建 / 测试 | `witchfinder_tests.exe` **ALL TESTS PASSED**；UI 静态 95 PASS；i18n 25 PASS |

复现：`build\bin\Release\witchfinder_java263_probe.exe --selftest`；`build\bin\Release\witchfinder_tests.exe`；
`build\bin\Release\witchfinder_tests.exe --benchmark --version 0 --seed -143551518615525778 --radius 30000000 --threads 0 --threshold -40`。

## 构建（Windows）

```powershell
cmake -S . -B build -G "Visual Studio 18 2026" -A x64 -DCMAKE_PREFIX_PATH=C:\Qt\6.11.2\msvc2022_64
cmake --build build --config Release --parallel
build\bin\Release\witchfinder_tests.exe
powershell -ExecutionPolicy Bypass -File scripts\package.ps1 -SkipBuild
```

产物：`dist\WitchFinder\`、`dist\WitchFinder-v<version>-win64.zip`（版本由 `CMakeLists.txt` 解析）。
构建需要 MSVC（VS 2026）、CMake、Qt 6.11.2 `msvc2022_64`；运行不需要。

- **CPU 全图极限评估与优化（2026-12-21）**：[docs/research/cpu-full-map-limit.md](docs/research/cpu-full-map-limit.md) — 优化前单线程全图 ~80 h；**round 7 已落地 TLS 并行 + erosion 早退 + final_get 低 Y 代理：默认范围 0.65 s（12 线程）/3.4 s（单线程），15.27M regions 9.25 s → 全图约 2.3 h**。旧 LowY 级 tiered 预筛理论 ~4–10 min 仍是下一步目标；完全穷举全图不可行。

- **OpenCL GPU 预筛已接入（2026-12-21）**：[docs/research/opencl-gpu-feasibility.md](docs/research/opencl-gpu-feasibility.md) — Java 原生精准档（Y ≤ −40）自动使用 OpenCL：GPU 候选/erosion/climate/9 叶 swamp 决策树/high-y entrance 预筛 + CPU PSL/baseheight/精确验证，16-band GPU/CPU 流水重叠。RX 6750 GRE 10GB 实测（2026-12-21 优化后）：默认 1,050,625 区域 CPU **0.314 s** / GPU 缓存后 **0.058 s**（GPU 首次含编译 1.71 s，二进制磁盘缓存后新进程 0.647 s）；**全图 13.73B 区域 33.8 s**（首版 56.8 s；CPU 外推约 57 min）；15.27M 区域 CPU 9.25→3.80 s。11/11 参考点 GPU exact、7 版本组 CPU/GPU hits 一致；Bedrock / 穷举档 / Y > −40 自动回退 CPU。UI GPU 开关/状态/文案与 i18n 已接入。

## 已知边界 / 后续方向

- **总方向**：逐步减少并最终取代对其它查找器项目（cubiomes 等）的依赖（LowYSwampHut 引擎已于 round 5 移除），走**全版本自研逆向**
  （Java / Bedrock 各版本），目标**字节码级精确 + 全图可用**。v0.4.0 的 Java 26.3 native exact 是第一步。
- 近期：early structure / Beardifier 的精确 jigsaw piece 几何与逐列 HPos 写回；GPU tiered-erosion 预筛；
  26.4 / 1.21.4 / 1.21–1.21.3 的自研 exact；stronghold gate；无 phase1 的完整 exact 全图。
- **剩余 Java 版本**：统一流程/顺序见 [docs/research/java-remaining-versions-plan.md](docs/research/java-remaining-versions-plan.md)
  （26.2 → 1.21.6–26.1.2 → 1.21.5 → 1.21.4 → 1.21–1.21.3 → 26.4；26.4 是大型 worldgen 重写，放最后）。
- C 端口当前单线程全局状态；GPU 未实现；26.3 CPU 1 分钟目标评估见研究文档 §12。
- Bedrock：BDS oracle 对拍、混合组 96 子集、D=5、覆盖求解进一步优化（沿用 v0.3.x 路线）。

## 许可与致谢

原创代码 **PolyForm Noncommercial License 1.0.0**（[LICENSE](LICENSE)），Copyright 2026 PillerBean (Guodong)。
第三方：cubiomes（MIT，Java 端口与 `reference/cubiomes` 头文件）、cubiomes-bedrock（MIT，独立 DLL）、
Qt 6（LGPLv3/GPLv3/商业）、SlimeFinder（UI/调色板改编）。
完整声明：[THIRD_PARTY_NOTICES.md](THIRD_PARTY_NOTICES.md)、[licenses/](licenses/)。
