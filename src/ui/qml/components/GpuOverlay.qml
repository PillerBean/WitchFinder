import QtQuick
import QtQuick.Layouts
import WitchFinder

AppModal {
    id: root

    function pct(v) { return v >= 0 ? v + "%" : "—" }

    title: qsTranslate("WitchFinder", "GPU 与硬件加速")
    subtitle: backend.gpuAvailable
              ? (backend.gpuEnabled ? qsTranslate("WitchFinder", "OpenCL GPU 预筛已启用 · CPU 精筛收尾")
                                    : qsTranslate("WitchFinder", "OpenCL GPU 预筛可用 · 当前已关闭"))
              : qsTranslate("WitchFinder", "CPU 多线程搜索 · 未检测到可用 OpenCL GPU")
    iconName: "target"
    cardWidth: 640
    cardHeight: 740
    footerHint: qsTranslate("WitchFinder", "OpenCL GPU 预筛 + CPU 精筛 · Java 原生精准档 Y ≤ −40 启用 · 其他情况自动回退 CPU")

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
                        text: backend.searchUsesGpu ? "GPU + CPU" : "CPU"
                        color: Theme.ink
                        font.family: Theme.monoFamily
                        font.pixelSize: 16
                        font.weight: Font.DemiBold
                    }
                    StatusPill {
                        text: backend.searchUsesGpu ? qsTranslate("WitchFinder", "上次搜索使用 GPU 预筛")
                                                    : qsTranslate("WitchFinder", "CPU 多线程")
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
        hint: qsTranslate("WitchFinder", "开启后：Java 原生精准档且 Y 上限 ≤ −40 时使用 GPU 预筛；Bedrock、完全穷举档与更高 Y 自动回退 CPU。关闭则全部使用 CPU")
        AppSwitch {
            checked: backend.gpuEnabled
            enabled: !backend.running
            onToggled: backend.gpuEnabled = nextChecked
        }
    }

    Text {
        Layout.fillWidth: true
        text: qsTranslate("WitchFinder", "OpenCL 后端已接入 Java 26.x 原生精准档：GPU 负责候选生成、erosion/climate、swamp 决策树与 high-y entrance 预筛；CPU 负责 PSL、footprint 中心 baseheight、精确 start gate 与 HPos。首次搜索会编译 OpenCL 内核（约 1–2 秒），之后缓存复用。GPU 预筛属于 fast 档 lossy 预筛，最终结果仍由 CPU 精确阶段验证。")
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
            qsTranslate("WitchFinder", "GPU 预筛流程：候选生成 → erosion 门 → 完整 climate → swamp 决策树 → 稠密 entrance(y=40..60) 过滤 → 候选压实；CPU 再做 PSL ≥ 56、baseheight 与精确验证。"),
            qsTranslate("WitchFinder", "未检测到 OpenCL GPU、驱动/内核失败，或配置为 Bedrock / 完全穷举档 / Y 上限 > −40 时，会自动回退 CPU 多线程搜索。")
        ]
    }
}
