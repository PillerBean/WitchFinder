# WitchFinder v0.5.7 — 交互修正、GPU 按需检测与穷举只提醒

发布日期：2026-12-22
上一版：v0.5.6

本版汇总了 UI 交互、GPU 状态机、完全穷举策略、更多选项与搜索期间界面流畅度的一轮修正。
**设置页的整体重做尚未实施**：方案见 [plans/settings-page-redesign-v0.5.7.md](plans/settings-page-redesign-v0.5.7.md)，需用户批准后再动手。

## 1. 进度条圆角溢出（0.27% 细竖线）

- **根因**：v0.5.6 的 Canvas 裁剪对「进度宽度 ≤ 2r」使用了一枚按进度宽度计算的胶囊。
  当进度只有 0.27%（约 1 px 宽）时，胶囊中段是矩形，不受按钮圆角约束，竖线便画到了
  圆角按钮外面；0.61% 及以上时又恢复成左圆角分支，所以只在极小进度出现。
- **修复**：`progressCanvas` 改为**双层裁剪**：先按完整按钮的圆角矩形裁剪（四角均按
  `actionBar.radius` 圆角），再按 `(0, 0, w, height)` 做真实进度的水平平切；删除 tiny /
  接近 100% / 中间态三分支。任何进度（0.01%–100%）都只能画在圆角按钮内部，右端仍在真实
  进度处平切。填充渐变与 70% 宽 sheen 共用同一裁剪。
- **验证**：首个可见填充帧 0.61% 做像素采样——圆角外左上/左下角为页面背景
  `(250,248,254)`，填充只出现在圆角按钮中段内部；静态断言改为检查双层裁剪，防止退回。

## 2. 点击结果自动跳转；移除地图聚焦按钮

- 点击 Java / Bedrock 的结果行，或点行尾的「复制 /tp」，都会选中该行并让地图自动跳转：
  Java 聚焦该命中点（1.0 px/block），Bedrock 聚焦该覆盖小屋（无效时回退覆盖方案适配）。
- 移除地图右侧的「聚焦命中 / 聚焦覆盖方案」target 按钮；「居中」、`+` / `−` 缩放和
  「居中」tooltip 保留。地图空态仍只有中央图标。
- 新增 `MapPanel.focusSelection()`；`activateRow()` 不再只是选中。

## 3. GPU 名称更易读

- OpenCL 在 Windows 上给 AMD 驱动返回的是架构代号 `gfx1031`。现在优先读取 Windows 显示
  适配器注册表 `DriverDesc`（跳过 Microsoft Basic / GameViewer / Virtual 等虚拟适配器），
  按厂商匹配出**营销名称**：本机显示为 `AMD Radeon RX 6750 GRE 10GB`。
- 读不到注册表时按 gfx 代号映射到系列（如 `gfx1031 → AMD Radeon RX 6700/6750 系列`）；
  NVIDIA / Intel 的 OpenCL 名称本身就是可读名称，直接使用。
- 新增 `gpuArchitecture` 次要信息（如 `gfx1031 · RDNA 2 · RX 6700/6750`），在 GPU 状态
  弹层设备名下方显示。`GPU 设备` 指标与设置页 OpenCL 状态同步使用友好名称。

## 4. GPU 切换按需检测；未通过则切换失败

- **开启 GPU 是一次真实的检测尝试**：点击开关 → 开关先进入开启/「检测中」→ 后台完整预检
  （设备 + context/queue + fast/strict/density 内核）→ 通过则保持开启并保存偏好；失败则
  **开关回退为关闭**、保持 CPU 模式并保存错误。开关与「重新检测」按钮可反复重试，不再出现
  「不可用 → 开关永久禁用」的死路。
- 启动时：只有已保存偏好为开启才自动发起一次检测（等价于一次尝试）；若偏好为关闭，启动不
  预检，界面显示「尚未检测 GPU · 开启时自动检测」，开关可点。
- 失败反馈：GPU 状态弹层显示红色「GPU 检测未通过，开关已回退为关闭，当前保持 CPU 模式」、
  错误摘要与「重新检测」；侧栏硬件面板显示「GPU 检测未通过 · 保持 CPU 模式 / 点击重试」。
- 检测期间 `gpuProbing` 阻止开始搜索；GPU 成功开启后仍是硬契约：GPU 搜索失败直接报错，
  **不会静默回退 CPU**。
- 新属性：`gpuChecked`、`gpuToggleEnabled`、`gpuArchitecture`。启动时旧偏好/失败状态不再
  被误显示为「当前档位不支持 GPU」。
