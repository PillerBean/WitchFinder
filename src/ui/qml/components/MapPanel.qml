import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import WitchFinder

// World map panel.
//  - Java: amber markers for low-Y candidate hits.
//  - Bedrock: spawn-shell rings around the suggested AFK centre + covered huts.
//  - Background: real biome colours from backend.biomeGrid() for the current
//    view (debounced + signature cached), with a dark veil so grid, search
//    frame and markers stay readable. Falls back to the plum backdrop when
//    there is no seed or the grid is unavailable.
// The view follows the effective (clipped) search rectangle; it no longer
// assumes a fixed origin-centred 524,288-block square. The plot fills the map
// card content rectangle (the caller insets MapPanel ~12px from the card
// edges): a wide rectangle with Z as the base span and X = Z * plot aspect,
// so world geometry keeps a uniform scale (circles stay circles).
Item {
    id: root
    clip: true

    // ---- data ----
    property var hits: []            // Java: [{rank, approxY, x, z, ...}]
    property var coverage: ({})      // Bedrock: {valid,count,centerX,centerZ,huts,...}
    property bool isBedrock: false
    property bool javaExact: false   // Java third-party exact tier: label Y as exact
    property int selectedIndex: -1
    property string seed: ""
    property int platform: 0
    property int mode: 0
    property int versionId: 0
    property string versionLabel: ""
    property int worldType: 0       // 0 default, 1 large biomes, 2 single swamp, 3 amplified (default biomes); map + search

    // ---- effective search scope (clipped, block coordinates, inclusive) ----
    property int searchMinX: -262144
    property int searchMaxX: 262144
    property int searchMinZ: -262144
    property int searchMaxZ: 262144
    property int searchCenterX: 0
    property int searchCenterZ: 0
    property int regionMinX: -512
    property int regionMaxX: 512
    property int regionMinZ: -512
    property int regionMaxZ: 512
    property int blockExtent: 524288
    property int gridColumns: 0
    property int regionCount: 0
    property bool scopeValid: true

    // ---- session ----
    property bool running: false
    property bool cancelling: false
    property string phase: "idle"
    property real progress: 0.0
    property string emptyHintText: ""

    // ---- view state: absolute px/block zoom (fixed 0.5–8, no fit) ----
    property real viewScale: 1.0
    property real viewCenterX: 0.0
    property real viewCenterZ: 0.0
    property real pulse: 0.0
    readonly property real minViewScale: 0.5
    readonly property real maxViewScale: 8.0

    // Plot rectangle inside MapPanel: the single geometry source for painting,
    // pointer mapping and hit-testing. The plot fills the whole panel (no
    // 4px vertical inset); the Canvas and MouseArea below cover exactly this
    // rect and the caller insets MapPanel inside the rounded mapCard. The
    // rounded frame silhouette reuses Theme.radius (same as mapCard.radius).
    readonly property real plotX: 0.0
    readonly property real plotY: 0.0
    readonly property real plotW: Math.max(1, root.width)
    readonly property real plotH: Math.max(1, root.height)
    readonly property real aspect: root.plotW / Math.max(1, root.plotH)
    readonly property bool plotReady: root.plotW > 120 && root.plotH > 90
    readonly property real frameRadius: Theme.radius

    readonly property real curSpanZ: root.plotH / Math.max(0.01, root.viewScale)
    readonly property real curSpanX: root.curSpanZ * root.aspect
    readonly property real curCX: root.viewCenterX
    readonly property real curCZ: root.viewCenterZ
    readonly property bool atMinScale: root.viewScale <= root.minViewScale * 1.001
    readonly property bool atMaxScale: root.viewScale >= root.maxViewScale * 0.999
    // Uniform absolute pixels-per-block used for both axes (no stretching).
    readonly property real pxPerBlock: root.viewScale
    readonly property real worldEdge: 29999984

    // ---- markers / coverage shortcuts ----
    readonly property var covHuts: (root.coverage && root.coverage.valid && root.coverage.huts) ? root.coverage.huts : []
    readonly property bool covValid: root.isBedrock && root.coverage !== undefined && root.coverage !== null
                                       && root.coverage.valid === true && root.covHuts.length > 0

    // ---- biome layer: world-aligned tiles in a bounded LRU cache ----
    readonly property int tileCells: 48
    property bool biomeOk: false
    property var biomeLegend: []
    property var visibleTiles: []
    property var tileCache: ({})
    property var tileLru: []
    property var tileFailed: ({})
    property int biomeCacheCount: 0
    property int biomeFetches: 0
    property int biomeCacheHits: 0

    signal hitClicked(int index)

    // ---------------------------------------------------------------- helpers
    function clamp(v, lo, hi) { return Math.max(lo, Math.min(hi, v)) }

    function fmtInt(v) {
        const n = Math.round(Number(v))
        return String(n).replace(/\B(?=(\d{3})+(?!\d))/g, ",")
    }

    function rgbCss(v) {
        const n = Number(v) & 0xFFFFFF
        return "#" + ("000000" + n.toString(16)).slice(-6)
    }

    function rgba(v, a) {
        const n = Number(v) & 0xFFFFFF
        return "rgba(" + ((n >> 16) & 255) + "," + ((n >> 8) & 255) + "," + (n & 255) + "," + a + ")"
    }

    function worldToX(wx) {
        return root.plotX + root.plotW / 2 + (wx - root.curCX) * root.pxPerBlock
    }

    function worldToY(wz) {
        return root.plotY + root.plotH / 2 + (wz - root.curCZ) * root.pxPerBlock
    }

    function clampView() {
        const s = root.clamp(root.viewScale, root.minViewScale, root.maxViewScale)
        const spanZ = root.plotH / Math.max(0.01, s)
        const hx = spanZ * root.aspect / 2
        const hz = spanZ / 2
        const limX = root.worldEdge - hx
        const limZ = root.worldEdge - hz
        const cx = limX > 0 ? root.clamp(root.curCX, -limX, limX) : 0
        const cz = limZ > 0 ? root.clamp(root.curCZ, -limZ, limZ) : 0
        root.viewScale = s
        root.viewCenterX = cx
        root.viewCenterZ = cz
    }

    function resetView() {
        // Centre: Bedrock coverage AFK (if valid), else selected/first Java hit,
        // else the search centre. Always 1.0 px/block (local view, not fit).
        root.viewScale = 1.0
        let cx = root.searchCenterX
        let cz = root.searchCenterZ
        if (root.isBedrock) {
            if (root.covValid) {
                cx = root.coverage.centerX
                cz = root.coverage.centerZ
            }
        } else if (root.hits && root.hits.length > 0) {
            const idx = (root.selectedIndex >= 0 && root.selectedIndex < root.hits.length)
                        ? root.selectedIndex : 0
            const h = root.hits[idx]
            if (h) { cx = h.x; cz = h.z }
        }
        root.viewCenterX = cx
        root.viewCenterZ = cz
        root.clampView()
    }

    function focusHits() {
        if (root.isBedrock) { root.focusCoverage(); return }
        if (!root.hits || root.hits.length === 0) { root.resetView(); return }
        const idx = (root.selectedIndex >= 0 && root.selectedIndex < root.hits.length)
                    ? root.selectedIndex : 0
        const h = root.hits[idx]
        root.viewScale = 1.0
        root.viewCenterX = h.x
        root.viewCenterZ = h.z
        root.clampView()
    }

    function focusCoverage() {
        if (!root.covValid) { root.resetView(); return }
        const c = root.coverage
        const outer = Number(c.outerRadius) || 128
        root.viewScale = root.clamp(root.plotH / Math.max(outer * 2 * 1.7, 420), root.minViewScale, root.maxViewScale)
        root.viewCenterX = c.centerX
        root.viewCenterZ = c.centerZ
        root.clampView()
    }

    // Clicking a result row calls this: Java jumps to the selected hit,
    // Bedrock jumps to the selected covered hut (falls back to coverage fit).
    function focusSelection() {
        if (root.isBedrock) {
            if (!root.covValid) { root.resetView(); return }
            const idx = (root.selectedIndex >= 0 && root.selectedIndex < root.covHuts.length)
                        ? root.selectedIndex : 0
            const h = root.covHuts[idx]
            if (h && h.x !== undefined && h.z !== undefined) {
                root.viewScale = 1.0
                root.viewCenterX = h.x
                root.viewCenterZ = h.z
                root.clampView()
                return
            }
            root.focusCoverage()
            return
        }
        root.focusHits()
    }

    function zoomBy(factor) {
        const cur = root.viewScale
        const target = root.clamp(cur * factor, root.minViewScale, root.maxViewScale)
        if (Math.abs(target - cur) <= cur * 0.0001) return
        root.viewScale = target
        root.clampView()
    }

    function panByPixels(dx, dy) {
        root.viewCenterX = root.curCX - dx / root.plotW * root.curSpanX
        root.viewCenterZ = root.curCZ - dy / root.plotH * root.curSpanZ
        root.clampView()
    }

    function hitIndexAt(mx, my) {
        let n = 0
        let getter = null
        if (root.isBedrock) {
            if (!root.covValid) return -1
            n = root.covHuts.length
            getter = function(i) { return root.covHuts[i] }
        } else {
            if (!root.hits) return -1
            n = root.hits.length
            getter = function(i) { return root.hits[i] }
        }
        let best = -1
        let bestD = 15 * 15
        for (let i = 0; i < n; ++i) {
            const h = getter(i)
            const dx = root.worldToX(h.x) - mx
            const dy = root.worldToY(h.z) - my
            const d = dx * dx + dy * dy
            if (d < bestD) { bestD = d; best = i }
        }
        return best
    }

    // ---- biome tiles: world-aligned sampling + bounded LRU (64 tiles) --------
    function cellBlocksFor(scale) {
        const cells = [1, 2, 4, 8]
        for (let i = 0; i < cells.length; ++i) {
            if (cells[i] * scale >= 3.5 - 1e-9) return cells[i]
        }
        return 8
    }

    function clearBiome() {
        root.biomeOk = false
        root.visibleTiles = []
        root.biomeLegend = []
        root.tileCache = ({})
        root.tileLru = []
        root.tileFailed = ({})
        root.biomeCacheCount = 0
        root.biomeFetches = 0
        root.biomeCacheHits = 0
        biomeCanvas.requestPaint()
        canvas.requestPaint()
    }

    function resetBiome() {
        root.clearBiome()
    }

    function scheduleBiome() {
        if (root.width <= 40 || root.height <= 40) return
        biomeTimer.restart()
    }

    function touchLru(key) {
        const i = root.tileLru.indexOf(key)
        if (i >= 0) root.tileLru.splice(i, 1)
        root.tileLru.push(key)
        while (root.tileLru.length > 64) {
            const old = root.tileLru.shift()
            if (old !== key && root.tileCache[old] !== undefined) delete root.tileCache[old]
        }
        root.biomeCacheCount = Object.keys(root.tileCache).length
    }

    function makeTile(key, res, x0, z0, x1, z1, cols, rows) {
        const colors = res.colors
        const cssMap = {}
        const css = new Array(colors.length)
        for (let i = 0; i < colors.length; ++i) {
            const c = Number(colors[i]) & 0xFFFFFF
            let s = cssMap[c]
            if (s === undefined) { s = root.rgbCss(c); cssMap[c] = s }
            css[i] = s
        }
        return {
            key: key,
            x0: res.x0 !== undefined ? Number(res.x0) : x0,
            z0: res.z0 !== undefined ? Number(res.z0) : z0,
            x1: res.x1 !== undefined ? Number(res.x1) : x1,
            z1: res.z1 !== undefined ? Number(res.z1) : z1,
            cols: res.cols !== undefined ? Number(res.cols) : cols,
            rows: res.rows !== undefined ? Number(res.rows) : rows,
            colors: colors,
            css: css,
            cssMap: cssMap,
            legendAll: res.legendAll ? res.legendAll : (res.legend ? res.legend : [])
        }
    }

    function loadBiome() {
        if (root.width <= 40 || root.height <= 40 || root.seed.length === 0
                || root.searchMaxX < root.searchMinX) {
            root.clearBiome()
            return
        }
        const cell = root.cellBlocksFor(root.viewScale)
        const tileBlocks = root.tileCells * cell
        const spanX = root.curSpanX
        const spanZ = root.curSpanZ
        const viewLeft = root.curCX - spanX / 2
        const viewRight = root.curCX + spanX / 2
        const viewTop = root.curCZ - spanZ / 2
        const viewBottom = root.curCZ + spanZ / 2
        const tx0 = Math.floor(viewLeft / tileBlocks)
        const tx1 = Math.floor((viewRight - 1e-6) / tileBlocks)
        const tz0 = Math.floor(viewTop / tileBlocks)
        const tz1 = Math.floor((viewBottom - 1e-6) / tileBlocks)
        const prefix = [root.seed, root.platform, root.versionId, root.worldType, cell].join("|")
        const keys = []
        for (let tz = tz0; tz <= tz1; ++tz) {
            for (let tx = tx0; tx <= tx1; ++tx) {
                const bx0 = tx * tileBlocks
                const bx1 = bx0 + tileBlocks - 1
                const bz0 = tz * tileBlocks
                const bz1 = bz0 + tileBlocks - 1
                if (bx1 < -root.worldEdge || bx0 > root.worldEdge
                        || bz1 < -root.worldEdge || bz0 > root.worldEdge) continue
                const key = prefix + "|" + tx + "|" + tz
                keys.push(key)
                if (root.tileCache[key] !== undefined) {
                    root.biomeCacheHits = root.biomeCacheHits + 1
                    root.touchLru(key)
                    continue
                }
                if (root.tileFailed[key] === true) continue
                const cx0 = Math.max(bx0, -root.worldEdge)
                const cx1 = Math.min(bx1, root.worldEdge)
                const cz0 = Math.max(bz0, -root.worldEdge)
                const cz1 = Math.min(bz1, root.worldEdge)
                const cols = Math.max(1, Math.ceil((cx1 - cx0 + 1) / cell))
                const rows = Math.max(1, Math.ceil((cz1 - cz0 + 1) / cell))
                let res = null
                try {
                    res = backend.biomeGrid(cx0, cz0, cx1, cz1, cols, rows)
                } catch (e) {
                    res = null
                }
                root.biomeFetches = root.biomeFetches + 1
                if (res && res.ok === true && res.colors && res.colors.length > 0) {
                    root.tileCache[key] = root.makeTile(key, res, cx0, cz0, cx1, cz1, cols, rows)
                    root.touchLru(key)
                } else {
                    root.tileFailed[key] = true
                }
            }
        }
        // Keep old visibleTiles painted while loading; swap once the viewport's
        // requested tiles are ready (or the ready subset if some failed).
        const ready = []
        const agg = {}
        for (let i = 0; i < keys.length; ++i) {
            const t = root.tileCache[keys[i]]
            if (t === undefined) continue
            ready.push(t)
            for (let j = 0; j < t.legendAll.length; ++j) {
                const e = t.legendAll[j]
                if (agg[e.id] === undefined) {
                    agg[e.id] = { id: e.id, name: e.name, color: e.color, cells: 0 }
                }
                agg[e.id].cells += Number(e.cells) || 0
            }
        }
        if (ready.length === 0) {
            biomeCanvas.requestPaint()
            canvas.requestPaint()
            return
        }
        const all = []
        for (let id in agg) all.push(agg[id])
        all.sort(function(a, b) {
            if (b.cells !== a.cells) return b.cells - a.cells
            if (a.name < b.name) return -1
            if (a.name > b.name) return 1
            return a.id - b.id
        })
        root.visibleTiles = ready
        root.biomeLegend = all.slice(0, 8)
        root.biomeOk = true
        root.biomeCacheCount = Object.keys(root.tileCache).length
        biomeCanvas.requestPaint()
        canvas.requestPaint()
    }

    function noteViewChanged() {
        biomeCanvas.requestPaint()
        canvas.requestPaint()
        root.scheduleBiome()
    }

    function handleResize() {
        if (root.width <= 40 || root.height <= 40) return
        root.clampView()
        root.noteViewChanged()
    }

    // ---- Canvas --------------------------------------------------------------
    Canvas {
        id: biomeCanvas
        x: root.plotX
        y: root.plotY
        width: root.plotW
        height: root.plotH
        visible: root.biomeOk
        antialiasing: true
        renderStrategy: Canvas.Immediate
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            root.paintBiome(ctx)
        }
    }

    Canvas {
        id: canvas
        x: root.plotX
        y: root.plotY
        width: root.plotW
        height: root.plotH
        antialiasing: true
        renderStrategy: Canvas.Immediate
        onWidthChanged: requestPaint()
        onHeightChanged: requestPaint()
        onPaint: {
            const ctx = getContext("2d")
            root.paintMap(ctx)
        }
    }

    MouseArea {
        id: mapMouse
        x: root.plotX
        y: root.plotY
        width: root.plotW
        height: root.plotH
        acceptedButtons: Qt.LeftButton
        hoverEnabled: true
        property real pressX: 0
        property real pressY: 0
        property real lastX: 0
        property real lastY: 0
        property bool dragging: false

        onPressed: (mouse) => {
            pressX = mouse.x
            pressY = mouse.y
            lastX = mouse.x
            lastY = mouse.y
            dragging = false
        }
        onPositionChanged: (mouse) => {
            if (!pressed) {
                cursorShape = root.hitIndexAt(mouse.x, mouse.y) >= 0
                              ? Qt.PointingHandCursor
                              : Qt.OpenHandCursor
                return
            }
            if (Math.abs(mouse.x - pressX) + Math.abs(mouse.y - pressY) > 4) dragging = true
            if (dragging) {
                root.panByPixels(mouse.x - lastX, mouse.y - lastY)
                lastX = mouse.x
                lastY = mouse.y
            }
        }
        onReleased: (mouse) => {
            if (!dragging) {
                const idx = root.hitIndexAt(mouse.x, mouse.y)
                if (idx >= 0) root.hitClicked(idx)
            }
            dragging = false
        }
        onWheel: (wheel) => {
            const step = wheel.angleDelta.y > 0 ? 1.25 : (1 / 1.25)
            root.zoomBy(step)
            wheel.accepted = true
        }
    }

    // ---- change handlers -----------------------------------------------------
    onHitsChanged: canvas.requestPaint()
    onCoverageChanged: canvas.requestPaint()
    onSelectedIndexChanged: canvas.requestPaint()
    onSeedChanged: {
        root.resetBiome()
        root.scheduleBiome()
    }
    onPlatformChanged: {
        root.resetBiome()
        root.scheduleBiome()
    }
    onVersionIdChanged: {
        root.resetBiome()
        root.scheduleBiome()
    }
    onWorldTypeChanged: {
        root.resetBiome()
        root.scheduleBiome()
    }
    onModeChanged: canvas.requestPaint()
    onScopeValidChanged: canvas.requestPaint()
    onPhaseChanged: canvas.requestPaint()
    onRunningChanged: canvas.requestPaint()
    onProgressChanged: canvas.requestPaint()
    onViewScaleChanged: root.noteViewChanged()
    onViewCenterXChanged: root.noteViewChanged()
    onViewCenterZChanged: root.noteViewChanged()
    onSearchMinXChanged: root.handleBoundsChanged()
    onSearchMaxXChanged: root.handleBoundsChanged()
    onSearchMinZChanged: root.handleBoundsChanged()
    onSearchMaxZChanged: root.handleBoundsChanged()
    onWidthChanged: root.handleResize()
    onHeightChanged: root.handleResize()

    function handleBoundsChanged() {
        if (root.width <= 40 || root.height <= 40) return
        root.resetView()
        root.scheduleBiome()
    }

    Connections {
        target: Theme
        function onDarkChanged() {
            biomeCanvas.requestPaint()
            canvas.requestPaint()
        }
    }

    Timer {
        id: biomeTimer
        interval: 120
        repeat: false
        onTriggered: root.loadBiome()
    }

    Timer {
        id: pulseTimer
        interval: 60
        repeat: true
        running: root.selectedIndex >= 0 || root.running
        onTriggered: {
            root.pulse = (root.pulse + 0.13) % (Math.PI * 2)
            canvas.requestPaint()
        }
    }

    Component.onCompleted: {
        root.resetView()
        root.scheduleBiome()
    }

    // ---- empty-seed state: icon only (no text inside the map frame) ---------
    Rectangle {
        visible: root.seed.length === 0
        anchors.centerIn: parent
        width: 46
        height: 46
        radius: 14
        color: "#12FFFFFF"
        border.width: 1
        border.color: "#22FFFFFF"
        AppIcon {
            anchors.centerIn: parent
            name: "map"
            iconSize: 22
            tone: "white"
            opacity: 0.82
        }
    }

    // ---- zoom buttons --------------------------------------------------------
    // Result-row clicks now jump the map (focusSelection), so the old "focus"
    // target button is intentionally gone; 居中 still resets to the search view.
    Column {
        id: zoomCol
        visible: root.seed.length > 0 && root.plotReady
        x: root.plotX + root.plotW - 34
        y: root.plotY + root.plotH - height - 26
        spacing: 4

        Rectangle {
            width: 26
            height: 26
            radius: 8
            color: inMouse.containsMouse && !root.atMaxScale ? "#3C2C59" : "#D91A1027"
            border.width: 1
            border.color: inMouse.containsMouse && !root.atMaxScale ? "#9B75CC" : "#24FFFFFF"
            opacity: root.atMaxScale ? 0.62 : 1.0
            AppIcon {
                anchors.centerIn: parent
                name: "plus"
                iconSize: 13
                tone: "white"
                opacity: 0.9
            }
            MouseArea {
                id: inMouse
                anchors.fill: parent
                hoverEnabled: true
                cursorShape: root.atMaxScale ? Qt.ArrowCursor : Qt.PointingHandCursor
                onClicked: if (!root.atMaxScale) root.zoomBy(1.45)
            }
            ToolTip.visible: inMouse.containsMouse
            ToolTip.text: qsTranslate("WitchFinder", "放大")
        }
        Rectangle {
            width: 26
            height: 26
            radius: 8
            color: outMouse.containsMouse && !root.atMinScale ? "#3C2C59" : "#D91A1027"
            border.width: 1
            border.color: outMouse.containsMouse && !root.atMinScale ? "#9B75CC" : "#24FFFFFF"
            opacity: root.atMinScale ? 0.62 : 1.0
            AppIcon {
                anchors.centerIn: parent
                name: "minus"
                iconSize: 13
                tone: "white"
                opacity: 0.9
            }
            MouseArea {
                id: outMouse
                anchors.fill: parent
                hoverEnabled: true
                // Kept enabled for hover/tooltip; clicking at min scale is a no-op.
                cursorShape: root.atMinScale ? Qt.ArrowCursor : Qt.PointingHandCursor
                onClicked: if (!root.atMinScale) root.zoomBy(1 / 1.45)
            }
            ToolTip.visible: outMouse.containsMouse
            ToolTip.text: qsTranslate("WitchFinder", "缩小")
        }
    }

    // ================================ painting ================================
    function roundedRect(ctx, x, y, w, h, r) {
        const rr = Math.min(r, w / 2, h / 2)
        ctx.beginPath()
        ctx.moveTo(x + rr, y)
        ctx.lineTo(x + w - rr, y)
        ctx.quadraticCurveTo(x + w, y, x + w, y + rr)
        ctx.lineTo(x + w, y + h - rr)
        ctx.quadraticCurveTo(x + w, y + h, x + w - rr, y + h)
        ctx.lineTo(x + rr, y + h)
        ctx.quadraticCurveTo(x, y + h, x, y + h - rr)
        ctx.lineTo(x, y + rr)
        ctx.quadraticCurveTo(x, y, x + rr, y)
        ctx.closePath()
    }

    function softBlob(ctx, cx, cy, rx, ry, rgb, a) {
        if (rx <= 0 || ry <= 0) return
        ctx.save()
        ctx.translate(cx, cy)
        ctx.scale(1, ry / rx)
        const g = ctx.createRadialGradient(0, 0, 0, 0, 0, rx)
        g.addColorStop(0, "rgba(" + rgb + "," + a + ")")
        g.addColorStop(0.55, "rgba(" + rgb + "," + (a * 0.45) + ")")
        g.addColorStop(1, "rgba(" + rgb + ",0)")
        ctx.fillStyle = g
        ctx.beginPath()
        ctx.arc(0, 0, rx, 0, Math.PI * 2)
        ctx.fill()
        ctx.restore()
    }

    function paintBackdrop(ctx, w, h) {
        const bg = ctx.createLinearGradient(0, 0, w, h)
        bg.addColorStop(0, Theme.mapBg)
        bg.addColorStop(0.55, Theme.mapBg2)
        bg.addColorStop(1, Theme.mapBg)
        ctx.fillStyle = bg
        ctx.fillRect(0, 0, w, h)

        const base = Math.min(w, h)
        root.softBlob(ctx, w * 0.18, h * 0.22, base * 0.60, base * 0.40, "137,108,196", 0.30)
        root.softBlob(ctx, w * 0.84, h * 0.16, base * 0.52, base * 0.34, "183,140,224", 0.22)
        root.softBlob(ctx, w * 0.70, h * 0.92, base * 0.72, base * 0.42, "82,62,140", 0.36)
        root.softBlob(ctx, w * 0.10, h * 0.90, base * 0.42, base * 0.30, "221,170,96", 0.13)
        root.softBlob(ctx, w * 0.50, h * 0.50, base * 0.80, base * 0.55, "110,84,170", 0.15)

        for (let i = 0; i < 46; ++i) {
            const sx = ((i * 977 + 131) % 1000) / 1000 * w
            const sy = ((i * 613 + 47) % 1000) / 1000 * h
            ctx.beginPath()
            ctx.arc(sx, sy, 0.7 + (i % 3) * 0.35, 0, Math.PI * 2)
            ctx.fillStyle = "rgba(229,216,248," + (0.08 + (i % 4) * 0.035) + ")"
            ctx.fill()
        }
    }

    // Biome tiles, drawn on the lower Canvas. Tiles are world-aligned and
    // cached by (identity|cell|tx|tz), so panning within the same viewScale
    // reuses the exact same world cells (boundaries do not change).
    function paintBiome(ctx) {
        const w = root.plotW
        const h = root.plotH
        if (w <= 0 || h <= 0) return
        ctx.clearRect(0, 0, w, h)
        if (!root.biomeOk) return
        ctx.save()
        root.roundedRect(ctx, 0.5, 0.5, w - 1, h - 1, root.frameRadius)
        ctx.clip()
        root.paintBackdrop(ctx, w, h)

        const px = root.plotX
        const py = root.plotY
        const pw = root.plotW
        const ph = root.plotH
        const scale = root.viewScale
        const viewLeft = root.curCX - root.curSpanX / 2
        const viewRight = root.curCX + root.curSpanX / 2
        const viewTop = root.curCZ - root.curSpanZ / 2
        const viewBottom = root.curCZ + root.curSpanZ / 2
        const tiles = root.visibleTiles
        ctx.save()
        ctx.beginPath()
        ctx.rect(px, py, pw, ph)
        ctx.clip()
        for (let t = 0; t < tiles.length; ++t) {
            const tile = tiles[t]
            const bw = tile.x1 - tile.x0 + 1
            const bh = tile.z1 - tile.z0 + 1
            if (bw <= 0 || bh <= 0 || tile.cols < 1 || tile.rows < 1) continue
            if (tile.x1 < viewLeft - 1 || tile.x0 > viewRight + 1
                    || tile.z1 < viewTop - 1 || tile.z0 > viewBottom + 1) continue
            const ox = px + pw / 2 + (tile.x0 - root.curCX) * scale
            const oy = py + ph / 2 + (tile.z0 - root.curCZ) * scale
            const cw = bw * scale / tile.cols
            const ch = bh * scale / tile.rows
            for (let r = 0; r < tile.rows; ++r) {
                const y0 = Math.floor(oy + r * ch)
                const y1 = Math.floor(oy + (r + 1) * ch)
                const hh = y1 - y0
                if (hh <= 0) continue
                for (let c = 0; c < tile.cols; ++c) {
                    const idx = r * tile.cols + c
                    if (idx >= tile.css.length) break
                    const x0 = Math.floor(ox + c * cw)
                    const x1 = Math.floor(ox + (c + 1) * cw)
                    const ww = x1 - x0
                    if (ww <= 0) continue
                    ctx.fillStyle = tile.css[idx]
                    ctx.fillRect(x0, y0, ww, hh)
                }
            }
        }
        ctx.restore()
        ctx.restore()
    }

    function paintMap(ctx) {
        const w = root.plotW
        const h = root.plotH
        if (w <= 0 || h <= 0) return
        ctx.clearRect(0, 0, w, h)
        const pw = root.plotW
        const ph = root.plotH
        const showPlot = root.seed.length > 0 && pw > 0 && ph > 0

        if (!root.biomeOk) {
            ctx.save()
            root.roundedRect(ctx, 0.5, 0.5, w - 1, h - 1, root.frameRadius)
            ctx.clip()
            root.paintBackdrop(ctx, w, h)
            if (showPlot) {
                const plate = ctx.createLinearGradient(root.plotX, root.plotY,
                                                       root.plotX + pw, root.plotY + ph)
                plate.addColorStop(0, "rgba(155,117,204,0.16)")
                plate.addColorStop(1, "rgba(88,63,142,0.10)")
                ctx.fillStyle = plate
                ctx.fillRect(root.plotX, root.plotY, pw, ph)
            }
            ctx.restore()
        }

        if (showPlot) root.paintPlot(ctx)

        root.roundedRect(ctx, 0.5, 0.5, w - 1, h - 1, root.frameRadius)
        ctx.strokeStyle = Theme.alpha(Theme.mapBorder, 0.45)
        ctx.lineWidth = 1
        ctx.stroke()
    }

    function paintPlot(ctx) {
        const pw = root.plotW
        const ph = root.plotH
        const px = root.plotX
        const py = root.plotY
        const cx = px + pw / 2
        const cy = py + ph / 2
        const spanX = root.curSpanX
        const spanZ = root.curSpanZ
        const viewLeft = root.curCX - spanX / 2
        const viewRight = root.curCX + spanX / 2
        const viewTop = root.curCZ - spanZ / 2
        const viewBottom = root.curCZ + spanZ / 2
        const mapX = function(wx) { return px + pw / 2 + (wx - root.curCX) * root.pxPerBlock }
        const mapY = function(wz) { return py + ph / 2 + (wz - root.curCZ) * root.pxPerBlock }

        // The plot fills the whole panel, so its corners coincide with the
        // rounded frame radius: clip all plot painting to that silhouette.
        ctx.save()
        root.roundedRect(ctx, 0.5, 0.5, pw - 1, ph - 1, root.frameRadius)
        ctx.clip()

        // translucent veil over the biome colours so overlays stay readable
        if (root.biomeOk) {
            ctx.save()
            ctx.beginPath()
            ctx.rect(px, py, pw, ph)
            ctx.clip()
            const vg = ctx.createLinearGradient(0, py, 0, py + ph)
            vg.addColorStop(0, "rgba(22,13,36,0.36)")
            vg.addColorStop(1, "rgba(12,8,20,0.26)")
            ctx.fillStyle = vg
            ctx.fillRect(px, py, pw, ph)
            ctx.restore()
        }

        ctx.save()
        ctx.beginPath()
        ctx.rect(px, py, pw, ph)
        ctx.clip()

        // ---- region grid (adaptive, aligned to 512-block regions) ----
        const steps = [512, 1024, 2048, 4096, 8192, 16384, 32768, 65536, 131072,
                       262144, 524288, 1048576, 2097152, 4194304, 8388608,
                       16777216, 33554432, 67108864, 134217728]
        let stepBlocks = steps[steps.length - 1]
        const gridBasis = Math.max(spanX, spanZ)
        for (let s = 0; s < steps.length; ++s) {
            if (steps[s] >= gridBasis / 16) { stepBlocks = steps[s]; break }
        }
        const gridAlpha = root.biomeOk ? 0.105 : 0.075
        const kx0 = Math.ceil(viewLeft / stepBlocks)
        const kx1 = Math.floor(viewRight / stepBlocks)
        for (let k = kx0; k <= kx1; ++k) {
            const gx = mapX(k * stepBlocks)
            ctx.beginPath()
            ctx.moveTo(gx, py)
            ctx.lineTo(gx, py + ph)
            ctx.strokeStyle = (k === 0) ? "rgba(229,216,248,0.22)"
                                        : "rgba(229,216,248," + gridAlpha + ")"
            ctx.lineWidth = 1
            ctx.stroke()
        }
        const kz0 = Math.ceil(viewTop / stepBlocks)
        const kz1 = Math.floor(viewBottom / stepBlocks)
        for (let k = kz0; k <= kz1; ++k) {
            const gy = mapY(k * stepBlocks)
            ctx.beginPath()
            ctx.moveTo(px, gy)
            ctx.lineTo(px + pw, gy)
            ctx.strokeStyle = (k === 0) ? "rgba(229,216,248,0.22)"
                                        : "rgba(229,216,248," + gridAlpha + ")"
            ctx.lineWidth = 1
            ctx.stroke()
        }
        // fine block grid when zoomed in close (keeps the view readable)
        if (root.viewScale >= 2.0) {
            const fine = 128
            const fx0 = Math.ceil(viewLeft / fine)
            const fx1 = Math.floor(viewRight / fine)
            for (let k = fx0; k <= fx1; ++k) {
                if ((k * fine) % stepBlocks === 0) continue
                const gx = mapX(k * fine)
                ctx.beginPath()
                ctx.moveTo(gx, py)
                ctx.lineTo(gx, py + ph)
                ctx.strokeStyle = "rgba(229,216,248,0.05)"
                ctx.lineWidth = 1
                ctx.stroke()
            }
            const fz0 = Math.ceil(viewTop / fine)
            const fz1 = Math.floor(viewBottom / fine)
            for (let k = fz0; k <= fz1; ++k) {
                if ((k * fine) % stepBlocks === 0) continue
                const gy = mapY(k * fine)
                ctx.beginPath()
                ctx.moveTo(px, gy)
                ctx.lineTo(px + pw, gy)
                ctx.strokeStyle = "rgba(229,216,248,0.05)"
                ctx.lineWidth = 1
                ctx.stroke()
            }
        }

        // ---- effective search rectangle ----
        const bx0 = mapX(root.searchMinX - 0.5)
        const bx1 = mapX(root.searchMaxX + 0.5)
        const by0 = mapY(root.searchMinZ - 0.5)
        const by1 = mapY(root.searchMaxZ + 0.5)
        if (root.scopeValid && bx1 > px && bx0 < px + pw && by1 > py && by0 < py + ph) {
            const inside = bx0 >= px - 1 && bx1 <= px + pw + 1
                           && by0 >= py - 1 && by1 <= py + ph + 1
            ctx.strokeStyle = inside ? "rgba(246,206,124,0.86)" : "rgba(246,206,124,0.28)"
            ctx.lineWidth = 1.2
            ctx.strokeRect(bx0, by0, bx1 - bx0, by1 - by0)
            if (inside) {
                const cl = Math.min(16, Math.max(8, Math.min(bx1 - bx0, by1 - by0) * 0.16))
                ctx.strokeStyle = "rgba(246,206,124,0.96)"
                ctx.lineWidth = 2
                ctx.lineCap = "round"
                const corners = [
                    [bx0, by0, 1, 1], [bx1, by0, -1, 1],
                    [bx0, by1, 1, -1], [bx1, by1, -1, -1]
                ]
                for (let c = 0; c < corners.length; ++c) {
                    const x = corners[c][0], y = corners[c][1]
                    const dx = corners[c][2], dy = corners[c][3]
                    ctx.beginPath()
                    ctx.moveTo(x + dx * cl, y)
                    ctx.lineTo(x + dx * 2, y)
                    ctx.lineTo(x, y)
                    ctx.lineTo(x, y + dy * 2)
                    ctx.lineTo(x, y + dy * cl)
                    ctx.stroke()
                }
                ctx.lineCap = "butt"
            }
        }

        // ---- origin reference ----
        const ox = mapX(0)
        const oy = mapY(0)
        if (ox > px - 4 && ox < px + pw + 4 && oy > py - 4 && oy < py + ph + 4) {
            ctx.strokeStyle = "rgba(246,206,124,0.50)"
            ctx.lineWidth = 1
            ctx.beginPath()
            ctx.moveTo(Math.max(px, ox - 7), oy)
            ctx.lineTo(Math.min(px + pw, ox + 7), oy)
            ctx.moveTo(ox, Math.max(py, oy - 7))
            ctx.lineTo(ox, Math.min(py + ph, oy + 7))
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(ox, oy, 2.4, 0, Math.PI * 2)
            ctx.fillStyle = "rgba(246,206,124,0.9)"
            ctx.fill()
        }

        // ---- Bedrock coverage shells + AFK marker ----
        if (root.isBedrock && root.covValid) {
            const c = root.coverage
            const afx = mapX(c.centerX)
            const afy = mapY(c.centerZ)
            const scale = root.pxPerBlock
            const rOuter = (Number(c.outerRadius) || 0) * scale
            const rInner = (Number(c.innerRadius) || 24) * scale
            if (rOuter > 0.8) {
                if (rOuter > rInner + 0.5) {
                    ctx.beginPath()
                    ctx.arc(afx, afy, (rOuter + rInner) / 2, 0, Math.PI * 2)
                    ctx.lineWidth = Math.max(1, rOuter - rInner)
                    ctx.strokeStyle = "rgba(246,206,124,0.15)"
                    ctx.stroke()
                }
                ctx.beginPath()
                ctx.setLineDash([5, 4])
                ctx.arc(afx, afy, rOuter, 0, Math.PI * 2)
                ctx.strokeStyle = "rgba(246,206,124,0.80)"
                ctx.lineWidth = 1.4
                ctx.stroke()
                if (rInner > 1.5) {
                    ctx.beginPath()
                    ctx.arc(afx, afy, rInner, 0, Math.PI * 2)
                    ctx.strokeStyle = "rgba(246,206,124,0.48)"
                    ctx.lineWidth = 1.1
                    ctx.stroke()
                }
                ctx.setLineDash([])
            }
            const lim = Number(c.chunkLimit) || 0
            if (lim > 0) {
                const hx = (lim + 0.5) * 16 * scale
                ctx.beginPath()
                ctx.moveTo(afx + hx, afy)
                ctx.lineTo(afx, afy + hx)
                ctx.lineTo(afx - hx, afy)
                ctx.lineTo(afx, afy - hx)
                ctx.closePath()
                ctx.setLineDash([3, 4])
                ctx.strokeStyle = "rgba(196,166,235,0.55)"
                ctx.lineWidth = 1
                ctx.stroke()
                ctx.setLineDash([])
            }
            // AFK centre marker
            const afkGlow = ctx.createRadialGradient(afx, afy, 0, afx, afy, 15)
            afkGlow.addColorStop(0, "rgba(255,240,204,0.55)")
            afkGlow.addColorStop(1, "rgba(255,240,204,0)")
            ctx.fillStyle = afkGlow
            ctx.beginPath()
            ctx.arc(afx, afy, 15, 0, Math.PI * 2)
            ctx.fill()
            ctx.beginPath()
            ctx.arc(afx, afy, 8.4 + 1.2 * Math.sin(root.pulse), 0, Math.PI * 2)
            ctx.strokeStyle = "rgba(255,247,230,0.92)"
            ctx.lineWidth = 1.5
            ctx.stroke()
            ctx.beginPath()
            ctx.arc(afx, afy, 3.8, 0, Math.PI * 2)
            ctx.fillStyle = "#FFF0CC"
            ctx.fill()
            ctx.strokeStyle = "rgba(42,24,10,0.75)"
            ctx.lineWidth = 1
            ctx.stroke()
        }

        // ---- markers ----
        if (root.isBedrock) {
            if (root.covValid) {
                const n = root.covHuts.length
                for (let i = 0; i < n; ++i) {
                    const hit = root.covHuts[i]
                    const hx = mapX(hit.x)
                    const hy = mapY(hit.z)
                    if (hx < px - 14 || hx > px + pw + 14 || hy < py - 14 || hy > py + ph + 14) continue
                    const sel = (i === root.selectedIndex)
                    const dense = n > 300
                    if (!dense) {
                        const gr = sel ? 15 : 10
                        const glow = ctx.createRadialGradient(hx, hy, 0, hx, hy, gr)
                        glow.addColorStop(0, sel ? "rgba(246,206,124,0.55)" : "rgba(246,206,124,0.34)")
                        glow.addColorStop(1, "rgba(246,206,124,0)")
                        ctx.fillStyle = glow
                        ctx.beginPath()
                        ctx.arc(hx, hy, gr, 0, Math.PI * 2)
                        ctx.fill()
                    }
                    const dotR = dense ? 2.2 : (sel ? 4.4 : 3.4)
                    ctx.beginPath()
                    ctx.arc(hx, hy, dotR, 0, Math.PI * 2)
                    ctx.fillStyle = sel ? "#FFF0CC" : Theme.mapAccent
                    ctx.fill()
                    ctx.strokeStyle = "rgba(42,24,10,0.75)"
                    ctx.lineWidth = 1
                    ctx.stroke()
                    if (sel) {
                        const pr = 8.8 + 1.4 * Math.sin(root.pulse)
                        ctx.beginPath()
                        ctx.arc(hx, hy, pr, 0, Math.PI * 2)
                        ctx.strokeStyle = "rgba(255,247,230,0.95)"
                        ctx.lineWidth = 1.6
                        ctx.stroke()
                    }
                }
            }
        } else {
            const n = root.hits ? root.hits.length : 0
            for (let i = 0; i < n; ++i) {
                const hit = root.hits[i]
                const hx = mapX(hit.x)
                const hy = mapY(hit.z)
                if (hx < px - 14 || hx > px + pw + 14 || hy < py - 14 || hy > py + ph + 14) continue
                const sel = (i === root.selectedIndex)
                const dense = n > 300

                if (!dense) {
                    const gr = sel ? 16 : 11
                    const glow = ctx.createRadialGradient(hx, hy, 0, hx, hy, gr)
                    glow.addColorStop(0, sel ? "rgba(246,206,124,0.52)" : "rgba(246,206,124,0.32)")
                    glow.addColorStop(1, "rgba(246,206,124,0)")
                    ctx.fillStyle = glow
                    ctx.beginPath()
                    ctx.arc(hx, hy, gr, 0, Math.PI * 2)
                    ctx.fill()
                    ctx.beginPath()
                    ctx.arc(hx, hy, sel ? 6.4 : 5.2, 0, Math.PI * 2)
                    ctx.fillStyle = sel ? "rgba(246,206,124,0.40)" : "rgba(246,206,124,0.25)"
                    ctx.fill()
                }

                const dotR = dense ? 2.2 : (sel ? 4.6 : 3.6)
                ctx.beginPath()
                ctx.arc(hx, hy, dotR, 0, Math.PI * 2)
                ctx.fillStyle = sel ? "#FFF0CC" : Theme.mapAccent
                ctx.fill()
                ctx.strokeStyle = "rgba(42,24,10,0.72)"
                ctx.lineWidth = 1
                ctx.stroke()

                if (sel) {
                    const pr = 9.2 + 1.5 * Math.sin(root.pulse)
                    ctx.beginPath()
                    ctx.arc(hx, hy, pr, 0, Math.PI * 2)
                    ctx.strokeStyle = "rgba(255,247,230,0.95)"
                    ctx.lineWidth = 1.6
                    ctx.stroke()
                    ctx.beginPath()
                    ctx.arc(hx, hy, pr + 5.5, 0, Math.PI * 2)
                    ctx.strokeStyle = "rgba(246,206,124,0.28)"
                    ctx.lineWidth = 1
                    ctx.stroke()
                }
            }
        }

        // ---- scan line (scanning Z bands from minZ to maxZ) ----
        if (root.running && root.phase !== "coverage") {
            const prog = root.clamp(root.progress, 0, 1)
            const scanWorldZ = root.searchMinZ + prog * (root.searchMaxZ - root.searchMinZ + 1)
            const scanY = mapY(scanWorldZ)
            if (scanY >= py - 1 && scanY <= py + ph + 1) {
                const bandH = Math.min(ph, 46)
                if (prog > 0.001) {
                    const bandTop = Math.max(py, scanY - bandH)
                    const g = ctx.createLinearGradient(0, bandTop, 0, scanY)
                    g.addColorStop(0, "rgba(174,138,217,0)")
                    g.addColorStop(1, "rgba(174,138,217,0.20)")
                    ctx.fillStyle = g
                    ctx.fillRect(px, bandTop, pw, scanY - bandTop)
                }
                ctx.strokeStyle = "rgba(196,166,235,0.95)"
                ctx.lineWidth = 1.6
                ctx.beginPath()
                ctx.moveTo(px, scanY)
                ctx.lineTo(px + pw, scanY)
                ctx.stroke()
                ctx.strokeStyle = "rgba(246,206,124,0.35)"
                ctx.lineWidth = 1
                ctx.beginPath()
                ctx.moveTo(px, scanY + 2.5)
                ctx.lineTo(px + pw, scanY + 2.5)
                ctx.stroke()
            }
        }

        ctx.restore()   // plot clip

        // The rounded frame stroke in paintMap is the single map boundary; the
        // old inset corner marks were clipped at the corners once the plot
        // filled the panel and now share the same Theme.radius silhouette.

        ctx.restore()   // rounded outer clip
    }
}
