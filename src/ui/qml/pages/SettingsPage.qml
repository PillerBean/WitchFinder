import QtQuick
import QtQuick.Window
import QtQuick.Controls
import QtQuick.Layouts
import WitchFinder

// Settings = application-level preferences only.
// Workbench parameters (platform / version / seed / centre / radius / Y / max
// results / search tier / D) are edited on the workbench and are never written
// or reset here.  The page has three categories and four cards; every card has
// at least one real control or explicit navigation.  Roadmap / capability
// status lists and disabled fake switches live in About / Help / GpuOverlay.
Item {
    id: page

    property int category: 0
    readonly property var localeCodes: ["zh_CN", "zh_TW", "en"]
    readonly property var categoryDefs: [
        { icon: "sliders", label: qsTranslate("WitchFinder", "通用") },
        { icon: "target", label: qsTranslate("WitchFinder", "搜索与 GPU") },
        { icon: "settings", label: qsTranslate("WitchFinder", "高级") }
    ]
    readonly property bool resetBlocked: backend.running || backend.cancelling || backend.gpuProbing

    function selectCategory(index) {
        if (page.category === index) return
        page.category = index
        settingsFlick.contentY = 0
    }

    function openOverlay(name) {
        if (Window.window && typeof Window.window.openOverlay === "function")
            Window.window.openOverlay(name)
    }

    function openWorkbench() {
        if (Window.window && typeof Window.window.switchPage === "function")
            Window.window.switchPage(0)
    }

    function resetBlockedReason() {
        if (backend.gpuProbing)
            return qsTranslate("WitchFinder", "GPU 检测进行中，暂时不能恢复默认设置。")
        return qsTranslate("WitchFinder", "搜索进行中，暂时不能恢复默认设置。")
    }

    function shortGpuError() {
        let s = String(backend.gpuProbeError || "").replace(/\s+/g, " ").trim()
        if (s.length > 220) s = s.slice(0, 217) + "…"
        return s
    }

    function gpuStatusText() {
        if (backend.platform === 1) return qsTranslate("WitchFinder", "Bedrock 仅 CPU")
        if (backend.gpuProbing) return qsTranslate("WitchFinder", "检测中…")
        if (backend.gpuAvailable) {
            if (backend.javaSearchMode === 1 && backend.gpuEnabled)
                return qsTranslate("WitchFinder", "完全穷举档 · 仅 CPU")
            return backend.gpuActive ? qsTranslate("WitchFinder", "已开启")
                                     : qsTranslate("WitchFinder", "已关闭")
        }
        return backend.gpuChecked ? qsTranslate("WitchFinder", "检测未通过")
                                  : qsTranslate("WitchFinder", "尚未检测")
    }

    function gpuStatusTone() {
        if (backend.platform === 1) return "neutral"
        if (backend.gpuProbing) return "brand"
        if (backend.gpuAvailable) {
            if (backend.javaSearchMode === 1 && backend.gpuEnabled) return "amber"
            return backend.gpuActive ? "ok" : "neutral"
        }
        return backend.gpuChecked ? "amber" : "neutral"
    }

    function gpuStatusHint() {
        if (backend.platform === 1)
            return qsTranslate("WitchFinder", "Bedrock 覆盖搜索仅使用 CPU；切回 Java 工作台后可开启 GPU。")
        if (backend.running || backend.cancelling)
            return qsTranslate("WitchFinder", "搜索进行中，结束后可修改 GPU 设置。")
        if (backend.gpuProbing)
            return qsTranslate("WitchFinder", "正在执行完整检测（设备 + OpenCL 内核），请稍候。")
        if (backend.gpuAvailable) {
            if (backend.javaSearchMode === 1 && backend.gpuEnabled)
                return qsTranslate("WitchFinder", "完全穷举档只使用 CPU；GPU 偏好保留，不会因此报错或阻止开始。")
            return backend.gpuActive
                    ? qsTranslate("WitchFinder", "已开启；仅 Java 原生精准档使用 GPU，实际是否使用由搜索条件决定。")
                    : qsTranslate("WitchFinder", "OpenCL GPU 可用 · 当前使用 CPU。")
        }
        if (backend.gpuChecked)
            return qsTranslate("WitchFinder", "GPU 检测未通过，已回退为 CPU；可重试。")
        return qsTranslate("WitchFinder", "尚未检测；开启时会先做完整检测，当前使用 CPU。")
    }

    function gpuSwitchHint() {
        if (backend.platform === 1)
            return qsTranslate("WitchFinder", "Bedrock 仅使用 CPU；切回 Java 工作台后再设置 GPU。")
        if (backend.running || backend.cancelling)
            return qsTranslate("WitchFinder", "搜索进行中，结束后可修改 GPU 加速。")
        if (backend.gpuProbing)
            return qsTranslate("WitchFinder", "正在检测 GPU，请稍候…")
        return qsTranslate("WitchFinder", "仅 Java 原生精准档使用；开启时先做完整检测，未通过则回退并保持 CPU。")
    }

    function threadHint() {
        if (backend.running || backend.cancelling)
            return qsTranslate("WitchFinder", "搜索进行中，结束后可调整线程设置。")
        if (backend.threadSetting === 0)
            return qsTranslate("WitchFinder", "自动 · %1 / %2 线程；为界面保留 2 个逻辑核心。")
                    .arg(backend.threadCount).arg(backend.hardwareThreads)
        return qsTranslate("WitchFinder", "手动 · %1 / %2 线程；只影响 CPU 搜索。")
                .arg(backend.threadCount).arg(backend.hardwareThreads)
    }

    function resetDefaults() {
        if (page.resetBlocked) return
        if (backend.resetPreferences()) {
            toast.show(qsTranslate("WitchFinder", "已恢复默认设置"),
                       qsTranslate("WitchFinder", "浅色主题、系统语言与自动搜索线程已恢复；当前搜索参数与结果保持不变。"),
                       "success")
        } else {
            toast.show(qsTranslate("WitchFinder", "部分设置未恢复"),
                       qsTranslate("WitchFinder", "界面语言加载失败，已保留当前语言；其他默认项已恢复。"),
                       "error")
        }
    }

    Component.onCompleted: {
        if (typeof initialSettingsCategory !== "undefined") {
            const c = Number(initialSettingsCategory)
            if (!isNaN(c) && c >= 0 && c < page.categoryDefs.length)
                page.category = Math.floor(c)
        }
    }

    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 12
        anchors.bottomMargin: 8
        spacing: 8

        ColumnLayout {
            Layout.fillWidth: true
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
                text: qsTranslate("WitchFinder", "调整外观、语言、GPU 与搜索性能；更改即时保存并生效。")
                color: Theme.muted
                font.family: Theme.fontFamily
                font.pixelSize: 11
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
                                                           : (catMouse.containsMouse ? Theme.surface2
                                                                                     : Theme.alpha(Theme.surface2, 0))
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

                    // ================= 0. 通用 =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 0
                        title: qsTranslate("WitchFinder", "外观与语言")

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
                                // Language names stay in their own language so the
                                // segmented control stays compact in every locale.
                                options: ["简体中文", "繁體中文", "English"]
                                currentIndex: Math.max(0, page.localeCodes.indexOf(backend.locale))
                                onActivated: function(index) {
                                    if (!backend.setLocale(page.localeCodes[index])) {
                                        toast.show(qsTranslate("WitchFinder", "界面语言加载失败"),
                                                   qsTranslate("WitchFinder", "已保留当前语言，请检查 i18n 文件。"),
                                                   "error")
                                    }
                                }
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "主题与语言立即生效并保存在本机，不会影响当前搜索或结果。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.45
                            topPadding: 2
                        }
                    }

                    // ================= 1. 搜索与 GPU =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 1
                        title: qsTranslate("WitchFinder", "GPU 加速")

                        SettingsRow {
                            title: qsTranslate("WitchFinder", "GPU 加速（OpenCL）")
                            hint: page.gpuSwitchHint()
                            AppSwitch {
                                checked: backend.gpuEnabled && backend.platform === 0
                                enabled: backend.gpuToggleEnabled
                                onToggled: backend.gpuEnabled = nextChecked
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "GPU 状态")
                            hint: page.gpuStatusHint()
                            StatusPill {
                                text: page.gpuStatusText()
                                tone: page.gpuStatusTone()
                                dot: true
                            }
                        }

                        // Failure state: switch reverted to off; show a concise
                        // native error summary and the single retry path (same
                        // backend.gpuEnabled=true detection) plus details link.
                        Rectangle {
                            Layout.fillWidth: true
                            visible: backend.platform === 0 && backend.gpuChecked && !backend.gpuAvailable
                                     && !backend.gpuProbing && backend.gpuProbeError.length > 0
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
                                    AppIcon { name: "warning"; iconSize: 14; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTranslate("WitchFinder", "GPU 检测未通过，已回退为 CPU。")
                                        color: Theme.danger
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.Wrap
                                    }
                                    AppButton {
                                        text: qsTranslate("WitchFinder", "重试 GPU 检测")
                                        small: true
                                        enabled: backend.gpuToggleEnabled
                                        onClicked: backend.gpuEnabled = true
                                    }
                                    AppButton {
                                        text: qsTranslate("WitchFinder", "查看 GPU 详情")
                                        small: true
                                        ghost: true
                                        onClicked: page.openOverlay("gpu")
                                    }
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: page.shortGpuError()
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

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            AppIcon { name: "info"; iconSize: 13; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
                            Text {
                                Layout.fillWidth: true
                                text: qsTranslate("WitchFinder", "仅 Java 原生精准档使用 GPU 全程搜索；完全穷举档只提醒、仅 CPU；Bedrock 仅 CPU。设备、架构、资源与完整错误见 GPU 详情。")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                wrapMode: Text.Wrap
                                lineHeight: 1.4
                            }
                            AppButton {
                                text: qsTranslate("WitchFinder", "查看 GPU 详情")
                                small: true
                                ghost: true
                                onClicked: page.openOverlay("gpu")
                            }
                        }
                    }

                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 1
                        title: qsTranslate("WitchFinder", "搜索线程与工作台")

                        SettingsRow {
                            title: qsTranslate("WitchFinder", "搜索线程")
                            hint: page.threadHint()
                            AppButton {
                                text: qsTranslate("WitchFinder", "在更多选项中调整…")
                                small: true
                                enabled: !backend.running && !backend.cancelling
                                onClicked: page.openOverlay("more")
                            }
                        }
                        SettingsRow {
                            title: qsTranslate("WitchFinder", "搜索参数")
                            hint: qsTranslate("WitchFinder", "平台、版本、种子、范围、Y 区间、结果上限与搜索档只在搜索工作台修改。")
                            AppButton {
                                text: qsTranslate("WitchFinder", "打开搜索工作台")
                                small: true
                                iconName: "search"
                                onClicked: page.openWorkbench()
                            }
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "搜索参数只在搜索工作台修改；修改会按原有规则清空旧结果并重置阶段。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.45
                            topPadding: 2
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "自动模式为界面保留 2 个逻辑核心；线程控件只在「更多选项」，下一次 CPU 搜索生效，运行中不可改。设置页只显示摘要。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.45
                            topPadding: 2
                        }
                    }

                    // ================= 2. 高级 =================
                    AppCard {
                        Layout.fillWidth: true
                        visible: page.category === 2
                        title: qsTranslate("WitchFinder", "恢复默认设置")

                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "恢复浅色主题、系统语言与自动搜索线程；在 Java 工作台会重新检测 GPU 并在可用时开启。不会修改当前搜索参数，也不会清空当前结果。")
                            color: Theme.ink2
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            wrapMode: Text.Wrap
                            lineHeight: 1.5
                        }
                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8
                            AppButton {
                                text: qsTranslate("WitchFinder", "恢复默认设置")
                                iconName: "refresh"
                                enabled: !page.resetBlocked
                                onClicked: page.resetDefaults()
                            }
                            Item { Layout.fillWidth: true }
                            Text {
                                visible: !page.resetBlocked
                                text: qsTranslate("WitchFinder", "主题 · 语言 · 搜索线程 · GPU 偏好")
                                color: Theme.faint
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                            }
                        }
                        Text {
                            visible: page.resetBlocked
                            Layout.fillWidth: true
                            text: page.resetBlockedReason()
                            color: Theme.amber
                            font.family: Theme.fontFamily
                            font.pixelSize: 10
                            wrapMode: Text.Wrap
                            lineHeight: 1.4
                        }
                        Text {
                            Layout.fillWidth: true
                            text: qsTranslate("WitchFinder", "恢复默认只影响应用级偏好：主题、语言、搜索线程与 GPU 偏好。工作台参数、当前结果、活动日志与终端保持不变；搜索或 GPU 检测进行中不可用。")
                            color: Theme.muted
                            font.family: Theme.fontFamily
                            font.pixelSize: 9
                            wrapMode: Text.Wrap
                            lineHeight: 1.45
                            topPadding: 2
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
