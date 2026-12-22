import QtQuick
import QtQuick.Layouts
import WitchFinder

// Hidden, rarely-changed parameters only.  Platform / version / range / search
// tier / max results live on the search workbench; they must not be duplicated
// here as read-only rows.  The one real knob here is the CPU search thread
// count (auto leaves headroom for the UI, or an explicit 1..logical-cores
// value); it is persisted by QmlBridge and applied to the next CPU search.
AppModal {
    id: root

    title: qsTranslate("WitchFinder", "更多选项")
    subtitle: qsTranslate("WitchFinder", "隐藏的高级参数：只放不常用的可调项")
    iconName: "sliders"
    cardWidth: 590
    cardHeight: 318
    footerHint: root.footerText()

    function threadChoices() {
        const hw = Math.max(1, Number(backend.hardwareThreads) || 1)
        const out = [{ value: 0,
                       label: qsTranslate("WitchFinder", "自动（%1 线程）").arg(backend.autoThreadCount) }]
        for (let n = 1; n <= hw; ++n) {
            out.push({ value: n, label: n + qsTranslate("WitchFinder", " 线程") })
        }
        return out
    }

    readonly property var threadModel: {
        const _l = backend.locale
        const _t = backend.threadSetting
        return threadChoices()
    }
    readonly property int threadIndex: {
        const arr = root.threadModel
        for (let i = 0; i < arr.length; ++i) {
            if (arr[i].value === backend.threadSetting) return i
        }
        return 0
    }

    function footerText() {
        const _l = backend.locale
        const _t = backend.threadSetting
        const _c = backend.threadCount
        if (backend.running) return qsTranslate("WitchFinder", "搜索进行中：线程设置暂不可改，下一次搜索生效。")
        return backend.threadSetting === 0
                ? qsTranslate("WitchFinder", "当前：自动 %1 线程（逻辑核心 %2，为界面保留余量）").arg(backend.threadCount).arg(backend.hardwareThreads)
                : qsTranslate("WitchFinder", "当前：手动 %1 线程（逻辑核心 %2）").arg(backend.threadCount).arg(backend.hardwareThreads)
    }

    Rectangle {
        Layout.fillWidth: true
        height: 48
        radius: 10
        color: Theme.brand50
        border.width: 1
        border.color: Theme.lineStrong

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 8

            AppIcon { name: "info"; iconSize: 15; tone: "auto"; Layout.alignment: Qt.AlignVCenter }
            Text {
                Layout.fillWidth: true
                text: qsTranslate("WitchFinder", "这里只放不常用的可调参数。平台、版本、搜索范围、搜索档与最大结果数都在搜索工作台调整，无需重复显示。")
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: 10
                wrapMode: Text.Wrap
                lineHeight: 1.35
            }
        }
    }

    Rectangle {
        Layout.fillWidth: true
        height: 92
        radius: 10
        color: Theme.surface2
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 13
            anchors.rightMargin: 12
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                spacing: 2
                RowLayout {
                    spacing: 7
                    Text {
                        text: qsTranslate("WitchFinder", "搜索线程")
                        color: Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: 12
                        font.weight: Font.DemiBold
                    }
                    StatusPill { text: qsTranslate("WitchFinder", "可调"); tone: "brand" }
                }
                Text {
                    Layout.fillWidth: true
                    text: qsTranslate("WitchFinder", "自动为界面保留 2 个逻辑核心（%1 / %2 线程）；手动可选 1–%2 线程。仅影响 CPU 搜索（CPU 原生精准档 / 完全穷举档），GPU 全程搜索主要使用 GPU。运行中不可改。")
                          .arg(backend.autoThreadCount).arg(backend.hardwareThreads)
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                    lineHeight: 1.35
                }
            }

            AppComboBox {
                Layout.preferredWidth: 142
                model: root.threadModel
                textRole: "label"
                currentIndex: root.threadIndex
                enabled: !backend.running
                onActivated: function(index) {
                    if (index >= 0 && index < root.threadModel.length)
                        backend.threadSetting = root.threadModel[index].value
                }
            }
        }
    }

    RowLayout {
        Layout.fillWidth: true
        spacing: 8
        AppIcon { name: "info"; iconSize: 13; tone: "auto" }
        Text {
            Layout.fillWidth: true
            text: qsTranslate("WitchFinder", "线程数保存在本机，下一次搜索生效。界面线程始终不受搜索线程数限制影响；GPU 搜索期间 CPU 占用很低。")
            color: Theme.muted
            font.family: Theme.fontFamily
            font.pixelSize: 10
            wrapMode: Text.Wrap
            lineHeight: 1.35
        }
        AppButton {
            text: qsTranslate("WitchFinder", "恢复自动")
            small: true
            ghost: true
            visible: backend.threadSetting !== 0
            enabled: !backend.running
            onClicked: backend.threadSetting = 0
        }
    }
}
