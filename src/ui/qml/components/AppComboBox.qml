import QtQuick
import QtQuick.Controls
import WitchFinder

ComboBox {
    id: root

    implicitWidth: 132
    implicitHeight: Theme.controlHeight
    font.family: Theme.fontFamily
    font.pixelSize: 12

    function optionText(data) {
        if (data === null || data === undefined) return ""
        if (root.textRole.length > 0 && typeof data === "object" && data[root.textRole] !== undefined)
            return String(data[root.textRole])
        if (typeof data === "object") return data.label !== undefined ? String(data.label) : ""
        return String(data)
    }

    function currentLabel() {
        const m = root.model
        const idx = root.currentIndex
        if (idx < 0 || m === null || m === undefined) return ""
        if (typeof m === "number") return String(idx)
        if (idx >= m.length) return ""
        return root.optionText(m[idx])
    }

    opacity: enabled ? 1.0 : 0.6
    Behavior on opacity { NumberAnimation { duration: Theme.motionFast } }

    background: Rectangle {
        id: bg
        radius: Theme.radiusSmall
        color: hover.hovered ? Theme.surfaceHover : Theme.surface
        border.width: 1
        border.color: root.activeFocus ? Theme.brand500 : Theme.line
        Behavior on color { ColorAnimation { duration: Theme.motionFast } }
        HoverHandler {
            id: hover
            enabled: root.enabled
            cursorShape: root.enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
        }
    }

    contentItem: Text {
        leftPadding: 9
        rightPadding: 22
        verticalAlignment: Text.AlignVCenter
        text: root.currentLabel()
        color: Theme.ink
        font: root.font
        elide: Text.ElideRight
    }

    indicator: AppIcon {
        x: root.width - width - 9
        y: (root.height - height) / 2
        name: "chevron-down"
        iconSize: 12
        tone: "auto"
    }

    popup: Popup {
        y: root.height + 3
        width: root.width
        implicitHeight: Math.min(contentItem.implicitHeight, 280)
        padding: 4
        background: Rectangle {
            radius: Theme.radiusSmall
            color: Theme.surface
            border.width: 1
            border.color: Theme.lineStrong
            Rectangle {
                anchors.fill: parent
                anchors.margins: -1
                z: -1
                radius: Theme.radiusSmall
                color: "transparent"
                border.width: 1
                border.color: Theme.dark ? "#0B0712" : "#E5DAF2"
            }
        }
        enter: Transition {
            NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 120; easing.type: Easing.OutCubic }
            NumberAnimation { property: "y"; from: root.height; to: root.height + 3; duration: 140; easing.type: Easing.OutCubic }
        }
        exit: Transition {
            NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 90; easing.type: Easing.OutCubic }
        }

        contentItem: ListView {
            clip: true
            highlightFollowsCurrentItem: false
            highlightMoveDuration: 0
            highlightRangeMode: ListView.NoHighlightRange
            currentIndex: -1
            implicitHeight: contentHeight
            model: root.popup.visible ? root.delegateModel : null
            ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }
        }
    }

    delegate: ItemDelegate {
        width: root.width - 8
        height: 28
        hoverEnabled: false
        contentItem: Text {
            text: root.optionText(modelData)
            color: root.currentIndex === index ? Theme.brandText : Theme.ink2
            font.family: Theme.fontFamily
            font.pixelSize: 11
            verticalAlignment: Text.AlignVCenter
        }
        background: Rectangle {
            radius: 6
            color: root.currentIndex === index ? Theme.brand50 : Theme.alpha(Theme.brand50, 0)
            Behavior on color { ColorAnimation { duration: 120 } }
        }
        highlighted: root.highlightedIndex === index
        onClicked: {
            root.popup.close()
            // Controlled usage: the parent owns currentIndex (e.g. via
            // backend.versionId) and updates it through `activated`.
            root.activated(index)
        }
    }
}
