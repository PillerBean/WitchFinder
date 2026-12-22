# WitchFinder v0.5.5 — 硬件面板 + 搜索按钮动画（参考 SlimeFinder 提案，保留真实进度）

发布日期：2026-12-22
上一版：v0.5.4

本轮只改 UI 动画与状态表现，没有改搜索算法、GPU 硬契约与结果语义。

## 参考与适配原则

参考 `SlimeFinder/docs/ui/hardware-activity-preview.html` 与 `search-button-proposal.html` 的动画/状态语言。
**没有照搬 SlimeFinder 的“无百分比 → 静态背景 + 已用时”前提**：SlimeFinder 的 GPU 阶段读不到百分比，
而 WitchFinder 的 CPU 与 GPU 都有真实的 `processed/total` 进度（GPU 扫描与收尾阶段仍是真实区域进度），
所以 WitchFinder 的搜索按钮始终保留 **determinate 真实百分比 + 整块背景填充**；只借鉴了它的视觉与
过渡动画，以及“取消 / 取消中 / 空结果”的状态分层。

## 搜索按钮（SearchPage.qml）

- **真实进度填充**：整块按钮背景按 `processed/total` 从左向右填充，中心显示两位小数真实百分比；
  进度填充渐变方向修正为水平、按完整按钮宽度铺开（不再随进度宽度压缩）；高光同样以按钮宽度为基准。
- **sheen 高光**：70% 按钮宽度的拖尾渐变 + 前缘硬切，1.35 s 循环、持续加速；用 `progressClip`
  （真实进度宽度的裁剪层）截断，所以高光速度不随进度缩放，且不会越过进度边界。
- **取消**：运行中悬停整条按钮 → 整块琥珀色「取消」层 + 2 s 扫光；点击后进入「正在取消中…」层
  （旋转图标 + 1.6 s 扫光）直到引擎真正停止；取消路径不会进入空结果态。
- **空结果**：仅当搜索 `completed`、无错误且结果行数为 0 时进入红色「没有找到结果」严重态：
  红色填充淡入 0.48 s，中心径向光晕扩散淡出 0.78 s，警告图标弹出/回正、文案上滑 0.42 s。
  失败、取消不进入；修改参数时 QmlBridge 把 phase 重置为 idle，红色态自动清除；点击红色按钮可重新搜索。
- **其它状态**：未就绪仍显示「缺少必要信息」并禁用；有结果完成后回到「开始搜索」；运行中下方提示加入
  **已用时间**（`搜索进行中 · 已用 mm:ss · ...`）。
- 所有状态同一 50 px 高度、同一按钮；运行中/空结果/悬停层 z 序保持单一交互。

## 硬件动画面板（HardwareActivityPanel.qml）

- **GPU**：空闲风扇静止且叶片淡显（0.32）；GPU 搜索时以约 32°/帧全速旋转、叶片满亮；
  从 CPU 切到 GPU（或预检完成进入 GPU 空闲）时做一次 0.9 s 的短暂起转自检；CPU 切换不做自检；
  搜索结束回到静止。
- **CPU**：空闲为紫色；CPU 实际搜索时 2.2 s 内渐变为暖金色，核心以 1.8 s 周期脉动；
  3 条热浪以 2.6 s 周期错峰上升/淡出（约 1 s 后出现并 1.2 s 渐显）；结束后颜色与热浪渐退回空闲。
- **切换/锁定**：开关滑块 240 ms 滑动、图标交叉缩放/淡入淡出；搜索中锁定开关，底部提示改为
  「搜索中 · 模式已锁定」。配色沿用 WitchFinder 紫/金主题（不照抄 SlimeFinder 的绿/橙）。
- GPU 不可用 / 当前档位不支持 / 预检中的显示与禁用逻辑保持 v0.5.4 的硬 GPU 契约不变。

## 验证

- `tests/test_ui_static.ps1`：**118 PASS**（原 112 + 6 条动画/数据语义断言：真实百分比与 sheen 裁剪、
  悬停/取消中扫光、空结果状态机与过渡、GPU 自检与风扇、CPU 升温与热浪）。
- `tests/test_ui_smoke.ps1` 重点场景：**53 checks / 7 scenarios PASS**：
  - `smoke-01-initial`（空闲 GPU 侧栏）
  - `smoke-02-running`（改为全图 30,000,000 半径、3.5 s：真实进度 + sheen + GPU 风扇全速）
  - **新增** `smoke-02b-cpu-running`（`WF_GPU_DISABLE=1`，r=1,000,000、3.2 s：CPU 金色 + 热浪 + 真实进度）
  - `smoke-03-done-known`、`smoke-04-nohit-123456789`（红色空结果态）、`smoke-13` / `smoke-13b`（GPU overlay）
- `tests/test_i18n.ps1`：25 PASS，683 条（新增 1 条运行时已用时文案）。
- `witchfinder_tests.exe`：**ALL TESTS PASSED（2533 checks）**；`witchfinder_java263_probe --selftest` PASS。
- 交互截图核对：真实进度/百分比较高光在填充边界内；CPU 运行态标题与芯片同步金色、热浪可见；
  完成 0 结果按钮为红色「没有找到结果」；鼠标移入运行中按钮显示琥珀「取消」层。

## 未变 / 已知边界

- 搜索算法、GPU 硬契约、纯 GPU 收尾、无静默 CPU 回退、Y>0 大范围阻止、Bedrock CPU-only 均未变。
- 结果精度边界同 v0.5.4（GPU 快速档 Y 为 63 列 baseheight 均值近似、不计算 CPU-only early-risk flags）。
- 动画依赖 Qt Quick 的 NumberAnimation/ColorAnimation/Canvas，无新增外部依赖；不改变窗口尺寸/最小尺寸。
