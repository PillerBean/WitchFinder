import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    readonly property bool checking: backend.updateState === "checking"
    readonly property bool available: backend.updateState === "available"

    title: qsTranslate("WitchFinder", "检查更新")
    subtitle: qsTranslate("WitchFinder", "仅从 GitHub Releases 获取更新")
    iconName: "update"
    cardWidth: 620
    cardHeight: 560
    primaryText: checking ? qsTranslate("WitchFinder", "正在检查…") : qsTranslate("WitchFinder", "检查更新")
    primaryIcon: "update"
    primaryBusy: checking
    primaryEnabled: !checking
    footerHint: qsTranslate("WitchFinder", "仅 GitHub Releases · 无其他更新源")
    onPrimaryClicked: backend.checkForUpdates()

    function stateTitle() {
        const _localeTag = backend.locale
        switch (backend.updateState) {
        case "checking": return qsTranslate("WitchFinder", "正在检查更新…")
        case "upToDate": return qsTranslate("WitchFinder", "已是最新版本")
        case "available": return qsTranslate("WitchFinder", "发现新版本 v") + backend.latestVersion
        case "noRelease": return qsTranslate("WitchFinder", "GitHub 上暂无 Release")
        case "error": return qsTranslate("WitchFinder", "检查失败")
        default: return qsTranslate("WitchFinder", "尚未检查更新")
        }
    }

    function stateDetail() {
        const _localeTag = backend.locale
        switch (backend.updateState) {
        case "checking":
            return qsTranslate("WitchFinder", "正在访问 GitHub Releases（api.github.com），请稍候。")
        case "upToDate":
            return qsTranslate("WitchFinder", "当前版本 v") + Qt.application.version + qsTranslate("WitchFinder", " 已是最新发布。")
        case "available":
            return qsTranslate("WitchFinder", "可前往 GitHub Releases 查看更新说明并下载新版本。")
        case "noRelease":
            return qsTranslate("WitchFinder", "仓库尚未发布 Release，暂时没有可下载的新版本。")
        case "error":
            return backend.updateMessage.length > 0 ? backend.updateMessage
                                                     : qsTranslate("WitchFinder", "无法访问 GitHub，请检查网络后重试。")
        default:
            return qsTranslate("WitchFinder", "点击「检查更新」访问 GitHub Releases 获取最新版本信息。")
        }
    }

    function stateIcon() {
        switch (backend.updateState) {
        case "checking": return "refresh"
        case "upToDate": return "check"
        case "available": return "download"
        case "noRelease": return "info"
        case "error": return "warning"
        default: return "update"
        }
    }

    // current version
    Rectangle {
        Layout.fillWidth: true
        height: 48
        radius: 10
        color: Theme.surface2
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 12
            spacing: 10

            Text {
                text: qsTranslate("WitchFinder", "当前版本")
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: 10
            }
            Text {
                text: "v" + Qt.application.version
                color: Theme.ink
                font.family: Theme.monoFamily
                font.pixelSize: 12
                font.weight: Font.DemiBold
            }
            Item { Layout.fillWidth: true }
            StatusPill {
                text: qsTranslate("WitchFinder", "已安装")
                tone: "ok"
                dot: true
            }
        }
    }

    // update state panel
    Rectangle {
        Layout.fillWidth: true
        Layout.preferredHeight: stateCol.implicitHeight + 26
        radius: 10
        color: backend.updateState === "available" ? Theme.brand50
               : (backend.updateState === "error" ? Theme.dangerSoft
                  : (backend.updateState === "upToDate" ? Theme.okSoft : Theme.surface2))
        border.width: 1
        border.color: backend.updateState === "available" ? Theme.alpha(Theme.brand500, 0.4)
                      : (backend.updateState === "error" ? Theme.alpha(Theme.danger, 0.35)
                         : (backend.updateState === "upToDate" ? Theme.alpha(Theme.ok, 0.32) : Theme.line))

        RowLayout {
            id: stateCol
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            anchors.topMargin: 13
            spacing: 10

            Item {
                id: stateIconWrap
                Layout.alignment: Qt.AlignTop
                Layout.preferredWidth: 20
                Layout.preferredHeight: 20

                AppIcon {
                    anchors.centerIn: parent
                    name: root.stateIcon()
                    iconSize: 20
                    tone: "auto"
                }

                // BUG-004: the checking state icon is a real animated spinner
                // (scene-graph RotationAnimator, no per-frame JS), matching
                // AppButton's busy indicator. It only runs while checking and
                // resets when the result replaces the refresh glyph.
                RotationAnimator on rotation {
                    from: 0
                    to: 360
                    duration: 900
                    loops: Animation.Infinite
                    running: root.checking
                    onRunningChanged: if (!running) stateIconWrap.rotation = 0
                }

                // Soft breathing pulse alongside the spin: keeps the checking
                // indicator visibly alive everywhere (including render paths
                // that do not drive Animator types) and stops with the state.
                SequentialAnimation {
                    running: root.checking
                    loops: Animation.Infinite
                    NumberAnimation {
                        target: stateIconWrap
                        property: "opacity"
                        from: 1.0
                        to: 0.6
                        duration: 600
                        easing.type: Easing.InOutSine
                    }
                    NumberAnimation {
                        target: stateIconWrap
                        property: "opacity"
                        from: 0.6
                        to: 1.0
                        duration: 600
                        easing.type: Easing.InOutSine
                    }
                    onRunningChanged: if (!running) stateIconWrap.opacity = 1.0
                }
            }
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 3

                Text {
                    text: root.stateTitle()
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 13
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    text: root.stateDetail()
                    color: Theme.ink2
                    font.family: Theme.fontFamily
                    font.pixelSize: 10
                    wrapMode: Text.Wrap
                    lineHeight: 1.4
                }
                Text {
                    visible: backend.updateState === "available" && backend.latestVersion.length > 0
                    text: qsTranslate("WitchFinder", "最新版本：v") + backend.latestVersion
                    color: Theme.brandText
                    font.family: Theme.monoFamily
                    font.pixelSize: 10
                }
            }
        }
    }

    // release actions
    RowLayout {
        Layout.fillWidth: true
        spacing: 8

        AppButton {
            text: qsTranslate("WitchFinder", "打开发布页")
            iconName: "external"
            enabled: !root.checking
            onClicked: backend.openReleasesPage()
        }
        AppButton {
            visible: root.available
            text: qsTranslate("WitchFinder", "查看新版本")
            iconName: "download"
            primary: true
            onClicked: {
                if (backend.releaseUrl.length > 0) backend.openUrl(backend.releaseUrl)
                else backend.openReleasesPage()
            }
        }
        Item { Layout.fillWidth: true }
        Text {
            visible: backend.releaseUrl.length > 0
            text: backend.releaseUrl
            color: Theme.faint
            font.family: Theme.monoFamily
            font.pixelSize: 9
            elide: Text.ElideMiddle
            Layout.maximumWidth: 240
            Layout.alignment: Qt.AlignVCenter
        }
    }

    Rectangle {
        Layout.fillWidth: true
        height: 72
        radius: 10
        color: Theme.surface2
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 12
            anchors.rightMargin: 12
            spacing: 9

            AppIcon { name: "info"; iconSize: 15; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 13 }
            Text {
                Layout.fillWidth: true
                text: qsTranslate("WitchFinder", "更新来源仅限 GitHub Releases（api.github.com / github.com）。检查更新会联网访问 GitHub；不发送任何个人信息，也不使用其他更新服务器。")
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: 10
                wrapMode: Text.Wrap
                lineHeight: 1.45
            }
        }
    }
}
