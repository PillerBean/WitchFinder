import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WitchFinder

Item {
    id: page

    property int category: 0
    readonly property var localeCodes: ["zh_CN", "zh_TW", "en"]
    readonly property var categoryDefs: [
        { icon: "sliders", label: qsTranslate("WitchFinder", "通用") },
        { icon: "search", label: qsTranslate("WitchFinder", "搜索") },
        { icon: "target", label: qsTranslate("WitchFinder", "后端与 GPU") },
        { icon: "log", label: qsTranslate("WitchFinder", "日志") },
        { icon: "settings", label: qsTranslate("WitchFinder", "高级") }
    ]

    function selectCategory(index) {
        if (page.category === index) return
        page.category = index
        settingsFlick.contentY = 0
    }

    function resetDefaults() {
        backend.resetPreferences()
        toast.show(qsTranslate("WitchFinder", "已恢复默认设置"),
            qsTranslate("WitchFinder", "浅色主题 · GPU 默认设置 · 系统语言"), "success")
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 12
        anchors.bottomMargin: 8
        spacing: 8

        RowLayout {
            Layout.fillWidth: true
            spacing: 10
            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 1
                Text {
                    text: qsTranslate("WitchFinder", "设置")
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: qsTranslate("WitchFinder", "主题、语言与实验性功能；部分设置将在后续版本开放。")
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
            }
            StatusPill { text: qsTranslate("WitchFinder", "本地保存"); tone: "brand"; dot: true }
            Text {
                text: "v" + Qt.application.version
                color: Theme.faint
                font.family: Theme.monoFamily
                font.pixelSize: 10
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // -------- category rail --------
            Rectangle {
                Layout.preferredWidth: 196
                Layout.minimumWidth: 196
                Layout.maximumWidth: 196
                Layout.fillHeight: true
                color: Theme.surface
                radius: Theme.radius
                border.width: 1
                border.color: Theme.line

                ColumnLayout {
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 4

                    Text {
                        text: qsTranslate("WitchFinder", "设置分类")
                        color: Theme.muted
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                        leftPadding: 6
                        topPadding: 2
                        bottomPadding: 4
                    }
                    Repeater {
                        model: page.categoryDefs
                        Rectangle {
                            Layout.fillWidth: true
                            height: 38
                            radius: 8
                            color: index === page.category ? Theme.brand50
                                                           : (catMouse.containsMouse ? Theme.surface2 : "transparent")
                            border.width: index === page.category ? 1 : 0
                            border.color: Theme.lineStrong
                            Behavior on color { ColorAnimation { duration: Theme.motionFast } }

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 9
                                anchors.rightMargin: 7
                                spacing: 8

                                AppIcon {
                                    name: modelData.icon
                                    iconSize: 15
                                    tone: "auto"
                                    opacity: index === page.category ? 1 : 0.7
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: modelData.label
                                    color: index === page.category ? Theme.brandText : Theme.ink2
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                    font.weight: index === page.category ? Font.DemiBold : Font.Normal
                                    elide: Text.ElideRight
                                }
                                AppIcon {
                                    name: "chevron-right"
                                    iconSize: 10
                                    tone: "auto"
                                    opacity: index === page.category ? 0.7 : 0.35
                                }
                            }
                            MouseArea {
                                id: catMouse
                                anchors.fill: parent
                                hoverEnabled: true
                                cursorShape: Qt.PointingHandCursor
                                onClicked: page.selectCategory(index)
                            }
                        }
                    }
                    Item { Layout.fillHeight: true }
                    Rectangle { Layout.fillWidth: true; height: 1; color: Theme.line; opacity: 0.7 }
                    Text {
                        Layout.fillWidth: true
                        text: qsTranslate("WitchFinder", "设置仅保存在本机（QSettings），不联网、不收集遥测。")
                        color: Theme.faint
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                        wrapMode: Text.Wrap
                        lineHeight: 1.4
                        leftPadding: 4
                        topPadding: 3
                        bottomPadding: 2
                    }
                }
            }

            // -------- content --------
            Flickable {
                id: settingsFlick
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentWidth: width
                contentHeight: settingsCol.implicitHeight + 2
                boundsBehavior: Flickable.StopAtBounds
                interactive: contentHeight > height

                WheelHandler {
                    onWheel: (event) => {
                        const maxY = Math.max(0, settingsFlick.contentHeight - settingsFlick.height)
                        settingsFlick.contentY = Math.max(0, Math.min(maxY, settingsFlick.contentY - event.angleDelta.y * 0.6))
                        event.accepted = true
                    }
                }
                ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

                ColumnLayout {
                    id: settingsCol
                    width: settingsFlick.width - 9
                    spacing: 10

                    // ================= 通用 =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 0
                        title: qsTranslate("WitchFinder", "外观与语言")
                        tag: qsTranslate("WitchFinder", "可用")
                        hint: qsTranslate("WitchFinder", "即时生效")

                        SettingsRow {
                            title: qsTranslate("WitchFinder", "界面主题")
                            hint: qsTranslate("WitchFinder", "浅色为默认；深色保留同一套紫色强调色与深紫侧栏")
                            SegmentedControl {
                                options: [qsTranslate("WitchFinder", "浅色"), qsTranslate("WitchFinder", "深色")]
                                currentIndex: backend.dark ? 1 : 0
                                onActivated: function(index) { backend.dark = (index === 1) }
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "界面语言")
                            hint: qsTranslate("WitchFinder", "切换后立即应用；翻译文件由外部 .qm 提供")
                            SegmentedControl {
                                // Language names stay in their own language (also keeps the
                                // segmented control compact in every UI locale).
                                options: ["简体中文", "繁體中文", "English"]
                                currentIndex: Math.max(0, page.localeCodes.indexOf(backend.locale))
                                onActivated: function(index) { backend.setLocale(page.localeCodes[index]) }
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "结果说明")
                            hint: backend.isBedrock
                                  ? qsTranslate("WitchFinder", "刷怪球壳覆盖为几何模型；旧组 D≥6 的 96 格限制已建模，1.20–1.20.41 子集未建模；真实生成验证规划中")
                                  : (backend.javaExact
                                     ? qsTranslate("WitchFinder", "原生精确档结果；仍非官方游戏内实测，真实生成验证规划中")
                                     : qsTranslate("WitchFinder", "估算 Y 为近似值；真实生成验证规划中"))
                            StatusPill {
                                text: backend.isBedrock ? qsTranslate("WitchFinder", "几何模型")
                                                        : (backend.javaExact ? qsTranslate("WitchFinder", "精确模式")
                                                                             : qsTranslate("WitchFinder", "估算模式"))
                                tone: backend.javaExact ? "brand" : "amber"
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "更新通道")
                            hint: qsTranslate("WitchFinder", "只访问 GitHub Releases，不使用其他更新源")
                            StatusPill { text: "GitHub-only"; tone: "brand" }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "主题与语言会立即生效并保存在本机；不会上传任何数据。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.4
                            topPadding: 2
                        }
                    }

                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 0
                        title: qsTranslate("WitchFinder", "关于本版本")
                        tag: "v" + Qt.application.version
                        hint: qsTranslate("WitchFinder", "预览版")

                        Text {
                            Layout.fillWidth: true
            text: qsTranslate("WitchFinder", "WitchFinder v0.5.7 支持 Java 多版本低 Y 筛选（7 个版本组均为原生精确档，支持 OpenCL GPU 全程搜索）、Bedrock 刷怪球壳覆盖、可调中心 / 半径与真实群系上色地图。以下是当前各模块的开放状态：")
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            wrapMode: Text.Wrap
                            lineHeight: 1.45
                        }
                        ColumnLayout {
                            Layout.fillWidth: true
                            spacing: 6
                            // Flows instead of fixed rows so the availability pills
                            // wrap inside the card on 1000x650 English windows.
                            Flow {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 0
                                Layout.preferredHeight: childrenRect.height
                                spacing: 6
                                StatusPill { text: qsTranslate("WitchFinder", "单种子搜索 · 可用"); tone: "ok"; dot: true }
                                StatusPill { text: qsTranslate("WitchFinder", "多版本与范围 · 可用"); tone: "ok"; dot: true }
                                StatusPill { text: qsTranslate("WitchFinder", "Java 精确档（部分版本） · 可用"); tone: "ok"; dot: true }
                                StatusPill { text: qsTranslate("WitchFinder", "群系上色地图 · 可用"); tone: "ok"; dot: true }
                                StatusPill { text: qsTranslate("WitchFinder", "Bedrock 覆盖 · 可用"); tone: "ok"; dot: true }
                            }
                            Flow {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                Layout.preferredWidth: 0
                                Layout.preferredHeight: childrenRect.height
                                spacing: 6
                                StatusPill { text: qsTranslate("WitchFinder", "种子列表 · 预览"); tone: "amber" }
                                StatusPill { text: qsTranslate("WitchFinder", "真实生成验证 · 规划中"); tone: "amber" }
                                StatusPill { text: qsTranslate("WitchFinder", "GPU / OpenCL · 已接入"); tone: "ok" }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "Java 的 7 个版本组（26.3、26.2、1.21.6–26.1.2、1.21.5、1.21.4、1.21–1.21.3、26.4）均使用原生精确档：逐版本 RTree / 群系门 + 精确地形高度 + early-structure risk flags（26.4 高度已与 Oracle 288,000/288,000 一致；仅旧 era 1 列残余，见研究文档）。Bedrock 的覆盖按刷怪球壳几何模型估算；1.16–1.17.41/1.18/1.19 组 D≥6 的 96 格限制已建模，1.20–1.20.41 子集未建模。三者都并非官方游戏内实测结果，仅供筛选参考。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.4
                        }
                    }

                    // ================= 搜索 =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 1
                        title: qsTranslate("WitchFinder", "当前搜索设置")
                        tag: qsTranslate("WitchFinder", "跟随工作台")
                        hint: qsTranslate("WitchFinder", "可编辑项在搜索工作台")

                        SettingsRow {
                            title: qsTranslate("WitchFinder", "默认线程数")
                            hint: qsTranslate("WitchFinder", "自动使用全部逻辑核心；自定义线程数规划中")
                            RowLayout {
                                spacing: 6
                                Text {
                                    text: backend.threadCount + qsTranslate("WitchFinder", " 线程")
                                    color: Theme.ink2
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 11
                                }
                                StatusPill { text: qsTranslate("WitchFinder", "自动"); tone: "brand" }
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "搜索范围")
                            hint: qsTranslate("WitchFinder", "中心 X/Z 与半径 R 可在「搜索范围」中自定义；超出世界边界自动裁剪，预设档位规划中")
                            RowLayout {
                                spacing: 6
                                Text {
                                    Layout.maximumWidth: 260
                                    text: backend.scopeSummary
                                    color: Theme.ink2
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 10
                                    elide: Text.ElideMiddle
                                }
                                StatusPill { text: qsTranslate("WitchFinder", "可调"); tone: "brand" }
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "平台与版本")
                            hint: qsTranslate("WitchFinder", "按群系算法变化分组；切换平台后版本列表与默认版本自动切换")
                            RowLayout {
                                spacing: 6
                                Text {
                                    text: (backend.isBedrock ? "Bedrock" : "Java") + " · " + backend.versionLabel
                                    color: Theme.ink2
                                    font.family: Theme.monoFamily
                                    font.pixelSize: 11
                                }
                                StatusPill { text: qsTranslate("WitchFinder", "可选"); tone: "brand" }
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "世界类型")
                            hint: qsTranslate("WitchFinder", "普通世界；其他世界类型规划中")
                            StatusPill { text: qsTranslate("WitchFinder", "固定"); tone: "brand" }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "精度模式")
                            hint: backend.isBedrock
                                  ? qsTranslate("WitchFinder", "刷怪球壳几何模型；1.16–1.17.41/1.18/1.19 组 D≥6 的 96 格限制已建模；1.20–1.20.41 子集未建模；不估算 Y")
                                  : (backend.javaExact
                                     ? qsTranslate("WitchFinder", "原生精确档：26.3/26.2/1.21.6–26.1.2/1.21.5/1.21.4/1.21–1.21.3/26.4")
                                     : qsTranslate("WitchFinder", "当前版本暂无原生精确引擎；近似回退口径（未来版本预留）"))
                            StatusPill {
                                text: backend.isBedrock ? qsTranslate("WitchFinder", "模型")
                                                        : (backend.javaExact ? qsTranslate("WitchFinder", "原生精确档")
                                                                             : qsTranslate("WitchFinder", "估算"))
                                tone: backend.isBedrock ? "amber" : (backend.javaExact ? "brand" : "amber")
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "最大结果数")
                            hint: backend.isBedrock
                                  ? qsTranslate("WitchFinder", "只输出覆盖数量最多的一个 AFK 中心方案")
                                  : (backend.javaExact
                                     ? qsTranslate("WitchFinder", "返回全部精确 Y ≤ −40 的候选")
                                     : qsTranslate("WitchFinder", "返回全部估算 Y ≤ −40 的候选"))
                            StatusPill { text: backend.isBedrock ? qsTranslate("WitchFinder", "最佳单方案") : qsTranslate("WitchFinder", "全部"); tone: "brand" }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "搜索参数在「搜索工作台」中按当前平台 / 版本 / 范围实时设置；此页展示当前值与固定约定，更多编辑能力（范围预设、线程数等）规划中。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.4
                            topPadding: 2
                        }
                    }

                    // ================= 后端与 GPU =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 2
                        title: qsTranslate("WitchFinder", "后端与 GPU")
                        tag: qsTranslate("WitchFinder", "已接入")
                        hint: backend.gpuProbing
                              ? qsTranslate("WitchFinder", "正在检测 GPU…")
                              : (backend.gpuAvailable ? qsTranslate("WitchFinder", "OpenCL GPU 全程搜索（预筛 + 收尾）")
                                                      : (backend.gpuChecked
                                                         ? qsTranslate("WitchFinder", "GPU 检测未通过 · 保持 CPU")
                                                         : qsTranslate("WitchFinder", "尚未检测 GPU · 开启时自动检测")))

                        SettingsRow {
                            title: qsTranslate("WitchFinder", "GPU 加速（OpenCL）")
                            hint: qsTranslate("WitchFinder", "开启时先做完整检测，未通过则开关回退并保持 CPU；完全穷举档只提醒、仅 CPU；Bedrock 仅 CPU")
                            AppSwitch {
                                checked: backend.gpuEnabled && backend.platform === 0
                                enabled: backend.gpuToggleEnabled
                                onToggled: backend.gpuEnabled = nextChecked
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "当前搜索后端")
                            hint: qsTranslate("WitchFinder", "搜索运行时显示实际后端；空闲时显示下次搜索将使用的后端")
                            StatusPill {
                                text: backend.isBedrock
                                      ? qsTranslate("WitchFinder", "Bedrock · 仅 CPU")
                                      : backend.gpuProbing
                                      ? qsTranslate("WitchFinder", "GPU 检测中…")
                                      : backend.running
                                      ? (backend.searchUsesGpu ? qsTranslate("WitchFinder", "GPU 全程搜索")
                                                               : (backend.javaSearchMode === 1 ? qsTranslate("WitchFinder", "完全穷举档 · 仅 CPU")
                                                                                               : qsTranslate("WitchFinder", "CPU 多线程")))
                                      : (backend.gpuActive
                                         ? qsTranslate("WitchFinder", "GPU 待命")
                                         : (backend.gpuEnabled
                                            ? (backend.javaSearchMode === 1
                                               ? qsTranslate("WitchFinder", "完全穷举档 · 仅 CPU")
                                               : (backend.gpuChecked && !backend.gpuAvailable
                                                  ? qsTranslate("WitchFinder", "GPU 检测未通过")
                                                  : qsTranslate("WitchFinder", "GPU 检测中…")))
                                            : qsTranslate("WitchFinder", "CPU 多线程")))
                                tone: "ok"
                                dot: true
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "OpenCL / GPU 加速")
                            hint: backend.gpuAvailable ? (backend.gpuDeviceName || qsTranslate("WitchFinder", "OpenCL GPU 可用"))
                                                       : (backend.gpuProbing ? qsTranslate("WitchFinder", "正在检测 GPU…")
                                                                             : (backend.gpuChecked
                                                                                ? qsTranslate("WitchFinder", "GPU 检测未通过 · 保持 CPU")
                                                                                : qsTranslate("WitchFinder", "尚未检测 GPU · 开启时自动检测")))
                            StatusPill {
                                text: backend.gpuAvailable ? qsTranslate("WitchFinder", "可用")
                                                           : (backend.gpuProbing ? qsTranslate("WitchFinder", "检测中")
                                                                                 : (backend.gpuChecked ? qsTranslate("WitchFinder", "不可用")
                                                                                                       : qsTranslate("WitchFinder", "待检测")))
                                tone: backend.gpuAvailable ? "ok" : "amber"
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "逻辑核心 / 搜索线程")
                            hint: qsTranslate("WitchFinder", "自动为界面保留 2 个逻辑核心；可在「更多选项」调整")
                            Text {
                                text: backend.hardwareThreads + " / " + backend.threadCount
                                color: Theme.ink2
                                font.family: Theme.monoFamily
                                font.pixelSize: 11
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "实时资源：") + backend.resourceText
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            topPadding: 2
                        }
                    }

                    // ================= 日志 =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 3
                        title: qsTranslate("WitchFinder", "日志与反馈")
                        tag: qsTranslate("WitchFinder", "规划中")
                        hint: qsTranslate("WitchFinder", "当前不写入文件")

                        SettingsRow {
                            title: qsTranslate("WitchFinder", "启用日志")
                            hint: qsTranslate("WitchFinder", "把搜索诊断写入本地日志文件（规划中）")
                            AppSwitch { checked: false; enabled: false }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "日志目录")
                            hint: qsTranslate("WitchFinder", "未启用日志；自定义目录规划中")
                            Text { text: "—"; color: Theme.faint; font.family: Theme.monoFamily; font.pixelSize: 11 }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "反馈面板")
                            hint: qsTranslate("WitchFinder", "活动栏 → 反馈（规划中）")
                            StatusPill { text: qsTranslate("WitchFinder", "规划中"); tone: "amber" }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "命令终端")
                            hint: qsTranslate("WitchFinder", "活动栏 → 命令终端（help / status / version / seed / start / cancel / clear / theme / language）")
                            StatusPill { text: qsTranslate("WitchFinder", "可用"); tone: "ok" }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "当前版本不写入日志文件，也不收集遥测。搜索过程可在活动栏 → 进度 / 命令终端查看。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.4
                            topPadding: 2
                        }
                    }

                    // ================= 高级 =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 4
                        title: qsTranslate("WitchFinder", "更新与版本")
                        tag: qsTranslate("WitchFinder", "部分可用")
                        hint: qsTranslate("WitchFinder", "GitHub-only")

                        SettingsRow {
                            title: qsTranslate("WitchFinder", "检查更新源")
                            hint: qsTranslate("WitchFinder", "仅 GitHub Releases；不使用其他更新源")
                            StatusPill { text: "GitHub-only"; tone: "brand" }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "当前版本")
                            hint: qsTranslate("WitchFinder", "WitchFinder v") + Qt.application.version + qsTranslate("WitchFinder", " 预览版")
                            Text {
                                text: "v" + Qt.application.version
                                color: Theme.ink2
                                font.family: Theme.monoFamily
                                font.pixelSize: 11
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "配置存储")
            hint: qsTranslate("WitchFinder", "仅用本机 QSettings 保存主题、语言、平台、版本、搜索范围与 GPU 加速开关")
                            StatusPill { text: qsTranslate("WitchFinder", "本地"); tone: "brand" }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "检查更新可前往侧栏「检查更新」；更新只访问 GitHub Releases。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.4
                            topPadding: 2
                        }
                    }

                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 4
                        title: qsTranslate("WitchFinder", "恢复默认设置")
                        tag: qsTranslate("WitchFinder", "可用")
                        hint: qsTranslate("WitchFinder", "不影响当前搜索结果")

                        Text {
                            Layout.fillWidth: true
            text: qsTranslate("WitchFinder", "恢复浅色主题、默认 GPU 设置（有可用 GPU 时开启）并恢复系统语言；不会清空当前搜索结果或中断正在进行的搜索。")
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            wrapMode: Text.Wrap
                            lineHeight: 1.45
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            AppButton {
                                text: qsTranslate("WitchFinder", "恢复默认设置")
                                iconName: "refresh"
                                onClicked: page.resetDefaults()
                            }
                            Item { Layout.fillWidth: true }
                            Text {
            text: qsTranslate("WitchFinder", "主题 · GPU 加速 · 界面语言")
                                color: Theme.faint
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                            }
                        }
                    }
                }
            }
        }
    }

    ChatToast {
        id: toast
        parent: Overlay.overlay
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 56
        width: 360
    }
}
