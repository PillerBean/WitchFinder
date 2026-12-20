import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    title: qsTranslate("WitchFinder", "更多选项")
    subtitle: qsTranslate("WitchFinder", "平台、版本与搜索范围之外的设置（其余规划中）")
    iconName: "sliders"
    cardWidth: 660
    cardHeight: 610
    footerHint: root.footerText()

    function footerText() {
        const _l = backend.locale
        let s = qsTranslate("WitchFinder", "当前实际搜索：")
        s += (backend.isBedrock ? "Bedrock · " : "Java · ") + backend.versionLabel
        s += " · " + backend.scopeSummary
        s += backend.isBedrock ? (" · " + qsTranslate("WitchFinder", "球壳覆盖搜索"))
                               : (" · " + (backend.javaExact ? qsTranslate("WitchFinder", "精确 Y ≤ ")
                                                             : qsTranslate("WitchFinder", "估算 Y ≤ ")) + backend.threshold)
        return s
    }

    Rectangle {
        Layout.fillWidth: true
        height: 44
        radius: 10
        color: Theme.amberSoft
        border.width: 1
        border.color: Theme.alpha(Theme.amber, 0.32)

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 8

            AppIcon { name: "info"; iconSize: 15; tone: "auto"; Layout.alignment: Qt.AlignVCenter }
            Text {
                Layout.fillWidth: true
                text: qsTranslate("WitchFinder", "平台、游戏版本与搜索范围已在「搜索设置 / 搜索范围」中开放；下列其余选项仍固定或尚未接入，修改它们不会改变实际搜索行为。")
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
        }
    }

    Repeater {
        model: {
            const _l = backend.locale
            return [
                { title: qsTranslate("WitchFinder", "游戏版本"), value: backend.versionLabel,
                  hint: qsTranslate("WitchFinder", "已在「搜索设置」按平台分组可选；更多版本随上游更新补充"),
                  pill: qsTranslate("WitchFinder", "可选"), tone: "brand" },
                { title: qsTranslate("WitchFinder", "平台"), value: backend.isBedrock ? qsTranslate("WitchFinder", "基岩版") : "Java",
                  hint: qsTranslate("WitchFinder", "Java 低 Y 筛选（原生精确档）与 Bedrock 球壳覆盖均可搜索"),
                  pill: qsTranslate("WitchFinder", "可用"), tone: "brand" },
                { title: qsTranslate("WitchFinder", "搜索范围"), value: qsTranslate("WitchFinder", "自定义中心 + 半径"),
                  hint: qsTranslate("WitchFinder", "中心 X/Z 与半径 R 可调（已按世界边界裁剪）；快捷范围预设规划中"),
                  pill: qsTranslate("WitchFinder", "可调"), tone: "brand" },
                { title: qsTranslate("WitchFinder", "世界类型"), value: qsTranslate("WitchFinder", "普通世界"),
                  hint: qsTranslate("WitchFinder", "巨型生物群系、单一沼泽群系规划中"),
                  pill: qsTranslate("WitchFinder", "规划中"), tone: "amber" },
                { title: qsTranslate("WitchFinder", "精度模式"),
                  value: backend.isBedrock
                         ? qsTranslate("WitchFinder", "球壳覆盖模型")
                         : (backend.javaExact ? qsTranslate("WitchFinder", "原生精确档")
                                              : qsTranslate("WitchFinder", "近似估算")),
                  hint: backend.isBedrock
                        ? qsTranslate("WitchFinder", "旧组 D≥6 的 96 格限制已建模；1.20–1.20.41 子集未建模；真实生成验证规划中")
                        : (backend.javaExact
                           ? qsTranslate("WitchFinder", "原生精确档；支持 26.3/26.2/1.21.6–26.1.2/1.21.5/1.21.4/1.21–1.21.3/26.4")
                           : qsTranslate("WitchFinder", "当前版本暂无原生精确引擎；真实生成验证规划中")),
                  pill: backend.isBedrock
                        ? qsTranslate("WitchFinder", "模型")
                        : (backend.javaExact ? qsTranslate("WitchFinder", "精确档")
                                             : qsTranslate("WitchFinder", "估算")),
                  tone: backend.isBedrock ? "amber" : (backend.javaExact ? "brand" : "amber") },
                { title: qsTranslate("WitchFinder", "线程数"), value: backend.threadCount + qsTranslate("WitchFinder", " 线程（自动）"),
                  hint: qsTranslate("WitchFinder", "逻辑核心 ") + backend.hardwareThreads + qsTranslate("WitchFinder", "；自定义线程数规划中"),
                  pill: qsTranslate("WitchFinder", "自动"), tone: "brand" },
                { title: qsTranslate("WitchFinder", "最大结果数"), value: backend.isBedrock ? qsTranslate("WitchFinder", "最佳单方案") : qsTranslate("WitchFinder", "全部"),
                  hint: qsTranslate("WitchFinder", "限制返回数量规划中；Bedrock 始终只输出覆盖最多的一座方案"),
                  pill: qsTranslate("WitchFinder", "规划中"), tone: "amber" }
            ]
        }
        delegate: Rectangle {
            Layout.fillWidth: true
            height: 50
            radius: 9
            color: Theme.surface2
            border.width: 1
            border.color: Theme.line

            RowLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 10
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 1
                    Text {
                        text: modelData.title
                        color: Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData.hint
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        elide: Text.ElideRight
                    }
                }
                Text {
                    text: modelData.value
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
                StatusPill {
                    text: modelData.pill
                    tone: modelData.tone
                }
            }
        }
    }
}
