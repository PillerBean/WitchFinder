import QtQuick
import QtQuick.Layouts
import WitchFinder

// Sidebar hardware panel. Java native fast mode can run the complete search on
// the OpenCL GPU (prefilter + finalize); paths not covered by GPU stay CPU-only
// and are blocked before start when GPU is selected.
Rectangle {
    id: panel

    implicitHeight: 200
    implicitWidth: 208
    radius: Theme.radius
    color: "#211434"
    border.width: 1
    border.color: Theme.sidebarLine

    readonly property bool running: backend.searchRunning
    readonly property bool selectedGpu: backend.gpuEnabled
    readonly property bool previewGpu: backend.gpuActive
    readonly property bool gpuUnsupported: backend.gpuEnabled && !backend.gpuActive && !backend.gpuProbing
    readonly property bool cpuRunning: running && !backend.searchUsesGpu
    // Idle GPU fan stays still (faint blades).  It spins while a GPU search is
    // actually running and briefly "spins up" when GPU mode is switched on;
    // CPU gets no self-test spin.
    property bool gpuSelfTest: false
    readonly property bool fanSpin: (running && backend.searchUsesGpu) || gpuSelfTest
    readonly property bool compact: height < 184

    property real fanAngle: 0
    property real heatPhase: 0   // seconds while CPU search runs
    property real heatOpacity: 0

    // CPU is purple at rest and warms to gold while it is actually searching
    // (the thermal ramp mirrors SlimeFinder's green->orange CPU animation).
    property color cpuColor: cpuRunning ? Theme.amberBright : Theme.brand500
    Behavior on cpuColor { ColorAnimation { duration: 2200; easing.type: Easing.InOutQuad } }
    readonly property color gpuColor: Theme.amber

    Timer {
        id: animTimer
        interval: 16
        repeat: true
        running: panel.running || panel.gpuSelfTest
        onTriggered: {
            if (panel.fanSpin) {
                const step = (panel.running && backend.searchUsesGpu) ? 32 : 18
                panel.fanAngle = (panel.fanAngle + step) % 360
            }
            if (panel.cpuRunning) panel.heatPhase += 0.016
        }
    }

    Timer {
        id: gpuSelfTestTimer
        interval: 900
        repeat: false
        onTriggered: panel.gpuSelfTest = false
    }

    Timer {
        id: heatDelayTimer
        interval: 1000
        repeat: false
        onTriggered: if (panel.cpuRunning) panel.heatOpacity = 1
    }

    onPreviewGpuChanged: {
        // Switching into GPU idle mode: one short self-test spin.  CPU is
        // available by default and does not get a spin-up animation.
        if (previewGpu && !running) {
            gpuSelfTest = true
            gpuSelfTestTimer.restart()
        } else {
            gpuSelfTest = false
            gpuSelfTestTimer.stop()
        }
    }
    onRunningChanged: {
        if (running) {
            gpuSelfTest = false
            gpuSelfTestTimer.stop()
        }
    }
    onCpuRunningChanged: {
        if (cpuRunning) {
            heatPhase = 0
            heatDelayTimer.restart()
        } else {
            heatDelayTimer.stop()
            heatOpacity = 0
            heatPhase = 0
        }
    }

    Connections {
        target: panel
        function onFanAngleChanged() { fanCanvas.requestPaint() }
        function onFanSpinChanged() { fanCanvas.requestPaint() }
        function onHeatPhaseChanged() { heatCanvas.requestPaint() }
        function onHeatOpacityChanged() { heatCanvas.requestPaint() }
        function onCpuColorChanged() { heatCanvas.requestPaint() }
        function onGpuColorChanged() { fanCanvas.requestPaint() }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 8
        anchors.topMargin: panel.compact ? 5 : 8
        anchors.bottomMargin: 6
        spacing: 0

        Item {
            Layout.fillWidth: true
            Layout.preferredHeight: panel.compact ? 72 : 84

            Item {
                id: cpuIcon
                anchors.centerIn: parent
                width: 96
                height: 70
                opacity: panel.previewGpu ? 0 : 1
                scale: panel.previewGpu ? 0.78 : 1
                Behavior on opacity { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }

                Canvas {
                    id: heatCanvas
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 0
                    width: 70
                    height: 30
                    opacity: panel.heatOpacity
                    Behavior on opacity { NumberAnimation { duration: 1200; easing.type: Easing.InOutQuad } }
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        if (panel.heatOpacity <= 0.01) return
                        ctx.lineWidth = 1.5
                        ctx.lineCap = "round"
                        ctx.strokeStyle = panel.cpuColor
                        // Three wavy heat streams rise from the chip and fade
                        // (2.6 s loop, staggered by a third of a cycle), like
                        // the SlimeFinder hardware preview's heatRise animation.
                        for (let i = 0; i < 3; ++i) {
                            const p = ((panel.heatPhase / 2.6 + i / 3) % 1 + 1) % 1
                            const baseX = 22 + i * 13
                            const cy = 23 - p * 14
                            const alpha = Math.sin(Math.PI * p)
                            ctx.beginPath()
                            ctx.globalAlpha = Math.max(0, Math.min(0.9, 0.9 * alpha))
                            for (let k = 0; k <= 8; ++k) {
                                const t = k / 8
                                const yy = cy + 5.5 - t * 11
                                const xx = baseX + Math.sin(t * Math.PI * 2 + i * 1.7) * 2.2
                                if (k === 0) ctx.moveTo(xx, yy)
                                else ctx.lineTo(xx, yy)
                            }
                            ctx.stroke()
                        }
                        ctx.globalAlpha = 1
                    }
                }

                Rectangle {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 32
                    width: 44
                    height: 30
                    radius: 5
                    color: "transparent"
                    border.width: 1.6
                    border.color: panel.cpuColor

                    Rectangle {
                        anchors.centerIn: parent
                        width: 16
                        height: 11
                        radius: 2
                        color: panel.cpuColor
                        opacity: panel.cpuRunning ? (0.55 + 0.45 * Math.abs(Math.sin(panel.heatPhase * Math.PI / 1.8))) : 0.9
                    }
                }

                Repeater {
                    model: [
                        { px: 29, py: 26, w: 6, h: 2 },
                        { px: 42, py: 26, w: 6, h: 2 },
                        { px: 55, py: 26, w: 6, h: 2 },
                        { px: 29, py: 66, w: 6, h: 2 },
                        { px: 42, py: 66, w: 6, h: 2 },
                        { px: 55, py: 66, w: 6, h: 2 },
                        { px: 12, py: 39, w: 2, h: 6 },
                        { px: 12, py: 51, w: 2, h: 6 },
                        { px: 74, py: 39, w: 2, h: 6 },
                        { px: 74, py: 51, w: 2, h: 6 }
                    ]
                    Rectangle {
                        x: modelData.px
                        y: modelData.py
                        width: modelData.w
                        height: modelData.h
                        radius: 1
                        color: panel.cpuColor
                        opacity: 0.5
                    }
                }
            }

            Item {
                id: gpuIcon
                anchors.centerIn: parent
                width: 104
                height: 70
                opacity: panel.previewGpu ? 1 : 0
                scale: panel.previewGpu ? 1 : 0.78
                Behavior on opacity { NumberAnimation { duration: 260; easing.type: Easing.OutCubic } }
                Behavior on scale { NumberAnimation { duration: 300; easing.type: Easing.OutCubic } }

                Rectangle {
                    width: 64
                    height: 30
                    radius: 5
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 16
                    color: "transparent"
                    border.width: 1.6
                    border.color: panel.gpuColor
                }
                Repeater {
                    model: 12
                    Rectangle {
                        width: 2.4
                        height: 5
                        radius: 0.6
                        color: panel.gpuColor
                        opacity: 0.75
                        x: 23 + index * 4.7
                        y: 47
                    }
                }
                Canvas {
                    id: fanCanvas
                    width: 44
                    height: 44
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 9
                    onPaint: {
                        const ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.save()
                        ctx.translate(width / 2, height / 2)
                        ctx.strokeStyle = panel.gpuColor
                        ctx.lineWidth = 1.4
                        ctx.globalAlpha = panel.fanSpin ? 1.0 : 0.55
                        ctx.beginPath()
                        ctx.arc(0, 0, 15, 0, Math.PI * 2)
                        ctx.stroke()
                        // Idle: faint, still blades.  Running / self-test: full
                        // opacity, spinning by panel.fanAngle.
                        ctx.globalAlpha = panel.fanSpin ? 1.0 : 0.32
                        ctx.rotate(panel.fanAngle * Math.PI / 180)
                        ctx.fillStyle = panel.gpuColor
                        for (let i = 0; i < 4; ++i) {
                            ctx.beginPath()
                            ctx.moveTo(0, 0)
                            ctx.quadraticCurveTo(9, -4, 13, 2)
                            ctx.quadraticCurveTo(7, 6, 0, 3)
                            ctx.closePath()
                            ctx.fill()
                            ctx.rotate(Math.PI / 2)
                        }
                        ctx.globalAlpha = 1.0
                        ctx.fillStyle = "#211434"
                        ctx.beginPath()
                        ctx.arc(0, 0, 2.6, 0, Math.PI * 2)
                        ctx.fill()
                        ctx.restore()
                    }
                }
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            text: panel.running
                  ? (backend.searchUsesGpu ? qsTranslate("WitchFinder", "GPU 搜索中")
                                           : qsTranslate("WitchFinder", "CPU 计算中"))
                  : (backend.gpuProbing ? qsTranslate("WitchFinder", "GPU 检测中…")
                                        : (panel.gpuUnsupported ? qsTranslate("WitchFinder", "当前档位不支持 GPU")
                                                                : (panel.previewGpu ? qsTranslate("WitchFinder", "GPU 全程加速已开启")
                                                                                    : qsTranslate("WitchFinder", "CPU 模式"))))
            color: panel.running
                   ? (backend.searchUsesGpu ? Theme.amberBright : panel.cpuColor)
                   : (backend.gpuProbing || panel.gpuUnsupported ? Theme.sidebarMuted
                                                                 : (panel.previewGpu ? Theme.amberBright : Theme.brand500))
            font.family: Theme.fontFamily
            font.pixelSize: panel.compact ? 10 : 12
            font.weight: Font.DemiBold
        }
        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 1
            text: panel.running
                  ? (backend.searchUsesGpu ? qsTranslate("WitchFinder", "OpenCL 全程计算（预筛 + 收尾）")
                                           : qsTranslate("WitchFinder", "CPU 多线程搜索中"))
                  : (backend.gpuProbing
                     ? qsTranslate("WitchFinder", "正在编译或加载 OpenCL 内核")
                     : (panel.gpuUnsupported
                        ? qsTranslate("WitchFinder", "请切回原生精准档或关闭 GPU")
                        : (panel.previewGpu ? qsTranslate("WitchFinder", "GPU 负责预筛与收尾")
                                            : qsTranslate("WitchFinder", "CPU 多线程 · 空闲"))))
            color: Theme.sidebarMuted
            font.family: Theme.fontFamily
            font.pixelSize: panel.compact ? 8 : 9
        }

        Item {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: panel.compact ? 3 : 6
            width: 100
            height: 22

            Text {
                anchors.verticalCenter: parent.verticalCenter
                x: 0
                text: "CPU"
                color: !panel.previewGpu ? (panel.cpuRunning ? Theme.amberBright : Theme.brand500) : Theme.sidebarFaint
                font.family: Theme.fontFamily
                font.pixelSize: 9
            }
            Text {
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: parent.right
                text: "GPU"
                color: panel.previewGpu ? Theme.amberBright : Theme.sidebarFaint
                font.family: Theme.fontFamily
                font.pixelSize: 9
            }
            Rectangle {
                width: 42
                height: 21
                radius: 11
                anchors.centerIn: parent
                color: panel.previewGpu ? "#5A4424" : "#35234D"
                border.width: 1
                border.color: panel.previewGpu ? Theme.alpha(Theme.amber, 0.65) : Theme.brand600
                Behavior on color { ColorAnimation { duration: 240 } }

                Rectangle {
                    width: 15
                    height: 15
                    radius: 8
                    y: 2
                    x: panel.previewGpu ? 24 : 2
                    color: panel.previewGpu ? Theme.amber : Theme.brand500
                    Behavior on x { NumberAnimation { duration: 240; easing.type: Easing.OutCubic } }
                    Behavior on color { ColorAnimation { duration: 240 } }
                }
                MouseArea {
                    anchors.fill: parent
                    enabled: !panel.running && !backend.gpuProbing && (backend.gpuEnabled || backend.gpuSelectable)
                    cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                    onClicked: backend.gpuEnabled = !backend.gpuEnabled
                }
            }
        }

        Text {
            Layout.alignment: Qt.AlignHCenter
            Layout.topMargin: 3
            text: panel.running ? qsTranslate("WitchFinder", "搜索中 · 模式已锁定")
                                : (backend.gpuProbing ? qsTranslate("WitchFinder", "正在检测 GPU…")
                                                      : (panel.gpuUnsupported ? qsTranslate("WitchFinder", "当前档位不支持 GPU")
                                                                              : (panel.selectedGpu ? qsTranslate("WitchFinder", "点击切换")
                                                                                                   : (backend.gpuSelectable ? qsTranslate("WitchFinder", "点击开启 GPU 加速")
                                                                                                                            : qsTranslate("WitchFinder", "GPU 不可用")))))
            color: Theme.sidebarFaint
            font.family: Theme.fontFamily
            font.pixelSize: 8
        }
    }
}
