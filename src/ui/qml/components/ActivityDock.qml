import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WitchFinder

// Floating activity dock: 进度 / 反馈 / 日志 / 命令终端.
// Progress and terminal are real; feedback/log are honest placeholders.
Rectangle {
    id: root

    property bool expanded: false
    property int tab: 0
    property string progressDisplayText: ""
    property string transcript: ""
    property var history: []
    property int historyIndex: 0
    property bool progressFollow: true
    property int maxPreferredHeight: 304

    height: expanded ? Math.min(maxPreferredHeight, Math.max(220, parent ? parent.height - 24 : maxPreferredHeight)) : 0
    visible: height > 0.5
    enabled: expanded
    opacity: expanded ? 1 : 0
    color: Theme.paper
    radius: 14
    border.width: 1
    border.color: Theme.lineStrong
    clip: true
    z: 80
    Behavior on height { NumberAnimation { duration: 220; easing.type: Easing.OutCubic } }
    Behavior on opacity { NumberAnimation { duration: 150; easing.type: Easing.OutCubic } }

    function statusText() {
        const _localeTag = backend.locale
        if (backend.running) {
            if (backend.cancelling) return qsTranslate("WitchFinder", "正在停止")
            if (backend.phase === "coverage") return qsTranslate("WitchFinder", "正在计算覆盖方案…")
            return qsTranslate("WitchFinder", "正在搜索")
        }
        if (backend.phase === "completed") {
            if (backend.isBedrock) {
                const c = backend.coverage
                if (c && c.valid === true)
                    return qsTranslate("WitchFinder", "完成") + " · " + qsTranslate("WitchFinder", "覆盖 %1 座").arg(c.count)
                return qsTranslate("WitchFinder", "完成") + " · " + qsTranslate("WitchFinder", "无覆盖方案")
            }
            return qsTranslate("WitchFinder", "完成") + " · " + backend.resultCount + qsTranslate("WitchFinder", " 个结果")
        }
        if (backend.phase === "cancelled") {
            if (backend.isBedrock) return qsTranslate("WitchFinder", "已停止") + " · " + qsTranslate("WitchFinder", "无覆盖方案")
            return qsTranslate("WitchFinder", "已停止") + " · " + backend.resultCount + qsTranslate("WitchFinder", " 个结果")
        }
        if (backend.phase === "failed") return qsTranslate("WitchFinder", "失败")
        return qsTranslate("WitchFinder", "就绪")
    }

    function refreshProgress() {
        const lines = backend.progressLog.split("\n")
        root.progressDisplayText = lines.reverse().join("\n")
        if (root.progressFollow) Qt.callLater(function() {
            const ci = progressScroll.contentItem
            if (ci) ci.contentY = 0
        })
    }

    function appendOutput(line, out) {
        if (out === "__CLEAR__") {
            root.transcript = ""
            return
        }
        root.transcript += "› " + line + "\n" + (out.length > 0 ? out + "\n" : "")
        Qt.callLater(function() {
            const ci = termScroll.contentItem
            if (ci) ci.contentY = Math.max(0, ci.contentHeight - ci.height)
        })
    }

    function runLine() {
        const line = commandInput.text.trim()
        if (line.length === 0) return
        if (root.history.length === 0 || root.history[root.history.length - 1] !== line) {
            root.history = root.history.concat([line])
        }
        root.historyIndex = root.history.length
        const out = backend.runCommand(line)
        appendOutput(line, out)
        commandInput.text = ""
    }

    Component.onCompleted: {
        root.transcript = backend.terminalBuffer
        root.refreshProgress()
    }

    Connections {
        target: backend
        function onProgressLogChanged() { root.refreshProgress() }
        function onTerminalBufferChanged() {
            if (backend.terminalBuffer.length === 0) {
                root.transcript = ""
            } else if (root.transcript.length === 0) {
                root.transcript = backend.terminalBuffer
            }
        }
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        RowLayout {
            Layout.fillWidth: true
            Layout.preferredHeight: 42
            Layout.leftMargin: 14
            Layout.rightMargin: 8
            spacing: 3

            Text {
                text: qsTranslate("WitchFinder", "活动")
                color: Theme.faint
                font.family: Theme.fontFamily
                font.pixelSize: 9
                rightPadding: 8
            }
            Repeater {
                model: [qsTranslate("WitchFinder", "进度"), qsTranslate("WitchFinder", "反馈"),
                        qsTranslate("WitchFinder", "日志"), qsTranslate("WitchFinder", "命令终端")]
                Rectangle {
                    Layout.preferredWidth: tabText.implicitWidth + 16
                    height: 28
                    radius: 7
                    color: index === root.tab ? Theme.brand700 : (tabMouse.containsMouse ? Theme.surfaceHover : "transparent")
                    Behavior on color { ColorAnimation { duration: Theme.motionFast } }
                    Text {
                        id: tabText
                        anchors.centerIn: parent
                        text: modelData
                        color: index === root.tab ? "#FFFFFF" : Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        font.weight: index === root.tab ? Font.DemiBold : Font.Normal
                    }
                    MouseArea {
                        id: tabMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: root.tab = index
                    }
                }
            }
            Item { Layout.fillWidth: true }
            Text {
                text: root.statusText()
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: 10
                elide: Text.ElideRight
                Layout.maximumWidth: 150
            }
            AppButton {
                iconName: "close"
                small: true
                ghost: true
                onClicked: root.expanded = false
                ToolTip.visible: hovered
                ToolTip.text: qsTranslate("WitchFinder", "收起（Ctrl+`）")
            }
        }

        Rectangle {
            Layout.fillWidth: true
            height: 1
            color: Theme.line
        }

        Rectangle {
            Layout.fillWidth: true
            Layout.fillHeight: true
            color: Theme.surface2
            clip: true

            // ---- 进度 ---------------------------------------------------------
            Item {
                anchors.fill: parent
                visible: root.tab === 0

                Rectangle {
                    id: livePanel
                    visible: backend.running
                    x: 10
                    y: 10
                    width: parent.width - 20
                    height: visible ? 46 : 0
                    radius: 9
                    color: Theme.surface
                    border.width: 1
                    border.color: Theme.line

                    Text {
                        anchors.left: parent.left
                        anchors.leftMargin: 10
                        anchors.top: parent.top
                        anchors.topMargin: 7
                        text: backend.cancelling
                              ? (qsTranslate("WitchFinder", "正在停止…") + "  ·  " + root.fmtElapsed(backend.elapsedSeconds))
                              : (backend.phase === "coverage"
                                 ? (qsTranslate("WitchFinder", "正在计算最佳覆盖方案…")
                                    + "  ·  " + qsTranslate("WitchFinder", "已找到 %1 座小屋").arg(backend.liveHits)
                                    + "  ·  " + root.fmtElapsed(backend.elapsedSeconds))
                                 : (qsTranslate("WitchFinder", "正在搜索")
                                    + "  " + (backend.progress * 100).toFixed(1) + "%"
                                    + "  ·  " + qsTranslate("WitchFinder", "已扫描")
                                    + " " + root.fmtInt(backend.processed) + " / " + root.fmtInt(backend.total)
                                    + "  ·  " + root.fmtElapsed(backend.elapsedSeconds)))
                        color: Theme.ink
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        elide: Text.ElideRight
                        width: parent.width - 20
                    }
                    Rectangle {
                        x: 10
                        y: 30
                        width: parent.width - 20
                        height: 6
                        radius: 3
                        color: Theme.surface2
                        Rectangle {
                            width: parent.width * Math.max(0, Math.min(1, backend.phase === "coverage" ? 1 : backend.progress))
                            height: parent.height
                            radius: 3
                            color: Theme.brand600
                            Behavior on width { NumberAnimation { duration: 140; easing.type: Easing.OutCubic } }
                        }
                    }
                }

                ScrollView {
                    id: progressScroll
                    anchors.fill: parent
                    anchors.margins: 10
                    anchors.topMargin: livePanel.visible ? livePanel.height + 16 : 10
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

                    TextArea {
                        width: progressScroll.availableWidth
                        readOnly: true
                        text: root.progressDisplayText.length > 0
                              ? root.progressDisplayText
                              : qsTranslate("WitchFinder", "搜索开始后，这里会显示累积进度。")
                        color: Theme.ink2
                        selectionColor: Theme.brand600
                        selectedTextColor: "#FFFFFF"
                        wrapMode: TextArea.WrapAnywhere
                        font.family: Theme.monoFamily
                        font.pixelSize: 10
                        background: null
                    }
                }
            }

            // ---- 反馈（占位） -------------------------------------------------
            Item {
                anchors.fill: parent
                visible: root.tab === 1
                anchors.margins: 10

                ScrollView {
                    anchors.fill: parent
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
                    TextArea {
                        width: parent.width
                        readOnly: true
                        text: backend.feedbackLog.length > 0
                              ? backend.feedbackLog
                              : qsTranslate("WitchFinder", "暂无反馈。\n\n反馈面板规划中：后续会在这里汇总失败原因、重试建议与可读的诊断信息。")
                        color: Theme.muted
                        selectionColor: Theme.brand600
                        selectedTextColor: "#FFFFFF"
                        wrapMode: TextArea.Wrap
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        background: null
                    }
                }
            }

            // ---- 日志（占位） -------------------------------------------------
            Item {
                anchors.fill: parent
                visible: root.tab === 2
                anchors.margins: 10

                ScrollView {
                    anchors.fill: parent
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
                    TextArea {
                        width: parent.width
                        readOnly: true
                        text: backend.logText.length > 0
                              ? backend.logText
                              : qsTranslate("WitchFinder", "日志未启用。当前版本不写入日志文件，日志落盘功能仍在规划中。")
                        color: Theme.muted
                        selectionColor: Theme.brand600
                        selectedTextColor: "#FFFFFF"
                        wrapMode: TextArea.WrapAnywhere
                        font.family: Theme.monoFamily
                        font.pixelSize: 10
                        background: null
                    }
                }
            }

            // ---- 命令终端 ------------------------------------------------------
            ColumnLayout {
                anchors.fill: parent
                visible: root.tab === 3
                anchors.margins: 10
                spacing: 6

                ScrollView {
                    id: termScroll
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                    ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

                    TextArea {
                        id: terminalOutput
                        width: termScroll.availableWidth
                        readOnly: true
                        text: root.transcript
                        color: Theme.ink2
                        selectionColor: Theme.brand600
                        selectedTextColor: "#FFFFFF"
                        wrapMode: TextArea.WrapAnywhere
                        font.family: Theme.monoFamily
                        font.pixelSize: 10
                        background: null
                    }
                }

                Rectangle {
                    Layout.fillWidth: true
                    height: 32
                    radius: 7
                    color: Theme.surface
                    border.width: 1
                    border.color: commandInput.activeFocus ? Theme.brand500 : Theme.line

                    MouseArea {
                        anchors.fill: parent
                        onClicked: commandInput.forceActiveFocus()
                    }

                    RowLayout {
                        anchors.fill: parent
                        anchors.leftMargin: 9
                        anchors.rightMargin: 9
                        spacing: 6
                        z: 1

                        Text {
                            text: "›"
                            color: Theme.brandText
                            font.family: Theme.monoFamily
                            font.pixelSize: 13
                        }
                        TextInput {
                            id: commandInput
                            Layout.fillWidth: true
                            color: Theme.ink
                            selectionColor: Theme.brand600
                            selectedTextColor: "#FFFFFF"
                            font.family: Theme.monoFamily
                            font.pixelSize: 11
                            clip: true
                            onAccepted: root.runLine()
                            Keys.onPressed: (event) => {
                                if (event.key === Qt.Key_Tab) {
                                    const c = backend.completeCommand(text, cursorPosition)
                                    const items = c.items || []
                                    if (items.length > 0) {
                                        const start = Math.max(0, Math.min(text.length, c.replaceStart || 0))
                                        text = text.slice(0, start) + items[0] + (c.appendSpace ? " " : "")
                                        cursorPosition = text.length
                                    }
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Up) {
                                    if (root.history.length > 0) {
                                        root.historyIndex = Math.max(0, root.historyIndex - 1)
                                        text = root.history[root.historyIndex] || ""
                                        cursorPosition = text.length
                                    }
                                    event.accepted = true
                                } else if (event.key === Qt.Key_Down) {
                                    if (root.history.length > 0) {
                                        root.historyIndex = Math.min(root.history.length, root.historyIndex + 1)
                                        text = root.historyIndex < root.history.length ? root.history[root.historyIndex] : ""
                                        cursorPosition = text.length
                                    }
                                    event.accepted = true
                                }
                            }
                        }
                        Text {
                            text: qsTranslate("WitchFinder", "Tab 补全 · Enter 执行 · ↑↓ 历史")
                            color: Theme.faint
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                        }
                    }
                }
            }
        }
    }

    function fmtInt(v) {
        return String(Math.round(Number(v))).replace(/\B(?=(\d{3})+(?!\d))/g, ",")
    }

    function fmtElapsed(seconds) {
        const total = Math.max(0, Math.floor(Number(seconds) || 0))
        const m = Math.floor(total / 60)
        const s = total % 60
        return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s
    }
}
