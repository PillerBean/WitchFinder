import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WitchFinder

// Floating activity dock: 进度 / 反馈 / 日志 / 命令终端.
// All four tabs are real: progress stream, flat feedback log with warning/error
// badge, opt-in diagnostic log viewer + daily file, and the live command terminal.
Rectangle {
    id: root

    property bool expanded: false
    property int tab: 0
    property string progressDisplayText: ""
    property string transcript: ""
    property string welcomeText: ""
    property var history: []
    property int historyIndex: 0
    property bool progressFollow: true
    property bool feedbackFollow: true
    property bool logFollow: true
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
        if (root.progressFollow) root.scrollProgressToLatest()
    }

    // APP-10: follow the live edge only while the user is actually there.
    // The progress stream is newest-first (top is the live edge); the log is
    // chronological (atYEnd is the live edge). Reading history must not be
    // yanked back by the 500 ms log refresh / progress updates; scrolling back
    // to the live edge resumes following.
    function syncProgressFollow() {
        const ci = progressScroll.contentItem
        if (ci) root.progressFollow = ci.contentY <= 1
    }

    function syncLogFollow() {
        const ci = logScroll.contentItem
        if (ci) root.logFollow = ci.atYEnd || (ci.contentY + ci.height >= ci.contentHeight - 1)
    }

    function scrollProgressToLatest() {
        if (!root.progressFollow) return
        Qt.callLater(function() {
            if (!root.progressFollow) return
            const ci = progressScroll.contentItem
            if (ci) ci.contentY = 0
        })
    }

    function scrollLogToEnd() {
        if (!root.logFollow) return
        Qt.callLater(function() {
            if (!root.logFollow) return
            const ci = logScroll.contentItem
            if (ci) ci.contentY = Math.max(0, ci.contentHeight - ci.height)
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
        root.welcomeText = backend.terminalBuffer
        root.transcript = backend.terminalBuffer
        root.refreshProgress()
        if (root.tab === 2) root.scrollLogToEnd()
        else if (root.tab === 0) root.scrollProgressToLatest()
    }

    onTabChanged: {
        if (root.tab === 2) root.scrollLogToEnd()
        else if (root.tab === 0) root.scrollProgressToLatest()
    }

    onExpandedChanged: {
        if (!root.expanded) return
        if (root.tab === 2) root.scrollLogToEnd()
        else if (root.tab === 0) root.scrollProgressToLatest()
    }

    Connections {
        target: backend
        function onProgressLogChanged() { root.refreshProgress() }
        function onTerminalBufferChanged() {
            // APP-11: the bridge only rebuilds the welcome while the terminal
            // has no user input; swap it in place only when the transcript is
            // still exactly the previous welcome (or empty). Clear stays clear.
            if (backend.terminalBuffer.length === 0) {
                root.transcript = ""
                root.welcomeText = ""
            } else if (root.transcript.length === 0 || root.transcript === root.welcomeText) {
                root.transcript = backend.terminalBuffer
                root.welcomeText = backend.terminalBuffer
            }
        }
        function onFeedbackLogChanged() {
            if (root.tab === 1 && root.feedbackFollow)
                Qt.callLater(function() { if (feedbackList.count > 0) feedbackList.positionViewAtEnd() })
        }
        function onLogTextChanged() {
            if (root.tab === 2 && root.logFollow) root.scrollLogToEnd()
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
                    Layout.preferredWidth: tabRow.implicitWidth + 16
                    height: 28
                    radius: 7
                    color: index === root.tab ? Theme.brand700
                                              : (tabMouse.containsMouse ? Theme.surfaceHover
                                                                        : Theme.alpha(Theme.surfaceHover, 0))
                    Behavior on color { ColorAnimation { duration: Theme.motionFast } }
                    Row {
                        id: tabRow
                        anchors.centerIn: parent
                        spacing: 4
                        Text {
                            id: tabText
                            text: modelData
                            color: index === root.tab ? "#FFFFFF" : Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            font.weight: index === root.tab ? Font.DemiBold : Font.Normal
                        }
                        Rectangle {
                            visible: index === 1 && (backend.feedbackWarningCount + backend.feedbackErrorCount) > 0
                            width: badgeText.implicitWidth + 8
                            height: 14
                            radius: 7
                            color: backend.feedbackErrorCount > 0 ? Theme.danger : Theme.amber
                            Text {
                                id: badgeText
                                anchors.centerIn: parent
                                text: String(backend.feedbackWarningCount + backend.feedbackErrorCount)
                                color: "#FFFFFF"
                                font.family: Theme.fontFamily
                                font.pixelSize: 8
                                font.weight: Font.DemiBold
                            }
                        }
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

            // ---- 反馈（真实事件；错误/警告/信息，不显示成功级） ------------------
            Item {
                anchors.fill: parent
                visible: root.tab === 1
                anchors.margins: 8

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 7
                        Text {
                            text: qsTranslate("WitchFinder", "反馈 %1 条").arg(backend.feedbackEntries.length)
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                        }
                        Text {
                            visible: backend.feedbackWarningCount > 0
                            text: qsTranslate("WitchFinder", "警告 %1").arg(backend.feedbackWarningCount)
                            color: Theme.amber
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                        }
                        Text {
                            visible: backend.feedbackErrorCount > 0
                            text: qsTranslate("WitchFinder", "错误 %1").arg(backend.feedbackErrorCount)
                            color: Theme.danger
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                        }
                        Item { Layout.fillWidth: true }
                        AppButton {
                            text: qsTranslate("WitchFinder", "复制全部")
                            small: true
                            ghost: true
                            enabled: backend.feedbackLog.length > 0
                            onClicked: backend.copyText(backend.feedbackLog)
                        }
                        AppButton {
                            text: qsTranslate("WitchFinder", "清空")
                            small: true
                            ghost: true
                            enabled: backend.feedbackEntries.length > 0
                            onClicked: backend.clearFeedback()
                        }
                    }

                    ListView {
                        id: feedbackList
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        visible: backend.feedbackEntries.length > 0
                        clip: true
                        spacing: 4
                        boundsBehavior: Flickable.StopAtBounds
                        model: backend.feedbackEntries
                        ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
                        onMovementEnded: root.feedbackFollow = atYEnd
                        delegate: Rectangle {
                            width: ListView.view.width
                            height: fbMessage.implicitHeight + 12
                            radius: 7
                            color: modelData.level === 0 ? Theme.dangerSoft
                                   : (modelData.level === 1 ? Theme.amberSoft : Theme.surface)
                            border.width: 1
                            border.color: modelData.level === 0 ? Theme.alpha(Theme.danger, 0.32)
                                          : (modelData.level === 1 ? Theme.alpha(Theme.amber, 0.3) : Theme.line)
                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 7
                                anchors.rightMargin: 7
                                spacing: 6
                                Text {
                                    text: modelData.time
                                    color: Theme.muted
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 9
                                    Layout.alignment: Qt.AlignTop
                                    Layout.topMargin: 2
                                }
                                Text {
                                    text: modelData.level === 0 ? qsTranslate("WitchFinder", "错误")
                                          : (modelData.level === 1 ? qsTranslate("WitchFinder", "警告")
                                                                   : qsTranslate("WitchFinder", "信息"))
                                    color: modelData.level === 0 ? Theme.danger
                                           : (modelData.level === 1 ? Theme.amber : Theme.brandText)
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    font.weight: Font.DemiBold
                                    Layout.alignment: Qt.AlignTop
                                    Layout.topMargin: 2
                                }
                                Text {
                                    id: fbMessage
                                    Layout.fillWidth: true
                                    text: modelData.message
                                    color: Theme.ink2
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 10
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.35
                                }
                            }
                        }
                    }
                    Text {
                        visible: backend.feedbackEntries.length === 0
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        horizontalAlignment: Text.AlignHCenter
                        verticalAlignment: Text.AlignVCenter
                        text: qsTranslate("WitchFinder", "暂无反馈。\n\n搜索开始/完成、GPU 检测未通过、错误与重试信息会显示在这里。")
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 10
                        wrapMode: Text.Wrap
                    }
                }
            }

            // ---- 日志（默认关闭；简要/详细；本机每日文件 + 500ms 节流视图） ----------
            Item {
                anchors.fill: parent
                visible: root.tab === 2
                anchors.margins: 8

                ColumnLayout {
                    anchors.fill: parent
                    spacing: 6

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 6
                        AppSwitch {
                            checked: backend.logEnabled
                            onToggled: backend.logEnabled = nextChecked
                        }
                        Text {
                            text: backend.logEnabled ? qsTranslate("WitchFinder", "日志已启用")
                                                     : qsTranslate("WitchFinder", "启用日志")
                            color: backend.logEnabled ? Theme.ink2 : Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                        }
                        AppComboBox {
                            visible: backend.logEnabled
                            Layout.preferredWidth: 78
                            model: [qsTranslate("WitchFinder", "简要"), qsTranslate("WitchFinder", "详细")]
                            currentIndex: backend.logMode
                            enabled: backend.logEnabled
                            onActivated: function(index) { backend.logMode = index }
                        }
                        AppComboBox {
                            visible: backend.logEnabled
                            Layout.preferredWidth: 88
                            model: [qsTranslate("WitchFinder", "全部"), qsTranslate("WitchFinder", "信息+"),
                                    qsTranslate("WitchFinder", "警告+"), qsTranslate("WitchFinder", "错误")]
                            currentIndex: backend.logFilter
                            enabled: backend.logEnabled
                            onActivated: function(index) { backend.logFilter = index }
                        }
                        Item { Layout.fillWidth: true }
                        AppButton {
                            visible: backend.logEnabled
                            iconName: "copy"
                            small: true
                            ghost: true
                            enabled: backend.logText.length > 0
                            onClicked: backend.copyText(backend.logText)
                            ToolTip.visible: hovered
                            ToolTip.text: qsTranslate("WitchFinder", "复制当前筛选下的全部日志")
                        }
                        AppButton {
                            visible: backend.logEnabled
                            iconName: "trash"
                            small: true
                            ghost: true
                            enabled: backend.logCount > 0
                            onClicked: backend.clearLog()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTranslate("WitchFinder", "清空内存日志缓冲（不删除已写入的文件）")
                        }
                        AppButton {
                            iconName: "folder"
                            small: true
                            ghost: true
                            onClicked: backend.openLogFolder()
                            ToolTip.visible: hovered
                            ToolTip.text: qsTranslate("WitchFinder", "打开日志文件夹")
                        }
                    }

                    Text {
                        visible: backend.logEnabled && backend.logError.length > 0
                        Layout.fillWidth: true
                        text: backend.logError
                        color: Theme.danger
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                        wrapMode: Text.Wrap
                    }
                    Text {
                        visible: backend.logEnabled
                        Layout.fillWidth: true
                        elide: Text.ElideMiddle
                        text: (backend.logMode === 0 ? qsTranslate("WitchFinder", "简要")
                                                     : qsTranslate("WitchFinder", "详细"))
                              + " · " + qsTranslate("WitchFinder", "%1 条").arg(backend.logCount)
                              + (backend.logDropped > 0
                                 ? " · " + qsTranslate("WitchFinder", "丢弃 %1").arg(backend.logDropped) : "")
                              + " · " + backend.logFile
                        color: Theme.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                        ToolTip.visible: logInfoMouse.containsMouse
                        ToolTip.text: backend.logFile
                        MouseArea { id: logInfoMouse; anchors.fill: parent; hoverEnabled: true; acceptedButtons: Qt.NoButton }
                    }

                    ScrollView {
                        id: logScroll
                        visible: backend.logEnabled
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        clip: true
                        ScrollBar.horizontal.policy: ScrollBar.AlwaysOff
                        ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
                        TextArea {
                            width: logScroll.availableWidth
                            readOnly: true
                            text: backend.logText.length > 0
                                  ? backend.logText
                                  : qsTranslate("WitchFinder", "已启用日志，等待事件…")
                            color: Theme.ink2
                            selectionColor: Theme.brand600
                            selectedTextColor: "#FFFFFF"
                            wrapMode: TextArea.WrapAnywhere
                            font.family: Theme.monoFamily
                            font.pixelSize: 10
                            background: null
                        }
                    }

                    Item {
                        visible: !backend.logEnabled
                        Layout.fillWidth: true
                        Layout.fillHeight: true
                        ColumnLayout {
                            anchors.centerIn: parent
                            width: Math.min(parent.width - 24, 440)
                            spacing: 5
                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: qsTranslate("WitchFinder", "日志默认关闭，不写入任何文件，也不收集遥测。")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                            }
                            Text {
                                Layout.fillWidth: true
                                horizontalAlignment: Text.AlignHCenter
                                text: qsTranslate("WitchFinder", "开启后写入本机 logs 目录的每日 performance-YYYY-MM-DD.log（保留 7 天）；关闭时零写盘。")
                                color: Theme.faint
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                wrapMode: Text.Wrap
                            }
                        }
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

    // Track user scrolling on the underlying flickables. contentY (not
    // contentHeight) is the signal used: appended text must not flip follow
    // off before the auto-scroll to the new end runs. Declared after the
    // ScrollViews so the ids are guaranteed to exist when the binding evaluates.
    Connections {
        target: progressScroll.contentItem
        function onContentYChanged() { root.syncProgressFollow() }
    }
    Connections {
        target: logScroll.contentItem
        function onContentYChanged() { root.syncLogFollow() }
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
