# WitchFinder v0.5.1 — GPU 模式修复 + 界面精简

发布日期：2026-12-21（预览版）

v0.5.1 是 v0.5.0 的修复/体验更新：修复「开启 GPU 后实际没有调用 GPU」，修正侧栏 GPU
风扇在搜索前一直旋转的问题，并按原 QML 结构精简主界面的说明与叠甲文字。核心算法与性能
目标不变（全图 33.82 s / 默认范围 CPU 0.314 s / GPU 缓存后 0.058 s）。

## 下载

- `WitchFinder-v0.5.1-win64.zip`（Windows 10/11 x64 便携包）
- `WitchFinder-v0.5.1-win64.zip.sha256`

## 修复与改进

### 1. 启用 GPU 模式现在会实际调用 GPU（任意 Y 上限）

- 根因：v0.5.0 的 `buildConfig()` 只在 `lowYThreshold <= -40` 时把 `gpuAccel` 传给搜索；
  界面上 Y 上限设为 −10 等更高值时，GPU 开关虽开启但实际悄悄走了 CPU。
- v0.5.1：
  - Java 原生精准档（fast 档）且启用 GPU 时，任何 Y 上限都会走 OpenCL 预筛；
  - **Y 上限 ≤ −40**：沿用已验证的 entrance(y=40..60) 低 Y 预筛 + CPU PSL≥56/baseheight；
  - **Y 上限 > −40**：GPU 只做候选生成 → erosion → climate → swamp 决策树 → 候选压实，
    返回全部 qy14 swamp 候选；CPU 沿用原 `final_get(probeY)` + baseheight 低 Y 代理。
  - Bedrock / 完全穷举档仍为 CPU-only；无 OpenCL / 内核失败自动回退 CPU。
- 验证：`threshold=-30`、`threshold=-10` 默认范围 GPU 实际运行且 hits=1；`threshold=320`
  oracle 范围（中心 0/0、r=10239）GPU fast 也得到 33/33 hits（与 exhaustive 一致）。
- 注意：Y 上限 > −40 时 GPU 只消除候选发现成本，CPU 仍需对 swamp 候选做 final_get/baseheight；
  全图 + 高 Y 仍可能较慢，建议先用默认 Y ≤ −40 或较小范围。

### 2. GPU 风扇只在搜索运行时旋转

- 侧栏硬件面板的 GPU 风扇计时器原先在 `gpuEnabled && gpuAvailable` 时（搜索开始前）就启动。
- 现在只有搜索实际运行（且使用 GPU 预筛）时才旋转；搜索前/完成后保持静止。
- 状态文案改为「GPU 预筛已开启 / 搜索时调用 OpenCL」；GPU 状态弹层在空闲时显示
  「下次搜索将使用 GPU 预筛」，运行中显示「本次搜索使用 GPU 预筛 / 本次搜索使用 CPU」，
  不再出现“开关已开但现在仍显示 CPU”的误导。

### 3. 主界面精简（在原 QML 基础上调整）

- SearchPage 删除：
  - 长段「定义：以 (中心 X, 中心 Z) 为中心…」范围说明 → 改为一行「半径 R 格；超出 ±30,000,000 格的部分自动裁剪。」
  - 长段「原生精准档：native 快速候选发现…」模式说明；
  - 4 个静态状态标签（沼泽群系门 / 精确 footprint 高度 / 真实生成验证 / 可建农场评分）；
  - 结果空态里的示例种子说明与重复的「精确 Y ≤ …」chip；
  - 顶栏「建议进游戏确认」、空态等待文案缩短为「等待开始搜索 / 填写种子后点击左侧「开始搜索」。」。
- 范围摘要从 4 行压到 2 行（中心/半径/区域数 + 方块范围）；精确档提示由
  「逐版本真实 RTree / 群系门 + 精确 footprint…」压缩为一行版本列表。
- 底部「缺少必要信息 · 请先填写世界种子」改为「请填写世界种子」，不再与按钮重复。
- GPU 状态弹层 / Settings 后端卡片 / 侧栏文案同步精简，移除过长的原理解释（详细内容仍在
  「条件说明」与「帮助与教程」弹层中，可按需查看，不再占主界面）。
- 功能不变：版本/种子/范围/Y 区间/最大结果数/两档/穷举确认/地图/结果/复制 `/tp`/Bedrock 覆盖/
  GPU 开关与状态全部保留；UI 静态检查 102 项仍全部通过。

## 验证（本版）

- `witchfinder_tests.exe`：**2523 checks PASS**（新增高 Y GPU 路径与 320-oracle GPU 33/33 对拍）。
- `witchfinder_java263_probe --selftest`：PASS。
- UI static **102 PASS**；i18n **25 PASS**（668 条，移除旧冗长文案、补齐 34 条新翻译）；
  新包 initial / GPU overlay smoke PASS。
- 性能保持 v0.5.0 结果：全图 13.73B 区域 33.82 s（hits=10，gatePasses=81）；默认范围
  CPU 0.314 s / GPU 缓存后 0.058 s；默认范围 Y≤−40 的 swamp/entrance/PSL/gate 计数不变。

## 已知边界

- fast 档候选发现仍为 lossy；GPU 预筛不是穷举档替代。
- Y 上限 > −40 的 GPU 模式只加速候选发现；CPU 的 final_get/baseheight 仍是瓶颈。
- Beardifier / camp / trial 等只做保守 risk flags；stronghold 未 gate；旧 era 1/288,000 列高度残余；
  Bedrock 覆盖为球壳几何模型。
- 其他预览/规划中功能同 v0.5.0。
