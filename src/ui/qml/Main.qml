import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import WitchFinder

Window {
    id: root

    width: 1280
    height: 860
    minimumWidth: 1000
    minimumHeight: 650
    visible: true
    title: "WitchFinder v" + (Qt.application.version.length > 0 ? Qt.application.version : "0.2.0")
    color: Theme.paper

    // Theme.dark is driven by the bridge (persisted in QSettings).
    Binding {
        target: Theme
        property: "dark"
        value: backend.dark
    }

    property int currentPage: 0
    readonly property int sidebarWidth: 232

    Component { id: searchComp; SearchPage {} }
    Component { id: seedsComp; SeedsPage {} }
    Component { id: settingsComp; SettingsPage {} }

    onClosing: function(close) {
        // Closing the window cancels and joins any in-flight search so no
        // background worker can outlive the UI.
        backend.shutdown()
    }

    function pageTitle(index) {
        const _localeTag = backend.locale
        return [qsTranslate("WitchFinder", "搜索"), qsTranslate("WitchFinder", "种子列表"),
                qsTranslate("WitchFinder", "设置")][index]
    }

    function switchPage(index) {
        index = Math.max(0, Math.min(2, index))
        if (root.currentPage === index) return
        root.currentPage = index
        pageLoader.sourceComponent = index === 0 ? searchComp : (index === 1 ? seedsComp : settingsComp)
    }

    function toggleFullscreen() {
        if (root.visibility === Window.FullScreen) root.showNormal()
        else root.showFullScreen()
    }

    function handleSideAction(action) {
        if (action === "help") helpOverlay.opened = true
        else if (action === "gpu") gpuOverlay.opened = true
        else if (action === "about") aboutOverlay.opened = true
        else if (action === "update") updateOverlay.opened = true
        else if (action === "theme") backend.toggleTheme()
    }

    function openOverlay(name) {
        if (name === "help") helpOverlay.opened = true
        else if (name === "about") aboutOverlay.opened = true
        else if (name === "update") updateOverlay.opened = true
        else if (name === "gpu") gpuOverlay.opened = true
        else if (name === "more" || name === "lowY") {
            if (root.currentPage !== 0) root.switchPage(0)
            Qt.callLater(function() {
                if (pageLoader.item && pageLoader.item.openOverlay) pageLoader.item.openOverlay(name)
            })
        }
    }

    function activitySummary() {
        const _localeTag = backend.locale
        if (backend.running) {
            if (backend.cancelling) return qsTranslate("WitchFinder", "正在停止")
            if (backend.phase === "coverage") return qsTranslate("WitchFinder", "正在计算覆盖方案…")
            return qsTranslate("WitchFinder", "正在搜索") + " " + Math.round(backend.progress * 100) + "%"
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
        if (backend.phase === "failed") return qsTranslate("WitchFinder", "失败")
        if (backend.phase === "cancelled") {
            if (backend.isBedrock) return qsTranslate("WitchFinder", "已停止") + " · " + qsTranslate("WitchFinder", "无覆盖方案")
            return qsTranslate("WitchFinder", "已停止") + " · " + backend.resultCount + qsTranslate("WitchFinder", " 个结果")
        }
        return qsTranslate("WitchFinder", "就绪")
    }

    function activityDot() {
        if (backend.running) return Theme.amber
        if (backend.phase === "completed") return Theme.ok
        if (backend.phase === "failed") return Theme.danger
        if (backend.phase === "cancelled") return Theme.amber
        return Theme.muted
    }

    Component.onCompleted: {
        if (typeof initialWidth !== "undefined" && initialWidth > 0) root.width = initialWidth
        if (typeof initialHeight !== "undefined" && initialHeight > 0) root.height = initialHeight
        if (typeof initialPage !== "undefined" && initialPage > 0) root.switchPage(initialPage)
        if (typeof initialActivity !== "undefined" && initialActivity > 0) {
            activityDock.expanded = true
            if (typeof initialActivityTab !== "undefined")
                activityDock.tab = Math.max(0, Math.min(3, initialActivityTab))
        }
        if (typeof initialOverlay === "string" && initialOverlay.length > 0)
            root.openOverlay(initialOverlay)
    }

    Rectangle {
        id: shell
        anchors.fill: parent
        color: Theme.paper
        opacity: 0

        Component.onCompleted: introFade.start()
        NumberAnimation {
            id: introFade
            target: shell
            property: "opacity"
            to: 1
            duration: 240
            easing.type: Easing.OutCubic
        }

        // ======================= Sidebar ====================================
        Rectangle {
            id: sidebar
            width: root.sidebarWidth
            height: parent.height
            gradient: Gradient {
                GradientStop { position: 0.0; color: "#241536" }
                GradientStop { position: 0.42; color: Theme.brand950 }
                GradientStop { position: 1.0; color: "#150C20" }
            }

            ColumnLayout {
                anchors.fill: parent
                anchors.leftMargin: 12
                anchors.rightMargin: 12
                anchors.topMargin: 10
                anchors.bottomMargin: 10
                spacing: 3

                RowLayout {
                    Layout.fillWidth: true
                    Layout.topMargin: 2
                    Layout.bottomMargin: 10
                    Layout.leftMargin: 2
                    spacing: 9

                    Image {
                        width: 36
                        height: 36
                        source: "qrc:/icons/brand-mark.svg"
                        sourceSize.width: 72
                        sourceSize.height: 72
                        fillMode: Image.PreserveAspectFit
                        smooth: true
                    }
                    ColumnLayout {
                        spacing: 0
                        Text {
                            text: "WitchFinder"
                            color: Theme.sidebarInk
                            font.family: Theme.fontFamily
                            font.pixelSize: 15
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: qsTranslate("WitchFinder", "低 Y 女巫小屋查找器")
                            color: Theme.sidebarMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                        }
                    }
                }

                Text {
                    text: qsTranslate("WitchFinder", "工作区")
                    color: Theme.sidebarFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 9
                    leftPadding: 8
                    bottomPadding: 4
                }

                Repeater {
                    model: [
                        { title: qsTranslate("WitchFinder", "搜索工作台"), iconName: "search", tag: "" },
                        { title: qsTranslate("WitchFinder", "种子列表"), iconName: "grid", tag: qsTranslate("WitchFinder", "预览") },
                        { title: qsTranslate("WitchFinder", "设置"), iconName: "settings", tag: "" }
                    ]
                    Rectangle {
                        Layout.fillWidth: true
                        height: 36
                        radius: 8
                        color: index === root.currentPage ? Theme.sidebarActive
                                                         : (navMouse.containsMouse ? Theme.sidebarHover : "transparent")
                        Behavior on color { ColorAnimation { duration: Theme.motionBase } }

                        AppIcon {
                            anchors.left: parent.left
                            anchors.leftMargin: 9
                            anchors.verticalCenter: parent.verticalCenter
                            name: modelData.iconName
                            iconSize: 17
                            tone: index === root.currentPage ? "white" : "muted"
                        }
                        Text {
                            anchors.left: parent.left
                            anchors.leftMargin: 38
                            anchors.verticalCenter: parent.verticalCenter
                            text: modelData.title
                            color: index === root.currentPage ? "#FFFFFF" : Theme.sidebarMuted
                            font.family: Theme.fontFamily
                            font.pixelSize: 12
                            font.weight: index === root.currentPage ? Font.DemiBold : Font.Normal
                        }
                        Rectangle {
                            visible: modelData.tag.length > 0 && index !== root.currentPage
                            anchors.right: parent.right
                            anchors.rightMargin: 8
                            anchors.verticalCenter: parent.verticalCenter
                            width: navTag.implicitWidth + 10
                            height: 17
                            radius: 8
                            color: "#16FFFFFF"
                            Text {
                                id: navTag
                                anchors.centerIn: parent
                                text: modelData.tag
                                color: Theme.sidebarMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 8
                            }
                        }
                        MouseArea {
                            id: navMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.switchPage(index)
                        }
                    }
                }

                Item { Layout.fillHeight: true }

                HardwareActivityPanel {
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.min(190, Math.max(132, sidebar.height - 500))
                    Layout.minimumHeight: 132
                    Layout.leftMargin: 2
                    Layout.rightMargin: 2
                }

                Item { Layout.fillHeight: true }

                Text {
                    Layout.fillWidth: true
                    text: backend.resourceText.length > 0 ? backend.resourceText : "CPU — · GPU — · RAM —"
                    color: Theme.sidebarFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 9
                    leftPadding: 8
                    elide: Text.ElideRight
                }
                Rectangle {
                    Layout.fillWidth: true
                    Layout.topMargin: 3
                    Layout.bottomMargin: 3
                    height: 1
                    color: Theme.sidebarLine
                }

                Repeater {
                    model: [
                        { iconName: "help", text: qsTranslate("WitchFinder", "帮助与教程"), action: "help" },
                        { iconName: "target", text: qsTranslate("WitchFinder", "GPU 状态"), action: "gpu" },
                        { iconName: "info", text: qsTranslate("WitchFinder", "关于 WitchFinder"), action: "about" },
                        { iconName: "update", text: qsTranslate("WitchFinder", "检查更新"), action: "update" },
                        { iconName: Theme.dark ? "sun" : "moon",
                          text: Theme.dark ? qsTranslate("WitchFinder", "切换浅色主题")
                                           : qsTranslate("WitchFinder", "切换深色主题"),
                          action: "theme" }
                    ]
                    Rectangle {
                        Layout.fillWidth: true
                        height: 28
                        radius: 7
                        color: sideMouse.containsMouse ? Theme.sidebarHover : "transparent"
                        Behavior on color { ColorAnimation { duration: Theme.motionFast } }

                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 9
                            anchors.rightMargin: 9
                            spacing: 7
                            AppIcon { name: modelData.iconName; iconSize: 13; tone: "muted" }
                            Text {
                                Layout.fillWidth: true
                                text: modelData.text
                                color: sideMouse.containsMouse ? Theme.sidebarInk : Theme.sidebarMuted
                                font.family: Theme.fontFamily
                                font.pixelSize: 11
                                elide: Text.ElideRight
                            }
                        }
                        MouseArea {
                            id: sideMouse
                            anchors.fill: parent
                            hoverEnabled: true
                            cursorShape: Qt.PointingHandCursor
                            onClicked: root.handleSideAction(modelData.action)
                        }
                    }
                }

                Text {
                    text: "v" + (Qt.application.version.length > 0 ? Qt.application.version : "0.2.0")
                    color: Theme.sidebarFaint
                    font.family: Theme.fontFamily
                    font.pixelSize: 9
                    leftPadding: 8
                    topPadding: 2
                }
            }
        }

        // ======================= Right column ===============================
        ColumnLayout {
            anchors.left: sidebar.right
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.bottom: parent.bottom
            spacing: 0

            // ---- topbar ----
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 56
                color: Theme.paper

                Rectangle {
                    anchors.left: parent.left
                    anchors.right: parent.right
                    anchors.bottom: parent.bottom
                    height: 1
                    color: Theme.line
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 14
                    spacing: 4

                    Text {
                        text: qsTranslate("WitchFinder", "工作台")
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                    }
                    Text {
                        text: "/"
                        color: Theme.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        leftPadding: 4
                        rightPadding: 4
                    }
                    Text {
                        text: root.pageTitle(root.currentPage)
                        color: Theme.ink2
                        font.family: Theme.fontFamily
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                    }
                    Item { Layout.fillWidth: true }

                    Rectangle {
                        visible: backend.running
                        width: 8
                        height: 8
                        radius: 4
                        color: Theme.amber
                        Layout.rightMargin: 4
                        SequentialAnimation on opacity {
                            loops: Animation.Infinite
                            running: backend.running
                            NumberAnimation { from: 1.0; to: 0.3; duration: 700; easing.type: Easing.InOutQuad }
                            NumberAnimation { from: 0.3; to: 1.0; duration: 700; easing.type: Easing.InOutQuad }
                        }
                    }
                    Text {
                        visible: backend.running
                        text: backend.cancelling ? qsTranslate("WitchFinder", "正在停止…")
                                                 : (Math.round(backend.progress * 100) + "%")
                        color: Theme.muted
                        font.family: Theme.monoFamily
                        font.pixelSize: 10
                        rightPadding: 6
                    }

                    AppButton {
                        iconName: "terminal"
                        small: true
                        ghost: true
                        onClicked: activityDock.expanded = !activityDock.expanded
                        ToolTip.visible: hovered
                        ToolTip.text: qsTranslate("WitchFinder", "活动与日志（Ctrl+`）")
                    }
                    AppButton {
                        iconName: "fit"
                        small: true
                        ghost: true
                        onClicked: root.toggleFullscreen()
                        ToolTip.visible: hovered
                        ToolTip.text: qsTranslate("WitchFinder", "全屏切换（F11）")
                    }
                }
            }

            // ---- thin progress line ----
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: 2
                color: Theme.line
                Rectangle {
                    width: parent.width * (backend.running ? Math.max(0, Math.min(1, backend.progress)) : 0)
                    height: parent.height
                    gradient: Gradient {
                        GradientStop { position: 0.0; color: Theme.brand700 }
                        GradientStop { position: 1.0; color: Theme.brand500 }
                    }
                    Behavior on width { NumberAnimation { duration: 180; easing.type: Easing.OutCubic } }
                }
            }

            // ---- page loader ----
            Loader {
                id: pageLoader
                Layout.fillWidth: true
                Layout.fillHeight: true
                sourceComponent: searchComp
                opacity: 1
                transform: Translate { id: pageOffset; y: 0 }
                onSourceComponentChanged: {
                    opacity = 0
                    pageOffset.y = 8
                    pageIn.restart()
                }
                ParallelAnimation {
                    id: pageIn
                    NumberAnimation { target: pageLoader; property: "opacity"; to: 1; duration: Theme.motionBase; easing.type: Easing.OutCubic }
                    NumberAnimation { target: pageOffset; property: "y"; to: 0; duration: Theme.motionBase; easing.type: Easing.OutCubic }
                }
            }

            // ---- collapsed activity strip (bottom-right pill) ----
            Item {
                Layout.fillWidth: true
                Layout.preferredHeight: 32

                Rectangle {
                    anchors.right: parent.right
                    anchors.rightMargin: 14
                    anchors.verticalCenter: parent.verticalCenter
                    visible: !activityDock.expanded
                    width: pillRow.implicitWidth + 22
                    height: 26
                    radius: 13
                    color: pillMouse.containsMouse ? Theme.surface : Theme.paper
                    border.width: 1
                    border.color: pillMouse.containsMouse ? Theme.lineStrong : Theme.line

                    RowLayout {
                        id: pillRow
                        anchors.centerIn: parent
                        spacing: 6

                        Rectangle {
                            width: 6
                            height: 6
                            radius: 3
                            color: root.activityDot()
                        }
                        Text {
                            text: qsTranslate("WitchFinder", "活动")
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                        }
                        Text {
                            text: "·"
                            color: Theme.faint
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                        }
                        Text {
                            text: root.activitySummary()
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                        }
                        AppIcon { name: "chevron-up"; iconSize: 10; tone: "auto"; opacity: 0.7 }
                    }
                    MouseArea {
                        id: pillMouse
                        anchors.fill: parent
                        hoverEnabled: true
                        cursorShape: Qt.PointingHandCursor
                        onClicked: activityDock.expanded = true
                    }
                }
            }
        }

        // ======================= Overlays ===================================
        HelpOverlay { id: helpOverlay; anchors.fill: parent }
        AboutOverlay { id: aboutOverlay; anchors.fill: parent }
        UpdateOverlay { id: updateOverlay; anchors.fill: parent }
        GpuOverlay { id: gpuOverlay; anchors.fill: parent }

        ActivityDock {
            id: activityDock
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 12
            anchors.bottomMargin: 12
            width: Math.min(560, root.width - root.sidebarWidth - 24)
        }
    }

    Shortcut {
        sequence: "Ctrl+`"
        onActivated: activityDock.expanded = !activityDock.expanded
    }
    Shortcut {
        sequence: "F11"
        onActivated: root.toggleFullscreen()
    }
    Shortcut {
        sequence: "F1"
        onActivated: helpOverlay.opened = true
    }
}
