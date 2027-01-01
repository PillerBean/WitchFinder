import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    title: qsTranslate("WitchFinder", "帮助与快速开始")
    subtitle: qsTranslate("WitchFinder", "第一次使用 WitchFinder？三步找到女巫小屋候选或 Bedrock 覆盖方案")
    iconName: "help"
    cardWidth: 740
    cardHeight: 650
    footerHint: qsTranslate("WitchFinder", "Esc / 点击遮罩关闭")

    InfoSection {
        heading: qsTranslate("WitchFinder", "快速开始")
        lines: [
            qsTranslate("WitchFinder", "① 在「搜索设置」选择平台（Java / 基岩版）与游戏版本；平台切换后版本列表与默认版本会自动切换。"),
            qsTranslate("WitchFinder", "② 填写世界种子（例如 -143551518615525778），在「搜索范围」设置中心 X / Z 与半径 R；超出范围上限 ±30,000,000 的部分会自动裁剪。"),
            qsTranslate("WitchFinder", "③ 点击「开始搜索」：Java 按 Y 门槛筛选低 Y 候选（精度说明见下方「Java 精度档」）；Bedrock 在「Bedrock 覆盖搜索」中设置模拟距离，求解覆盖最多小屋的 AFK 中心。"),
            qsTranslate("WitchFinder", "④ 点击任意一条结果会自动选中并让地图跳转到该结果（Java 聚焦命中点、Bedrock 聚焦覆盖小屋）；行尾「复制 / tp」会同时选中并复制 /tp（Bedrock 的 Y 使用 ~）。")
        ]
    }

    InfoSection {
        heading: qsTranslate("WitchFinder", "当前版本（v%1）提供什么").arg(Qt.application.version)
        lines: [
            qsTranslate("WitchFinder", "Java：按群系算法变化分组的多个正式版本（完整列表与当前选择见「搜索设置」下拉，新→旧，默认取最新组 26.4–26.4.1）；全部 11 个版本组（26.4–26.4.1、26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、1.20–1.20.6、1.19.3–1.19.4、1.19–1.19.2、1.18–1.18.2）均使用原生精确档。只保留精确 Y 落在 [Y下限, Y上限] 内的候选（默认 [−64, −40]，两栏均可修改，允许 −64..320）；按「Y 升序 → X 升序 → Z 升序」排列。"),
            qsTranslate("WitchFinder", "Bedrock：按群系算法变化分组的多个正式版本（完整列表与当前选择见下拉；0.14–0.16 会标注「近似」）；按 24 格内径的刷怪球壳与模拟距离 D（4–12，默认取游戏默认值 4，可在「Bedrock 覆盖搜索」调整）求解覆盖数量最多的单方案。1.16–1.17.41 / 1.18 / 1.19 组在 D≥6 时已建模 96 格水平限制。"),
            qsTranslate("WitchFinder", "搜索范围：中心 X / Z 可调，半径为正方形半边长；Java 上限 30,000,000 格，Bedrock 上限 2,097,152 格，并按世界边界裁剪。有效范围、区域数与区域边界会实时显示。"),
            qsTranslate("WitchFinder", "地图：按当前版本、种子与可视范围绘制真实群系颜色（y=63 采样），并显示有效搜索框、区域网格、命中点 / 覆盖球壳、覆盖小屋与群系图例；无种子或群系不可用时保留紫色底图。"),
            qsTranslate("WitchFinder", "种子列表（批量筛选）已移除，不再开发；Java 快捷半径（局部 / 附近 / 较大 / 全图）已可用，点击即改半径并参与搜索；自定义范围预设档位未实装。本工具为预览版、离线筛选辅助，不做真实生成验证（官方 oracle）；结果请进游戏确认。OpenCL GPU 全程搜索仅用于 Java 原生精准档；完全穷举档只提醒、仅使用 CPU（已开启的 GPU 不参与）；Bedrock 仅 CPU。开启 GPU 时会先做完整检测，失败则开关回退并保持 CPU，可再次点击开关或「重新检测」重试。")
        ]
    }

    InfoSection {
        heading: qsTranslate("WitchFinder", "Java 精度档（v%1）").arg(Qt.application.version)
        lines: [
            qsTranslate("WitchFinder", "精确档：WitchFinder 原生精确引擎（逐版本真实 RTree / 群系门 + 精确 footprint 地形高度 + early-structure risk flags）。按实际朝向的 7×9 / 9×7 footprint 取地表高度并平均；26.2 与 26.4 的 11 个公开参考点均与 trueY 11/11 一致。"),
            qsTranslate("WitchFinder", "支持全部 11 个 Java 组（26.4–26.4.1、26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、1.20–1.20.6、1.19.3–1.19.4、1.19–1.19.2、1.18–1.18.2）。26.4 高度已与 Oracle 288,000/288,000 一致；仅旧 era 仍有 1 列残余（见研究文档），其余经 Oracle 回归验证；结果仍建议进游戏确认。"),
            qsTranslate("WitchFinder", "两档（仅 Java）：原生精准档（默认）用 native qy14 climate 嗅探 + 实际 footprint 中心 baseheight 预筛，再精确重算；速度快但候选发现不保证穷尽。完全穷举档逐个 placement candidate、仅用无损 precheck，不漏候选但慢：默认范围约 4–5 分钟（自动 10 线程 / 12 线程；单线程约 15 分钟）。只提醒、不阻止开始：显示预计耗时，并说明仅使用 CPU，已开启的 GPU 不参与。"),
            qsTranslate("WitchFinder", "默认范围（种子 -143551518615525778、中心 0,0、半径 262,144）下，原生精准档为 Y −54：v0.5.12 实测约 0.08–0.11 s（12 线程，best 0.082 / median 0.107 s）/ 0.336–0.358 s（单线程），机器相关（Ryzen 5 5600，详见 docs/release-notes-v0.5.12.md）；当前实现采用 erosion 部分和早退 gate、角点高度缓存、动态 band 调度与 TLS 并行；进度与提前取消已接入。LowYSwampHut 2.0.3 引擎已移除；cubiomes 仅保留群系地图与 RTree 数据表用途。"),
            qsTranslate("WitchFinder", "原生精确档由本地引擎离线计算，不是官方游戏内实测或真实结构生成；仍建议进游戏确认。")
        ]
    }

    InfoSection {
        heading: qsTranslate("WitchFinder", "结果可信度")
        lines: [
            qsTranslate("WitchFinder", "Java 近似档已不再用于当前 11 个版本组（全部原生精确）；未来若出现暂无原生引擎的新版本，仍会回退到 cubiomes 近似口径（按 footprint 平均地表高度，不含雕刻层/含水层）。旧 26.4 近似档为 8/11 完全一致、最大偏差 −9 格，现已被原生精确档取代。"),
            qsTranslate("WitchFinder", "Bedrock 覆盖：按水平欧氏距离的球壳几何模型估算（内半径 24 格）。现代模型（1.16–1.17.41 起，1.16 早期为近似）：D = 4 时 24–44 格、D > 4 时 24–128 格并附加区块 taxicab ≤ D−1；旧版模型（0.14–1.14 组）：约 24–54 格并忽略模拟距离。1.16–1.17.41 / 1.18 / 1.19 组在 D≥6 时已建模 1.20.50 前的 96 格水平限制（小屋所在区块 NW 中心 chunk×16+7 距 AFK 欧氏 ≤96 格，含端点），D=4/5 不受影响；1.20–1.21.44 混合组保持现代模型，其中 1.20–1.20.41 子集仍未建模。不模拟真实刷怪，不估算 Y。"),
            qsTranslate("WitchFinder", "0.14–0.16 版本组的群系上色与生成按上游 1.0 近似；Bedrock 的覆盖结果、Java 的精确档都只是筛选依据，建议进游戏验证。")
        ]
    }

    InfoSection {
        heading: qsTranslate("WitchFinder", "离线与隐私")
        lines: [
            qsTranslate("WitchFinder", "不收集遥测、不联网搜索。只有当你点击「检查更新」时才会访问 GitHub Releases。"),
            qsTranslate("WitchFinder", "更完整的公式与规则说明见「条件说明 / 规则说明」；快捷键：F11 全屏、Ctrl+` 活动栏、Esc 关闭弹层。")
        ]
    }
}