- 实测（本机）：
  - 将 `search/gpuEnabled` 置 false 后启动 → 侧栏「CPU 模式 · 点击开启 GPU 加速」；
    点击 GPU 开关 → 检测通过 → 开关开启、面板显示「完全穷举档 · 仅 CPU / GPU 已开启，本次仅
    使用 CPU」，注册表 `gpuEnabled=true`。
  - 同样流程加 `WF_GPU_DISABLE=1` → 点击后开关自动回退关闭，面板显示「GPU 检测未通过」，
    注册表 `gpuEnabled=false`；「重新检测」按钮存在且可点。

## 5. 移除 Java 的「低 Y 查找 / 农场规划」切换；搜索档移到搜索范围之前

- Java 是低 Y 查找，Bedrock 是覆盖 / 农场规划；Java 工作台不再提供结果种类切换，也不
  再显示「农场规划」占位卡、「农场」占位列与「农场评分：未接入」文案。农场规划说明归
  Bedrock（覆盖搜索）。
- 搜索工作台顺序改为：**搜索设置 → 搜索档 → 搜索范围 → 操作区**；Bedrock 仍为
  搜索设置 → 搜索范围 → Bedrock 覆盖块。
- 清理：`WITCHFINDER_MODE` QA hook 与 `smoke-07-farm-mode` 场景移除；
  `backend.mode` 不再被 QML 使用；新增 `WITCHFINDER_JAVA_MODE` QA hook 用于穷举场景验证。
- 注意：切到完全穷举档时，ETA 提示会让左栏略高，最大结果数需向下滚动（左栏 Flickable 可
  滚动；未隐藏该字段）。

## 6. 完全穷举档：取消拒绝，只提醒

- **不再拒绝**：删除 core 中 `gpuAccel + 完全穷举 = InvalidConfiguration` 的校验；删除 UI /
  QmlBridge 的「我已知晓预计耗时」确认、`exhaustiveTooLarge`（>6,000,000 区域拒绝）与
  `gpuUnsupportedMode`（GPU 不支持穷举的阻止）。`exhaustiveAck` / `exhaustiveNeedsAck`
  API 一并移除；`WITCHFINDER_MODE` 同步移除。
- **只提醒**：穷举档在 UI 显示预计耗时，并明确「仅提醒、不阻止开始；该档位只使用 CPU，已开启
  的 GPU 也不会参与本次搜索」。空闲时底部提示也给出同一提醒。
- **实际行为**：保留 GPU 偏好，但穷举搜索走 CPU；`searchUsesGpu=false`，不把这次运行算作
  GPU 运行，因此不会触发 GPU 失败 / 回退文案，也不会在日志里写「GPU 失败」。结束后日志写
  「加速后端：CPU 多线程（完全穷举档；GPU 不参与）」。
- **仍保留**：Java 原生精准档开启 GPU 且 `Y 上限 > 0` 的大范围限制（这是 GPU 能力限制，不是
  穷举限制）；CPU 完全穷举档不受此限制。
- 验证：core `GPU+穷举` 现在 `error=None, completed=true, usedGpu=false, hits=1`（与 CPU-only
  穷举一致）；GUI：穷举 + GPU 开启 + 半径 30,000 → 用时约 3 s 完成并命中 `(15008,−54,−2784)`，
  面板显示「CPU 计算中 · 完全穷举档 · 仅使用 CPU」。

## 7. 「更多选项」只保留可调线程数

- 删除「游戏版本 / 平台 / 搜索范围 / 世界类型 / 精度模式 / 最大结果数」只读行及相关预览
  / 规划中标签；「更多选项」现在只放不常用的隐藏参数。
- 唯一控件为**搜索线程**：`自动（10 线程）` 或手动 `1–12 线程`（逻辑核心 12 时）。自动为
  Qt 界面保留 2 个逻辑核心（`autoThreadCount = max(1, hw − min(2, hw−1))`）；手动可选 1–N。
  选项通过 `backend.threadSetting` 持久化到 QSettings `search/threadSetting`（0 = 自动），
  `SearchConfig.threads` 使用解析后的 `threadCount`；运行中禁用并提示。
- 移除「恢复自动」按钮可在未自定义时隐藏；底部显示当前自动/手动线程数与逻辑核心。
- 不影响 GPU 全程搜索：GPU 负责预筛与收尾，线程数只影响 CPU 搜索（也影响 GPU 的主机编排，
  但主要计算在 GPU；界面说明如此标注）。新增属性：`threadSetting`、`autoThreadCount`；
  `threadCount` 改为随设置变化发出通知。

