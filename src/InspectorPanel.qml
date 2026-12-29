import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: panel
    color: "#13151b"

    property var m: backend.selectedMonitor
    property bool hasMonitor: m && m.output !== undefined && m.output.length > 0
    property bool customModeOpen: false

    Rectangle {
        anchors.top: parent.top
        anchors.bottom: parent.bottom
        anchors.left: parent.left
        width: 1
        color: "#232732"
    }

    Label {
        anchors.centerIn: parent
        visible: !panel.hasMonitor
        text: qsTr("Select a display on the canvas")
        font.pixelSize: 13
        color: "#727a8b"
    }

    Flickable {
        id: flick
        anchors.fill: parent
        anchors.leftMargin: 1
        contentWidth: width
        contentHeight: contentCol.implicitHeight + 36
        clip: true
        visible: panel.hasMonitor
        boundsBehavior: Flickable.StopAtBounds

        ScrollBar.vertical: ScrollBar { policy: ScrollBar.AsNeeded }

        ColumnLayout {
            id: contentCol
            x: 18
            y: 14
            width: flick.width - 36
            spacing: 12

            // Header
            RowLayout {
                Layout.fillWidth: true
                spacing: 10

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 2

                    RowLayout {
                        spacing: 8
                        Label {
                            text: panel.hasMonitor ? panel.m.output : ""
                            font.pixelSize: 20
                            font.weight: Font.Bold
                            color: "#f4f5f8"
                        }
                        Rectangle {
                            width: labelStatus.implicitWidth + 12
                            height: 20
                            radius: Math.min(4, theme.radius)
                            color: panel.hasMonitor && panel.m.connected ? "#162d21" : "#222530"
                            border.width: 1
                            border.color: panel.hasMonitor && panel.m.connected ? "#2a5d42" : "#353b4a"

                            Label {
                                id: labelStatus
                                anchors.centerIn: parent
                                text: panel.hasMonitor && panel.m.connected ? qsTr("Connected") : qsTr("Offline")
                                font.pixelSize: 10
                                font.weight: Font.DemiBold
                                color: panel.hasMonitor && panel.m.connected ? "#6ee7a8" : "#98a0b0"
                            }
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: panel.hasMonitor ? panel.m.title : ""
                        font.pixelSize: 12
                        color: "#8891a2"
                        elide: Text.ElideRight
                    }

                    Label {
                        visible: panel.hasMonitor && panel.m.physicalWidthMm > 0 && panel.m.physicalHeightMm > 0
                        text: panel.hasMonitor
                            ? qsTr("%1 × %2 mm physical").arg(panel.m.physicalWidthMm).arg(panel.m.physicalHeightMm)
                            : ""
                        font.pixelSize: 11
                        color: "#616a7b"
                    }
                }

                Switch {
                    id: enabledSwitch
                    checked: panel.hasMonitor && !panel.m.disabled
                    enabled: panel.hasMonitor
                    onToggled: backend.setMonitorEnabled(panel.m.output, checked)
                    ToolTip.visible: hovered
                    ToolTip.text: qsTr("Enable or disable this display")
                }
            }

            // Offline removal action
            UiButton {
                visible: panel.hasMonitor && !panel.m.connected && panel.m.savedInConfig && !panel.m.configUneditable
                Layout.fillWidth: true
                text: qsTr("Remove saved offline rule")
                implicitHeight: 34
                textColor: "#f87171"
                onClicked: backend.removeOfflineRule(panel.m.output)
            }

            // Uneditable warning
            Rectangle {
                visible: panel.hasMonitor && panel.m.configUneditable
                Layout.fillWidth: true
                implicitHeight: uneditLabel.implicitHeight + 16
                color: "#2a2114"
                border.width: 1
                border.color: "#6e4e1c"
                radius: Math.min(4, theme.radius)

                Label {
                    id: uneditLabel
                    anchors.fill: parent
                    anchors.margins: 8
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                    color: "#fcd34d"
                    text: qsTr("This display uses a multi-line or duplicate rule in monitors.lua and will not be overwritten automatically.")
                }
            }

            // Divider
            Rectangle { Layout.fillWidth: true; height: 1; color: "#222631" }

            // Resolution & Refresh Rate
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                enabled: panel.hasMonitor && !panel.m.disabled

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("MODE")
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.9
                        color: "#778091"
                        Layout.fillWidth: true
                    }
                    UiButton {
                        text: panel.customModeOpen ? qsTr("Presets") : qsTr("Custom")
                        subtle: true
                        fontSize: 11
                        implicitHeight: 26
                        hPad: 8
                        onClicked: panel.customModeOpen = !panel.customModeOpen
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: !panel.customModeOpen

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 3
                        spacing: 4

                        Label {
                            text: qsTr("Resolution")
                            font.pixelSize: 11
                            color: "#9aa2b2"
                        }

                        ComboBox {
                            id: resCombo
                            Layout.fillWidth: true
                            implicitHeight: 34
                            textRole: "label"
                            model: panel.hasMonitor ? panel.m.resolutions : []
                            enabled: count > 0
                            Material.roundedScale: Math.min(4, theme.radius)
                            currentIndex: {
                                if (!panel.hasMonitor) return -1
                                var cur = panel.m.width + "x" + panel.m.height
                                for (var i = 0; i < count; ++i) {
                                    if (model[i].value === cur) return i
                                }
                                return -1
                            }
                            onActivated: (idx) => {
                                var item = model[idx]
                                if (item) backend.setMonitorResolution(panel.m.output, item.width, item.height)
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        Layout.preferredWidth: 2
                        spacing: 4

                        Label {
                            text: qsTr("Refresh")
                            font.pixelSize: 11
                            color: "#9aa2b2"
                        }

                        ComboBox {
                            id: hzCombo
                            Layout.fillWidth: true
                            implicitHeight: 34
                            textRole: "label"
                            model: panel.hasMonitor ? panel.m.refreshRates : []
                            enabled: count > 0
                            Material.roundedScale: Math.min(4, theme.radius)
                            currentIndex: {
                                if (!panel.hasMonitor) return -1
                                var best = -1
                                var bestDiff = 1e9
                                for (var i = 0; i < count; ++i) {
                                    var d = Math.abs(model[i].hz - panel.m.refreshHz)
                                    if (d < bestDiff) { bestDiff = d; best = i }
                                }
                                return bestDiff <= 0.6 ? best : -1
                            }
                            onActivated: (idx) => {
                                var item = model[idx]
                                if (item) backend.setMonitorRefresh(panel.m.output, item.hz)
                            }
                        }
                    }
                }

                // Custom mode entry (handy for offline displays or adapter caps)
                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    visible: panel.customModeOpen || (panel.hasMonitor && panel.m.resolutions.length === 0)

                    TextField {
                        id: customModeField
                        Layout.fillWidth: true
                        implicitHeight: 38
                        font.family: "monospace"
                        font.pixelSize: 12
                        text: panel.hasMonitor ? panel.m.mode : ""
                        placeholderText: qsTr("e.g. 1920x1080@60 or preferred")
                        Material.roundedScale: Math.min(4, theme.radius)
                        onAccepted: backend.setMonitorMode(panel.m.output, text)
                    }

                    UiButton {
                        text: qsTr("Set")
                        primary: true
                        implicitHeight: 38
                        onClicked: backend.setMonitorMode(panel.m.output, customModeField.text)
                    }
                }
            }

            // Divider
            Rectangle { Layout.fillWidth: true; height: 1; color: "#222631" }

            // Scale
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                enabled: panel.hasMonitor && !panel.m.disabled

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("SCALE")
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.9
                        color: "#778091"
                        Layout.fillWidth: true
                    }
                    Label {
                        text: panel.hasMonitor
                            ? (panel.m.scaleIsAuto
                                ? qsTr("auto")
                                : qsTr("%1×  (%2×%3)").arg(Number(panel.m.scale.toFixed(2)))
                                                      .arg(panel.m.logicalWidth)
                                                      .arg(panel.m.logicalHeight))
                            : ""
                        font.pixelSize: 11
                        font.family: "monospace"
                        color: "#a7b0c0"
                    }
                }

                Flow {
                    Layout.fillWidth: true
                    spacing: 6

                    UiButton {
                        text: qsTr("Auto")
                        implicitHeight: 30
                        hPad: 10
                        fontSize: 11
                        active: panel.hasMonitor && panel.m.scaleIsAuto
                        onClicked: backend.setMonitorScaleAuto(panel.m.output, true)
                    }

                    Repeater {
                        model: panel.hasMonitor ? panel.m.scalePresets : []
                        delegate: UiButton {
                            required property var modelData
                            readonly property bool isCurrent: panel.hasMonitor && !panel.m.scaleIsAuto
                                                              && Math.abs(panel.m.scale - modelData) < 0.005
                            text: Number(Number(modelData).toFixed(2)) + "×"
                            implicitHeight: 30
                            hPad: 10
                            fontSize: 11
                            active: isCurrent
                            onClicked: backend.setMonitorScale(panel.m.output, modelData, true)
                        }
                    }
                }
            }

            // Divider
            Rectangle { Layout.fillWidth: true; height: 1; color: "#222631" }

            // Orientation
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                enabled: panel.hasMonitor && !panel.m.disabled

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("ORIENTATION")
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.9
                        color: "#778091"
                        Layout.fillWidth: true
                    }
                    CheckBox {
                        text: qsTr("Flipped")
                        font.pixelSize: 11
                        checked: panel.hasMonitor && panel.m.transform >= 4
                        Material.roundedScale: Math.min(4, theme.radius)
                        onToggled: {
                            var base = panel.m.transform % 4
                            backend.setMonitorTransform(panel.m.output, checked ? base + 4 : base)
                        }
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 6

                    Repeater {
                        model: [
                            { deg: 0, label: "0°" },
                            { deg: 1, label: "90°" },
                            { deg: 2, label: "180°" },
                            { deg: 3, label: "270°" }
                        ]
                        delegate: UiButton {
                            required property var modelData
                            readonly property bool isCurrent: panel.hasMonitor && (panel.m.transform % 4) === modelData.deg
                            Layout.fillWidth: true
                            implicitHeight: 34
                            text: modelData.label
                            fontSize: 12
                            active: isCurrent
                            onClicked: {
                                var flipped = panel.m.transform >= 4 ? 4 : 0
                                backend.setMonitorTransform(panel.m.output, flipped + modelData.deg)
                            }
                        }
                    }
                }
            }

            // Divider
            Rectangle { Layout.fillWidth: true; height: 1; color: "#222631" }

            // Position & Mirror
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 8
                enabled: panel.hasMonitor && !panel.m.disabled

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("POSITION & MIRROR")
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.9
                        color: "#778091"
                        Layout.fillWidth: true
                    }
                    CheckBox {
                        text: qsTr("Auto")
                        font.pixelSize: 11
                        checked: panel.hasMonitor && panel.m.autoPosition
                        Material.roundedScale: Math.min(4, theme.radius)
                        onToggled: backend.setMonitorPosition(panel.m.output, panel.m.x, panel.m.y, checked)
                    }
                }

                RowLayout {
                    Layout.fillWidth: true
                    spacing: 8
                    enabled: panel.hasMonitor && !panel.m.autoPosition

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Label { text: "X"; font.pixelSize: 11; color: "#9aa2b2" }
                        TextField {
                            id: posXField
                            Layout.fillWidth: true
                            implicitHeight: 36
                            font.family: "monospace"
                            font.pixelSize: 12
                            text: panel.hasMonitor ? String(panel.m.x) : "0"
                            Material.roundedScale: Math.min(4, theme.radius)
                            onAccepted: {
                                var v = parseInt(text, 10)
                                if (!isNaN(v)) backend.setMonitorPosition(panel.m.output, v, panel.m.y, false)
                            }
                            onEditingFinished: {
                                var v = parseInt(text, 10)
                                if (!isNaN(v) && v !== panel.m.x)
                                    backend.setMonitorPosition(panel.m.output, v, panel.m.y, false)
                            }
                        }
                    }

                    ColumnLayout {
                        Layout.fillWidth: true
                        spacing: 3
                        Label { text: "Y"; font.pixelSize: 11; color: "#9aa2b2" }
                        TextField {
                            id: posYField
                            Layout.fillWidth: true
                            implicitHeight: 36
                            font.family: "monospace"
                            font.pixelSize: 12
                            text: panel.hasMonitor ? String(panel.m.y) : "0"
                            Material.roundedScale: Math.min(4, theme.radius)
                            onAccepted: {
                                var v = parseInt(text, 10)
                                if (!isNaN(v)) backend.setMonitorPosition(panel.m.output, panel.m.x, v, false)
                            }
                            onEditingFinished: {
                                var v = parseInt(text, 10)
                                if (!isNaN(v) && v !== panel.m.y)
                                    backend.setMonitorPosition(panel.m.output, panel.m.x, v, false)
                            }
                        }
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Label { text: qsTr("Mirror display"); font.pixelSize: 11; color: "#9aa2b2" }
                    ComboBox {
                        Layout.fillWidth: true
                        implicitHeight: 36
                        textRole: "label"
                        model: backend.mirrorTargets
                        Material.roundedScale: Math.min(4, theme.radius)
                        currentIndex: {
                            if (!panel.hasMonitor) return 0
                            var cur = panel.m.mirror || ""
                            for (var i = 0; i < count; ++i) {
                                if (model[i].output === cur) return i
                            }
                            return 0
                        }
                        onActivated: (idx) => {
                            var item = model[idx]
                            if (item) backend.setMonitorMirror(panel.m.output, item.output)
                        }
                    }
                }
            }

            // Divider
            Rectangle { Layout.fillWidth: true; height: 1; color: "#222631" }

            // Brightness
            ColumnLayout {
                Layout.fillWidth: true
                spacing: 6

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("BRIGHTNESS")
                        font.pixelSize: 10
                        font.weight: Font.DemiBold
                        font.letterSpacing: 0.9
                        color: "#778091"
                        Layout.fillWidth: true
                    }
                    Label {
                        text: backend.brightness >= 0 ? (backend.brightness + "%") : "—"
                        font.pixelSize: 11
                        font.family: "monospace"
                        color: "#a7b0c0"
                    }
                    UiButton {
                        text: qsTr("Probe")
                        subtle: true
                        fontSize: 11
                        implicitHeight: 26
                        hPad: 8
                        enabled: panel.hasMonitor && panel.m.connected && !panel.m.disabled && !backend.brightnessBusy
                        onClicked: backend.refreshBrightness(panel.m.output)
                    }
                }

                Slider {
                    Layout.fillWidth: true
                    from: 1
                    to: 100
                    stepSize: 1
                    value: backend.brightness >= 1 ? backend.brightness : 50
                    enabled: backend.brightnessSupported && panel.hasMonitor && panel.m.connected && !panel.m.disabled
                    onMoved: backend.setBrightness(panel.m.output, Math.round(value))
                }

                Label {
                    visible: !backend.brightnessSupported && backend.brightnessError.length > 0
                    Layout.fillWidth: true
                    wrapMode: Text.WordWrap
                    font.pixelSize: 11
                    color: "#6b7384"
                    text: backend.brightnessError
                }
            }

            // Divider
            Rectangle { Layout.fillWidth: true; height: 1; color: "#222631" }

            // VRR & Bit depth
            RowLayout {
                Layout.fillWidth: true
                spacing: 8
                enabled: panel.hasMonitor && !panel.m.disabled

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Label { text: qsTr("Adaptive sync (VRR)"); font.pixelSize: 11; color: "#9aa2b2" }
                    ComboBox {
                        Layout.fillWidth: true
                        implicitHeight: 36
                        model: [qsTr("Off"), qsTr("On"), qsTr("Fullscreen")]
                        currentIndex: panel.hasMonitor ? panel.m.vrr : 0
                        Material.roundedScale: Math.min(4, theme.radius)
                        onActivated: (idx) => backend.setMonitorVrr(panel.m.output, idx)
                    }
                }

                ColumnLayout {
                    Layout.fillWidth: true
                    spacing: 3
                    Label { text: qsTr("Color depth"); font.pixelSize: 11; color: "#9aa2b2" }
                    ComboBox {
                        Layout.fillWidth: true
                        implicitHeight: 36
                        model: [qsTr("Default"), "8-bit", "10-bit"]
                        currentIndex: panel.hasMonitor ? (panel.m.bitdepth === 8 ? 1 : (panel.m.bitdepth === 10 ? 2 : 0)) : 0
                        Material.roundedScale: Math.min(4, theme.radius)
                        onActivated: (idx) => backend.setMonitorBitdepth(panel.m.output, idx === 1 ? 8 : (idx === 2 ? 10 : 0))
                    }
                }
            }

            // Lua preview
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: luaCol.implicitHeight + 16
                color: "#0b0d12"
                border.width: 1
                border.color: "#222631"
                radius: Math.min(4, theme.radius)

                ColumnLayout {
                    id: luaCol
                    anchors.fill: parent
                    anchors.margins: 8
                    spacing: 4

                    Label {
                        text: qsTr("monitors.lua rule")
                        font.pixelSize: 10
                        font.letterSpacing: 0.7
                        color: "#697283"
                    }

                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WrapAnywhere
                        font.family: "monospace"
                        font.pixelSize: 10
                        color: "#b7c2d6"
                        text: backend.selectedLuaPreview
                    }
                }
            }
        }
    }
}
