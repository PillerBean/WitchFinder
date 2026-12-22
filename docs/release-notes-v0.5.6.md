# WitchFinder v0.5.6 — 修复运行中进度条左侧圆角被填充盖成直角

发布日期：2026-12-22
上一版：v0.5.5

## 问题

v0.5.5 的搜索按钮在运行中把整条进度填充（以及 sheen 高光）放在一个 `clip: true` 的 `Item` 里。
Qt Quick 的 `clip` 只按**矩形**边界裁剪，不遵循 `Rectangle.radius`，所以填充会盖住按钮的左侧圆角，
运行时左侧两个角变成直角（空闲、悬停取消、取消中、空结果层都有圆角，只有运行中进度层没有）。
这是 v0.5.5 引入的回归。

## 修复

- 运行中的进度填充 + sheen 改为 **Canvas 圆角裁剪路径**（`progressCanvas`）：
  - 左端使用与 `actionBar.radius` 一致的圆角（`r=10`）；右端在**真实进度边界**平切，保持“整块填充”的语义；
  - 进度宽度 ≤ 2r 时画成小胶囊；达到 100% 时四角都按按钮圆角收圆；中间态只有左侧圆角；
  - 填充与 sheen 共用同一圆角 clip，因此高光也不会从左侧圆角外溢出；
  - 水平填充渐变（brand700 → brand500）、70% 宽度的 13 段拖尾 + 前缘硬切 sheen、1.35 s 加速循环、
    阴影/百分比文字/悬停取消/取消中/空结果状态均保持 v0.5.5 的表现。
- 其它状态层（空闲、悬停取消、取消中、空结果）本来就使用 `radius: actionBar.radius` 的 Rectangle，
  未受影响。
- 新增 1 条静态回归断言（`UI static` 119 PASS）：验证 Canvas 裁剪路径包含左侧圆角、满进度四角、以及
  小进度的胶囊分支，防止再次退回矩形 `clip`。
- 截图复核：
  - 中途 33.05%：左圆角可见、sheen 在进度边界内被硬切、右侧保持直角平切；
  - 100.00%：四角圆角与按钮外轮廓一致；100% 时百分比仍显示真实 `100.00%`。
  - 与 v0.5.5 相同位置的像素采样：圆角外侧像素现为页面背景（之前是填充色）。

## 验证

- `tests/test_ui_static.ps1`：**119 PASS**（原 118 + 圆角回归断言）。
- 动画重点 smoke：**53 checks / 7 scenarios PASS**（初始、GPU 全图运行中、CPU 运行中、完成、
  无结果、GPU overlay、GPU 不可用；stderr 仍为空，无 QML/Canvas 警告）。
- `tests/test_i18n.ps1`：25 PASS（683 条）；`witchfinder_tests.exe`：**ALL TESTS PASSED（2533 checks）**；
  `witchfinder_java263_probe --selftest` PASS。
- 版本：**v0.5.6**。搜索算法、GPU 硬契约、结果集与 v0.5.5 完全相同（无改动）。
