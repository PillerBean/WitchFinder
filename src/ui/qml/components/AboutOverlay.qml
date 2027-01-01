import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    title: qsTranslate("WitchFinder", "关于 WitchFinder")
    subtitle: qsTranslate("WitchFinder", "低 Y 女巫小屋查找器 · 离线桌面工具")
    iconName: "info"
    cardWidth: 640
    cardHeight: 640
    primaryText: qsTranslate("WitchFinder", "打开 GitHub 仓库")
    primaryIcon: "external"
    footerHint: "PolyForm Noncommercial 1.0.0 · cubiomes MIT · UI adapted from SlimeFinder"
    onPrimaryClicked: backend.openUrl("https://github.com/PillerBean/WitchFinder")

    RowLayout {
        Layout.fillWidth: true
        spacing: 14

        Image {
            width: 64
            height: 64
            source: "qrc:/icons/brand-mark.png"
            sourceSize.width: 128
            sourceSize.height: 128
            fillMode: Image.PreserveAspectFit
            smooth: true
        }
        ColumnLayout {
            spacing: 2
            RowLayout {
                spacing: 8
                Text {
                    text: "WitchFinder"
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 24
                    font.weight: Font.DemiBold
                }
                StatusPill {
                    text: "v" + Qt.application.version
                    tone: "brand"
                }
            }
            Text {
                text: qsTranslate("WitchFinder", "低 Y 女巫小屋查找器 · Low-Y Witch Hut Finder")
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: 11
            }
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTranslate("WitchFinder", "面向 Minecraft Java 版与基岩版的离线桌面工具：Java 支持多个版本组并筛选低 Y 女巫小屋候选（26.4–26.4.1、26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、1.20–1.20.6、1.19.3–1.19.4、1.19–1.19.2、1.18–1.18.2 共 11 组全部使用原生精确档；旧 era 仍有极少数列残余，详见研究文档；26.4 高度已 288,000/288,000 与 Oracle 一致）；Bedrock 按刷怪球壳覆盖求解覆盖最多小屋的 AFK 中心（1.16–1.17.41 / 1.18 / 1.19 组 D≥6 的 96 格限制已建模，1.20–1.20.41 子集仍未建模）。支持可调中心与半径、真实群系上色地图，并可一键复制 /tp 命令。当前 v%1 为预览版：精确档、估算 Y 与覆盖模型都不是官方游戏内实测结果，仅供筛选参考。").arg(Qt.application.version)
        color: Theme.ink2
        font.family: Theme.fontFamily
        font.pixelSize: 11
        wrapMode: Text.Wrap
        lineHeight: 1.5
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: infoColumn.implicitHeight + 22
        radius: 10
        color: Theme.surface2
        border.width: 1
        border.color: Theme.line

        ColumnLayout {
            id: infoColumn
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 11
            spacing: 8

            Repeater {
                model: {
                    const _l = backend.locale
                    return [
                        { k: qsTranslate("WitchFinder", "版本"), v: "WitchFinder v" + Qt.application.version + qsTranslate("WitchFinder", "（预览版）") },
                        { k: qsTranslate("WitchFinder", "项目许可"), v: "PolyForm Noncommercial 1.0.0" },
                        { k: qsTranslate("WitchFinder", "算法参考"), v: qsTranslate("WitchFinder", "cubiomes 与 cubiomes-bedrock（MIT，独立移植；不包含 Mojang 代码）；WitchFinder 原生精确引擎（自研；Java 两档全部 native；LowYSwampHut 引擎已移除）") },
                        { k: qsTranslate("WitchFinder", "版本与地图"), v: qsTranslate("WitchFinder", "Java / Bedrock 多版本组（Java 11 组均为原生精确档）；群系地图按 y=63 真实群系采样（0.14–0.16 为近似）") },
                        { k: qsTranslate("WitchFinder", "界面来源"), v: qsTranslate("WitchFinder", "改编自同一作者的 SlimeFinder QML 界面（紫色女巫主题）") },
                        { k: qsTranslate("WitchFinder", "项目仓库"), v: "github.com/PillerBean/WitchFinder" }
                    ]
                }
                delegate: RowLayout {
                    Layout.fillWidth: true
                    spacing: 10
                    Text {
                        Layout.preferredWidth: 108
                        text: modelData.k
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                    }
                    Text {
                        Layout.fillWidth: true
                        text: modelData.v
                        color: Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        wrapMode: Text.Wrap
                    }
                }
            }
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTranslate("WitchFinder", "致谢：cubiomes / cubiomes-bedrock（Cubitect 等上游作者，MIT）；SlimeFinder 界面与图标（同一作者）。原 LowYSwampHutFinderBase 2.0.3（MIT）引擎已移除，仅保留历史致谢。本工具与 Mojang / Microsoft 无关；Minecraft 是 Mojang Studios 的商标。检查更新仅访问 GitHub Releases，其余功能离线运行。")
        color: Theme.faint
        font.family: Theme.fontFamily
        font.pixelSize: 9
        wrapMode: Text.Wrap
        lineHeight: 1.45
    }
}
