import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    title: backend.isBedrock ? qsTranslate("WitchFinder", "Bedrock 覆盖规则") : qsTranslate("WitchFinder", "低 Y 条件说明")
    subtitle: backend.isBedrock
              ? qsTranslate("WitchFinder", "刷怪球壳覆盖模型、模拟距离与版本差异")
              : (backend.javaExact
                 ? qsTranslate("WitchFinder", "Java 低 Y 筛选条件与「精确 Y」的含义（原生精确档）")
                 : qsTranslate("WitchFinder", "Java 低 Y 筛选条件与「估算 Y」的含义"))
    iconName: "sliders"
    cardWidth: 740
    cardHeight: 670
    footerHint: backend.isBedrock
                ? qsTranslate("WitchFinder", "覆盖结果基于几何模型，请进游戏验证")
                : (backend.javaExact
                   ? qsTranslate("WitchFinder", "精确档由本地原生引擎离线计算，仍请进游戏确认")
                   : qsTranslate("WitchFinder", "估算结果仅供筛选参考，请进游戏确认"))

    // ---- current condition callout ----
    Rectangle {
        Layout.fillWidth: true
        height: 58
        radius: 10
        color: Theme.brand50
        border.width: 1
        border.color: Theme.lineStrong

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 10

            Text {
                text: backend.isBedrock ? qsTranslate("WitchFinder", "当前球壳") : qsTranslate("WitchFinder", "当前门槛")
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: 10
            }
            Text {
                Layout.fillWidth: true
                text: {
                    // bedrockSpawnHint also depends on the version group; read
                    // these so the binding refreshes on version / locale changes.
                    const _l = backend.locale
                    const _v = backend.versionId
                    const _d = backend.bedrockSimDistance
                    return backend.isBedrock
                           ? backend.bedrockSpawnHint
                           : (backend.javaExact
                              ? qsTranslate("WitchFinder", "精确 Y ≤ ") + backend.threshold
                              : qsTranslate("WitchFinder", "估算 Y ≤ ") + backend.threshold)
                }
                color: Theme.brandText
                font.family: Theme.monoFamily
                font.pixelSize: backend.isBedrock ? 12 : 19
                font.weight: Font.DemiBold
                wrapMode: Text.Wrap
                elide: backend.isBedrock ? Text.ElideNone : Text.ElideRight
            }
            StatusPill {
                visible: !backend.isBedrock
                text: backend.javaExact ? qsTranslate("WitchFinder", "原生精确档")
                                        : qsTranslate("WitchFinder", "近似估算")
                tone: backend.javaExact ? "brand" : "amber"
                dot: true
            }
            StatusPill {
                text: (backend.isBedrock ? "Bedrock · " : "Java · ") + backend.versionLabel
                tone: "brand"
                dot: true
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: scopeInfo.implicitHeight + 16
        radius: 8
        color: Theme.surface2
        border.width: 1
        border.color: Theme.line

        Text {
            id: scopeInfo
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 11
            anchors.rightMargin: 10
            anchors.topMargin: 8
            text: qsTranslate("WitchFinder", "当前有效范围：") + backend.scopeSummary
                  + qsTranslate("WitchFinder", "（单位：格；超出世界边界 ±30,000,000 的部分会裁剪）")
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: 9
            wrapMode: Text.Wrap
            lineHeight: 1.35
        }
    }

    // ======================= Java: third-party exact tier =======================
    InfoSection {
        visible: !backend.isBedrock && backend.javaExact
        heading: qsTranslate("WitchFinder", "Java 精度档（v0.5.6）")
        lines: [
            qsTranslate("WitchFinder", "精确档：WitchFinder 原生精确引擎（逐版本真实 RTree / 群系门 + 精确 footprint 地形高度 + early-structure risk flags）。按实际朝向的 7×9 / 9×7 footprint 取地表高度并平均；26.2 与 26.4 的 11 个公开参考点均与 trueY 11/11 一致。"),
            qsTranslate("WitchFinder", "支持全部 7 个 Java 组（26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、26.4）。26.4 高度已与 Oracle 288,000/288,000 一致；仅旧 era 仍有 1 列残余（见研究文档），其余经 Oracle 回归验证；结果仍建议进游戏确认。"),
            qsTranslate("WitchFinder", "两档（仅 Java）：原生精准档（默认）用 native qy14 climate 嗅探 + 实际 footprint 中心 baseheight 预筛，再精确重算；速度快但候选发现不保证穷尽。完全穷举档逐个 placement candidate、仅用无损 precheck，不漏候选但慢：默认范围约 4–5 分钟（12 线程；单线程约 15 分钟），需打开确认开关；预计超过约 30 分钟的范围（约 600 万区域）被守卫阻止。"),
            qsTranslate("WitchFinder", "默认范围（种子 -143551518615525778、中心 0,0、半径 262,144）下，原生精准档为 Y −54，约 0.65 s（12 线程）/3.4 s 单线程（erosion 早退 + final_get 低 Y 代理 + TLS 并行）；进度与提前取消已接入。LowYSwampHut 2.0.3 引擎已移除；cubiomes 仅保留群系地图与 RTree 数据表用途。"),
            qsTranslate("WitchFinder", "原生精确档由本地引擎离线计算，不是官方游戏内实测或真实结构生成；仍建议进游戏确认。")
        ]
    }

    InfoSection {
        visible: !backend.isBedrock && backend.javaExact
        heading: qsTranslate("WitchFinder", "当前公式（精确档）")
        lines: [
            qsTranslate("WitchFinder", "按实际朝向取 footprint：南 / 北 → 7×9，东 / 西 → 9×7（X×Z，共 63 列）。"),
            qsTranslate("WitchFinder", "对 footprint 计算精确地表高度（含含水层与雕刻层）并取平均，得到「精确 Y」（HPos）；再通过真实沼泽群系门，并按闭区间 [Y下限, Y上限] 过滤（默认 [−64, −40]，两栏均可填写）。"),
            qsTranslate("WitchFinder", "结果按精确 Y 升序、再按 X 与 Z 升序输出；「距中心」为小屋到搜索中心 (中心X, 中心Z) 的水平距离。最大结果数仅截断排序后的显示列表（默认 10，0=不限）：先全量搜索 → 排序 → 截断显示，进度/总数保留全量命中数，界面显示「显示 N / 共 M」。")
        ]
    }

    InfoSection {
        visible: !backend.isBedrock && backend.javaExact
        heading: qsTranslate("WitchFinder", "不包含什么 / 规划中（精确档）")
        lines: [
            qsTranslate("WitchFinder", "原生精确档不是官方游戏内实测，也不运行真实结构 piece 生成、碰撞、玩家站立脚底 Y 或真实刷怪；不保证候选在游戏内一定生成。原生精准档为 lossy 候选发现，不保证穷尽；如需完整枚举请用完全穷举档（慢，仍受确认/范围守卫约束）。两档都保留 early/Beardifier risk 与旧 era 1 列边界，请进游戏确认。"),
            qsTranslate("WitchFinder", "真实生成验证（官方 oracle）仍规划中；结果表中的「验证」列在精确档显示「精确」（原生精确档），不代表已进游戏验证。"),
            qsTranslate("WitchFinder", "可建农场评分、覆盖率与 AFK 挂机点：规划中，结果表中的「农场」列目前显示为「—」。")
        ]
    }

    InfoSection {
        visible: !backend.isBedrock && backend.javaExact
        heading: qsTranslate("WitchFinder", "精度参考（精确档 · 11 个参考点）")
        lines: [
            qsTranslate("WitchFinder", "原生精确档：26.2 与 26.4 的 11 个公开参考点均与 trueY 11/11 一致（旧 26.4 近似档仅 8/11，已被取代）。"),
            qsTranslate("WitchFinder", "默认范围下种子 -143551518615525778 的 (15008, -2784)：26.3 与 26.4 原生精确档均为 Y −54。"),
            qsTranslate("WitchFinder", "参考点分布在全图；默认中心 (0, 0)、半径 262,144 格只覆盖其中的第 2 点。仅旧 era 仍有 1 列残余高度（26.4 高度已 288,000/288,000 与 Oracle 一致），实际表现请以游戏内验证为准。")
        ]
    }

    // ======================= Java: cubiomes estimate tier =======================
    InfoSection {
        visible: !backend.isBedrock && !backend.javaExact
        heading: qsTranslate("WitchFinder", "当前公式（原生精确档）")
        lines: [
            qsTranslate("WitchFinder", "当前 7 个 Java 组均使用原生精确档；近似档仅作为未来暂无原生引擎版本的回退口径（cubiomes 等效地形按 footprint 平均地表高度）。"),
            qsTranslate("WitchFinder", "先用所选版本的 cubiomes 等效算法求每个区域的女巫小屋候选原点，并检查群系是否为沼泽（群系门）。不同版本组对应各自的群系 / 群系算法。"),
            qsTranslate("WitchFinder", "按朝向取 footprint：南 / 北 → 7×9，东 / 西 → 9×7（X×Z，共 63 列）。"),
            qsTranslate("WitchFinder", "对 footprint 的 63 列取所选版本 cubiomes 等效地形噪声的地表高度，求和后整数除以 63（向零取整），得到「估算 Y」。"),
            qsTranslate("WitchFinder", "只保留估算 Y ≤ −40 的候选，并按估算 Y 升序、再按 X 与 Z 升序输出；「距中心」为小屋到搜索中心 (中心X, 中心Z) 的水平距离。")
        ]
    }

    InfoSection {
        visible: !backend.isBedrock && !backend.javaExact
        heading: qsTranslate("WitchFinder", "不包含什么（近似档）")
        lines: [
            qsTranslate("WitchFinder", "不含雕刻层（carver）、含水层（aquifer）、真实结构 piece 生成与碰撞；因此它不是官方精确结构高度，也不是玩家站立脚底 Y。"),
            qsTranslate("WitchFinder", "不保证候选在游戏中一定生成，也不保证找到所有可能的小屋。请把它当作候选筛选工具，并进游戏确认。")
        ]
    }

    InfoSection {
        visible: !backend.isBedrock && !backend.javaExact
        heading: qsTranslate("WitchFinder", "旧近似档误差参考（26.4 · 11 个参考点，已被取代）")
        lines: [
            qsTranslate("WitchFinder", "旧 26.4 近似档（已被原生精确档取代）：8/11 完全一致 · 10/11 误差 ≤1 格 · 11/11 误差 ≤10 格；最大偏差为第 11 点的 −9 格。"),
            qsTranslate("WitchFinder", "已知种子 -143551518615525778 的 (15008, -2784)：26.3 与 26.4 原生精确档均为 Y −54。"),
            qsTranslate("WitchFinder", "参考点分布在全图；搜索范围已可调，默认中心 (0, 0)、半径 262,144 格，只覆盖其中的第 2 点。当前 7 个 Java 组均用原生精确档；实际表现请以游戏内验证为准。")
        ]
    }

    InfoSection {
        visible: !backend.isBedrock && !backend.javaExact
        heading: qsTranslate("WitchFinder", "规划中（当前不参与筛选）")
        lines: [
            qsTranslate("WitchFinder", "真实生成验证（官方 oracle）：规划中，结果表中的「验证」目前只标记为「估算」。"),
            qsTranslate("WitchFinder", "可建农场评分、覆盖率与 AFK 挂机点：规划中，结果表中的「农场」列目前显示为「—」。")
        ]
    }

    // ======================= Bedrock =======================
    InfoSection {
        visible: backend.isBedrock
        heading: qsTranslate("WitchFinder", "覆盖模型（几何近似）")
        lines: [
            qsTranslate("WitchFinder", "以建议 AFK 中心为原点，统计水平欧氏距离 d 满足「内半径 24 格 < d ≤ 外半径」且通过区块限制的沼泽小屋结构原点数量；只输出覆盖数量最多的一个 AFK 中心方案。"),
            qsTranslate("WitchFinder", "现代模型（1.16–1.17.41 起，1.16 早期按近似处理）：模拟距离 D = 4 时外半径为 44 格、无额外区块限制；D > 4 时外半径为 128 格，并要求玩家与小屋所在区块的 taxicab 距离 ≤ D−1。"),
            qsTranslate("WitchFinder", "1.16–1.17.41 / 1.18 / 1.19 组在 D≥6 时另有 96 格水平限制：小屋所在区块 NW 中心（chunk×16+7）距 AFK 的欧氏距离须 ≤96 格（含端点）；D=4/5 不受影响。"),
            qsTranslate("WitchFinder", "旧版模型（0.14–1.14 等早期版本组）：球壳约 24–54 格、忽略模拟距离；1.16–1.17.41 组起已随模拟距离变化（1.16.100 起），1.16 早期为近似。"),
            qsTranslate("WitchFinder", "结果给出覆盖数、建议 AFK 中心、覆盖小屋列表（按小屋坐标 (x,z) 升序，界面显示距 AFK）、扫到的沼泽小屋总数与球壳参数；不估算 Y，/tp 命令的 Y 使用 ~ 以保持当前高度。")
        ]
    }

    InfoSection {
        visible: backend.isBedrock
        heading: qsTranslate("WitchFinder", "版本与近似")
        lines: [
            qsTranslate("WitchFinder", "版本按群系算法变化分组；模拟距离 D 的取值范围为 4–12（默认取游戏默认值 4），修改 D 或版本会清空当前结果。"),
            qsTranslate("WitchFinder", "0.14–0.16 版本组的群系上色与生成按上游 1.0 近似（界面会标注「近似」）；旧版球壳（0.14–1.14 等早期组）仅以 24–54 格近似，忽略模拟距离。"),
            qsTranslate("WitchFinder", "1.20–1.21.44 混合组保持现代模型（1.20.50+ 行为）；其中 1.20–1.20.41 子集的 1.20.50 前 96 格限制仍未建模。")
        ]
    }

    InfoSection {
        visible: backend.isBedrock
        heading: qsTranslate("WitchFinder", "不包含什么 / 规划中")
        lines: [
            qsTranslate("WitchFinder", "不模拟真实刷怪、生物上限、洞穴层、基岩层或玩家可达性，也不含结构碰撞；1.16–1.17.41 / 1.18 / 1.19 组 D≥6 的 96 格水平限制已建模，但 1.20–1.21.44 混合组中的 1.20–1.20.41 子集仍未建模；不是官方精确结果。"),
            qsTranslate("WitchFinder", "真实生成验证、可建农场评分与覆盖率（含平台 / 挂机安全点）仍为规划中；覆盖方案仅用于筛选 AFK 中心候选，建议进游戏验证。")
        ]
    }
}