## 8. 搜索期间界面流畅度

针对搜索运行中的 UI 线程开销做了实测 + 结构性优化：

- **GPU 风扇**：从「Timer 每 16 ms 旋转 Canvas 重绘」改为**静态 Canvas + GPU 侧
  `RotationAnimator`**（场景图变换，不再每帧重绘）；叶片透明度只在 spin 状态变化时重绘。
- **进度 sheen**：由 60 fps `NumberAnimation` 改为 30 fps Timer 推进（1.35 s 循环、InQuad
  加速不变）；进度 Canvas 同时只受 80 ms 进度更新与 30 fps sheen 驱动。
- **CPU 热浪**：Timer 16 ms → 33 ms（30 fps）；CPU 核心脉动/热浪周期不变。
- **资源采样移出 UI 线程**：`ResourceMonitor::sample()`（含 PDH GPU Engine 数组查询，可能
  耗时数十毫秒）改在后台线程执行，用 `resourceBusy_` 去重、结果 queued 回 UI；1 s tick 不再
  阻塞界面。
- **CPU 线程留余量**：自动模式留 2 个逻辑核心给界面/合成器；也可在「更多选项」手动改。
- **新增 QA 帧探针**：`WITCHFINDER_FRAME_LOG=<path>`，仅在搜索运行中记录
  `QQuickWindow::frameSwapped` 间隔，退出时写 frames / span / avg / p50 / p95 / p99 / max /
  over_33ms / over_50ms / fps。
- **实测结果（本机 RX 6750 GRE / Ryzen 5 5600，1280×860）**：
  - GPU 全图搜索（约 12 s 样本）：841 帧 / 11,971 ms，平均 14.23 ms，p95 33 ms，p99 37 ms，
    最大 42 ms，>50 ms **0 次**；
  - CPU 搜索（半径 8,000,000，自动 10 线程）：956 帧 / 7,960 ms，平均 8.33 ms，p95 24 ms，
    p99 25 ms，最大 26 ms，>33 ms **0 次**；
  - 对照：手动 12 线程也保持流畅（954 帧 / 7,965 ms，平均 8.35 ms，p95 25 ms，最大 31 ms，
    >33 ms 0 次）。自动档仍为界面保留 2 核余量。

## 9. 设置页重做：仅方案，待批准

- 仍在 `docs/plans/settings-page-redesign-v0.5.7.md`（326 行），**本轮未改 SettingsPage 的
  5 类结构**；只同步了本轮必须的 GPU 名称 / 检测失败 / 穷举仅 CPU / 线程提示文案。
- 方案要点：5 类缩为 3 类（通用 / 搜索与 GPU / 高级）；只保留主题、语言、GPU 开关与失败重试、
  线程入口、恢复默认；删掉关于本版本、当前搜索设置、日志与反馈、更新与版本等状态式卡片与
  假开关；工作台 = 本次搜索，设置 = 应用级偏好；“恢复默认”改为只重置应用级设置（不动
  工作台/结果），运行/探测中禁用；日志、范围预设、减少动画等留待单独批准。

## 10. 验证

- `witchfinder_tests.exe`：**ALL TESTS PASSED（2535 checks）**（+2：GPU+穷举改为 CPU-only
  成功断言；其余 core 2533 全保留）。
- `tests/test_ui_static.ps1`：**124 PASS**（旧 119 更新 + 新增线程设置 / GPU 按需检测 /
  友好名称 / 双层圆角裁剪 / 跳转 / 流畅度等断言）。
- `tests/test_i18n.ps1`：**25 PASS**（664 条；新增 44 条 GPU 检测 / 线程 / 穷举提醒文案 + 11 条帮助/条件/错误文案 + 3 条 Bedrock CPU-only 文案（共 58 条；清理旧键后总数 664））。
- `tests/test_ui_smoke.ps1`（最终 dist）：**445 checks / 63 scenarios PASS**（新增
  `smoke-61-exhaustive-warn`、`smoke-62-exhaustive-complete`；`smoke-07-farm-mode` 移除；
  63 张截图两两不同，stderr 全为空，无 QML/绑定警告）。覆盖 GPU 全图/CPU 运行中、完成、
  无结果、GPU overlay/不可用、更多选项、帮助/条件/设置、深色/最小尺寸/English/繁體、
  Bedrock 覆盖与版本组、地图场景，以及穷举只提醒/CPU 完成。
- `witchfinder_java263_probe --selftest`：PASS。
- 测试资产：zip 的 SHA-256 记录在 `dist/WitchFinder-v0.5.7-win64.zip.sha256` 与 GitHub Release。
