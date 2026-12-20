# History and Research

## 版本历史

| 版本 | 内容 |
|---|---|
| **v0.4.0**（2026-12-20） | Java 26.3 native exact 引擎 + early-structure risk gate；26.3 小范围完整 exact / 大范围 hybrid；全图 234.74 s；mineshaft 精确 piece；release notes & research §10–§12 |
| v0.3.2 | 地图局部视图（0.5–8 px/block）、居中、世界对齐瓦片 + 64-tile LRU、框内无文字 |
| v0.3.1 | 第三方 LowYSwampHut 2.0.3 精确档；Bedrock 96 格限制（1.16–1.17.41 / 1.18 / 1.19 D≥6）；版本/范围/地图 |
| v0.3.0 | 真实版本选择（Java 7 组 / Bedrock 17 组）、范围推导、群系地图、Bedrock 覆盖 |
| v0.2.0 / v0.1.0 | 早期基础 |

完整发布记录：[CHANGELOG.md](https://github.com/PillerBean/WitchFinder/blob/main/CHANGELOG.md)；v0.4.0 说明：
[docs/release-notes-v0.4.0.md](https://github.com/PillerBean/WitchFinder/blob/main/docs/release-notes-v0.4.0.md)。

## 研究文档

- [docs/research/README.md](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/README.md) — 索引
- [v0.3.3 Java 26.3 逆向](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3.3-java-26.3-reverse-engineering.md)
  — Stage 1 规则、Stage 2 C 移植与 Oracle 对拍、**§10 验收矩阵 / §11 全图实测 / §12 CPU 1 分钟下限**
- [v0.3.1 精度 / 96 格](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3.1-precision-and-map-fixes.md)
- [v0.3 版本 / Bedrock 几何](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3-versions-and-bedrock-mechanics.md)
- [v0.3.2 地图短注](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3.2-map-zoom-tiles.md)

## 源码入口

- [src/core/worldgen/java263/README.md](https://github.com/PillerBean/WitchFinder/blob/main/src/core/worldgen/java263/README.md)
  — 26.3 native 模块 API / 验证 / 限制
- `src/core/worldgen/java263/` — noise/density/aquifer/carver/surface/spread/gate/early risk
- `src/core/search/java263_search.cpp` — small-range exact 与 large-range hybrid refine
- `tests/java263_probe.cpp` — `witchfinder_java263_probe`
- `docs/archive/README-full-2026-12-20.md` — v0.3.2 时代完整长版 README（地图 / UI / Bedrock / QA 细节）

## 原研究报告与 raw evidence

`_scratch/java263/`（未 track）保留 Oracle 世界、Java 探针、C 原型与全部实验日志；关键数字已摘入
`docs/research/v0.3.3-java-26.3-reverse-engineering.md` 与 `CHANGELOG.md`。
