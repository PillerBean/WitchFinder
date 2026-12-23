import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    function pct(v) { return v >= 0 ? v + "%" : "—" }
    function shortGpuError() {
        let s = String(backend.gpuProbeError || "").replace(/\s+/g, " ").trim()
        if (s.length > 220) s = s.slice(0, 217) + "…"
        return s
    }
    // gpuActive already encodes platform / search-tier / probing; reading the
    // platform and tier explicitly too keeps the binding correct even if a
    // future transition forgets a signal (defence in depth for APP-01).
    readonly property bool gpuNext: backend.gpuActive && backend.platform === 0 &&
                                    backend.javaSearchMode === 0

    title: qsTranslate("WitchFinder", "GPU 与硬件加速")
    subtitle: backend.isBedrock
              ? qsTranslate("WitchFinder", "Bedrock 覆盖搜索仅使用 CPU（GPU 仅 Java 原生精准档）")
              : (backend.gpuProbing
                 ? qsTranslate("WitchFinder", "正在检测 GPU…")
                 : (backend.gpuAvailable
                 ? (backend.gpuActive
                    ? qsTranslate("WitchFinder", "OpenCL GPU 全程搜索已开启")
                    : (backend.gpuEnabled && backend.javaSearchMode === 1
                       ? qsTranslate("WitchFinder", "完全穷举档仅使用 CPU · GPU 开关已保留")
                       : qsTranslate("WitchFinder", "OpenCL GPU 可用 · 当前已关闭")))
                 : (backend.gpuChecked
                    ? qsTranslate("WitchFinder", "GPU 检测未通过 · 仅可使用 CPU（可重试）")
                    : qsTranslate("WitchFinder", "尚未检测 GPU · 开启时自动检测"))))
    iconName: "target"
    cardWidth: 640
    cardHeight: 780
    footerHint: qsTranslate("WitchFinder", "GPU 全程搜索仅用于 Java 原生精准档 · 完全穷举档只提醒、仅 CPU · Bedrock 仅 CPU")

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
                              : (backend.isBedrock
                                 ? qsTranslate("WitchFinder", "Bedrock · 仅 CPU")
                                 : (backend.gpuProbing
                                 ? qsTranslate("WitchFinder", "正在检测 GPU…")
                                 : (root.gpuNext
                                    ? qsTranslate("WitchFinder", "下次搜索将使用 GPU（全程）")
                                    : (backend.gpuEnabled && backend.javaSearchMode === 1
                                       ? qsTranslate("WitchFinder", "完全穷举档仅使用 CPU")
                                       : (backend.gpuEnabled && !backend.gpuAvailable
                                          ? qsTranslate("WitchFinder", "GPU 检测未通过 · 保持 CPU")
                                          : qsTranslate("WitchFinder", "CPU 多线程"))))))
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
                                                                         : (backend.gpuChecked ? qsTranslate("WitchFinder", "检测未通过")
                                                                                               : qsTranslate("WitchFinder", "未检测")))
                        color: Theme.ink
                        font.family: Theme.monoFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    StatusPill {
                        text: backend.gpuProbing ? qsTranslate("WitchFinder", "检测中")
                                                 : (backend.gpuAvailable ? qsTranslate("WitchFinder", "可用")
                                                                         : (backend.gpuChecked ? qsTranslate("WitchFinder", "不可用")
                                                                                               : qsTranslate("WitchFinder", "待检测")))
                        tone: backend.gpuAvailable ? "ok" : "amber"
                    }
                }
                Text {
                    visible: backend.gpuAvailable && backend.gpuArchitecture.length > 0
                    text: backend.gpuArchitecture
                    color: Theme.muted
                    font.family: Theme.monoFamily
                    font.pixelSize: 9
                }
            }
            Item { Layout.fillWidth: true }
        }
    }

    SettingsRow {
        title: qsTranslate("WitchFinder", "GPU 加速（OpenCL）")
        hint: qsTranslate("WitchFinder", "开启时先执行完整检测（设备 + OpenCL 内核），未通过则开关回退并保持 CPU；完全穷举档只提醒、仅用 CPU，Bedrock 仅 CPU")
        AppSwitch {
            checked: backend.gpuEnabled && backend.platform === 0
            enabled: backend.gpuToggleEnabled
            onToggled: backend.gpuEnabled = nextChecked
        }
    }

    Rectangle {
        Layout.fillWidth: true
        visible: backend.gpuChecked && !backend.gpuAvailable && !backend.gpuProbing
                 && backend.gpuProbeError.length > 0
        Layout.preferredHeight: gpuErrCol.implicitHeight + 18
        radius: 9
        color: Theme.dangerSoft
        border.width: 1
        border.color: Theme.alpha(Theme.danger, 0.38)

        ColumnLayout {
            id: gpuErrCol
            anchors.fill: parent
            anchors.margins: 9
            spacing: 3

            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                AppIcon { name: "warning"; iconSize: 14; tone: "auto" }
                Text {
                    Layout.fillWidth: true
                    text: qsTranslate("WitchFinder", "GPU 检测未通过，开关已回退为关闭，当前保持 CPU 模式。")
                    color: Theme.danger
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                    font.weight: Font.DemiBold
                    wrapMode: Text.Wrap
                }
                AppButton {
                    text: qsTranslate("WitchFinder", "重新检测")
                    small: true
                    enabled: backend.gpuToggleEnabled
                    onClicked: backend.gpuEnabled = true
                }
            }
            Text {
                Layout.fillWidth: true
                text: root.shortGpuError()
                color: Theme.ink2
                font.family: Theme.fontFamily
                font.pixelSize: 9
                wrapMode: Text.Wrap
                maximumLineCount: 2
                elide: Text.ElideRight
                lineHeight: 1.3
            }
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTranslate("WitchFinder", "GPU 负责候选预筛与收尾（全程 GPU，不把逐候选收尾交给 CPU）。每次开启 GPU 都会先做完整检测；首次会编译或加载 OpenCL 内核（约数秒），之后复用缓存。")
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
                { k: qsTranslate("WitchFinder", "GPU 设备"), v: backend.gpuAvailable ? backend.gpuDeviceName : "—", small: true },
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
                        font.pixelSize: modelData.small ? 10 : 15
                        font.weight: Font.DemiBold
                        elide: Text.ElideRight
                        Layout.fillWidth: true
                    }
                }
            }
        }
    }

    InfoSection {
        heading: qsTranslate("WitchFinder", "后端说明")
        lines: [
            qsTranslate("WitchFinder", "开启 GPU 时会先执行完整检测；未通过则开关回退为关闭并保持 CPU 模式，可再次点击开关或“重新检测”重试。"),
            qsTranslate("WitchFinder", "完全穷举档只提醒、不阻止开始，但只使用 CPU（已开启的 GPU 不参与）；Bedrock 仅 CPU。"),
            qsTranslate("WitchFinder", "搜索中 GPU/OpenCL 出错会直接报错终止，不静默回退 CPU。")
        ]
    }
}
