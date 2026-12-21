# 使用教程 · WitchFinder v0.5.1

适用版本：**WitchFinder v0.5.1（预览版，Windows 10/11 x64）**。
当前能力：Java 1.21–26.4（7 个版本组）原生精确筛选、Bedrock 0.14.0–26.71（17 组）刷怪球壳覆盖、
真实群系上色地图、OpenCL GPU 预筛（Java 原生精准档）。

> 更早的 v0.3.x / v0.4.0 界面截图与历史 QA 记录保留在 `docs/images`、`docs/qa-report.md` 与
> `docs/research`；当前版本行为以本页、`README.md`、`CHANGELOG.md` 与程序界面为准。

## 1. 启动前

- 系统：Windows 10/11 x64；解压便携包后双击 `WitchFinder.exe`。
- 必须保留整个目录：Qt DLL、`WitchFinder\`（QML 元数据）、`i18n\`、`WitchFinderBedrock.dll`、
  `licenses\`。不要只复制 exe。
- 不需要 JDK / Python / 安装器。OpenCL 加速使用系统显卡驱动自带的 `OpenCL.dll`；
  没有可用 GPU 或驱动时自动回退 CPU，不影响结果。
- 游戏版本：Java 1.21–26.4（7 组，默认 26.4）；Bedrock 0.14.0–26.71（17 组，默认 26.60–26.71）。
  Java 1.20.6 及更早不支持；Bedrock 26.66 / 1.3 / 1.15 不存在。

## 2. 搜索工作台（Java 低 Y）

1. 平台选「Java」，选择版本组（26.3、26.4、26.2、1.21.x 等）。
2. 输入世界种子；设置中心 X / Z、半径（正方形半边长，按世界边界裁剪；Java 上限 30,000,000）。
3. 选择搜索档：
   - **原生精准档（默认）**：fast 候选预筛 + native exact start gate / HPos。
  候选发现是 **lossy**（可能漏候选）；开启 GPU 时优先使用 OpenCL 预筛，
     否则走 CPU 多线程 fast 路径。
   - **完全穷举档**：枚举全部 placement candidate，仅用 lossless `gate263_precheck` 修枝，
     **不会漏候选**，但仅 CPU 且慢（大范围有 ETA、>60 秒确认与大范围守卫）。
4. 设置 Y 下限 / Y 上限（默认 −64 / −40）与最大结果数（默认 10；0 表示不限）。
5. 点击开始搜索。搜索期间可查看进度、取消；完全穷举档大范围会先要求确认。
6. 结果按 `(Y, X, Z)` 升序排序；点击结果行可复制 `/tp X Y Z`。
   默认种子 `-143551518615525778`、中心 0/0、半径 262144 → `(15008, −54, −2784)`。

### GPU 预筛行为

- Java 原生精准档启用；Bedrock、完全穷举档自动走 CPU。
- 侧栏 / 「设置 → 后端与 GPU」/「GPU 状态」弹层显示真实设备名（如 `gfx1031`）、可用性、
  当前或上次搜索是否使用 GPU 预筛。GPU 开关默认开启（fresh profile），运行中禁用；关闭后全部 CPU。
- GPU 管线：候选生成 → erosion → climate → 9 叶 swamp 决策树 → 候选压实。
  Y 上限 ≤ −40 时 GPU 额外做 entrance(y=40..60) 低 Y 预筛，CPU 做 PSL ≥ 56 → baseheight；
  Y 上限 > −40 时 GPU 返回 swamp 候选，CPU 再做 final_get(probeY) → baseheight → 精确 start gate / HPos。
- OpenCL 编译结果缓存到 `%LOCALAPPDATA%\PillerBean\WitchFinder\opencl-cache\`。
  同一进程首次使用 GPU 需要编译或加载内核（约 0.6–1.7 秒）；后续搜索约 0.06 秒。
- 无 OpenCL / 内核编译失败 / 运行错误：自动回退 CPU 多线程，搜索日志会提示回退。
- 目标机（RX 6750 GRE 10GB / Ryzen 5 5600）：全图 13.73B 区域 **33.82 s**；
  默认范围 CPU **0.314 s**、GPU 缓存后 **0.058 s**。其他硬件/首次冷启动会更慢。

## 3. 结果、地图与 `/tp`

- 结果列表包含排名、精确 Y（HPos）、X / Z、early-risk 标记与 `/tp` 文本；
  点击行复制命令，粘贴到游戏聊天栏即可（Java；Bedrock 的 Y 使用 `~`）。
- `hposRisk()` / early-risk 标记来自 camp / trial / ruined portal / mineshaft / 其他 Beardifier 的保守包络；
  flagged 候选不应称为 certified exact，建议进游戏确认。
- 地图按当前版本、种子与范围绘制 y=63 真实群系颜色，叠加搜索框、命中点 / 覆盖球壳与图例；
  支持平移、缩放与「居中」。群系颜色仅用于参考，不参与搜索门。

## 4. Bedrock 覆盖搜索

- 平台选「基岩版」，选择版本组、种子、中心、半径与模拟距离 D（默认 4，可调 4–12）。
- 求解在给定范围内能覆盖最多沼泽小屋的单个 AFK 球壳方案（24 格内径；D 决定外径与 chunk 限制）。
- 96 格水平限制仅在 1.16–1.17.41、1.18、1.19 三组且 D≥6 时建模；1.20–1.20.41 子集未建模。
- 覆盖是**几何模型**：不模拟 Y / 地形 / 洞穴 / 真实刷怪与农场产出，非 BDS oracle；
  大簇为启发式，不保证全局最优；结果请进游戏验证。

## 5. 设置、GPU 面板与日志

- **通用**：主题、界面语言（简体中文 / 繁體中文 / English）。
- **搜索**：当前版本的范围、Y 区间、最大结果数、Java 搜索档等参数说明。
- **后端与 GPU**：GPU 加速开关、当前搜索后端、设备可用性 / 名称、逻辑核心 / 搜索线程、资源占用。
「GPU 加速（OpenCL）」关闭后全部使用 CPU；Bedrock / 穷举档仍会自动走 CPU。
- **日志 / 活动栏**：搜索进度、完成日志、后端提示；反馈与命令终端为预览功能。
- **高级**：恢复默认设置（会恢复浅色、GPU 开启、Java 26.4、中心 0/0、半径 262144、D=4，
  并清空当前结果；运行中不会生效）；检查更新仅访问 GitHub Releases。
- **帮助与教程**（F1）、**关于 WitchFinder**、**GPU 状态**、**低 Y 条件** 等弹层可从侧栏或顶栏打开。

## 6. 准确性与边界

- **fast / 原生精准档**：候选发现是 lossy 预筛；已知 11 公开参考点与 oracle 范围已对拍，
  但任意未知 seed 不保证与完全穷举档完全相同。
- **完全穷举档**：保证不漏 placement candidate；仍共用同一 exact 预测器；CPU-only，全图不可实际完成。
- **Java 版本**：7 组均为 native 精确档；26.4 高度 288,000/288,000 exact；旧 era 仍有
  1/288,000 列高度残余；Beardifier / stronghold 未逐列写回 HPos。
- **Bedrock**：见 §4，几何模型而非游戏内实测。
- 本工具是离线筛选辅助，不是官方生成验证；`/tp` 只是文本命令。

## 7. 故障排查

- **QML root failed to load**：缺少 `WitchFinder\` 或 Qt 插件，请解压完整 zip。
- **Bedrock 搜索失败 / 群系地图紫色**：缺少 `WitchFinderBedrock.dll`。
- **GPU 不可用 / 自动回退 CPU**：显卡驱动未提供 OpenCL，或配置为 Bedrock / 穷举档；
  可在 GPU 状态弹层查看设备；CPU 路径仍可正常搜索。
- **首次 GPU 搜索较慢**：内核编译（约 1–2 秒）；之后会使用磁盘缓存。
- **结果与参考不同**：确认版本组、种子、中心/半径、Y 上限与搜索档；fast 档为 lossy。

更多细节见 [README](../README.md)、[release-notes-v0.5.1.md](release-notes-v0.5.1.md)、
[research/opencl-gpu-feasibility.md](research/opencl-gpu-feasibility.md) 与 [CHANGELOG.md](../CHANGELOG.md)。
