# FAQ

**v0.4.0 支持哪些版本？**
Java 1.21–26.4 的 18 个正式版 → 7 组，默认 26.4；Bedrock 0.14.0–26.71 → 17 组，默认 26.60–26.71。
版本表是 2026-12-17 时点数据；26.4.1 仅 RC，未列入。

**为什么默认 26.4 的结果是 Y −55，切 26.3 是 −54？**
默认 26.4 仍是 cubiomes 近似档（估算 Y −55）；26.3 在 v0.4.0 走 native 26.3 exact 引擎（默认范围 hybrid，
target 命中 exact HPos −54）。**不要把 26.4 的 −55 当精确值。**

**26.3 现在"完全精确"了吗？**
不是全场景 blind exact。已验证：26.3 生成期地形高度图（675 chunk×256 列 0 diff）、start gate（353/353）、
getBaseHeight（343/343）、HPos/BB（6/6）、mineshaft piece（29/29）。默认大范围仍是旧 phase1 候选发现 +
native exact HPos/risk 重算；小范围（regionCount≤256）才完整 exact。early/camp/trial 等仍为 risk-gated，
未逐列写回 HPos；详见 [Accuracy and Boundaries](Accuracy-and-Boundaries)。

**全图要多久？**
v0.4.0 的 26.3 全图 hybrid（world border，13.73B regions，12 逻辑核）实测 **234.74 s（3.91 min）** / 11 hits。
默认半径 262144 约 0.225 s。全图 3.91 min 依赖旧 phase1 候选发现，不是 blind exact；CPU 1 分钟目标评估见
[研究文档 §12](https://github.com/PillerBean/WitchFinder/blob/main/docs/research/v0.3.3-java-26.3-reverse-engineering.md)。

**为什么有的命中带 `hposRisk` / `earlyRiskFlags`？**
早写结构 / Beardifier 可能改变 63 列高度均值：camp（2×2 NW）、trial_chambers（包络）、ruined_portal、
mineshaft（精确 piece；bit 8/16/32/128）、village/outpost/trail/ancient（粗半径）。`hposRisk()` 为 true 的
候选不能称为 certified exact；`--certified-only` / `searchSwampHutExact(..., certifiedOnly=true)` 只留 clean。
flag 是保守的，命中 flag 不代表 HPos 一定改变。

**为什么 26.3 全图只有 11 个命中，但之前说 4047 幸存？**
4,047 是旧 LowY phase1 幸存数（候选），不是最终低 Y 命中。v0.4.0 在默认世界边界 full map 的 hybrid 结果是 11 个 hit；
其中 4 个 `hposRisk()==false`（3 个无 flag + 1 个仅 mineshaft chunk bit=8）。

**如何构建 / 打包 / 发版？**
见 [Build and Release](Build-and-Release)。版本号、UI 文案、i18n 与 package.ps1 的 bump 步骤都列在那里。

**Wiki 在哪里编辑？**
`docs/wiki/*.md` 是 Wiki 源文件（tracked）；GitHub Wiki 的首次建页必须通过网页保存一次（GitHub 无 API），
之后用 `scripts/publish-wiki.ps1` 推送。见 `scripts/publish-wiki.ps1` 说明。

**许可证？**
原创代码 PolyForm Noncommercial 1.0.0；第三方（cubiomes / cubiomes-bedrock / LowYSwampHutFinderBase / Qt6 等）
见 [THIRD_PARTY_NOTICES.md](https://github.com/PillerBean/WitchFinder/blob/main/THIRD_PARTY_NOTICES.md)。商业使用需另行授权。
