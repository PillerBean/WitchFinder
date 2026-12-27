import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WitchFinder

Item {
    id: page

    readonly property int leftWidth: Math.max(300, Math.min(360, width * 0.35))

    // ---------------------------------------------------------------- platform / version
    readonly property bool isBedrock: backend.isBedrock === true
    readonly property var versionChoices: {
        const _l = backend.locale
        const opts = backend.versionOptions || []
        const out = []
        for (let i = 0; i < opts.length; ++i) {
            const o = opts[i]
            let label = String(o.label !== undefined ? o.label : "")
            if (o.approximate === true) label += " · " + qsTranslate("WitchFinder", "近似")
            out.push({ id: o.id, label: label })
        }
        return out
    }
    readonly property int versionIndex: {
        const arr = page.versionChoices
        const id = backend.versionId
        for (let i = 0; i < arr.length; ++i) if (arr[i].id === id) return i
        return 0
    }
    readonly property var currentVersionOption: {
        const _l = backend.locale
        const opts = backend.versionOptions || []
        for (let i = 0; i < opts.length; ++i) if (opts[i].id === backend.versionId) return opts[i]
        return ({ approximate: false, legacySpawn: false, exact: false, label: backend.versionLabel })
    }
    readonly property bool versionApproximate: page.currentVersionOption.approximate === true
    readonly property bool versionLegacySpawn: page.currentVersionOption.legacySpawn === true
    // Java native exact tier (all 7 groups) for supported
    // version groups; 26.4 / 1.21.4 / 1.21–1.21.3 stay on the cubiomes estimate.
    readonly property bool javaExact: !page.isBedrock && page.currentVersionOption.exact === true

    // ---------------------------------------------------------------- world type (Java only)
    // 0 = default, 1 = large biomes, 2 = single biome (swamp). Bedrock keeps
    // the default world (the selector is hidden). Non-default types only drive
    // the biome map preview; backend.startBlockReason() blocks start with
    // "worldTypeUnsupported" so no search silently runs on the default world.
    readonly property var worldTypeChoices: [
        { label: qsTranslate("WitchFinder", "默认"), value: 0 },
        { label: qsTranslate("WitchFinder", "群系巨大化"), value: 1 },
        { label: qsTranslate("WitchFinder", "单群系 · 沼泽"), value: 2 }
    ]
    readonly property bool worldTypeUnsupported: !page.isBedrock && backend.worldType !== 0
    readonly property bool worldTypeLocked: backend.running || backend.cancelling || backend.gpuProbing

    // ---------------------------------------------------------------- rows (Java hits / Bedrock covered huts)
    readonly property var activeHits: {
        const _phase = backend.phase
        return !page.isBedrock ? backend.hits : []
    }
    readonly property int hitCount: page.activeHits ? page.activeHits.length : 0
    readonly property var coverage: {
        const _phase = backend.phase
        return backend.coverage ? backend.coverage : ({})
    }
    readonly property var covHuts: (page.isBedrock && page.coverage && page.coverage.huts) ? page.coverage.huts : []
    // Java quick radius presets (SlimeFinder-style pills directly under the
    // radius field; Bedrock keeps its own limits and hides the row).
    readonly property var rangePresets: [
        { label: qsTranslate("WitchFinder", "局部"), value: "10000" },
        { label: qsTranslate("WitchFinder", "附近"), value: "100000" },
        { label: qsTranslate("WitchFinder", "较大"), value: "2000000" },
        { label: qsTranslate("WitchFinder", "全图"), value: "30000000" }
    ]
    readonly property bool covValid: page.isBedrock && page.coverage !== undefined && page.coverage !== null
                                     && page.coverage.valid === true && page.covHuts.length > 0
    readonly property int coveredCount: page.covValid ? page.covHuts.length : 0
    readonly property int totalHuts: (page.coverage && page.coverage.totalHuts !== undefined) ? page.coverage.totalHuts : 0
    readonly property int rowCount: {
        const _phase = backend.phase
        if (page.isBedrock) {
            const c = page.coverage
            return (c && c.valid === true && c.huts) ? c.huts.length : 0
        }
        return page.hitCount
    }
    // A valid effective scope for the map / summary. An over-limit radius is
    // reported separately and must not make the map jump to the world border.
    readonly property bool rangeValid: backend.searchWidth > 0 && backend.searchHeight > 0 && !page.radiusInvalid()

    readonly property bool compactCols: resultsCard.width < 480
    readonly property real colRank: compactCols ? 28 : 34
    readonly property real colDist: compactCols ? 68 : 82
    readonly property real colTp: compactCols ? 54 : 70

    property int selectedIndex: -1
    property int lastRowCount: 0
    property var lastValidScope: ({ minX: -262144, maxX: 262144, minZ: -262144, maxZ: 262144,
                                    centerX: 0, centerZ: 0,
                                    regionMinX: -512, regionMaxX: 512, regionMinZ: -512, regionMaxZ: 512 })

    // ---------------------------------------------------------------- action bar states
    // SlimeFinder's search-button proposal only shows a filled bar for real
    // progress.  WitchFinder DOES have a real processed/total fraction on both
    // CPU and GPU (including the GPU finalize stages), so we keep the
    // determinate fill + real two-decimal percentage at all times; we do NOT
    // copy the indeterminate "busy + elapsed only" state.
    //
    // "Empty result" is the red severe state: only a completed search with
    // zero rows enters it.  Cancel (phase cancelled), failure, errors and a
    // fresh start never do.  QmlBridge::resetSession() sets phase back to idle
    // on every parameter edit, so the red state clears automatically.
    readonly property bool emptyResult: backend.phase === "completed"
                                        && !backend.running
                                        && page.rowCount === 0
                                        && backend.errorKind.length === 0

    property real emptyGlowOpacity: 0
    property real emptyGlowScale: 0.2
    property real emptyContentOpacity: 0
    property real emptyContentOffset: 0
    property real emptyIconScale: 1
    property real emptyIconRotation: 0

    onEmptyResultChanged: {
        if (emptyResult) {
            emptyEnterAnim.restart()
            emptyContentAnim.restart()
        } else {
            emptyEnterAnim.stop()
            emptyContentAnim.stop()
            page.emptyGlowOpacity = 0
            page.emptyGlowScale = 0.2
            page.emptyContentOpacity = 0
            page.emptyContentOffset = 0
            page.emptyIconScale = 1
            page.emptyIconRotation = 0
        }
    }

    // Loading -> 0 result: red fill fades in, one radial glow expands/fades,
    // the warning icon pops and the label slides up.  Cancel path can not
    // trigger this (phase is cancelled, not completed).
    SequentialAnimation {
        id: emptyEnterAnim
        ParallelAnimation {
            NumberAnimation { target: page; property: "emptyGlowOpacity"; from: 0; to: 0.55; duration: 220; easing.type: Easing.OutQuad }
            NumberAnimation { target: page; property: "emptyGlowScale"; from: 0.2; to: 0.82; duration: 780; easing.type: Easing.OutCubic }
        }
        ParallelAnimation {
            NumberAnimation { target: page; property: "emptyGlowOpacity"; from: 0.55; to: 0; duration: 540; easing.type: Easing.InOutQuad }
            NumberAnimation { target: page; property: "emptyGlowScale"; from: 0.82; to: 1.3; duration: 540; easing.type: Easing.OutCubic }
        }
    }
    SequentialAnimation {
        id: emptyContentAnim
        PauseAnimation { duration: 100 }
        ParallelAnimation {
            NumberAnimation { target: page; property: "emptyContentOpacity"; from: 0; to: 1; duration: 420; easing.type: Easing.OutCubic }
            NumberAnimation { target: page; property: "emptyContentOffset"; from: 5; to: 0; duration: 420; easing.type: Easing.OutCubic }
            NumberAnimation { target: page; property: "emptyIconScale"; from: 0.65; to: 1; duration: 500; easing.type: Easing.OutBack; easing.overshoot: 1.35 }
            NumberAnimation { target: page; property: "emptyIconRotation"; from: -7; to: 0; duration: 500; easing.type: Easing.OutCubic }
        }
    }

    // ---------------------------------------------------------------- helpers
    function fmtInt(v) {
        return String(Math.round(Number(v))).replace(/\B(?=(\d{3})+(?!\d))/g, ",")
    }

    function fmtElapsed(seconds) {
        const total = Math.max(0, Math.floor(Number(seconds) || 0))
        const m = Math.floor(total / 60)
        const s = total % 60
        return (m < 10 ? "0" : "") + m + ":" + (s < 10 ? "0" : "") + s
    }

    function rgbCss(v) {
        const n = Number(v) & 0xFFFFFF
        return "#" + ("000000" + n.toString(16)).slice(-6)
    }

    // APP-09: localised biome legend display names.  The canonical
    // cubiomes-style English name stays the stable id used for tile
    // aggregation / sorting (modelData.name); only the visible label is
    // translated. Unknown names fall back to the canonical string, and the
    // backend.locale read keeps the bindings fresh after retranslate.
    function biomeLabel(name) {
        const _localeTag = backend.locale
        switch (String(name || "")) {
        case "badlands": return qsTranslate("WitchFinder", "恶地")
        case "badlands_plateau": return qsTranslate("WitchFinder", "恶地高原")
        case "bamboo_jungle": return qsTranslate("WitchFinder", "竹林")
        case "bamboo_jungle_hills": return qsTranslate("WitchFinder", "竹林丘陵")
        case "basalt_deltas": return qsTranslate("WitchFinder", "玄武岩三角洲")
        case "beach": return qsTranslate("WitchFinder", "沙滩")
        case "birch_forest": return qsTranslate("WitchFinder", "桦木森林")
        case "birch_forest_hills": return qsTranslate("WitchFinder", "桦木森林丘陵")
        case "cherry_grove": return qsTranslate("WitchFinder", "樱花树林")
        case "cold_ocean": return qsTranslate("WitchFinder", "冷水海洋")
        case "crimson_forest": return qsTranslate("WitchFinder", "绯红森林")
        case "dappled_forest": return qsTranslate("WitchFinder", "斑驳森林")
        case "dark_forest": return qsTranslate("WitchFinder", "黑森林")
        case "dark_forest_hills": return qsTranslate("WitchFinder", "黑森林丘陵")
        case "deep_cold_ocean": return qsTranslate("WitchFinder", "冷水深海")
        case "deep_dark": return qsTranslate("WitchFinder", "深暗之域")
        case "deep_frozen_ocean": return qsTranslate("WitchFinder", "封冻深海")
        case "deep_lukewarm_ocean": return qsTranslate("WitchFinder", "温水深海")
        case "deep_ocean": return qsTranslate("WitchFinder", "深海")
        case "deep_warm_ocean": return qsTranslate("WitchFinder", "暖水深海")
        case "desert": return qsTranslate("WitchFinder", "沙漠")
        case "desert_hills": return qsTranslate("WitchFinder", "沙漠丘陵")
        case "desert_lakes": return qsTranslate("WitchFinder", "沙漠湖泊")
        case "dripstone_caves": return qsTranslate("WitchFinder", "溶洞")
        case "end_barrens": return qsTranslate("WitchFinder", "末地荒地")
        case "end_highlands": return qsTranslate("WitchFinder", "末地高地")
        case "end_midlands": return qsTranslate("WitchFinder", "末地内陆")
        case "eroded_badlands": return qsTranslate("WitchFinder", "风蚀恶地")
        case "flower_forest": return qsTranslate("WitchFinder", "繁花森林")
        case "forest": return qsTranslate("WitchFinder", "森林")
        case "frozen_ocean": return qsTranslate("WitchFinder", "冻洋")
        case "frozen_peaks": return qsTranslate("WitchFinder", "冰封山峰")
        case "frozen_river": return qsTranslate("WitchFinder", "冻河")
        case "giant_spruce_taiga": return qsTranslate("WitchFinder", "巨型云杉针叶林")
        case "giant_spruce_taiga_hills": return qsTranslate("WitchFinder", "巨型云杉针叶林丘陵")
        case "giant_tree_taiga": return qsTranslate("WitchFinder", "巨型针叶林")
        case "giant_tree_taiga_hills": return qsTranslate("WitchFinder", "巨型针叶林丘陵")
        case "gravelly_mountains": return qsTranslate("WitchFinder", "沙砾山地")
        case "grove": return qsTranslate("WitchFinder", "雪林")
        case "ice_caves": return qsTranslate("WitchFinder", "冰洞")
        case "ice_spikes": return qsTranslate("WitchFinder", "冰刺之地")
        case "jagged_peaks": return qsTranslate("WitchFinder", "尖峭山峰")
        case "jungle": return qsTranslate("WitchFinder", "丛林")
        case "jungle_edge": return qsTranslate("WitchFinder", "丛林边缘")
        case "jungle_hills": return qsTranslate("WitchFinder", "丛林丘陵")
        case "lukewarm_ocean": return qsTranslate("WitchFinder", "温水海洋")
        case "lush_caves": return qsTranslate("WitchFinder", "繁茂洞穴")
        case "mangrove_swamp": return qsTranslate("WitchFinder", "红树林沼泽")
        case "meadow": return qsTranslate("WitchFinder", "草甸")
        case "modified_badlands_plateau": return qsTranslate("WitchFinder", "恶地高原变种")
        case "modified_gravelly_mountains": return qsTranslate("WitchFinder", "沙砾山地变种")
        case "modified_jungle": return qsTranslate("WitchFinder", "丛林变种")
        case "modified_jungle_edge": return qsTranslate("WitchFinder", "丛林边缘变种")
        case "modified_wooded_badlands_plateau": return qsTranslate("WitchFinder", "繁茂的恶地高原变种")
        case "mountain_edge": return qsTranslate("WitchFinder", "山地边缘")
        case "mountains": return qsTranslate("WitchFinder", "山地")
        case "mushroom_field_shore": return qsTranslate("WitchFinder", "蘑菇岛岸")
        case "mushroom_fields": return qsTranslate("WitchFinder", "蘑菇岛")
        case "nether_wastes": return qsTranslate("WitchFinder", "下界荒地")
        case "ocean": return qsTranslate("WitchFinder", "海洋")
        case "old_growth_birch_forest": return qsTranslate("WitchFinder", "原始桦木森林")
        case "old_growth_spruce_taiga": return qsTranslate("WitchFinder", "原始云杉针叶林")
        case "pale_garden": return qsTranslate("WitchFinder", "苍白之园")
        case "plains": return qsTranslate("WitchFinder", "平原")
        case "rainforest": return qsTranslate("WitchFinder", "雨林")
        case "river": return qsTranslate("WitchFinder", "河流")
        case "savanna": return qsTranslate("WitchFinder", "热带草原")
        case "savanna_plateau": return qsTranslate("WitchFinder", "热带高原")
        case "seasonal_forest": return qsTranslate("WitchFinder", "季节性森林")
        case "shattered_savanna": return qsTranslate("WitchFinder", "破碎的热带草原")
        case "shattered_savanna_plateau": return qsTranslate("WitchFinder", "破碎的热带高原")
        case "shrubland": return qsTranslate("WitchFinder", "灌木林")
        case "small_end_islands": return qsTranslate("WitchFinder", "末地小型岛屿")
        case "snowy_beach": return qsTranslate("WitchFinder", "积雪的沙滩")
        case "snowy_mountains": return qsTranslate("WitchFinder", "雪山")
        case "snowy_plains_legacy": return qsTranslate("WitchFinder", "积雪平原（旧版）")
        case "snowy_slopes": return qsTranslate("WitchFinder", "积雪山坡")
        case "snowy_taiga": return qsTranslate("WitchFinder", "积雪的针叶林")
        case "snowy_taiga_hills": return qsTranslate("WitchFinder", "积雪的针叶林丘陵")
        case "snowy_taiga_mountains": return qsTranslate("WitchFinder", "积雪的针叶林山地")
        case "snowy_tundra": return qsTranslate("WitchFinder", "雪原")
        case "soul_sand_valley": return qsTranslate("WitchFinder", "灵魂沙峡谷")
        case "stone_shore": return qsTranslate("WitchFinder", "石岸")
        case "stony_peaks": return qsTranslate("WitchFinder", "裸岩山峰")
        case "sulfur_caves": return qsTranslate("WitchFinder", "硫磺洞穴")
        case "sunflower_plains": return qsTranslate("WitchFinder", "向日葵平原")
        case "swamp": return qsTranslate("WitchFinder", "沼泽")
        case "swamp_hills": return qsTranslate("WitchFinder", "沼泽丘陵")
        case "taiga": return qsTranslate("WitchFinder", "针叶林")
        case "taiga_hills": return qsTranslate("WitchFinder", "针叶林丘陵")
        case "taiga_mountains": return qsTranslate("WitchFinder", "针叶林山地")
        case "tall_birch_forest": return qsTranslate("WitchFinder", "高大桦木森林")
        case "tall_birch_hills": return qsTranslate("WitchFinder", "高大桦木丘陵")
        case "the_end": return qsTranslate("WitchFinder", "末地")
        case "the_void": return qsTranslate("WitchFinder", "虚空")
        case "warm_ocean": return qsTranslate("WitchFinder", "暖水海洋")
        case "warped_forest": return qsTranslate("WitchFinder", "诡异森林")
        case "windswept_gravelly_hills": return qsTranslate("WitchFinder", "风袭沙砾丘陵")
        case "windswept_savanna": return qsTranslate("WitchFinder", "风袭热带草原")
        case "wooded_badlands_plateau": return qsTranslate("WitchFinder", "繁茂的恶地高原")
        case "wooded_hills": return qsTranslate("WitchFinder", "森林丘陵")
        case "wooded_mountains": return qsTranslate("WitchFinder", "繁茂的山地")
        case "unknown": return qsTranslate("WitchFinder", "未知群系")
        default: return String(name || "")
        }
    }

    function rowForIndex(index) {
        if (index < 0 || index >= page.rowCount) return null
        return page.isBedrock ? page.covHuts[index] : page.activeHits[index]
    }

    function selectedRow() {
        return page.rowForIndex(page.selectedIndex)
    }

    // Java hits carry a /tp command; Bedrock has no Y estimate, so relative ~ is used.
    function tpOfRow(row) {
        if (!row) return ""
        if (page.isBedrock) return "/tp " + row.x + " ~ " + row.z
        if (row.tp && row.tp.length > 0) return row.tp
        return "/tp " + row.x + " " + row.approxY + " " + row.z
    }

    function tpAfk() {
        const c = page.coverage
        if (!page.covValid || !c) return ""
        return "/tp " + c.centerX + " ~ " + c.centerZ
    }

    function copyRow(row) {
        if (!row) return
        const tp = page.tpOfRow(row)
        backend.copyText(tp)
        toast.show(qsTranslate("WitchFinder", "已复制 /tp"), tp, "success")
    }

    function copyAfkCenter() {
        const tp = page.tpAfk()
        if (tp.length === 0) return
        backend.copyText(tp)
        toast.show(qsTranslate("WitchFinder", "已复制 AFK 中心 /tp"), tp, "success")
    }

    function activateRow(index) {
        if (index < 0 || index >= page.rowCount) return
        page.selectedIndex = index
        // Clicking a result jumps the map to it (the old map "focus" button
        // was removed in favour of this automatic jump).
        mapPanel.focusSelection()
    }

    function selectFromMap(index) {
        if (index < 0 || index >= page.rowCount) return
        page.selectedIndex = index
        if (page.isBedrock) bedrockList.positionViewAtIndex(index, ListView.Contain)
        else resultList.positionViewAtIndex(index, ListView.Contain)
    }

    function syncSelection() {
        const count = page.rowCount
        if (count === 0) {
            if (page.selectedIndex !== -1) page.selectedIndex = -1
        } else if (page.selectedIndex < 0 || page.selectedIndex >= count) {
            page.selectedIndex = 0
        }
    }

    function handleSessionChange() {
        const count = page.rowCount
        const gained = count > 0 && page.lastRowCount === 0
        page.lastRowCount = count
        page.syncSelection()
        const ph = backend.phase
        if (ph === "running") {
            mapPanel.resetView()
        }
        if (count === 0 && !backend.running) mapPanel.resetView()
        else if (gained) {
            Qt.callLater(function() {
                if (page.isBedrock) mapPanel.focusCoverage()
                else mapPanel.focusHits()
            })
        }
    }

    function openOverlay(name) {
        if (name === "more") moreOptionsOverlay.opened = true
        else if (name === "lowY") lowYOverlay.opened = true
    }

    function resetRange() {
        if (backend.running) return
        backend.centerX = "0"
        backend.centerZ = "0"
        backend.radius = "262144"
    }

    function captureScope() {
        if (!(backend.searchWidth > 0 && backend.searchHeight > 0)) return
        if (backend.startBlockReason === "radiusTooLarge" || backend.startBlockReason === "emptyScope") return
        page.lastValidScope = ({
            minX: backend.searchMinX, maxX: backend.searchMaxX,
            minZ: backend.searchMinZ, maxZ: backend.searchMaxZ,
            centerX: backend.searchCenterX, centerZ: backend.searchCenterZ,
            regionMinX: backend.regionMinX, regionMaxX: backend.regionMaxX,
            regionMinZ: backend.regionMinZ, regionMaxZ: backend.regionMaxZ
        })
    }

    // ---- world type labels / banner ----
    function worldTypeLabel(v) {
        const _l = backend.locale
        if (v === 1) return qsTranslate("WitchFinder", "群系巨大化")
        if (v === 2) return qsTranslate("WitchFinder", "单群系 · 沼泽")
        return qsTranslate("WitchFinder", "默认")
    }

    function worldTypeBannerText() {
        const _l = backend.locale
        if (backend.worldType === 0) return ""
        return qsTranslate("WitchFinder", "世界类型：%1 · 当前仅用于群系地图预览；搜索请切回「默认」。")
                .arg(page.worldTypeLabel(backend.worldType))
    }

    // ---- validation / error text ----
    function isRangeError(r) {
        return r === "invalidCenter" || r === "centerOutOfRange" || r === "invalidRadius"
                || r === "radiusTooLarge" || r === "emptyScope"
                || r === "invalidLowYMin" || r === "invalidLowYMax" || r === "lowYRange"
                || r === "invalidMaxResults" || r === "invalidSearchMode"
                || r === "gpuUnavailable" || r === "gpuUnsupportedY"
    }

    function rangeIssueText() {
        const _l = backend.locale
        const r = backend.startBlockReason
        if (r === "invalidCenter") return qsTranslate("WitchFinder", "中心坐标无效：请输入整数方块坐标（X / Z）。")
        if (r === "centerOutOfRange") return qsTranslate("WitchFinder", "中心超出范围上限：X、Z 必须在 ±30,000,000 以内。")
        if (r === "invalidRadius") return qsTranslate("WitchFinder", "半径无效：请输入非负整数（单位：格）。")
        if (r === "radiusTooLarge") return qsTranslate("WitchFinder", "半径超出当前平台上限：") + page.fmtInt(backend.radiusMax) + qsTranslate("WitchFinder", " 格。")
        if (r === "emptyScope") return qsTranslate("WitchFinder", "有效搜索范围为空：请检查中心与半径。")
        if (r === "invalidLowYMin") return qsTranslate("WitchFinder", "Y 下限无效：请输入 −64 到 320 之间的整数。")
        if (r === "invalidLowYMax") return qsTranslate("WitchFinder", "Y 上限无效：请输入 −64 到 320 之间的整数。")
        if (r === "lowYRange") return qsTranslate("WitchFinder", "Y 下限不能大于 Y 上限。")
        if (r === "invalidMaxResults") return qsTranslate("WitchFinder", "最大结果数无效：请输入 0（不限）到 1,000,000 之间的整数。")
        if (r === "invalidSearchMode") return qsTranslate("WitchFinder", "搜索档位无效，请重新选择。")
        if (r === "gpuUnavailable") return qsTranslate("WitchFinder", "GPU 检测未通过：请重新开启 GPU 重试检测，或保持关闭 GPU 使用 CPU。")
        if (r === "gpuUnsupportedY") return qsTranslate("WitchFinder", "GPU 搜索在 Y 上限 > 0 时仅支持小范围：请缩小范围、调整 Y 上限，或关闭 GPU 加速。")
        return ""
    }

    // Normal GPU probing is a wait state, not an error: the range card stays
    // clean and the start button says what is actually happening instead of
    // claiming required information is missing (APP-13).
    function startButtonText() {
        const _localeTag = backend.locale
        if (backend.canStart) return qsTranslate("WitchFinder", "开始搜索")
        if (backend.startBlockReason === "gpuProbing")
            return qsTranslate("WitchFinder", "正在检测 GPU，请稍候。")
        if (backend.startBlockReason === "worldTypeUnsupported")
            return qsTranslate("WitchFinder", "仅群系地图预览 · 请切回「默认」搜索")
        return qsTranslate("WitchFinder", "缺少必要信息")
    }

    function centerInvalid() {
        const r = backend.startBlockReason
        return r === "invalidCenter" || r === "centerOutOfRange"
    }

    function radiusInvalid() {
        const r = backend.startBlockReason
        return r === "invalidRadius" || r === "radiusTooLarge" || r === "emptyScope"
    }

    function yMinInvalid() {
        const r = backend.startBlockReason
        return r === "invalidLowYMin" || r === "lowYRange"
    }

    function yMaxInvalid() {
        const r = backend.startBlockReason
        return r === "invalidLowYMax" || r === "lowYRange"
    }

    function maxResultsInvalid() {
        const r = backend.startBlockReason
        return r === "invalidMaxResults" || r === "invalidSearchMode"
    }

    function errorText() {
        const _localeTag = backend.locale
        if (backend.errorKind === "invalidSeed")
            return qsTranslate("WitchFinder", "种子无效：请输入 −2^63 到 2^63−1 之间的整数。")
        if (backend.errorKind === "internal")
            return qsTranslate("WitchFinder", "搜索失败：内部错误，请重试或查看活动栏。")
        if (backend.errorKind === "gpuFailed")
            return qsTranslate("WitchFinder", "GPU 搜索失败：未回退到 CPU。请查看活动栏或 GPU 状态后重试。")
        if (backend.errorKind === "gpuUnavailable")
            return qsTranslate("WitchFinder", "GPU 检测未通过：请重新开启 GPU 重试检测，或关闭 GPU 使用 CPU。")
        if (backend.errorKind === "translation")
            return qsTranslate("WitchFinder", "界面语言加载失败：已保留当前语言。")
        return qsTranslate("WitchFinder", "出现错误，请重试。")
    }

    function actionHint() {
        const _localeTag = backend.locale
        const r = backend.startBlockReason
        if (r === "running") {
            if (backend.phase === "coverage") return qsTranslate("WitchFinder", "正在计算最佳覆盖方案…")
            return backend.cancelling ? qsTranslate("WitchFinder", "正在停止搜索，请稍候…")
                                      : qsTranslate("WitchFinder", "搜索进行中 · 已用 %1 · 可点击「取消」提前结束并保留已有结果").arg(page.fmtElapsed(backend.elapsedSeconds))
        }
        if (r === "emptySeed") return qsTranslate("WitchFinder", "请填写世界种子")
        if (r === "invalidSeed") return qsTranslate("WitchFinder", "种子无效") + " · " + qsTranslate("WitchFinder", "请输入 −2^63 到 2^63−1 之间的整数")
        if (r === "invalidCenter") return qsTranslate("WitchFinder", "中心无效") + " · " + qsTranslate("WitchFinder", "请输入整数方块坐标")
        if (r === "centerOutOfRange") return qsTranslate("WitchFinder", "中心超出范围上限") + " · " + qsTranslate("WitchFinder", "X、Z 必须在 ±30,000,000 以内")
        if (r === "invalidRadius") return qsTranslate("WitchFinder", "半径无效") + " · " + qsTranslate("WitchFinder", "请输入非负整数（格）")
        if (r === "radiusTooLarge") return qsTranslate("WitchFinder", "半径超出上限") + " · " + qsTranslate("WitchFinder", "当前上限 ") + page.fmtInt(backend.radiusMax) + qsTranslate("WitchFinder", " 格")
        if (r === "emptyScope") return qsTranslate("WitchFinder", "有效范围为空") + " · " + qsTranslate("WitchFinder", "请检查中心与半径")
        if (r === "invalidLowYMin") return qsTranslate("WitchFinder", "Y 下限无效") + " · " + qsTranslate("WitchFinder", "请输入 −64..320 的整数")
        if (r === "invalidLowYMax") return qsTranslate("WitchFinder", "Y 上限无效") + " · " + qsTranslate("WitchFinder", "请输入 −64..320 的整数")
        if (r === "lowYRange") return qsTranslate("WitchFinder", "Y 范围无效") + " · " + qsTranslate("WitchFinder", "下限不能大于上限")
        if (r === "invalidMaxResults") return qsTranslate("WitchFinder", "最大结果数无效") + " · " + qsTranslate("WitchFinder", "请输入 0..1,000,000 的整数")
        if (r === "invalidSearchMode") return qsTranslate("WitchFinder", "搜索档位无效") + " · " + qsTranslate("WitchFinder", "请重新选择")
        if (r === "gpuProbing") return qsTranslate("WitchFinder", "正在检测 GPU…")
        if (r === "gpuUnavailable") return qsTranslate("WitchFinder", "GPU 检测未通过") + " · " + qsTranslate("WitchFinder", "请重新开启 GPU 重试检测或继续 CPU")
        if (r === "gpuUnsupportedY") return qsTranslate("WitchFinder", "GPU 大范围仅支持 Y 上限 ≤ 0") + " · " + qsTranslate("WitchFinder", "请缩小范围或关闭 GPU")
        if (r === "invalidVersion") return qsTranslate("WitchFinder", "版本无效") + " · " + qsTranslate("WitchFinder", "请重新选择版本")
        if (r === "worldTypeUnsupported")
            return qsTranslate("WitchFinder", "世界类型搜索尚未支持：巨大化/单群系目前仅用于群系地图预览；请切回「默认」后再搜索。")
        if (backend.javaSearchMode === 1 && backend.phase === "idle" && !page.isBedrock)
            return qsTranslate("WitchFinder", "完全穷举档仅使用 CPU（已开启的 GPU 不参与）；只提醒、不阻止开始 · 预计耗时约 %1").arg(page.fmtElapsed(backend.exhaustiveEtaSeconds))
        if (backend.phase === "completed") {
            if (page.isBedrock) {
                if (page.covValid) return qsTranslate("WitchFinder", "搜索完成 · 覆盖 %1 座小屋 · 用时 %2").arg(page.coveredCount).arg(page.fmtElapsed(backend.elapsedSeconds))
                return qsTranslate("WitchFinder", "搜索完成 · 未找到可覆盖方案 · 用时 %1").arg(page.fmtElapsed(backend.elapsedSeconds))
            }
            if (page.hitCount < backend.liveHits)
                return qsTranslate("WitchFinder", "搜索完成 · 显示前 %1 / 共 %2 条 · 用时 %3").arg(page.hitCount).arg(backend.liveHits).arg(page.fmtElapsed(backend.elapsedSeconds))
            return qsTranslate("WitchFinder", "搜索完成 · 命中 %1 条 · 用时 %2").arg(page.hitCount).arg(page.fmtElapsed(backend.elapsedSeconds))
        }
        if (backend.phase === "cancelled") {
            if (page.isBedrock) return qsTranslate("WitchFinder", "已停止 · 未生成覆盖方案")
            return qsTranslate("WitchFinder", "已停止 · 保留 %1 条结果").arg(page.hitCount)
        }
        if (backend.phase === "failed") return qsTranslate("WitchFinder", "搜索失败 · 请查看错误提示后重试")
        return qsTranslate("WitchFinder", "就绪") + " · " + backend.scopeSummary
    }

    function actionHintColor() {
        const r = backend.startBlockReason
        if (r === "invalidSeed" || page.isRangeError(r) || r === "invalidVersion" || backend.phase === "failed")
            return Theme.danger
        if (r === "worldTypeUnsupported") return Theme.amber
        if (r === "gpuProbing") return Theme.muted
        if (backend.javaSearchMode === 1 && backend.phase === "idle" && !page.isBedrock && r.length === 0)
            return Theme.amber
        return Theme.muted
    }

    function runningLabel() {
        const _localeTag = backend.locale
        const pct = (Math.max(0, Math.min(1, backend.progress)) * 100).toFixed(1) + "%"
        if (backend.phase === "coverage") {
            let s = qsTranslate("WitchFinder", "正在计算最佳覆盖方案…")
            if (page.leftWidth >= 332) s += "  ·  " + qsTranslate("WitchFinder", "已找到 %1 座小屋").arg(backend.liveHits)
            return s
        }
        if (backend.cancelling) return qsTranslate("WitchFinder", "正在停止…") + "  " + pct
        let s = qsTranslate("WitchFinder", "正在搜索 ") + pct + "  ·  " + page.fmtElapsed(backend.elapsedSeconds)
        if (page.leftWidth >= 332) {
            s += "  ·  " + qsTranslate("WitchFinder", "已扫描 ") + page.fmtInt(backend.processed)
                    + " / " + page.fmtInt(backend.total)
        }
        return s
    }

    function resultsHint() {
        const _localeTag = backend.locale
        if (page.isBedrock) {
            if (page.covValid) return qsTranslate("WitchFinder", "点击行查看，点击复制按钮复制 /tp（Y 用 ~）")
            if (backend.running) return backend.phase === "coverage" ? qsTranslate("WitchFinder", "正在求解最佳覆盖…")
                                                                     : qsTranslate("WitchFinder", "查找中…")
            return qsTranslate("WitchFinder", "还没有结果")
        }
        if (page.hitCount > 0) return qsTranslate("WitchFinder", "点击行查看，点击复制按钮复制 /tp 命令")
        return qsTranslate("WitchFinder", "还没有结果")
    }

    function countPillText() {
        const _localeTag = backend.locale
        if (page.isBedrock) {
            if (page.covValid) return qsTranslate("WitchFinder", "覆盖 %1 座").arg(page.coveredCount)
            if (backend.running) {
                if (backend.phase === "coverage") return qsTranslate("WitchFinder", "求解中…")
                return qsTranslate("WitchFinder", "小屋 %1 座").arg(backend.liveHits)
            }
            return qsTranslate("WitchFinder", "0 座")
        }
        if (!backend.running && page.hitCount < backend.liveHits) {
            return qsTranslate("WitchFinder", "显示 %1 / 共 %2 个").arg(page.hitCount).arg(backend.liveHits)
        }
        return (backend.running ? backend.liveHits : page.hitCount) + qsTranslate("WitchFinder", " 个")
    }

    function countPillTone() {
        if (page.isBedrock) return page.covValid ? "brand" : "muted"
        return page.hitCount > 0 ? "brand" : "muted"
    }

    function mapEmptyHint() {
        const _localeTag = backend.locale
        const ph = backend.phase
        if (page.isBedrock) {
            if (ph === "completed") {
                if (page.totalHuts <= 0) return qsTranslate("WitchFinder", "范围内没有找到沼泽小屋")
                return qsTranslate("WitchFinder", "没有找到可覆盖的沼泽小屋")
            }
            if (ph === "cancelled") return qsTranslate("WitchFinder", "已停止 · 未生成覆盖方案")
            if (ph === "failed") return qsTranslate("WitchFinder", "搜索失败")
            return qsTranslate("WitchFinder", "开始搜索后，覆盖方案会显示在这里")
        }
        if (ph === "completed") {
            return (page.javaExact
                    ? qsTranslate("WitchFinder", "没有找到精确 Y ≤ %1 的候选")
                    : qsTranslate("WitchFinder", "没有找到估算 Y ≤ %1 的候选")).arg(backend.threshold)
        }
        if (ph === "cancelled") return qsTranslate("WitchFinder", "已停止 · 尚无命中")
        if (ph === "failed") return qsTranslate("WitchFinder", "搜索失败")
        return qsTranslate("WitchFinder", "开始搜索后，命中点会显示在这里")
    }

    function emptyIconName() {
        if (backend.running) return "refresh"
        if (backend.phase === "failed") return "warning"
        if (backend.phase === "cancelled") return "stop"
        if (page.isBedrock && backend.phase === "completed") return "target"
        return "search"
    }

    function emptyAccent() {
        if (backend.phase === "failed") return Theme.danger
        if (backend.phase === "completed" || backend.phase === "cancelled" || backend.running) return Theme.amber
        return Theme.brandText
    }

    function emptyTitle() {
        const _localeTag = backend.locale
        if (backend.running) {
            if (backend.phase === "coverage") return qsTranslate("WitchFinder", "正在计算最佳覆盖方案…")
            return backend.cancelling ? qsTranslate("WitchFinder", "正在停止…") : qsTranslate("WitchFinder", "正在搜索…")
        }
        if (backend.phase === "failed") return qsTranslate("WitchFinder", "搜索失败")
        if (backend.phase === "cancelled") {
            return page.isBedrock ? qsTranslate("WitchFinder", "已停止 · 未生成覆盖方案")
                                  : qsTranslate("WitchFinder", "已停止 · 保留 0 条结果")
        }
        if (backend.phase === "completed") {
            if (page.isBedrock) {
                if (page.totalHuts <= 0) return qsTranslate("WitchFinder", "范围内没有找到沼泽小屋。")
                return qsTranslate("WitchFinder", "没有找到可覆盖的沼泽小屋。")
            }
            return (page.javaExact
                    ? qsTranslate("WitchFinder", "没有找到精确 Y ≤ %1 的候选。")
                    : qsTranslate("WitchFinder", "没有找到估算 Y ≤ %1 的候选。")).arg(backend.threshold)
        }
        return qsTranslate("WitchFinder", "等待开始搜索")
    }

    function emptySub() {
        const _localeTag = backend.locale
        if (backend.running) {
            if (backend.phase === "coverage")
                return qsTranslate("WitchFinder", "已找到 %1 座沼泽小屋，正在求解最佳 AFK 覆盖中心…").arg(backend.liveHits)
            if (backend.cancelling) return qsTranslate("WitchFinder", "正在停止搜索，已找到的结果会保留。")
            if (page.isBedrock)
                return qsTranslate("WitchFinder", "已扫描 %1 / %2 个区域 · 完成后给出最佳覆盖方案").arg(page.fmtInt(backend.processed)).arg(page.fmtInt(backend.total))
            return qsTranslate("WitchFinder", "已扫描 %1 / %2 个区域 · 完成后一次性显示结果").arg(page.fmtInt(backend.processed)).arg(page.fmtInt(backend.total))
        }
        if (backend.phase === "failed") return qsTranslate("WitchFinder", "搜索过程出现内部错误；请查看左侧错误提示后重试，详情可在活动栏查看。")
        if (backend.phase === "cancelled") {
            if (page.isBedrock) return qsTranslate("WitchFinder", "已停止 · 覆盖方案只在搜索完成后生成；可以重新开始搜索。")
            return qsTranslate("WitchFinder", "已停止 · 当前没有命中的候选；可以重新开始搜索。")
        }
        if (backend.phase === "completed") {
            if (page.isBedrock) {
                if (page.totalHuts <= 0) return qsTranslate("WitchFinder", "可以尝试扩大范围、调整中心，或更换种子 / 版本。")
                return qsTranslate("WitchFinder", "范围内共扫到 %1 座沼泽小屋，但没有找到可用的覆盖方案；可以尝试调整中心或扩大范围。").arg(page.totalHuts)
            }
            return qsTranslate("WitchFinder", "可以尝试更换种子、扩大范围或更换版本。")
        }
        if (backend.errorKind === "invalidSeed")
            return qsTranslate("WitchFinder", "请填写有效的世界种子：−2^63 到 2^63−1 之间的整数。")
        if (backend.seed.trim().length === 0) {
            if (page.isBedrock)
                return qsTranslate("WitchFinder", "填写种子后点击左侧「开始搜索」。")
            return qsTranslate("WitchFinder", "填写种子后点击左侧「开始搜索」。")
        }
        if (page.isBedrock) return qsTranslate("WitchFinder", "设置种子与搜索范围后点击左侧「开始搜索」，Bedrock 结果会给出覆盖最多小屋的 AFK 中心。")
        return page.javaExact
               ? qsTranslate("WitchFinder", "点击左侧「开始搜索」，结果会按精确 Y 升序显示。")
               : qsTranslate("WitchFinder", "点击左侧「开始搜索」，结果会按估算 Y 升序显示。")
    }

    function noticeText() {
        const _localeTag = backend.locale
        if (backend.phase === "cancelled") {
            if (page.isBedrock) return qsTranslate("WitchFinder", "已停止 · 未生成覆盖方案")
            return qsTranslate("WitchFinder", "已停止 · 保留 %1 条结果").arg(page.hitCount)
        }
        if (page.isBedrock || page.hitCount === 0) return qsTranslate("WitchFinder", "搜索失败 · 请查看错误提示后重试")
        return qsTranslate("WitchFinder", "搜索失败 · 保留 %1 条结果").arg(page.hitCount)
    }

    function noticeBg() { return backend.phase === "failed" ? Theme.dangerSoft : Theme.amberSoft }
    function noticeBorder() {
        return backend.phase === "failed" ? Theme.alpha(Theme.danger, 0.35) : Theme.alpha(Theme.amber, 0.32)
    }
    function noticeFg() { return backend.phase === "failed" ? Theme.danger : Theme.amber }

    function selectionSummary() {
        const _localeTag = backend.locale
        if (page.isBedrock) {
            if (!page.covValid || page.selectedIndex < 0 || page.selectedIndex >= page.covHuts.length)
                return qsTranslate("WitchFinder", "选择一行以查看覆盖小屋详情")
            const h = page.covHuts[page.selectedIndex]
            const c = page.coverage
            return qsTranslate("WitchFinder", "已选 #%1 · X %2 · Z %3 · 距 AFK 中心 %4 格 · 球壳 %5–%6 格")
                    .arg(page.selectedIndex + 1).arg(page.fmtInt(h.x)).arg(page.fmtInt(h.z))
                    .arg(page.fmtInt(h.dist))
                    .arg(c.innerRadius !== undefined ? c.innerRadius : 24)
                    .arg(c.outerRadius !== undefined ? c.outerRadius : 0)
        }
        const hit = page.selectedRow()
        if (!hit) return qsTranslate("WitchFinder", "选择一行以查看候选详情")
        if (page.javaExact) {
            return qsTranslate("WitchFinder", "已选 #%1 · 精确 Y %2 · 群系：沼泽（群系门通过）")
                    .arg(hit.rank).arg(hit.approxY)
        }
        return qsTranslate("WitchFinder", "已选 #%1 · 估算 Y %2 · 群系：沼泽（群系门通过）")
                .arg(hit.rank).arg(hit.approxY)
    }

    function coverageShellLine() {
        const _localeTag = backend.locale
        const c = page.coverage
        if (!c || c.valid !== true) return ""
        const inner = c.innerRadius !== undefined ? c.innerRadius : 24
        const outer = c.outerRadius !== undefined ? c.outerRadius : 0
        let s = qsTranslate("WitchFinder", "球壳 %1–%2 格").arg(inner).arg(outer)
        if (c.legacySpawn === true) {
            s += " · " + qsTranslate("WitchFinder", "旧版球壳模型（忽略模拟距离）")
        } else {
            s += " · " + qsTranslate("WitchFinder", "模拟距离 D=%1").arg(c.simDistance !== undefined ? c.simDistance : backend.bedrockSimDistance)
            if (c.chunkLimit !== undefined && c.chunkLimit > 0)
                s += " · " + qsTranslate("WitchFinder", "区块 taxicab ≤ %1").arg(c.chunkLimit)
        }
        return s
    }

    function spawnHintText() {
        // bedrockSpawnHint also depends on the selected version group; read both
        // properties so the binding refreshes on versionChanged as well.
        const _l = backend.locale
        const _v = backend.versionId
        const _d = backend.bedrockSimDistance
        return backend.bedrockSpawnHint
    }

    // Tick label centre for simulation distance v: aligned with the handle
    // centre for that value (the 16px handle travels inside the track's
    // leftPadding/availableWidth), so 4/12 sit at the handle ends and 8 is
    // centred exactly under the thumb at the default position.
    function simTickX(v) {
        const handleW = 16
        const usable = Math.max(0, simSlider.availableWidth - handleW)
        const frac = (v - simSlider.from) / Math.max(1, simSlider.to - simSlider.from)
        return simSlider.leftPadding + handleW / 2 + frac * usable
    }

    // -------------------------------------------------------------- lifecycle
    Component.onCompleted: {
        page.captureScope()
        page.lastRowCount = page.rowCount
        page.syncSelection()
        if (page.rowCount > 0) {
            page.selectedIndex = 0
            Qt.callLater(function() {
                if (page.isBedrock) mapPanel.focusCoverage()
                else mapPanel.focusHits()
            })
        }
    }

    Connections {
        target: backend
        function onHitsChanged() { page.handleSessionChange() }
        function onCoverageChanged() { page.handleSessionChange() }
        function onStateChanged() { page.handleSessionChange() }
        function onRangeChanged() {
            if (centerXField.text !== backend.centerX) centerXField.text = backend.centerX
            if (centerZField.text !== backend.centerZ) centerZField.text = backend.centerZ
            if (radiusField.text !== backend.radius) radiusField.text = backend.radius
            page.captureScope()
        }
        function onBedrockSimDistanceChanged() {
            if (Math.round(simSlider.value) !== backend.bedrockSimDistance)
                simSlider.value = backend.bedrockSimDistance
        }
    }

    // ================================ layout =================================
    ColumnLayout {
        anchors.fill: parent
        anchors.leftMargin: 16
        anchors.rightMargin: 16
        anchors.topMargin: 12
        anchors.bottomMargin: 8
        spacing: 8

        // ---- page header ----
        RowLayout {
            Layout.fillWidth: true
            spacing: 10

            ColumnLayout {
                Layout.fillWidth: true
                Layout.minimumWidth: 0
                spacing: 1
                Text {
                    text: qsTranslate("WitchFinder", "搜索工作台")
                    color: Theme.ink
                    font.family: Theme.fontFamily
                    font.pixelSize: 21
                    font.weight: Font.DemiBold
                }
                Text {
                    Layout.fillWidth: true
                    elide: Text.ElideRight
                    text: page.isBedrock
                          ? qsTranslate("WitchFinder", "选择版本与范围，求解最大覆盖的 AFK 中心。")
                          : (page.javaExact
                             ? qsTranslate("WitchFinder", "选择版本与范围，筛选低 Y 沼泽女巫小屋候选。")
                             : qsTranslate("WitchFinder", "选择版本与范围，筛选估算低 Y 候选。"))
                    color: Theme.muted
                    font.family: Theme.fontFamily
                    font.pixelSize: 11
                }
            }
            StatusPill {
                text: page.isBedrock
                      ? qsTranslate("WitchFinder", "覆盖模型")
                      : (page.javaExact ? qsTranslate("WitchFinder", "原生精确档")
                                        : qsTranslate("WitchFinder", "近似估算"))
                tone: page.javaExact ? "brand" : "amber"
                dot: true
            }
        }

        RowLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 10

            // ============================ LEFT COLUMN =========================
            ColumnLayout {
                Layout.preferredWidth: page.leftWidth
                Layout.minimumWidth: page.leftWidth
                Layout.maximumWidth: page.leftWidth
                Layout.fillHeight: true
                spacing: 7

                Flickable {
                    id: leftFlick
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    clip: true
                    contentWidth: width
                    contentHeight: leftCol.implicitHeight + 10
                    boundsBehavior: Flickable.StopAtBounds
                    interactive: contentHeight > height

                    function scrollBy(dy) {
                        const maxY = Math.max(0, contentHeight - height)
                        contentY = Math.max(0, Math.min(maxY, contentY - dy))
                    }

                    WheelHandler {
                        onWheel: (event) => {
                            leftFlick.scrollBy(event.angleDelta.y * 0.6)
                            event.accepted = true
                        }
                    }

                    ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

                    ColumnLayout {
                        id: leftCol
                        width: leftFlick.width - 9
                        spacing: 8

                        // ---------- 1. 搜索设置 ----------
                        AppCard {
                            Layout.fillWidth: true
                            title: qsTranslate("WitchFinder", "搜索设置")
                            tag: backend.platform === 0 ? "Java" : qsTranslate("WitchFinder", "基岩版")
                            hint: qsTranslate("WitchFinder", "平台、版本与种子")

                            // platform
                            SegmentedControl {
                                Layout.fillWidth: true
                                options: ["Java", qsTranslate("WitchFinder", "基岩版")]
                                currentIndex: backend.platform
                                enabled: !backend.running
                                onActivated: function(index) { backend.platform = index }
                            }

                            // version group (per platform, new → old)
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Layout.topMargin: 1

                                Text {
                                    text: qsTranslate("WitchFinder", "游戏版本")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                }
                                Item { Layout.fillWidth: true }
                                AppComboBox {
                                    id: versionCombo
                                    Layout.preferredWidth: 172
                                    model: page.versionChoices
                                    textRole: "label"
                                    currentIndex: page.versionIndex
                                    enabled: !backend.running
                                    onActivated: function(index) {
                                        const arr = page.versionChoices
                                        if (index >= 0 && index < arr.length) backend.versionId = arr[index].id
                                    }
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTranslate("WitchFinder", "按群系算法变化分组的正式版本；切换平台后列表与默认值会自动切换")
                                }
                            }

                            Rectangle {
                                Layout.fillWidth: true
                                visible: page.versionApproximate
                                Layout.preferredHeight: approxRow.implicitHeight + 16
                                radius: 8
                                color: Theme.amberSoft
                                border.width: 1
                                border.color: Theme.alpha(Theme.amber, 0.32)

                                RowLayout {
                                    id: approxRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 9
                                    anchors.rightMargin: 9
                                    anchors.topMargin: 8
                                    anchors.bottomMargin: 8
                                    spacing: 7
                                    AppIcon { name: "warning"; iconSize: 13; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTranslate("WitchFinder", "该早期版本组的群系上色与生成按上游 1.0 近似（上游群系表自 1.0 起），刷怪球壳按旧版模型处理。")
                                        color: Theme.ink2
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        wrapMode: Text.Wrap
                                        lineHeight: 1.35
                                    }
                                }
                            }

                            // world type (Java only; Bedrock is fixed to the default world)
                            RowLayout {
                                Layout.fillWidth: true
                                visible: !page.isBedrock
                                spacing: 6
                                Layout.topMargin: 1

                                Text {
                                    text: qsTranslate("WitchFinder", "世界类型")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                }
                                Item { Layout.fillWidth: true }
                                AppComboBox {
                                    id: worldTypeCombo
                                    Layout.preferredWidth: 172
                                    model: page.worldTypeChoices
                                    textRole: "label"
                                    currentIndex: backend.worldType
                                    enabled: !page.worldTypeLocked
                                    onActivated: function(index) {
                                        const arr = page.worldTypeChoices
                                        if (index >= 0 && index < arr.length && index !== backend.worldType)
                                            backend.worldType = index
                                    }
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTranslate("WitchFinder", "世界类型影响群系地图采样；搜索目前只支持「默认」。")
                                }
                            }

                            // Non-default world types are map-preview only: a clear amber
                            // banner next to the selector; the action hint + start button
                            // text also read backend.startBlockReason().
                            Rectangle {
                                Layout.fillWidth: true
                                visible: page.worldTypeUnsupported
                                Layout.preferredHeight: worldTypeBannerRow.implicitHeight + 16
                                radius: 8
                                color: Theme.amberSoft
                                border.width: 1
                                border.color: Theme.alpha(Theme.amber, 0.32)

                                RowLayout {
                                    id: worldTypeBannerRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 9
                                    anchors.rightMargin: 9
                                    anchors.topMargin: 8
                                    anchors.bottomMargin: 8
                                    spacing: 7
                                    AppIcon { name: "warning"; iconSize: 13; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
                                    Text {
                                        Layout.fillWidth: true
                                        text: page.worldTypeBannerText()
                                        color: Theme.ink2
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        wrapMode: Text.Wrap
                                        lineHeight: 1.35
                                    }
                                }
                            }

                            // seed
                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6
                                Layout.topMargin: 1

                                Text {
                                    text: qsTranslate("WitchFinder", "世界种子")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                }
                                Item { Layout.fillWidth: true }
                                Item {
                                    Layout.preferredWidth: exampleText.implicitWidth + 4
                                    Layout.preferredHeight: 16

                                    Text {
                                        id: exampleText
                                        anchors.centerIn: parent
                                        text: qsTranslate("WitchFinder", "填入示例")
                                        color: Theme.brandText
                                        opacity: !exampleMouse.enabled ? 0.4 : (exampleMouse.containsMouse ? 1.0 : 0.8)
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        font.underline: exampleMouse.containsMouse
                                    }
                                    MouseArea {
                                        id: exampleMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !backend.running
                                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        onClicked: backend.seed = "-143551518615525778"
                                    }
                                    ToolTip.visible: exampleMouse.containsMouse
                                    ToolTip.text: qsTranslate("WitchFinder", "示例种子 -143551518615525778（来自公开参考点；命中与覆盖结果随平台、版本与范围而变化）")
                                }
                            }

                            Field {
                                id: seedField
                                Layout.fillWidth: true
                                placeholder: qsTranslate("WitchFinder", "填写种子，例如 -143551518615525778")
                                mono: true
                                inputHeight: 36
                                clearable: true
                                enabled: !backend.running
                                invalid: backend.errorKind === "invalidSeed" || backend.startBlockReason === "invalidSeed"
                                text: backend.seed
                                onTextChanged: if (text !== backend.seed) backend.seed = text
                                onEditingFinished: if (backend.canStart) backend.start()

                                Connections {
                                    target: backend
                                    function onSeedChanged() {
                                        if (seedField.text !== backend.seed) seedField.text = backend.seed
                                    }
                                }
                            }

                            // Result kind is fixed by platform: Java = low-Y search,
                            // Bedrock = coverage / AFK farm planning.  The old
                            // Java-side 低 Y/农场切换 (and its preview placeholder)
                            // is intentionally removed.
                            RowLayout {
                                Layout.fillWidth: true
                                visible: !page.isBedrock
                                spacing: 8
                                Layout.topMargin: 1

                                Item { Layout.fillWidth: true }
                                AppButton {
                                    text: qsTranslate("WitchFinder", "更多选项")
                                    iconName: "sliders"
                                    small: true
                                    enabled: !backend.running
                                    onClicked: moreOptionsOverlay.opened = true
                                }
                            }
                            // Bedrock: coverage notice + simulation distance. The D control
                            // lives here so it stays above the fold together with the range.
                            ColumnLayout {
                                Layout.fillWidth: true
                                visible: page.isBedrock
                                spacing: 4
                                Layout.topMargin: 1

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    StatusPill {
                                        text: qsTranslate("WitchFinder", "球壳覆盖")
                                        tone: "brand"
                                        dot: true
                                    }
                                    Item { Layout.fillWidth: true }
                                    Item {
                                        Layout.preferredWidth: rulesText.implicitWidth + 4
                                        Layout.preferredHeight: 16
                                        Text {
                                            id: rulesText
                                            anchors.centerIn: parent
                                            text: qsTranslate("WitchFinder", "规则")
                                            color: Theme.brandText
                                            opacity: rulesMouse.containsMouse ? 1.0 : 0.8
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 10
                                            font.underline: rulesMouse.containsMouse
                                        }
                                        MouseArea {
                                            id: rulesMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            cursorShape: Qt.PointingHandCursor
                                            onClicked: lowYOverlay.opened = true
                                        }
                                    }
                                    AppButton {
                                        text: qsTranslate("WitchFinder", "更多选项")
                                        iconName: "sliders"
                                        small: true
                                        enabled: !backend.running
                                        onClicked: moreOptionsOverlay.opened = true
                                    }
                                }

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 6
                                    Layout.topMargin: 1

                                    Text {
                                        text: qsTranslate("WitchFinder", "模拟距离 D")
                                        color: Theme.muted
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                    }
                                    Item { Layout.fillWidth: true }
                                    StatusPill {
                                        visible: page.versionLegacySpawn
                                        text: qsTranslate("WitchFinder", "旧版忽略 D")
                                        tone: "amber"
                                    }
                                    // Single row reads "模拟距离 D = 8" (the label
                                    // already contains "D"); avoids the old "D  D = 8".
                                    Text {
                                        text: "= " + backend.bedrockSimDistance
                                        color: Theme.brandText
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 12
                                        font.weight: Font.DemiBold
                                    }
                                }

                                Slider {
                                    id: simSlider
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 26
                                    from: 4
                                    to: 12
                                    stepSize: 1
                                    snapMode: Slider.SnapAlways
                                    value: backend.bedrockSimDistance
                                    enabled: !backend.running
                                    leftPadding: 8
                                    rightPadding: 8
                                    topPadding: 5
                                    bottomPadding: 5
                                    onMoved: backend.bedrockSimDistance = Math.round(value)

                                    background: Rectangle {
                                        x: simSlider.leftPadding
                                        y: simSlider.topPadding + simSlider.availableHeight / 2 - height / 2
                                        width: simSlider.availableWidth
                                        height: 5
                                        radius: 3
                                        color: Theme.surface2
                                        border.width: 1
                                        border.color: Theme.line
                                        Rectangle {
                                            width: Math.max(0, Math.min(parent.width, parent.width * ((simSlider.value - simSlider.from) / (simSlider.to - simSlider.from))))
                                            height: parent.height
                                            radius: 3
                                            color: simSlider.enabled ? Theme.brand500 : Theme.lineStrong
                                        }
                                    }
                                    handle: Rectangle {
                                        x: simSlider.leftPadding + simSlider.visualPosition * (simSlider.availableWidth - width)
                                        y: simSlider.topPadding + simSlider.availableHeight / 2 - height / 2
                                        width: 16
                                        height: 16
                                        radius: 8
                                        color: Theme.surface
                                        border.width: 2
                                        border.color: simSlider.enabled ? Theme.brand600 : Theme.lineStrong
                                        opacity: simSlider.enabled ? 1 : 0.6
                                    }
                                }

                                // 4..12 labels sit at explicit x positions aligned
                                // with the Slider handle centres (see simTickX), not
                                // in equal-width cells (which misaligned 4/12/8).
                                Item {
                                    Layout.fillWidth: true
                                    Layout.preferredHeight: 14

                                    Repeater {
                                        model: [4, 5, 6, 7, 8, 9, 10, 11, 12]
                                        delegate: Text {
                                            x: page.simTickX(modelData) - implicitWidth / 2
                                            y: 0
                                            text: String(modelData)
                                            color: modelData === backend.bedrockSimDistance ? Theme.brandText : Theme.faint
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 9
                                            font.weight: modelData === backend.bedrockSimDistance ? Font.DemiBold : Font.Normal
                                        }
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: page.spawnHintText()
                                    color: Theme.brandText
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.3
                                }
                            }
                        }

                        // ---------- 2. Java 搜索档 ----------
                        AppCard {
                            Layout.fillWidth: true
                            visible: !page.isBedrock
                            title: qsTranslate("WitchFinder", "搜索档")
                            tag: qsTranslate("WitchFinder", "Java")

                            SegmentedControl {
                                Layout.fillWidth: true
                                options: [qsTranslate("WitchFinder", "原生精准档"), qsTranslate("WitchFinder", "完全穷举档")]
                                currentIndex: backend.javaSearchMode
                                enabled: !backend.running
                                onActivated: function(index) { backend.javaSearchMode = index }
                            }

                            Text {
                                visible: backend.javaSearchMode === 1
                                Layout.fillWidth: true
                                text: qsTranslate("WitchFinder", "完全穷举档预计耗时约 %1（并行估算；默认范围约 4–5 分钟，会明显更慢）。仅提醒、不阻止开始；该档位只使用 CPU，已开启的 GPU 也不会参与本次搜索。").arg(page.fmtElapsed(backend.exhaustiveEtaSeconds))
                                color: Theme.amber
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                wrapMode: Text.Wrap
                                lineHeight: 1.35
                            }


                        }

                        // ---------- 3. 搜索范围 ----------
                        AppCard {
                            Layout.fillWidth: true
                            title: qsTranslate("WitchFinder", "搜索范围")
                            tag: qsTranslate("WitchFinder", "可调")
                            hint: qsTranslate("WitchFinder", "中心 + 半径")

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                Text {
                                    text: qsTranslate("WitchFinder", "中心与半径")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 11
                                }
                                Item { Layout.fillWidth: true }
                                Text {
                                    text: page.isBedrock
                                          ? qsTranslate("WitchFinder", "上限 %1 格").arg(page.fmtInt(backend.radiusMax))
                                          : qsTranslate("WitchFinder", "上限 ±30,000,000 格")
                                    color: Theme.faint
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                }
                                Item {
                                    Layout.preferredWidth: resetRangeText.implicitWidth + 4
                                    Layout.preferredHeight: 16
                                    Text {
                                        id: resetRangeText
                                        anchors.centerIn: parent
                                        text: qsTranslate("WitchFinder", "恢复默认")
                                        color: Theme.brandText
                                        opacity: !resetRangeMouse.enabled ? 0.4 : (resetRangeMouse.containsMouse ? 1.0 : 0.8)
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        font.underline: resetRangeMouse.containsMouse
                                    }
                                    MouseArea {
                                        id: resetRangeMouse
                                        anchors.fill: parent
                                        hoverEnabled: true
                                        enabled: !backend.running
                                        cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                        onClicked: page.resetRange()
                                    }
                                    ToolTip.visible: resetRangeMouse.containsMouse
                                    ToolTip.text: qsTranslate("WitchFinder", "重置为中心 (0, 0)、半径 262,144 格")
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 8

                                Field {
                                    id: centerXField
                                    Layout.fillWidth: true
                                    label: qsTranslate("WitchFinder", "中心 X")
                                    placeholder: "0"
                                    mono: true
                                    inputHeight: 34
                                    invalid: page.centerInvalid()
                                    enabled: !backend.running
                                    text: backend.centerX
                                    onTextChanged: if (text !== backend.centerX) backend.centerX = text
                                }
                                Field {
                                    id: centerZField
                                    Layout.fillWidth: true
                                    label: qsTranslate("WitchFinder", "中心 Z")
                                    placeholder: "0"
                                    mono: true
                                    inputHeight: 34
                                    invalid: page.centerInvalid()
                                    enabled: !backend.running
                                    text: backend.centerZ
                                    onTextChanged: if (text !== backend.centerZ) backend.centerZ = text
                                }
                            }

                            Field {
                                id: radiusField
                                Layout.fillWidth: true
                                label: qsTranslate("WitchFinder", "半径 R")
                                placeholder: "262144"
                                unit: qsTranslate("WitchFinder", "格")
                                mono: true
                                inputHeight: 34
                                invalid: page.radiusInvalid()
                                enabled: !backend.running
                                text: backend.radius
                                onTextChanged: if (text !== backend.radius) backend.radius = text
                            }

                            // Quick radius pills: same placement as SlimeFinder
                            // (directly beneath the range-size field); Java only.
                            RowLayout {
                                visible: !page.isBedrock
                                Layout.fillWidth: true
                                spacing: 5
                                Repeater {
                                    model: page.rangePresets
                                    Rectangle {
                                        Layout.fillWidth: true
                                        height: 26
                                        radius: 13
                                        readonly property bool active: String(backend.radius) === modelData.value
                                        readonly property bool hovered: presetMouse.containsMouse && !backend.running
                                        color: active ? Theme.brand50
                                                      : (hovered ? Theme.surfaceHover : Theme.surface2)
                                        border.width: 1
                                        border.color: active || hovered ? Theme.brand500 : Theme.line
                                        Behavior on color { ColorAnimation { duration: Theme.motionFast } }
                                        Behavior on border.color { ColorAnimation { duration: Theme.motionFast } }
                                        Text {
                                            anchors.centerIn: parent
                                            text: modelData.label
                                            color: active ? Theme.brandText
                                                          : (hovered ? Theme.brand700 : Theme.muted)
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 10
                                            font.weight: active ? Font.DemiBold : Font.Normal
                                        }
                                        MouseArea {
                                            id: presetMouse
                                            anchors.fill: parent
                                            hoverEnabled: true
                                            enabled: !backend.running
                                            cursorShape: enabled ? Qt.PointingHandCursor : Qt.ArrowCursor
                                            onClicked: backend.radius = modelData.value
                                        }
                                        ToolTip.visible: presetMouse.containsMouse
                                        ToolTip.text: qsTranslate("WitchFinder", "半径 %1 格")
                                                          .arg(page.fmtInt(Number(modelData.value)))
                                    }
                                }
                            }

                            // Java Y range + display cap: kept directly under the
                            // centre/radius fields so they are visible without scrolling.
                            ColumnLayout {
                                visible: !page.isBedrock
                                Layout.fillWidth: true
                                spacing: 8

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    Field {
                                        id: yMinField
                                        Layout.fillWidth: true
                                        label: qsTranslate("WitchFinder", "Y 下限")
                                        placeholder: "−64"
                                        unit: "Y"
                                        mono: true
                                        inputHeight: 34
                                        invalid: page.yMinInvalid()
                                        enabled: !backend.running
                                        text: backend.lowYMin
                                        onTextChanged: if (text !== backend.lowYMin) backend.lowYMin = text
                                    }
                                    Field {
                                        id: yMaxField
                                        Layout.fillWidth: true
                                        label: qsTranslate("WitchFinder", "Y 上限")
                                        placeholder: "−40"
                                        unit: "Y"
                                        mono: true
                                        inputHeight: 34
                                        invalid: page.yMaxInvalid()
                                        enabled: !backend.running
                                        text: backend.lowYMax
                                        onTextChanged: if (text !== backend.lowYMax) backend.lowYMax = text
                                    }
                                }

                                Field {
                                    id: maxResultsField
                                    Layout.fillWidth: true
                                    label: qsTranslate("WitchFinder", "最大结果数")
                                    placeholder: "10"
                                    unit: qsTranslate("WitchFinder", "条")
                                    mono: true
                                    inputHeight: 34
                                    invalid: page.maxResultsInvalid()
                                    enabled: !backend.running
                                    text: backend.maxResults
                                    onTextChanged: if (text !== backend.maxResults) backend.maxResults = text
                                }
                            }

                            // inline validation error from backend.startBlockReason
                            Rectangle {
                                Layout.fillWidth: true
                                visible: page.rangeIssueText().length > 0
                                Layout.preferredHeight: rangeIssueRow.implicitHeight + 16
                                radius: 8
                                color: Theme.dangerSoft
                                border.width: 1
                                border.color: Theme.alpha(Theme.danger, 0.38)

                                RowLayout {
                                    id: rangeIssueRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 9
                                    anchors.rightMargin: 8
                                    anchors.topMargin: 8
                                    anchors.bottomMargin: 8
                                    spacing: 6
                                    AppIcon { name: "warning"; iconSize: 13; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
                                    Text {
                                        Layout.fillWidth: true
                                        text: page.rangeIssueText()
                                        color: Theme.danger
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        wrapMode: Text.Wrap
                                        lineHeight: 1.35
                                    }
                                }
                            }

                            // world-border clipping hint
                            Rectangle {
                                Layout.fillWidth: true
                                visible: backend.radiusClipped === true && page.rangeValid
                                Layout.preferredHeight: clipRow.implicitHeight + 16
                                radius: 8
                                color: Theme.amberSoft
                                border.width: 1
                                border.color: Theme.alpha(Theme.amber, 0.32)

                                RowLayout {
                                    id: clipRow
                                    anchors.fill: parent
                                    anchors.leftMargin: 9
                                    anchors.rightMargin: 9
                                    anchors.topMargin: 8
                                    anchors.bottomMargin: 8
                                    spacing: 7
                                    AppIcon { name: "info"; iconSize: 13; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTranslate("WitchFinder", "范围超出上限 ±30,000,000 格，已自动裁剪。")
                                        color: Theme.ink2
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 10
                                        wrapMode: Text.Wrap
                                        lineHeight: 1.35
                                    }
                                }
                            }

                        }

                        // ---------- 3c. Bedrock 覆盖搜索（球壳模型） ----------
                        AppCard {
                            Layout.fillWidth: true
                            visible: page.isBedrock
                            title: qsTranslate("WitchFinder", "Bedrock 覆盖搜索")
                            tag: qsTranslate("WitchFinder", "球壳模型")
                            hint: qsTranslate("WitchFinder", "最多覆盖优先")

                            Rectangle {
                                Layout.fillWidth: true
                                Layout.preferredHeight: spawnCol.implicitHeight + 20
                                radius: 10
                                color: Theme.brand50
                                border.width: 1
                                border.color: Theme.lineStrong

                                ColumnLayout {
                                    id: spawnCol
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.top: parent.top
                                    anchors.leftMargin: 11
                                    anchors.rightMargin: 11
                                    anchors.topMargin: 10
                                    spacing: 5

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 6
                                        AppIcon { name: "target"; iconSize: 14; tone: "auto" }
                                        Text {
                                            text: qsTranslate("WitchFinder", "刷怪球壳")
                                            color: Theme.ink
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 11
                                            font.weight: Font.DemiBold
                                        }
                                        Item { Layout.fillWidth: true }
                                        StatusPill {
                                            text: page.versionLegacySpawn ? qsTranslate("WitchFinder", "旧版模型") : qsTranslate("WitchFinder", "现代模型")
                                            tone: page.versionLegacySpawn ? "amber" : "brand"
                                        }
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: page.spawnHintText()
                                        color: Theme.brandText
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 11
                                        font.weight: Font.DemiBold
                                        wrapMode: Text.Wrap
                                        lineHeight: 1.3
                                    }
                                    Text {
                                        Layout.fillWidth: true
                                        text: qsTranslate("WitchFinder", "内半径固定 24 格；只统计水平欧氏距离在球壳内、且满足区块限制的沼泽小屋结构原点；只输出覆盖数量最多的一个 AFK 中心方案。")
                                        color: Theme.ink2
                                        font.family: Theme.fontFamily
                                        font.pixelSize: 9
                                        wrapMode: Text.Wrap
                                        lineHeight: 1.35
                                    }
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                spacing: 6

                                AppButton {
                                    text: qsTranslate("WitchFinder", "规则说明")
                                    iconName: "help"
                                    small: true
                                    onClicked: lowYOverlay.opened = true
                                }
                                Item { Layout.fillWidth: true }
                                AppButton {
                                    text: qsTranslate("WitchFinder", "清空结果")
                                    iconName: "trash"
                                    small: true
                                    ghost: true
                                    enabled: !backend.running && (page.rowCount > 0 || backend.phase !== "idle")
                                    onClicked: backend.clearResults()
                                    ToolTip.visible: hovered
                                    ToolTip.text: qsTranslate("WitchFinder", "清空当前结果并重置搜索状态")
                                }
                            }
                        }
                    }
                }

                // ---------- 操作区（固定在左栏底部） ----------
                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Rectangle {
                        Layout.fillWidth: true
                        visible: backend.errorKind.length > 0
                        Layout.preferredHeight: errorRow.implicitHeight + 16
                        radius: 9
                        color: Theme.dangerSoft
                        border.width: 1
                        border.color: Theme.alpha(Theme.danger, 0.38)

                        RowLayout {
                            id: errorRow
                            anchors.fill: parent
                            anchors.leftMargin: 9
                            anchors.rightMargin: 5
                            anchors.topMargin: 8
                            anchors.bottomMargin: 8
                            spacing: 6

                            AppIcon { name: "warning"; iconSize: 14; tone: "auto"; Layout.alignment: Qt.AlignTop; Layout.topMargin: 1 }
                            Text {
                                Layout.fillWidth: true
                                text: page.errorText()
                                color: Theme.danger
                                font.family: Theme.fontFamily
                                font.pixelSize: 10
                                wrapMode: Text.Wrap
                                lineHeight: 1.35
                            }
                            AppButton {
                                iconName: "close"
                                small: true
                                ghost: true
                                onClicked: backend.clearError()
                                ToolTip.visible: hovered
                                ToolTip.text: qsTranslate("WitchFinder", "关闭错误提示")
                            }
                        }
                    }

                    // Unified action bar adapted from SlimeFinder's search-button
                    // proposal, while keeping WitchFinder's REAL progress: CPU and
                    // GPU both report processed/total, so the fill and two-decimal
                    // percentage stay determinate while running (we do NOT copy the
                    // indeterminate GPU "busy + elapsed only" state).  States:
                    // idle/disabled -> determinate fill with a progress-clipped sheen
                    // -> hover whole-bar amber Cancel -> cancelling -> completed with
                    // zero rows shows the red "没有找到结果" state (cancel/failure
                    // never enter it; parameter edits reset the phase to idle).
                    Rectangle {
                        id: actionBar
                        Layout.fillWidth: true
                        Layout.preferredHeight: 50
                        radius: 10
                        clip: true
                        readonly property real progressFrac: Math.max(0, Math.min(1, backend.progress))
                        readonly property bool hoverCancel: backend.running && actionMouse.containsMouse && !backend.cancelling
                        color: backend.running ? Theme.brand900
                               : (page.emptyResult ? (Theme.dark ? "#3B1E29" : "#6A2A36")
                                                   : (backend.canStart
                                                      ? (actionMouse.containsMouse ? Theme.brand800 : Theme.brand700)
                                                      : Theme.surface2))
                        border.width: (backend.running || backend.canStart || page.emptyResult) ? 0 : 1
                        border.color: Theme.line
                        Behavior on color { ColorAnimation { duration: Theme.motionFast } }

                        // ---- empty-result severe background (fades in over the bar) ----
                        Rectangle {
                            id: emptyFill
                            anchors.fill: parent
                            z: 1
                            radius: actionBar.radius
                            opacity: page.emptyResult ? 1 : 0
                            gradient: Gradient {
                                orientation: Gradient.Horizontal
                                GradientStop { position: 0.0; color: Theme.dark ? "#C95767" : "#B5495B" }
                                GradientStop { position: 1.0; color: Theme.dark ? "#8E3145" : "#782B3B" }
                            }
                            Behavior on opacity { NumberAnimation { duration: 480; easing.type: Easing.OutCubic } }
                        }

                        // ---- determinate fill: gradient + sheen span the whole button
                        //      width and are clipped to a rounded-left progress shape.
                        //      QML clip:true is only rectangular, so a plain child made
                        //      the left corners square; drawing through a rounded Canvas
                        //      clip keeps the button's rounded corners while still
                        //      cutting the fill hard at the real progress boundary. ----
                        Canvas {
                            id: progressCanvas
                            anchors.fill: parent
                            visible: backend.running
                            z: 1
                            property real progressFrac: actionBar.progressFrac
                            property real sheenX: -width * 0.77
                            property real sheenT: 0
                            property bool darkMode: Theme.dark
                            onProgressFracChanged: requestPaint()
                            onSheenXChanged: if (visible) requestPaint()
                            onDarkModeChanged: requestPaint()
                            onWidthChanged: requestPaint()
                            onHeightChanged: requestPaint()
                            onVisibleChanged: if (visible) requestPaint()

                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                const frac = Math.max(0, Math.min(1, progressFrac))
                                const w = frac * width
                                if (w <= 0.01) return
                                const r = Math.min(actionBar.radius, height / 2)

                                // Two clips: (1) the COMPLETE rounded button shape,
                                // so even a 0.27% sliver can never paint in the corner
                                // outside the button (the old single rounded-left path
                                // used a tiny pill whose square middle leaked outside
                                // the rounded corners at very small progress);
                                // (2) a flat horizontal cut at the real progress edge.
                                ctx.save()
                                ctx.beginPath()
                                ctx.moveTo(r, 0); ctx.lineTo(width - r, 0)
                                ctx.quadraticCurveTo(width, 0, width, r)
                                ctx.lineTo(width, height - r)
                                ctx.quadraticCurveTo(width, height, width - r, height)
                                ctx.lineTo(r, height)
                                ctx.quadraticCurveTo(0, height, 0, height - r)
                                ctx.lineTo(0, r)
                                ctx.quadraticCurveTo(0, 0, r, 0)
                                ctx.closePath()
                                ctx.clip()
                                ctx.beginPath()
                                ctx.rect(0, 0, w, height)
                                ctx.clip()

                                const fill = ctx.createLinearGradient(0, 0, width, 0)
                                fill.addColorStop(0.0, Theme.brand700)
                                fill.addColorStop(1.0, Theme.brand500)
                                ctx.fillStyle = fill
                                ctx.fillRect(0, 0, width, height)

                                // Sheen: 70% of button width; 13-stop trail ending in
                                // a hard bright edge.  x is in button pixels, so the
                                // speed is independent of the filled width.
                                const sw = width * 0.70
                                const sg = ctx.createLinearGradient(sheenX, 0, sheenX + sw, 0)
                                sg.addColorStop(0.000, "rgba(255,255,255,0)")
                                sg.addColorStop(0.070, "rgba(255,255,255,0.008)")
                                sg.addColorStop(0.200, "rgba(255,255,255,0.02)")
                                sg.addColorStop(0.330, "rgba(255,255,255,0.043)")
                                sg.addColorStop(0.470, "rgba(255,255,255,0.09)")
                                sg.addColorStop(0.580, "rgba(255,255,255,0.17)")
                                sg.addColorStop(0.670, "rgba(255,255,255,0.30)")
                                sg.addColorStop(0.740, "rgba(255,255,255,0.52)")
                                sg.addColorStop(0.800, "rgba(255,255,255,0.84)")
                                sg.addColorStop(0.835, "rgba(255,255,255,1)")
                                sg.addColorStop(0.843, "rgba(255,255,255,1)")
                                sg.addColorStop(0.845, "rgba(255,255,255,0)")
                                sg.addColorStop(1.000, "rgba(255,255,255,0)")
                                ctx.fillStyle = sg
                                ctx.fillRect(0, 0, width, height)
                                ctx.restore()
                            }
                        }

                        // 70%-wide sheen with a hard bright leading edge, moving at
                        // full-button scale (speed does not shrink with progress).
                        // 30 fps timer: Canvas is a software/raster layer, so this
                        // halves its main-thread paint cost versus 60 fps and keeps
                        // the rest of the UI fluid while a GPU/CPU search runs.
                        Timer {
                            id: sheenTimer
                            interval: 33
                            repeat: true
                            running: backend.running && !backend.cancelling
                            onRunningChanged: {
                                if (running) {
                                    progressCanvas.sheenT = 0
                                    progressCanvas.sheenX = -progressCanvas.width * 0.77
                                    if (progressCanvas.visible) progressCanvas.requestPaint()
                                }
                            }
                            onTriggered: {
                                progressCanvas.sheenT = (progressCanvas.sheenT + 33) % 1350
                                const f = progressCanvas.sheenT / 1350
                                progressCanvas.sheenX = -progressCanvas.width * 0.77 +
                                                         f * f * progressCanvas.width * 2.52
                            }
                        }
                        // Real percentage from processed/total (thin, no outline).
                        Text {
                            visible: backend.running && !backend.cancelling
                            anchors.centerIn: parent
                            z: 6
                            text: (actionBar.progressFrac * 100).toFixed(2) + "%"
                            color: "#FFFFFF"
                            font.family: Theme.fontFamily
                            font.pixelSize: 24
                            font.weight: Font.Light
                        }

                        // ---- idle / unavailable layer ----
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 15
                            anchors.rightMargin: 15
                            spacing: 10
                            visible: !backend.running && !page.emptyResult
                            z: 3
                            AppIcon {
                                name: "search"
                                tone: backend.canStart ? "white" : "muted"
                                iconSize: 17
                            }
                            Text {
                                Layout.fillWidth: true
                                text: page.startButtonText()
                                color: backend.canStart ? "#FFFFFF" : Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                        }

                        // ---- completed with zero rows: red severe state + pop-in ----
                        Canvas {
                            id: emptyGlow
                            anchors.fill: parent
                            anchors.margins: -6
                            z: 2
                            opacity: page.emptyGlowOpacity
                            scale: page.emptyGlowScale
                            visible: page.emptyResult && page.emptyGlowOpacity > 0.001
                            onVisibleChanged: if (visible) requestPaint()
                            onWidthChanged: requestPaint()
                            onHeightChanged: requestPaint()
                            onPaint: {
                                const ctx = getContext("2d")
                                ctx.clearRect(0, 0, width, height)
                                const g = ctx.createRadialGradient(width / 2, height / 2, 0,
                                                                   width / 2, height / 2, Math.max(width, height) * 0.62)
                                g.addColorStop(0.0, "rgba(255,255,255,0.42)")
                                g.addColorStop(0.35, "rgba(255,255,255,0.16)")
                                g.addColorStop(0.58, "rgba(255,255,255,0)")
                                g.addColorStop(1.0, "rgba(255,255,255,0)")
                                ctx.fillStyle = g
                                ctx.fillRect(0, 0, width, height)
                            }
                        }
                        RowLayout {
                            anchors.fill: parent
                            anchors.leftMargin: 15
                            anchors.rightMargin: 15
                            spacing: 10
                            visible: page.emptyResult
                            opacity: page.emptyContentOpacity
                            transform: Translate { y: page.emptyContentOffset }
                            z: 5
                            Item {
                                width: 17
                                height: 17
                                scale: page.emptyIconScale
                                rotation: page.emptyIconRotation
                                transformOrigin: Item.Center
                                AppIcon {
                                    anchors.fill: parent
                                    name: "warning"
                                    tone: "white"
                                    iconSize: 17
                                }
                            }
                            Text {
                                Layout.fillWidth: true
                                text: qsTranslate("WitchFinder", "没有找到结果")
                                color: "#FFFFFF"
                                font.family: Theme.fontFamily
                                font.pixelSize: 14
                                font.weight: Font.DemiBold
                            }
                        }

                        // ---- running + hover: whole bar cross-fades to amber Cancel (with sheen) ----
                        Rectangle {
                            anchors.fill: parent
                            z: 8
                            radius: actionBar.radius
                            clip: true
                            color: Theme.amber
                            opacity: backend.running && actionMouse.containsMouse && !backend.cancelling ? 1 : 0
                            Behavior on opacity { NumberAnimation { duration: 120 } }

                            Rectangle {
                                id: cancelSheen
                                y: 0
                                width: parent.width * 0.45
                                height: parent.height
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: "#00FFFFFF" }
                                    GradientStop { position: 0.45; color: "#38FFFFFF" }
                                    GradientStop { position: 0.55; color: "#38FFFFFF" }
                                    GradientStop { position: 1.0; color: "#00FFFFFF" }
                                }
                                NumberAnimation on x {
                                    from: -cancelSheen.width * 1.1
                                    to: actionBar.width + cancelSheen.width * 0.15
                                    duration: 2000
                                    loops: Animation.Infinite
                                    easing.type: Easing.InOutQuad
                                    running: backend.running && actionMouse.containsMouse && !backend.cancelling
                                }
                            }

                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 8
                                AppIcon { name: "stop"; tone: "white"; iconSize: 15 }
                                Text {
                                    text: qsTranslate("WitchFinder", "取消")
                                    color: "#FFFFFF"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                            }
                        }

                        // ---- cancel requested but the engine has not stopped yet ----
                        Rectangle {
                            anchors.fill: parent
                            z: 9
                            radius: actionBar.radius
                            clip: true
                            visible: backend.running && backend.cancelling
                            color: Theme.amber

                            Rectangle {
                                id: cancellingSheen
                                y: 0
                                width: parent.width * 0.45
                                height: parent.height
                                gradient: Gradient {
                                    orientation: Gradient.Horizontal
                                    GradientStop { position: 0.0; color: "#00FFFFFF" }
                                    GradientStop { position: 0.45; color: "#38FFFFFF" }
                                    GradientStop { position: 0.55; color: "#38FFFFFF" }
                                    GradientStop { position: 1.0; color: "#00FFFFFF" }
                                }
                                NumberAnimation on x {
                                    from: -cancellingSheen.width * 1.1
                                    to: actionBar.width + cancellingSheen.width * 0.15
                                    duration: 1600
                                    loops: Animation.Infinite
                                    easing.type: Easing.InOutQuad
                                    running: backend.running && backend.cancelling
                                }
                            }

                            RowLayout {
                                anchors.centerIn: parent
                                spacing: 9
                                AppIcon {
                                    name: "refresh"
                                    tone: "white"
                                    iconSize: 15
                                    RotationAnimator on rotation {
                                        from: 0
                                        to: 360
                                        duration: 900
                                        loops: Animation.Infinite
                                        running: backend.running && backend.cancelling
                                    }
                                }
                                Text {
                                    text: qsTranslate("WitchFinder", "正在取消中…")
                                    color: "#FFFFFF"
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                }
                            }
                        }

                        MouseArea {
                            id: actionMouse
                            anchors.fill: parent
                            z: 100
                            hoverEnabled: true
                            cursorShape: (backend.running || backend.canStart || page.emptyResult) ? Qt.PointingHandCursor : Qt.ArrowCursor
                            onClicked: {
                                if (backend.running) {
                                    if (backend.cancelling) return
                                    backend.cancel()
                                } else if (backend.canStart) {
                                    backend.start()
                                }
                            }
                        }
                    }
                    Text {
                        Layout.fillWidth: true
                        text: page.actionHint()
                        color: page.actionHintColor()
                        font.family: Theme.fontFamily
                        font.pixelSize: 9
                        wrapMode: Text.Wrap
                        lineHeight: 1.3
                    }
                }
            }

            // ============================ RIGHT COLUMN ========================
            ColumnLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                Layout.minimumWidth: 0
                spacing: 10

                // ---------- map card ----------
                Rectangle {
                    id: mapCard
                    Layout.fillWidth: true
                    Layout.preferredHeight: Math.max(240, Math.min(420, page.height * 0.50))
                    Layout.minimumHeight: 220
                    color: Theme.surface
                    radius: Theme.radius
                    clip: true
                    border.width: 1
                    border.color: Theme.line

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 14
                            Layout.rightMargin: 8
                            Layout.topMargin: 8
                            Layout.bottomMargin: 7
                            spacing: 7

                            Text {
                                text: qsTranslate("WitchFinder", "地图")
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            StatusPill {
                                text: (page.isBedrock ? "Bedrock · " : "Java · ") + backend.versionLabel
                                tone: "brand"
                            }
                            StatusPill {
                                visible: page.worldTypeUnsupported
                                text: page.worldTypeLabel(backend.worldType)
                                tone: "amber"
                            }
                            StatusPill {
                                visible: page.versionApproximate
                                text: qsTranslate("WitchFinder", "近似")
                                tone: "amber"
                            }
                            Item { Layout.fillWidth: true }

                            RowLayout {
                                visible: mapCard.width >= 480
                                spacing: 4
                                Rectangle { width: 6; height: 6; radius: 3; color: Theme.amberBright; Layout.alignment: Qt.AlignVCenter }
                                Text {
                                    text: page.isBedrock ? qsTranslate("WitchFinder", "覆盖小屋") : qsTranslate("WitchFinder", "命中小屋")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                }
                            }
                            RowLayout {
                                visible: page.isBedrock && mapCard.width >= 480
                                spacing: 4
                                Rectangle {
                                    width: 10
                                    height: 10
                                    radius: 5
                                    color: Theme.alpha(Theme.surface, 0)
                                    border.width: 1.4
                                    border.color: Theme.amberBright
                                    Layout.alignment: Qt.AlignVCenter
                                }
                                Text {
                                    text: qsTranslate("WitchFinder", "覆盖球壳")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                }
                            }
                            RowLayout {
                                visible: mapCard.width >= 480
                                spacing: 4
                                Rectangle {
                                    width: 10
                                    height: 9
                                    radius: 2
                                    color: Theme.alpha(Theme.surface, 0)
                                    border.width: 1.4
                                    border.color: Theme.brand500
                                    Layout.alignment: Qt.AlignVCenter
                                }
                                Text {
                                    text: qsTranslate("WitchFinder", "搜索范围")
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                }
                            }
                            AppButton {
                                text: qsTranslate("WitchFinder", "居中")
                                iconName: "fit"
                                small: true
                                ghost: true
                                onClicked: mapPanel.resetView()
                                ToolTip.visible: hovered
                                ToolTip.text: qsTranslate("WitchFinder", "重置视角：居中显示命中 / 覆盖；无结果时回到搜索中心")
                            }
                        }

                        MapPanel {
                            id: mapPanel
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.bottomMargin: 12
                            Layout.topMargin: 0

                            hits: page.activeHits
                            coverage: page.coverage
                            isBedrock: page.isBedrock
                            javaExact: page.javaExact
                            selectedIndex: page.selectedIndex
                            seed: backend.seed.trim()
                            platform: backend.platform
                            versionId: backend.versionId
                            versionLabel: backend.versionLabel
                            worldType: backend.worldType
                            scopeValid: page.rangeValid
                            searchMinX: page.rangeValid ? backend.searchMinX : page.lastValidScope.minX
                            searchMaxX: page.rangeValid ? backend.searchMaxX : page.lastValidScope.maxX
                            searchMinZ: page.rangeValid ? backend.searchMinZ : page.lastValidScope.minZ
                            searchMaxZ: page.rangeValid ? backend.searchMaxZ : page.lastValidScope.maxZ
                            searchCenterX: page.rangeValid ? backend.searchCenterX : page.lastValidScope.centerX
                            searchCenterZ: page.rangeValid ? backend.searchCenterZ : page.lastValidScope.centerZ
                            regionMinX: page.rangeValid ? backend.regionMinX : page.lastValidScope.regionMinX
                            regionMaxX: page.rangeValid ? backend.regionMaxX : page.lastValidScope.regionMaxX
                            regionMinZ: page.rangeValid ? backend.regionMinZ : page.lastValidScope.regionMinZ
                            regionMaxZ: page.rangeValid ? backend.regionMaxZ : page.lastValidScope.regionMaxZ
                            blockExtent: page.rangeValid ? backend.blockExtent : Math.max(1, page.lastValidScope.maxX - page.lastValidScope.minX + 1, page.lastValidScope.maxZ - page.lastValidScope.minZ + 1)
                            gridColumns: page.rangeValid ? backend.gridColumns : 0
                            regionCount: page.rangeValid ? backend.regionCount : 0
                            running: backend.running
                            cancelling: backend.cancelling
                            phase: backend.phase
                            progress: backend.progress
                            emptyHintText: page.mapEmptyHint()

                            onHitClicked: function(index) { page.selectFromMap(index) }
                        }

                        // biome legend (from backend.biomeGrid; hidden on very short
                        // cards). The slot height depends only on mapCard.height and
                        // whether a seed is present, not on whether tiles have loaded:
                        // the map frame therefore keeps ONE stable height once a seed
                        // is entered instead of jumping when the legend appears.
                        Item {
                            id: biomeLegendSlot
                            visible: mapCard.height >= 320 && mapPanel.seed.length > 0
                            clip: true
                            Layout.fillWidth: true
                            Layout.preferredHeight: visible ? 44 : 0
                            Layout.leftMargin: 14
                            Layout.rightMargin: 12
                            Layout.bottomMargin: visible ? 8 : 0

                            Flow {
                                id: biomeLegendFlow
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                visible: mapPanel.biomeOk && mapPanel.biomeLegend.length > 0
                                clip: true
                                spacing: 8

                                Repeater {
                                    model: mapPanel.biomeLegend
                                    delegate: RowLayout {
                                        spacing: 4
                                        Rectangle {
                                            width: 9
                                            height: 9
                                            radius: 2
                                            color: page.rgbCss(modelData.color)
                                            border.width: 1
                                            border.color: "#40FFFFFF"
                                            Layout.alignment: Qt.AlignVCenter
                                        }
                                        Text {
                                            text: page.biomeLabel(modelData.name)
                                            color: Theme.muted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 9
                                        }
                                    }
                                }
                            }
                        }
                    }
                }

                // ---------- results card ----------
                Rectangle {
                    id: resultsCard
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                    Layout.minimumHeight: 170
                    color: Theme.surface
                    radius: Theme.radius
                    border.width: 1
                    border.color: Theme.line

                    ColumnLayout {
                        anchors.fill: parent
                        spacing: 0

                        // header
                        RowLayout {
                            Layout.fillWidth: true
                            Layout.leftMargin: 14
                            Layout.rightMargin: 12
                            Layout.topMargin: 9
                            Layout.bottomMargin: 7
                            spacing: 7

                            Text {
                                text: qsTranslate("WitchFinder", "结果")
                                color: Theme.ink
                                font.family: Theme.fontFamily
                                font.pixelSize: 13
                                font.weight: Font.DemiBold
                            }
                            StatusPill {
                                text: page.countPillText()
                                tone: page.countPillTone()
                            }
                            Text {
                                Layout.fillWidth: true
                                Layout.minimumWidth: 0
                                horizontalAlignment: Text.AlignRight
                                text: page.resultsHint()
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                elide: Text.ElideRight
                            }
                        }

                        // cancelled / failed notice
                        Rectangle {
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.bottomMargin: 6
                            visible: (backend.phase === "cancelled" || backend.phase === "failed")
                            height: 28
                            radius: 8
                            color: page.noticeBg()
                            border.width: 1
                            border.color: page.noticeBorder()

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 9
                                anchors.rightMargin: 9
                                spacing: 6
                                AppIcon {
                                    name: backend.phase === "failed" ? "warning" : "info"
                                    iconSize: 12
                                    tone: "auto"
                                }
                                Text {
                                    Layout.fillWidth: true
                                    text: page.noticeText()
                                    color: page.noticeFg()
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 10
                                    elide: Text.ElideRight
                                }
                            }
                        }

                        // ============ Bedrock: best coverage plan ============
                        Rectangle {
                            visible: page.isBedrock && page.covValid
                            Layout.fillWidth: true
                            Layout.leftMargin: 12
                            Layout.rightMargin: 12
                            Layout.topMargin: 1
                            Layout.bottomMargin: 6
                            Layout.preferredHeight: covCol.implicitHeight + 22
                            radius: 10
                            color: Theme.brand50
                            border.width: 1
                            border.color: Theme.lineStrong

                            ColumnLayout {
                                id: covCol
                                anchors.left: parent.left
                                anchors.right: parent.right
                                anchors.top: parent.top
                                anchors.leftMargin: 12
                                anchors.rightMargin: 10
                                anchors.topMargin: 10
                                spacing: 6

                                RowLayout {
                                    Layout.fillWidth: true
                                    spacing: 8

                                    ColumnLayout {
                                        spacing: 1
                                        RowLayout {
                                            spacing: 4
                                            Text {
                                                text: qsTranslate("WitchFinder", "覆盖")
                                                color: Theme.muted
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 10
                                            }
                                            Text {
                                                text: String(page.coveredCount)
                                                color: Theme.brandText
                                                font.family: Theme.monoFamily
                                                font.pixelSize: 23
                                                font.weight: Font.DemiBold
                                            }
                                            Text {
                                                text: qsTranslate("WitchFinder", "座小屋")
                                                color: Theme.muted
                                                font.family: Theme.fontFamily
                                                font.pixelSize: 10
                                            }
                                        }
                                        Text {
                                            text: qsTranslate("WitchFinder", "范围内共扫到 %1 座沼泽小屋").arg(page.totalHuts)
                                            color: Theme.muted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 9
                                        }
                                    }
                                    Item { Layout.fillWidth: true }
                                    ColumnLayout {
                                        spacing: 2

                                        Text {
                                            Layout.alignment: Qt.AlignRight
                                            text: qsTranslate("WitchFinder", "建议 AFK 中心")
                                            color: Theme.muted
                                            font.family: Theme.fontFamily
                                            font.pixelSize: 9
                                        }
                                        RowLayout {
                                            spacing: 6
                                            Text {
                                                text: "X " + page.fmtInt(page.coverage.centerX) + "  Z " + page.fmtInt(page.coverage.centerZ)
                                                color: Theme.ink
                                                font.family: Theme.monoFamily
                                                font.pixelSize: 11
                                                font.weight: Font.DemiBold
                                            }
                                            AppButton {
                                                text: qsTranslate("WitchFinder", "复制 /tp")
                                                iconName: "copy"
                                                small: true
                                                onClicked: page.copyAfkCenter()
                                                ToolTip.visible: hovered
                                                ToolTip.text: page.tpAfk() + qsTranslate("WitchFinder", " · Y 使用 ~（保持当前高度）")
                                            }
                                        }
                                    }
                                }

                                Text {
                                    Layout.fillWidth: true
                                    text: page.coverageShellLine()
                                    color: Theme.ink2
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.35
                                }
                            }
                        }

                        // ============ Java column header ============
                        RowLayout {
                            visible: !page.isBedrock && page.hitCount > 0
                            Layout.fillWidth: true
                            Layout.leftMargin: 16
                            Layout.rightMargin: 14
                            Layout.topMargin: 1
                            Layout.bottomMargin: 4
                            spacing: 8

                            Text {
                                Layout.preferredWidth: page.colRank
                                text: qsTranslate("WitchFinder", "排名")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                            }
                            Text {
                                Layout.fillWidth: true
                                text: page.javaExact
                                      ? qsTranslate("WitchFinder", "小屋精确坐标 (X / 精确 Y / Z)")
                                      : qsTranslate("WitchFinder", "小屋估算坐标 (X / 估算 Y / Z)")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.preferredWidth: page.colDist
                                text: qsTranslate("WitchFinder", "距中心")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                horizontalAlignment: Text.AlignRight
                                elide: Text.ElideRight
                            }
                            Text {
                                visible: !page.compactCols
                                Layout.preferredWidth: 48
                                text: qsTranslate("WitchFinder", "精度")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                horizontalAlignment: Text.AlignHCenter
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.preferredWidth: page.colTp
                                text: "/tp"
                                color: Theme.muted
                                font.family: Theme.monoFamily
                                font.pixelSize: 9
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }

                        Rectangle {
                            visible: !page.isBedrock && page.hitCount > 0
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            height: 1
                            color: Theme.line
                            opacity: 0.8
                        }

                        // ============ Bedrock column header ============
                        RowLayout {
                            visible: page.isBedrock && page.covValid
                            Layout.fillWidth: true
                            Layout.leftMargin: 16
                            Layout.rightMargin: 14
                            Layout.topMargin: 1
                            Layout.bottomMargin: 4
                            spacing: 8

                            Text {
                                Layout.preferredWidth: page.colRank
                                text: qsTranslate("WitchFinder", "排名")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                            }
                            Text {
                                Layout.fillWidth: true
                                text: qsTranslate("WitchFinder", "覆盖小屋坐标 (X / Z)")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.preferredWidth: page.colDist
                                text: qsTranslate("WitchFinder", "距 AFK")
                                color: Theme.muted
                                font.family: Theme.fontFamily
                                font.pixelSize: 9
                                horizontalAlignment: Text.AlignRight
                                elide: Text.ElideRight
                            }
                            Text {
                                Layout.preferredWidth: page.colTp
                                text: "/tp"
                                color: Theme.muted
                                font.family: Theme.monoFamily
                                font.pixelSize: 9
                                horizontalAlignment: Text.AlignHCenter
                            }
                        }

                        Rectangle {
                            visible: page.isBedrock && page.covValid
                            Layout.fillWidth: true
                            Layout.leftMargin: 10
                            Layout.rightMargin: 10
                            height: 1
                            color: Theme.line
                            opacity: 0.8
                        }

                        // ============ Java rows ============
                        ListView {
                            id: resultList
                            visible: !page.isBedrock && page.hitCount > 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.leftMargin: 6
                            Layout.rightMargin: 6
                            Layout.topMargin: 3
                            Layout.bottomMargin: 3
                            clip: true
                            spacing: 1
                            model: page.activeHits
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

                            delegate: Rectangle {
                                id: hitRow
                                width: ListView.view ? ListView.view.width : 0
                                height: 40
                                radius: 8
                                color: index === page.selectedIndex ? Theme.brand50
                                                                    : (rowMouse.containsMouse ? Theme.surface2 : Theme.surface)
                                Behavior on color { ColorAnimation { duration: Theme.motionFast } }

                                Rectangle {
                                    visible: index === page.selectedIndex
                                    anchors.left: parent.left
                                    anchors.leftMargin: 1
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: 22
                                    radius: 2
                                    color: Theme.brand600
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 8
                                    spacing: 8

                                    Text {
                                        Layout.preferredWidth: page.colRank - 10
                                        text: "#" + modelData.rank
                                        color: index === page.selectedIndex ? Theme.brandText : Theme.muted
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 10
                                        font.weight: index === page.selectedIndex ? Font.DemiBold : Font.Normal
                                    }

                                    // X / 估算 Y / Z
                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5

                                        Text {
                                            text: "X"
                                            color: Theme.faint
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 9
                                        }
                                        Text {
                                            text: page.fmtInt(modelData.x)
                                            color: Theme.ink
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                        }
                                        Rectangle {
                                            width: 48
                                            height: 22
                                            radius: 6
                                            color: page.javaExact ? Theme.brand50 : Theme.amberSoft
                                            border.width: 1
                                            border.color: page.javaExact ? Theme.alpha(Theme.brand500, 0.36)
                                                                         : Theme.alpha(Theme.amber, 0.36)
                                            Text {
                                                anchors.centerIn: parent
                                                text: "Y " + modelData.approxY
                                                color: page.javaExact ? Theme.brandText : Theme.amber
                                                font.family: Theme.monoFamily
                                                font.pixelSize: 10
                                                font.weight: Font.DemiBold
                                            }
                                        }
                                        Text {
                                            text: "Z"
                                            color: Theme.faint
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 9
                                        }
                                        Text {
                                            text: page.fmtInt(modelData.z)
                                            color: Theme.ink
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Text {
                                        Layout.preferredWidth: page.colDist - 8
                                        text: page.fmtInt(modelData.distance) + qsTranslate("WitchFinder", " 格")
                                        color: Theme.ink2
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 10
                                        horizontalAlignment: Text.AlignRight
                                    }

                                    Item {
                                        visible: !page.compactCols
                                        Layout.preferredWidth: 48
                                        Layout.preferredHeight: 22
                                        StatusPill {
                                            anchors.centerIn: parent
                                            text: page.javaExact ? qsTranslate("WitchFinder", "精确")
                                                                 : qsTranslate("WitchFinder", "估算")
                                            tone: page.javaExact ? "brand" : "amber"
                                        }
                                    }
                                    // copy /tp chip
                                    Item {
                                        Layout.preferredWidth: page.colTp
                                        Layout.preferredHeight: 24

                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: page.compactCols ? 46 : 58
                                            height: 24
                                            radius: 6
                                            color: copyMouse.containsMouse ? Theme.brand100 : Theme.surface2
                                            border.width: 1
                                            border.color: copyMouse.containsMouse ? Theme.alpha(Theme.brand500, 0.5) : Theme.line
                                            Behavior on color { ColorAnimation { duration: Theme.motionFast } }

                                            RowLayout {
                                                anchors.centerIn: parent
                                                spacing: 3
                                                AppIcon { name: "copy"; iconSize: 10; tone: "auto"; opacity: 0.8 }
                                                Text {
                                                    text: page.compactCols ? qsTranslate("WitchFinder", "复制")
                                                                           : qsTranslate("WitchFinder", "复制 /tp")
                                                    color: copyMouse.containsMouse ? Theme.brandText : Theme.ink2
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 9
                                                    font.weight: Font.DemiBold
                                                }
                                            }
                                            MouseArea {
                                                id: copyMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    page.activateRow(index)
                                                    page.copyRow(modelData)
                                                }
                                            }
                                            ToolTip.visible: copyMouse.containsMouse
                                            ToolTip.text: page.tpOfRow(modelData) + qsTranslate("WitchFinder", " · 点击复制")
                                        }
                                    }
                                }

                                MouseArea {
                                    id: rowMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    z: -1
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: page.activateRow(index)
                                }

                                Rectangle {
                                    visible: index < page.hitCount - 1
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    height: 1
                                    color: Theme.line
                                    opacity: 0.55
                                }
                            }
                        }

                        // ============ Bedrock covered-hut rows ============
                        ListView {
                            id: bedrockList
                            visible: page.isBedrock && page.covValid
                            Layout.fillWidth: true
                            Layout.fillHeight: true
                            Layout.leftMargin: 6
                            Layout.rightMargin: 6
                            Layout.topMargin: 3
                            Layout.bottomMargin: 3
                            clip: true
                            spacing: 1
                            model: page.covHuts
                            boundsBehavior: Flickable.StopAtBounds
                            ScrollBar.vertical: AppScrollBar { policy: ScrollBar.AsNeeded }

                            delegate: Rectangle {
                                id: brRow
                                width: ListView.view ? ListView.view.width : 0
                                height: 40
                                radius: 8
                                color: index === page.selectedIndex ? Theme.brand50
                                                                    : (brMouse.containsMouse ? Theme.surface2 : Theme.surface)
                                Behavior on color { ColorAnimation { duration: Theme.motionFast } }

                                Rectangle {
                                    visible: index === page.selectedIndex
                                    anchors.left: parent.left
                                    anchors.leftMargin: 1
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 3
                                    height: 22
                                    radius: 2
                                    color: Theme.brand600
                                }

                                RowLayout {
                                    anchors.fill: parent
                                    anchors.leftMargin: 10
                                    anchors.rightMargin: 8
                                    spacing: 8

                                    Text {
                                        Layout.preferredWidth: page.colRank - 10
                                        text: "#" + (index + 1)
                                        color: index === page.selectedIndex ? Theme.brandText : Theme.muted
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 10
                                        font.weight: index === page.selectedIndex ? Font.DemiBold : Font.Normal
                                    }

                                    RowLayout {
                                        Layout.fillWidth: true
                                        spacing: 5

                                        Text {
                                            text: "X"
                                            color: Theme.faint
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 9
                                        }
                                        Text {
                                            text: page.fmtInt(modelData.x)
                                            color: Theme.ink
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                        }
                                        Text {
                                            text: "Z"
                                            color: Theme.faint
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 9
                                        }
                                        Text {
                                            text: page.fmtInt(modelData.z)
                                            color: Theme.ink
                                            font.family: Theme.monoFamily
                                            font.pixelSize: 11
                                            font.weight: Font.Medium
                                            elide: Text.ElideRight
                                            Layout.fillWidth: true
                                        }
                                    }

                                    Text {
                                        Layout.preferredWidth: page.colDist - 8
                                        text: page.fmtInt(modelData.dist) + qsTranslate("WitchFinder", " 格")
                                        color: Theme.ink2
                                        font.family: Theme.monoFamily
                                        font.pixelSize: 10
                                        horizontalAlignment: Text.AlignRight
                                    }

                                    Item {
                                        Layout.preferredWidth: page.colTp
                                        Layout.preferredHeight: 24

                                        Rectangle {
                                            anchors.centerIn: parent
                                            width: page.compactCols ? 46 : 58
                                            height: 24
                                            radius: 6
                                            color: brCopyMouse.containsMouse ? Theme.brand100 : Theme.surface2
                                            border.width: 1
                                            border.color: brCopyMouse.containsMouse ? Theme.alpha(Theme.brand500, 0.5) : Theme.line
                                            Behavior on color { ColorAnimation { duration: Theme.motionFast } }

                                            RowLayout {
                                                anchors.centerIn: parent
                                                spacing: 3
                                                AppIcon { name: "copy"; iconSize: 10; tone: "auto"; opacity: 0.8 }
                                                Text {
                                                    text: page.compactCols ? qsTranslate("WitchFinder", "复制")
                                                                           : qsTranslate("WitchFinder", "复制 /tp")
                                                    color: brCopyMouse.containsMouse ? Theme.brandText : Theme.ink2
                                                    font.family: Theme.fontFamily
                                                    font.pixelSize: 9
                                                    font.weight: Font.DemiBold
                                                }
                                            }
                                            MouseArea {
                                                id: brCopyMouse
                                                anchors.fill: parent
                                                hoverEnabled: true
                                                cursorShape: Qt.PointingHandCursor
                                                onClicked: {
                                                    page.activateRow(index)
                                                    page.copyRow(modelData)
                                                }
                                            }
                                            ToolTip.visible: brCopyMouse.containsMouse
                                            ToolTip.text: page.tpOfRow(modelData) + qsTranslate("WitchFinder", " · 点击复制")
                                        }
                                    }
                                }

                                MouseArea {
                                    id: brMouse
                                    anchors.fill: parent
                                    hoverEnabled: true
                                    z: -1
                                    cursorShape: Qt.PointingHandCursor
                                    onClicked: page.activateRow(index)
                                }

                                Rectangle {
                                    visible: index < page.covHuts.length - 1
                                    anchors.left: parent.left
                                    anchors.right: parent.right
                                    anchors.bottom: parent.bottom
                                    anchors.leftMargin: 12
                                    anchors.rightMargin: 12
                                    height: 1
                                    color: Theme.line
                                    opacity: 0.55
                                }
                            }
                        }

                        // ============ empty state (both platforms) ============
                        Item {
                            visible: page.rowCount === 0
                            Layout.fillWidth: true
                            Layout.fillHeight: true

                            Column {
                                anchors.centerIn: parent
                                width: Math.min(parent.width - 44, 430)
                                spacing: 7

                                Rectangle {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: 54
                                    height: 54
                                    radius: 17
                                    color: Theme.alpha(page.emptyAccent(), 0.10)
                                    border.width: 1
                                    border.color: Theme.alpha(page.emptyAccent(), 0.30)

                                    AppIcon {
                                        anchors.centerIn: parent
                                        name: page.emptyIconName()
                                        iconSize: 24
                                        tone: "auto"
                                        RotationAnimator on rotation {
                                            from: 0
                                            to: 360
                                            duration: 1000
                                            loops: Animation.Infinite
                                            running: backend.running
                                        }
                                    }
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    text: page.emptyTitle()
                                    color: Theme.ink2
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 13
                                    font.weight: Font.DemiBold
                                    wrapMode: Text.Wrap
                                }
                                Text {
                                    anchors.horizontalCenter: parent.horizontalCenter
                                    width: parent.width
                                    horizontalAlignment: Text.AlignHCenter
                                    text: page.emptySub()
                                    color: Theme.muted
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 10
                                    wrapMode: Text.Wrap
                                    lineHeight: 1.4
                                }
                            }
                        }

                        // selected candidate detail strip
                        Rectangle {
                            visible: page.rowCount > 0 && resultsCard.height >= 230
                            Layout.fillWidth: true
                            Layout.leftMargin: 8
                            Layout.rightMargin: 8
                            Layout.topMargin: 3
                            Layout.bottomMargin: 8
                            Layout.preferredHeight: 40
                            radius: 9
                            color: Theme.surface2
                            border.width: 1
                            border.color: Theme.line

                            RowLayout {
                                anchors.fill: parent
                                anchors.leftMargin: 10
                                anchors.rightMargin: 7
                                spacing: 7

                                AppIcon { name: "target"; iconSize: 13; tone: "auto"; opacity: 0.8; Layout.alignment: Qt.AlignVCenter }
                                Text {
                                    Layout.fillWidth: true
                                    text: page.selectionSummary()
                                    color: Theme.ink2
                                    font.family: Theme.fontFamily
                                    font.pixelSize: 9
                                    elide: Text.ElideRight
                                }
                                AppButton {
                                    visible: page.isBedrock
                                    text: qsTranslate("WitchFinder", "复制 /tp")
                                    iconName: "copy"
                                    small: true
                                    onClicked: page.copyRow(page.selectedRow())
                                    ToolTip.visible: hovered
                                    ToolTip.text: page.tpOfRow(page.selectedRow()) + qsTranslate("WitchFinder", " · Y 使用 ~（保持当前高度）")
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    // =============================== overlays ================================
    MoreOptionsOverlay {
        id: moreOptionsOverlay
        parent: Overlay.overlay
        anchors.fill: parent
    }
    LowYConditionOverlay {
        id: lowYOverlay
        parent: Overlay.overlay
        anchors.fill: parent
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
