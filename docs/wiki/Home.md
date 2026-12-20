# WitchFinder Wiki

面向 Minecraft **Java 版与基岩版**的离线桌面工具：查找低 Y 沼泽女巫小屋、做 Bedrock 刷怪球壳最大覆盖，
并以 **Java 26.3 字节码级 native exact 引擎**做精确地形 / start gate / HPos 预测。

## 下载

- 最新版：[WitchFinder v0.4.0](https://github.com/PillerBean/WitchFinder/releases/tag/v0.4.0)
  - `WitchFinder-v0.4.0-win64.zip`（Windows 10/11 x64 便携包）
  - `WitchFinder-v0.4.0-win64.zip.sha256`
- 解压整个目录后双击 `WitchFinder.exe`；无需 JDK / Python / 安装器。请保留 `WitchFinder\`、`i18n\`、Qt DLL 与 `WitchFinderBedrock.dll`。

## 页面

- [Java 26.3 Exact Engine](Java-26.3-Exact-Engine) — native 26.3 链路、API、Oracle 回归数字
- [Accuracy and Boundaries](Accuracy-and-Boundaries) — 精度档、early-structure risk gate 与已知边界（**先读**）
- [Build and Release](Build-and-Release) — 构建、测试、打包与发布流程
- [FAQ](FAQ) — 常见问题
- [History and Research](History-and-Research) — 版本历史与完整研究文档索引

## 快速开始

1. 下载并解压 `WitchFinder-v0.4.0-win64.zip`，双击 `WitchFinder.exe`。
2. **默认 Java 26.4 近似档示例**：种子 `-143551518615525778`、中心 0/0、半径 262144
   → 1 条命中 `(15008, -2784)`，估算 Y `-55`，`/tp 15008 -55 -2784`。
3. **Java 26.3 精确档示例**：版本改为 `26.3` → 同一命中 Y **−54**，`/tp 15008 -54 -2784`。
4. **Bedrock 示例**：平台「基岩版」、版本 `26.60–26.71`、种子 `12345`、半径 30000、模拟距离 D=8 → 覆盖方案。

完整操作说明：[docs/USAGE.md](https://github.com/PillerBean/WitchFinder/blob/main/docs/USAGE.md)。

## 验证摘要（v0.4.0）

| 检查 | 结果 |
|---|---|
| 26.3 地形生成期高度图 | **675/675 chunk × 256 列 0 diff**（3 个 tick-freeze 区；carver-on；target 区 carver-off 也 0） |
| start gate / getBaseHeight | **353/353** / **343/343** |
| HPos / BB / spawn / 朝向 | **6/6** 完整小屋；`witchfinder_java263_probe --selftest` PASS |
| mineshaft piece 几何 | **29/29** oracle BB 多重集一致 |
| early-risk flags | 225 chunk 与 early263 全量一致 |
| 全图 CPU hybrid | **234.74 s**（3.91 min）、13.73B regions、11 hits、58.5M regions/s |
| 构建 / 测试 | core tests ALL PASSED；UI 静态 95 PASS；i18n 25 PASS |

## 总方向

逐步减少并最终取代对其它查找器项目（LowYSwampHutFinderBase、cubiomes 等）的依赖，走**全版本自研逆向**
（Java / Bedrock 各版本），目标**字节码级精确 + 全图可用**。v0.4.0 的 Java 26.3 native exact 是第一步；
26.3 early/Beardifier 精确几何、GPU tiered-erosion 预筛、26.4 及其它版本的原生逆向是后续工作。
