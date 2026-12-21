import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    function pct(v) { return v >= 0 ? v + "%" : "—" }
    readonly property bool gpuNext: backend.platform === 0 && backend.javaSearchMode === 0 &&
                                   backend.gpuEnabled && backend.gpuAvailable

    title: qsTranslate("WitchFinder", "GPU 与硬件加速")
    subtitle: backend.gpuAvailable
              ? (backend.gpuEnabled ? qsTranslate("WitchFinder", "OpenCL GPU 预筛已开启 · 搜索时调用")
                                    : qsTranslate("WitchFinder", "OpenCL GPU 可用 · 当前已关闭"))
              : qsTranslate("WitchFinder", "未检测到可用 OpenCL GPU · 使用 CPU")
    iconName: "target"
    cardWidth: 640
    cardHeight: 690
    footerHint: qsTranslate("WitchFinder", "Java 原生精准档启用 GPU 预筛 · Bedrock / 穷举档回退 CPU")

    Rectangle {
        Layout.fillWidth: true
        height: 74
        radius: 10
        color: Theme.surface2
        border.width: 1
        border.color: Theme.line

        RowLayout {
            anchors.fill: parent
            anchors.leftMargin: 14
            anchors.rightMargin: 14
            spacing: 12

            ColumnLayout {
                spacing: 2
                Text {
                    text: qsTranslate("WitchFinder", "当前搜索后端")
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 9
                }
                RowLayout {
                    spacing: 7
                    Text {
                        text: (backend.running ? backend.searchUsesGpu : root.gpuNext) ? "GPU + CPU" : "CPU"
                        color: Theme.ink
                        font.family: Theme.monoFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    StatusPill {
                        text: backend.running
                              ? (backend.searchUsesGpu ? qsTranslate("WitchFinder", "本次搜索使用 GPU 预筛")
                                                       : qsTranslate("WitchFinder", "本次搜索使用 CPU"))
                              : (root.gpuNext ? qsTranslate("WitchFinder", "下次搜索将使用 GPU 预筛")
                                              : qsTranslate("WitchFinder", "CPU 多线程"))
                        tone: "ok"
                        dot: true
                    }
                }
            }
            Rectangle { width: 1; height: 38; color: Theme.line }
            ColumnLayout {
                spacing: 2
                Text {
                    text: qsTranslate("WitchFinder", "OpenCL / GPU 加速")
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 9
                }
                RowLayout {
                    spacing: 7
                    Text {
                        text: backend.gpuProbing ? qsTranslate("WitchFinder", "探测中")
                                                 : (backend.gpuAvailable ? (backend.gpuDeviceName || qsTranslate("WitchFinder", "可用"))
                                                                         : qsTranslate("WitchFinder", "未检测到 GPU"))
                        color: Theme.ink
                        font.family: Theme.monoFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    StatusPill {
                        text: backend.gpuAvailable ? qsTranslate("WitchFinder", "可用")
                                                   : qsTranslate("WitchFinder", "不可用")
                        tone: backend.gpuAvailable ? "ok" : "amber"
                    }
                }
            }
            Item { Layout.fillWidth: true }
        }
    }

    SettingsRow {
        title: qsTranslate("WitchFinder", "GPU 加速（OpenCL）")
        hint: qsTranslate("WitchFinder", "Java 原生精准档搜索时启用；Bedrock、完全穷举档自动回退 CPU。关闭则全部使用 CPU")
        AppSwitch {
            checked: backend.gpuEnabled
            enabled: !backend.running
            onToggled: backend.gpuEnabled = nextChecked
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTranslate("WitchFinder", "GPU 负责候选预筛，CPU 负责精确收尾。首次使用会编译或加载 OpenCL 内核（约 1–2 秒），之后复用缓存。")
        color: Theme.ink2
        font.family: Theme.fontFamily
        font.pixelSize: 10
        wrapMode: Text.Wrap
        lineHeight: 1.45
    }

    GridLayout {
        Layout.fillWidth: true
        columns: 3
        columnSpacing: 8
        rowSpacing: 8

        Repeater {
            model: [
                { k: qsTranslate("WitchFinder", "逻辑核心"), v: String(backend.hardwareThreads) },
                { k: qsTranslate("WitchFinder", "搜索线程"), v: String(backend.threadCount) },
                { k: qsTranslate("WitchFinder", "GPU 设备"), v: backend.gpuAvailable ? backend.gpuDeviceName : "—" },
                { k: qsTranslate("WitchFinder", "CPU 占用"), v: root.pct(backend.cpuPercent) },
                { k: qsTranslate("WitchFinder", "GPU 占用"), v: root.pct(backend.gpuPercent) },
                { k: qsTranslate("WitchFinder", "内存占用"), v: root.pct(backend.ramPercent) },
                { k: qsTranslate("WitchFinder", "搜索状态"), v: backend.running ? qsTranslate("WitchFinder", "运行中") : qsTranslate("WitchFinder", "空闲") }
            ]
            delegate: Rectangle {
                Layout.fillWidth: true
                height: 56
                radius: 9
                color: Theme.surface2
                border.width: 1
                border.color: Theme.line

                ColumnLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 11
                    anchors.topMargin: 8
                    spacing: 1
                    Text {
                        text: modelData.k
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                    }
                    Text {
                        text: modelData.v
                        color: Theme.ink
                        font.family: Theme.monoFamily
                        font.pixelSize: 15
                        font.weight: Font.DemiBold
                    }
                }
            }
        }
    }

    InfoSection {
        heading: qsTranslate("WitchFinder", "后端说明")
        lines: [
            qsTranslate("WitchFinder", "Y 上限 ≤ −40：GPU 额外做 entrance 低 Y 预筛；更高 Y 仍由 GPU 预筛沼泽候选，再由 CPU 做 baseheight。"),
            qsTranslate("WitchFinder", "无可用 OpenCL 或内核失败时自动回退 CPU；Bedrock / 完全穷举档保持 CPU 多线程。")
        ]
    }
}
