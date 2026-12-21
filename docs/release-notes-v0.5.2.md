# WitchFinder v0.5.2 — GPU 全流程覆盖 Y≤0 + 继续精简界面

发布日期：2026-12-21（预览版）

v0.5.2 针对 v0.5.1 的反馈：`Y 上限 = −10` 等负 Y 搜索只让 GPU 工作一会就把大量
final_get/baseheight 交给 CPU；同时移除主界面剩余的两块红框内容并进一步简化搜索档卡片。

## 下载

- `WitchFinder-v0.5.2-win64.zip`（Windows 10/11 x64 便携包）
- `WitchFinder-v0.5.2-win64.zip.sha256`

## 修复与改进

### 1. GPU 全流程覆盖 Y 上限 ≤ 0（不再把 −10 的大量终筛甩给 CPU）

- 根因：v0.5.1 只对 `Y 上限 ≤ −40` 使用 GPU 的完整低 Y 预筛（entrance + PSL）。
  `−40 < Y 上限 ≤ 0`（如 −10）时，GPU 只筛出 swamp 候选，随后 CPU 要对该范围所有 swamp
  候选做 `final_get(probeY)` + baseheight；在 30,000,000 半径下耗时很长，表现为 GPU 只工作一会。
- v0.5.2：**`Y 上限 ≤ 0` 均走完整 GPU 低 Y 预筛**（erosion/climate/swamp 决策树 →
  entrance(y=40..60) → 候选压实；CPU 只做 PSL≥56、baseheight、精确 start gate/HPos 收尾）。
  - 验证：11 个公开参考点（HPos −43..−55）与 target −54 全部保留；全图
    `radius=30,000,000, Y 上限=−10` 实测 **35.08 s / 68 hits**（HPos −54..−10；
    entrance 657,173 → PSL 105,552 → base 850 → gatePasses 435），说明 entrance 低 Y 预筛
    也覆盖了全图的中间高度命中（−34..−10 等），GPU 完成主要筛选、CPU 仅做收尾。
    同范围的 `Y≤−40` 全图 33.82 s / 10 hits 保持不变。
  - `Y 上限 > 0`（例如 320 的 Oracle 范围包含 HPos 63..80 的地表小屋）仍走通用模式：
    GPU 只预筛 swamp 候选，CPU 做 `final_get` + baseheight；Oracle 320 的 33/33 hits 保持。
  - Bedrock / 完全穷举档保持 CPU-only；无 OpenCL / 内核失败自动回退 CPU。
  - oracle r=10239：`threshold=-10` 为 0 hits（CPU 同）；`threshold=320`（含 HPos 63..80 地表
    命中）仍为 **33/33**。fast 档仍为 lossy 候选发现，未对全图做 CPU generic 全量对拍。
- 现在你截图中的 `半径 30,000,000 / Y 上限 −10` 组合会像默认 −40 一样由 GPU 完成主要筛选；
  全图预计回到 ~34 秒量级（CPU 仅做尾部收尾），不再出现 GPU 短暂工作后长时间 CPU 慢筛。

### 2. 移除红框内容

- 删除版本下方的 **精确档提示框**（“精确档：WitchFinder 原生精确引擎…”）及其辅助函数；
  原生精确档徽标仍在顶栏/版本选择中体现，详细精度说明在帮助/关于/研究文档中。
- 删除**有效范围摘要框**（“中心 (0,0) · 半径 … · 方块范围 X…”）及下方重复的半径说明；
  范围信息只保留在可输入字段与「上限 ±30,000,000 格」一行内。

### 3. 简化黄框（低 Y 筛选卡片）

- 卡片更名为「搜索档」，只保留两项切换：`原生精准档` / `完全穷举档`。
- 删除：「精确 Y 门槛 ≤ −10 / 越低越稀有」大号展示块、「条件说明」「清空结果」按钮。
  Y 门槛已经在搜索范围的 Y 上限字段中可编辑；条件说明/边界细节保留在「帮助与教程」等弹层。
- 完全穷举档的 ETA、>60s 确认开关、范围守卫等安全提示仍保留（仅在选择穷举档时出现）。
- 移除后卡片高度显著缩小，搜索范围与搜索档更紧凑，初始界面无需滚动即可看到主要设置。

## 验证（本版）

- `witchfinder_tests.exe`：**2525 checks PASS**（新增默认范围 threshold −10 的 GPU 全流程用例；
  high-Y oracle 320 仍为 GPU generic 33/33；−30/−10 默认范围 GPU hits=1）。
- `witchfinder_java263_probe --selftest` PASS。
- UI static **102 PASS**；i18n **25 PASS**；initial / completed / GPU overlay smoke PASS。
- 真实 GUI（radius 1,000,000, Y 上限 −10）捕获 `gpu-pipeline: total=1.71s scanned=15,272,464
  swamp=204,302 entrance=700 psl=111 base=5 hits=1`；单测新增默认范围 threshold −10 用例。
- 既有性能/计数（Y≤−40）：全图 33.82 s、默认范围 CPU 0.314 s / GPU 缓存后 0.058 s 保持。

## 已知边界

- fast 档候选发现为 lossy；GPU 预筛不是穷举档替代；`Y 上限 > 0` 时 CPU final_get/baseheight
  仍是瓶颈（full map 高 Y 可能很慢）。
- Beardifier / camp / trial 等只做保守 risk flags；stronghold 未 gate；旧 era 1/288,000 列高度残余；
  Bedrock 覆盖为球壳几何模型；其他预览/规划中功能同前。
