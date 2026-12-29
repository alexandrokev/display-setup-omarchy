import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material

Item {
    id: root

    property var monitors: backend.monitors
    property string selectedOutput: backend.selectedOutput
    property bool isDragging: false
    property string draggedOutput: ""
    property real dragStartMouseX: 0
    property real dragStartMouseY: 0
    property int dragStartLogicalX: 0
    property int dragStartLogicalY: 0

    // View transform frozen while dragging so cards never jump under the cursor.
    property real viewScale: 0.2
    property real viewOffsetX: 0
    property real viewOffsetY: 0

    function computeBounds() {
        var list = monitors || []
        if (list.length === 0) {
            return { minX: 0, minY: 0, maxX: 1920, maxY: 1200 }
        }
        var minX = 1e9, minY = 1e9, maxX = -1e9, maxY = -1e9
        for (var i = 0; i < list.length; ++i) {
            var m = list[i]
            var x1 = m.x
            var y1 = m.y
            var x2 = x1 + m.logicalWidth
            var y2 = y1 + m.logicalHeight
            if (x1 < minX) minX = x1
            if (y1 < minY) minY = y1
            if (x2 > maxX) maxX = x2
            if (y2 > maxY) maxY = y2
        }
        return { minX: minX, minY: minY, maxX: maxX, maxY: maxY }
    }

    function fitView() {
        if (isDragging || width < 100 || height < 100) return
        var b = computeBounds()
        var bw = Math.max(400, b.maxX - b.minX)
        var bh = Math.max(300, b.maxY - b.minY)
        var padX = 96
        var padY = 110
        var sx = (width - padX * 2) / bw
        var sy = (height - padY * 2) / bh
        var s = Math.max(0.06, Math.min(0.45, Math.min(sx, sy)))
        viewScale = s
        var cx = (b.minX + b.maxX) * 0.5
        var cy = (b.minY + b.maxY) * 0.5
        viewOffsetX = width * 0.5 - cx * s
        viewOffsetY = (height - 46) * 0.5 - cy * s
    }

    onWidthChanged: fitView()
    onHeightChanged: fitView()
    onMonitorsChanged: if (!isDragging) fitView()
    Component.onCompleted: fitView()

    // Background stage with architectural dot grid
    Rectangle {
        anchors.fill: parent
        color: "#0a0b0f"
        clip: true

        Canvas {
            id: gridCanvas
            anchors.fill: parent
            property real step: Math.max(20, Math.round(480 * root.viewScale))
            onStepChanged: requestPaint()
            onWidthChanged: requestPaint()
            onHeightChanged: requestPaint()
            Component.onCompleted: requestPaint()
            Connections {
                target: root
                function onViewOffsetXChanged() { gridCanvas.requestPaint() }
                function onViewOffsetYChanged() { gridCanvas.requestPaint() }
            }
            onPaint: {
                var ctx = getContext("2d")
                ctx.clearRect(0, 0, width, height)
                var spacing = Math.max(22, 40)
                var ox = ((root.viewOffsetX % spacing) + spacing) % spacing
                var oy = ((root.viewOffsetY % spacing) + spacing) % spacing
                ctx.fillStyle = "#1f232e"
                for (var x = ox; x < width; x += spacing) {
                    for (var y = oy; y < height; y += spacing) {
                        ctx.fillRect(Math.round(x), Math.round(y), 2, 2)
                    }
                }
                // Subtle origin crosshairs at desktop (0, 0)
                var zx = Math.round(root.viewOffsetX)
                var zy = Math.round(root.viewOffsetY)
                ctx.strokeStyle = "#1e222d"
                ctx.lineWidth = 1
                ctx.beginPath()
                ctx.moveTo(zx, 0)
                ctx.lineTo(zx, height)
                ctx.moveTo(0, zy)
                ctx.lineTo(width, zy)
                ctx.stroke()
            }
        }

        // Origin pill
        Label {
            x: Math.round(root.viewOffsetX + 6)
            y: Math.round(root.viewOffsetY + 4)
            text: "0, 0"
            font.pixelSize: 10
            font.family: "monospace"
            color: "#434957"
            visible: root.viewOffsetX > 0 && root.viewOffsetX < root.width - 40
                     && root.viewOffsetY > 0 && root.viewOffsetY < root.height - 64
        }

        // Empty state
        Column {
            anchors.centerIn: parent
            anchors.verticalCenterOffset: -24
            spacing: 8
            visible: !root.monitors || root.monitors.length === 0

            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("No displays detected")
                font.pixelSize: 16
                font.weight: Font.DemiBold
                color: "#c8cdd8"
            }
            Label {
                anchors.horizontalCenter: parent.horizontalCenter
                text: qsTr("Enable 'Show offline' or click Refresh to re-query Hyprland.")
                font.pixelSize: 12
                color: "#737b8c"
            }
        }

        // Monitor arrangement cards
        Repeater {
            model: root.monitors

            delegate: Item {
                id: card
                required property var modelData

                readonly property bool isSelected: modelData.output === root.selectedOutput
                readonly property bool isConnected: modelData.connected
                readonly property bool isDisabled: modelData.disabled
                readonly property bool isMirrored: modelData.mirror && modelData.mirror.length > 0
                readonly property real cardX: Math.round(root.viewOffsetX + modelData.x * root.viewScale)
                readonly property real cardY: Math.round(root.viewOffsetY + modelData.y * root.viewScale)
                readonly property real cardW: Math.max(76, Math.round(modelData.logicalWidth * root.viewScale))
                readonly property real cardH: Math.max(60, Math.round(modelData.logicalHeight * root.viewScale))

                x: cardX
                y: cardY
                width: cardW
                height: cardH
                z: root.draggedOutput === modelData.output ? 20 : (isSelected ? 10 : (isConnected ? 5 : 2))

                // Soft screen body
                Rectangle {
                    id: body
                    anchors.fill: parent
                    radius: Math.min(8, theme.radius)
                    color: isDisabled
                        ? "#101116"
                        : (isSelected
                            ? Qt.tint("#13161e", Qt.rgba(Qt.color(theme.accent).r, Qt.color(theme.accent).g, Qt.color(theme.accent).b, 0.16))
                            : (isConnected ? "#151923" : "#11131a"))
                    border.width: isSelected ? 2 : 1
                    border.color: isSelected
                        ? theme.accent
                        : (isConnected ? (cardMouse.containsMouse ? "#4c566b" : "#303646") : "#282c38")
                    opacity: isDisabled ? 0.55 : (isConnected ? 1.0 : 0.78)
                }

                // Dashed overlay outline for offline saved displays
                Canvas {
                    anchors.fill: parent
                    visible: !card.isConnected
                    onWidthChanged: requestPaint()
                    onHeightChanged: requestPaint()
                    onVisibleChanged: if (visible) requestPaint()
                    Component.onCompleted: if (visible) requestPaint()
                    onPaint: {
                        var ctx = getContext("2d")
                        ctx.clearRect(0, 0, width, height)
                        ctx.strokeStyle = card.isSelected ? theme.accent : "#4e5668"
                        ctx.lineWidth = card.isSelected ? 2 : 1.5
                        ctx.setLineDash([6, 4])
                        ctx.strokeRect(1, 1, width - 2, height - 2)
                    }
                }

                // Accent top bar for connected active screens
                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 3
                    color: card.isDisabled ? "#3b3f4c" : (card.isSelected ? theme.accent : (card.isConnected ? "#3b465e" : "transparent"))
                }

                // Card content
                Item {
                    anchors.fill: parent
                    anchors.margins: 10
                    clip: true

                    // Status pills at top
                    Row {
                        id: topRow
                        anchors.top: parent.top
                        anchors.left: parent.left
                        anchors.right: parent.right
                        spacing: 6

                        Rectangle {
                            width: 7
                            height: 7
                            radius: 4
                            anchors.verticalCenter: parent.verticalCenter
                            color: card.isDisabled ? "#676f7d" : (card.isConnected ? "#4ade80" : "#8b92a2")
                        }

                        Label {
                            text: card.isDisabled
                                ? qsTr("OFF")
                                : (card.isMirrored
                                    ? qsTr("MIRROR")
                                    : (card.isConnected ? (card.modelData.focused ? qsTr("FOCUSED") : qsTr("ACTIVE")) : qsTr("OFFLINE")))
                            font.pixelSize: 10
                            font.weight: Font.DemiBold
                            font.letterSpacing: 0.6
                            color: card.isSelected ? theme.accent : (card.isConnected ? "#9aa5b8" : "#6b7282")
                            anchors.verticalCenter: parent.verticalCenter
                        }

                        Item {
                            width: 6
                            height: 1
                            visible: card.modelData.modified
                        }

                        Rectangle {
                            visible: card.modelData.modified
                            width: 6
                            height: 6
                            radius: 3
                            color: "#fbbf24"
                            anchors.verticalCenter: parent.verticalCenter
                        }
                    }

                    // Center label block
                    Column {
                        anchors.centerIn: parent
                        width: parent.width
                        spacing: 3

                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: card.modelData.output
                            font.pixelSize: Math.max(14, Math.min(24, Math.round(Math.min(card.cardW, card.cardH) * 0.14)))
                            font.weight: Font.Bold
                            color: card.isConnected ? "#f4f5f8" : "#a0a6b5"
                            elide: Text.ElideRight
                        }

                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: card.modelData.title
                            font.pixelSize: 11
                            color: "#80899a"
                            elide: Text.ElideRight
                            visible: card.cardH >= 112 && card.modelData.title !== card.modelData.output
                        }

                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: {
                                var hz = (Math.abs(card.modelData.refreshHz - Math.round(card.modelData.refreshHz)) < 0.05
                                          ? Math.round(card.modelData.refreshHz)
                                          : card.modelData.refreshHz.toFixed(1))
                                return card.cardW < 150
                                    ? card.modelData.width + "×" + card.modelData.height + "@" + hz
                                    : card.modelData.width + "×" + card.modelData.height + " @ " + hz + " Hz"
                            }
                            font.pixelSize: card.cardW < 150 ? 10 : 11
                            font.family: "monospace"
                            color: card.isSelected ? "#e4e7ee" : "#9ba3b4"
                            elide: Text.ElideRight
                            visible: card.cardH >= 90
                        }

                        Label {
                            width: parent.width
                            horizontalAlignment: Text.AlignHCenter
                            text: {
                                var parts = []
                                var sc = card.modelData.scaleIsAuto ? qsTr("auto") : (Number(card.modelData.scale.toFixed(2)) + "×")
                                parts.push(sc)
                                if (card.modelData.transform !== 0) {
                                    var deg = (card.modelData.transform % 4) * 90
                                    parts.push(deg + "°")
                                }
                                if (card.isMirrored)
                                    parts.push("→ " + card.modelData.mirror)
                                return parts.join(" · ")
                            }
                            font.pixelSize: 10
                            color: "#6e7788"
                            elide: Text.ElideRight
                            visible: card.cardH >= 132
                        }
                    }

                    // Bottom coordinate readout
                    Label {
                        anchors.bottom: parent.bottom
                        anchors.left: parent.left
                        text: card.modelData.autoPosition
                            ? qsTr("auto")
                            : (card.modelData.x + ", " + card.modelData.y)
                        font.pixelSize: 10
                        font.family: "monospace"
                        color: card.isSelected ? "#8d98ac" : "#677185"
                        visible: card.cardH >= 74 && card.cardW >= 96
                    }

                    Label {
                        anchors.bottom: parent.bottom
                        anchors.right: parent.right
                        text: card.modelData.logicalWidth + "×" + card.modelData.logicalHeight
                        font.pixelSize: 10
                        font.family: "monospace"
                        color: "#5f687a"
                        visible: card.cardH >= 74 && card.cardW >= 140
                    }
                }

                MouseArea {
                    id: cardMouse
                    anchors.fill: parent
                    hoverEnabled: true
                    preventStealing: true
                    cursorShape: pressed ? Qt.ClosedHandCursor : Qt.OpenHandCursor

                    onPressed: (mouse) => {
                        var pt = cardMouse.mapToItem(root, mouse.x, mouse.y)
                        root.isDragging = true
                        root.draggedOutput = card.modelData.output
                        root.dragStartMouseX = pt.x
                        root.dragStartMouseY = pt.y
                        root.dragStartLogicalX = card.modelData.x
                        root.dragStartLogicalY = card.modelData.y
                        backend.beginDrag(card.modelData.output)
                    }

                    onPositionChanged: (mouse) => {
                        if (!pressed || !root.isDragging) return
                        var pt = cardMouse.mapToItem(root, mouse.x, mouse.y)
                        var dx = Math.round((pt.x - root.dragStartMouseX) / root.viewScale)
                        var dy = Math.round((pt.y - root.dragStartMouseY) / root.viewScale)
                        var thresholdLogical = Math.max(16, Math.round(14 / root.viewScale))
                        backend.dragMonitor(card.modelData.output,
                                            root.dragStartLogicalX + dx,
                                            root.dragStartLogicalY + dy,
                                            thresholdLogical)
                    }

                    onReleased: {
                        root.isDragging = false
                        root.draggedOutput = ""
                        backend.endDrag()
                        root.fitView()
                    }

                    onCanceled: {
                        root.isDragging = false
                        root.draggedOutput = ""
                        backend.endDrag()
                        root.fitView()
                    }

                    onDoubleClicked: backend.identifyDisplays()
                }
            }
        }

        // Magnetic alignment guide lines
        Rectangle {
            visible: backend.hasGuideX
            x: Math.round(root.viewOffsetX + backend.guideX * root.viewScale)
            y: 0
            width: 1
            height: parent.height - 46
            color: theme.accent
            opacity: 0.85
            z: 50
        }

        Rectangle {
            visible: backend.hasGuideY
            x: 0
            y: Math.round(root.viewOffsetY + backend.guideY * root.viewScale)
            width: parent.width
            height: 1
            color: theme.accent
            opacity: 0.85
            z: 50
        }

        // Subtle floating bottom control strip
        Rectangle {
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            height: 46
            color: "#111319"
            z: 60

            Rectangle {
                anchors.top: parent.top
                anchors.left: parent.left
                anchors.right: parent.right
                height: 1
                color: "#222630"
            }

            Row {
                anchors.left: parent.left
                anchors.leftMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 8

                CheckBox {
                    id: snapToggle
                    text: qsTr("Snap")
                    checked: backend.snapEnabled
                    font.pixelSize: 12
                    Material.roundedScale: Math.min(4, theme.radius)
                    onToggled: backend.snapEnabled = checked
                }

                CheckBox {
                    text: qsTr("Show offline")
                    checked: backend.showOffline
                    font.pixelSize: 12
                    Material.roundedScale: Math.min(4, theme.radius)
                    onToggled: backend.showOffline = checked
                }
            }

            Row {
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                spacing: 6

                Repeater {
                    model: [
                        { label: qsTr("Above"), cmd: "centerAbove" },
                        { label: qsTr("Below"), cmd: "centerBelow" },
                        { label: qsTr("Left"), cmd: "leftOf" },
                        { label: qsTr("Right"), cmd: "rightOf" },
                        { label: qsTr("0,0"), cmd: "origin" }
                    ]
                    delegate: UiButton {
                        required property var modelData
                        text: modelData.label
                        subtle: true
                        fontSize: 11
                        implicitHeight: 28
                        hPad: 9
                        enabled: root.selectedOutput.length > 0
                        onClicked: {
                            backend.alignSelected(modelData.cmd)
                            root.fitView()
                        }
                    }
                }

                Rectangle {
                    width: 1
                    height: 18
                    color: "#262b36"
                    anchors.verticalCenter: parent.verticalCenter
                }

                UiButton {
                    text: qsTr("Fit")
                    subtle: true
                    fontSize: 11
                    implicitHeight: 28
                    hPad: 10
                    onClicked: root.fitView()
                }
            }
        }

        // Top-left drag hint
        Label {
            anchors.top: parent.top
            anchors.left: parent.left
            anchors.margins: 14
            text: qsTr("Drag displays to arrange · Arrow keys nudge 1 px (Shift: 10 px)")
            font.pixelSize: 11
            color: "#5e6778"
        }
    }
}
