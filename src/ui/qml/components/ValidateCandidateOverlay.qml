import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    property bool hasCandidate: false
    property int rank: 0
    property int approxY: 0
    property string seedText: ""
    property string xText: ""
    property string yText: ""
    property string zText: ""

    function setCandidate(seed, hit) {
        root.hasCandidate = hit !== null && hit !== undefined
        root.seedText = seed !== undefined && seed !== null ? String(seed).trim() : ""
        if (root.hasCandidate) {
            root.rank = hit.rank !== undefined ? hit.rank : 1
            root.approxY = hit.approxY
            root.xText = String(hit.x)
            root.yText = String(hit.approxY)
            root.zText = String(hit.z)
        } else {
            root.rank = 0
            root.approxY = 0
            root.xText = ""
            root.yText = ""
            root.zText = ""
        }
    }

    title: qsTranslate("WitchFinder", "验证候选")
    subtitle: qsTranslate("WitchFinder", "Java 低 Y 候选 · 真实生成验证 · 规划中")
    iconName: "target"
    cardWidth: 600
    cardHeight: 600
    primaryText: qsTranslate("WitchFinder", "开始验证（规划中）")
    primaryIcon: "target"
    primaryEnabled: false
    footerHint: qsTranslate("WitchFinder", "真实生成验证将在准确性里程碑接入")

    Rectangle {
        Layout.fillWidth: true
        height: 46
        radius: 10
        color: Theme.brand50
        border.width: 1
        border.color: Theme.lineStrong

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 8

            AppIcon { name: "target"; iconSize: 15; tone: "auto"; Layout.alignment: Qt.AlignVCenter }
            Text {
                Layout.fillWidth: true
                text: root.hasCandidate
                      ? qsTranslate("WitchFinder", "已选候选 #") + root.rank
                        + " · " + (backend.javaExact ? qsTranslate("WitchFinder", "精确 Y")
                                                     : qsTranslate("WitchFinder", "估算 Y"))
                        + " " + root.approxY
                        + qsTranslate("WitchFinder", "（来自结果列表，尚未真实验证）")
                      : qsTranslate("WitchFinder", "尚未选择候选：请先在结果列表中选择一行，再打开验证。")
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: 10
                wrapMode: Text.Wrap
            }
            StatusPill {
                visible: root.hasCandidate
                text: qsTranslate("WitchFinder", "待验证")
                tone: "amber"
            }
            StatusPill {
                visible: root.hasCandidate && backend.javaExact
                text: qsTranslate("WitchFinder", "原生精确档")
                tone: "brand"
            }
        }
    }

    Field {
        label: qsTranslate("WitchFinder", "世界种子")
        placeholder: qsTranslate("WitchFinder", "例如 -143551518615525778")
        text: root.seedText
        mono: true
        onTextChanged: if (text !== root.seedText) root.seedText = text
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        Field {
            label: "X"
            placeholder: "15008"
            text: root.xText
            mono: true
            Layout.fillWidth: true
            onTextChanged: if (text !== root.xText) root.xText = text
        }
        Field {
            label: backend.javaExact ? qsTranslate("WitchFinder", "精确 Y")
                                      : qsTranslate("WitchFinder", "估算 Y")
            placeholder: backend.javaExact ? "-54" : "-55"
            text: root.yText
            mono: true
            Layout.fillWidth: true
            onTextChanged: if (text !== root.yText) root.yText = text
        }
        Field {
            label: "Z"
            placeholder: "-2784"
            text: root.zText
            mono: true
            Layout.fillWidth: true
            onTextChanged: if (text !== root.zText) root.zText = text
        }
    }

    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: warnCol.implicitHeight + 24
        radius: 10
        color: Theme.amberSoft
        border.width: 1
        border.color: Theme.alpha(Theme.amber, 0.32)

        RowLayout {
            id: warnCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 13
            anchors.rightMargin: 13
            anchors.topMargin: 11
            spacing: 9

            AppIcon { name: "warning"; iconSize: 16; tone: "auto"; Layout.alignment: Qt.AlignTop }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3
                Text {
                    text: qsTranslate("WitchFinder", "验证尚未接入（规划中）")
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: backend.javaExact
                          ? qsTranslate("WitchFinder", "精确档使用 WitchFinder 原生精确引擎（逐版本 RTree / 群系门 + 精确地形高度 + early flags），但它不是官方游戏内实测或真实结构生成；官方生成 oracle 的真实生成验证尚未接入。当前表单仅作界面预览，「开始验证」不会执行计算，也不会修改结果。")
                          : qsTranslate("WitchFinder", "近似档的 Java 结果只提供估算 Y 与群系门 / 地形估算；官方生成 oracle 的真实生成验证尚未接入。当前表单仅作界面预览，「开始验证」不会执行计算，也不会修改结果。")
                    color: Theme.ink2
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                    lineHeight: 1.45
                }
            }
        }
    }

    InfoSection {
        heading: qsTranslate("WitchFinder", "接入后将检查")
        lines: [
            qsTranslate("WitchFinder", "候选原点是否属于该区域、群系门是否通过、雕刻与含水层后的真实 footprint 高度，以及结构 piece 是否能实际生成。"),
            backend.javaExact
                ? qsTranslate("WitchFinder", "验证会按当前所选版本组进行；验证结果将与本页的精确 Y 并列展示；在此之前，结果表中的「验证」列显示「精确」（原生精确档），不代表已进游戏验证。")
                : qsTranslate("WitchFinder", "验证会按当前所选版本组进行；验证结果将与本页的估算 Y 并列展示；在此之前，结果表中的「验证」列仅表示「估算」。")
        ]
    }
}
