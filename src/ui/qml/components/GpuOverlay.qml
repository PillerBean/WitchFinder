import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    function pct(v) { return v >= 0 ? v + "%" : "—" }
    readonly property bool gpuNext: backend.gpuActive

    title: qsTranslate("WitchFinder", "GPU 与硬件加速")
    subtitle: backend.gpuProbing
              ? qsTranslate("WitchFinder", "正在检测 GPU…")
              : (backend.gpuAvailable
                 ? (backend.gpuActive ? qsTranslate("WitchFinder", "OpenCL GPU 全程搜索已开启")
                                      : (backend.gpuEnabled ? qsTranslate("WitchFinder", "当前档位不支持 GPU 搜索")
                                                            : qsTranslate("WitchFinder", "OpenCL GPU 可用 · 当前已关闭")))
                 : qsTranslate("WitchFinder", "GPU 不可用 · 仅可使用 CPU（GPU 开关已禁用）"))
    iconName: "target"
    cardWidth: 640
    cardHeight: 690
    footerHint: qsTranslate("WitchFinder", "GPU 全程搜索仅支持 Java 原生精准档 · 完全穷举档 / Bedrock 仅 CPU")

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
                        text: (backend.running ? backend.searchUsesGpu : root.gpuNext) ? "GPU" : "CPU"
                        color: Theme.ink
                        font.family: Theme.monoFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    StatusPill {
                        text: backend.running
                              ? (backend.searchUsesGpu ? qsTranslate("WitchFinder", "本次搜索使用 GPU（全程）")
                                                       : qsTranslate("WitchFinder", "本次搜索使用 CPU"))
                              : (backend.gpuProbing
                                 ? qsTranslate("WitchFinder", "正在检测 GPU…")
                                 : (root.gpuNext
                                    ? qsTranslate("WitchFinder", "下次搜索将使用 GPU（全程）")
                                    : (backend.gpuEnabled
                                       ? qsTranslate("WitchFinder", "当前档位不支持 GPU")
                                       : qsTranslate("WitchFinder", "CPU 多线程"))))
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
        hint: qsTranslate("WitchFinder", "仅 Java 原生精准档支持 GPU 全程搜索；完全穷举档与 Bedrock 不使用 GPU；关闭后仅使用 CPU")
        AppSwitch {
            checked: backend.gpuEnabled
            enabled: !backend.running && !backend.gpuProbing && (backend.gpuEnabled || backend.gpuSelectable)
            onToggled: backend.gpuEnabled = nextChecked
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTranslate("WitchFinder", "GPU 负责候选预筛与收尾（全程 GPU，不把逐候选收尾交给 CPU）。首次使用会编译或加载 OpenCL 内核（约 1–2 秒），之后复用缓存。")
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
            qsTranslate("WitchFinder", "GPU 不可用或当前档位不支持时，GPU 开关被禁用且不能开始 GPU 搜索；不会在搜索中降级为 CPU。"),
            qsTranslate("WitchFinder", "搜索中 GPU/OpenCL 出错会直接报错终止，不静默回退 CPU；完全穷举档与 Bedrock 仅使用 CPU。")
        ]
    }
}
