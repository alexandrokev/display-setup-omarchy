import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: overlay
    color: Qt.rgba(0, 0, 0, 0.64)
    visible: false
    z: 210
    signal closeRequested()

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.closeRequested()
    }

    Rectangle {
        width: 480
        implicitHeight: col.implicitHeight + 40
        anchors.centerIn: parent
        color: "#151820"
        border.width: 1
        border.color: "#2c3140"
        radius: theme.radius

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            id: col
            anchors.fill: parent
            anchors.margins: 20
            spacing: 12

            RowLayout {
                Layout.fillWidth: true
                Label {
                    text: qsTr("Keyboard Shortcuts")
                    font.pixelSize: 17
                    font.weight: Font.Bold
                    color: "#f4f5f8"
                    Layout.fillWidth: true
                }
                UiButton {
                    text: qsTr("Close")
                    subtle: true
                    implicitHeight: 30
                    onClicked: overlay.closeRequested()
                }
            }

            Repeater {
                model: [
                    { key: "Space", desc: qsTr("Identify displays") },
                    { key: "Ctrl + Enter / Ctrl + S", desc: qsTr("Apply & preview changes") },
                    { key: "Enter", desc: qsTr("Keep previewed changes") },
                    { key: "Esc", desc: qsTr("Revert preview or close overlay") },
                    { key: "Arrow keys", desc: qsTr("Nudge selected display 1 px") },
                    { key: "Shift + Arrows", desc: qsTr("Nudge selected display 10 px") },
                    { key: "Ctrl + Z / Ctrl + Shift + Z", desc: qsTr("Undo / Redo") },
                    { key: "P", desc: qsTr("Open layout profiles") },
                    { key: "Ctrl + R", desc: qsTr("Refresh from Hyprland") },
                    { key: "?", desc: qsTr("Toggle shortcuts overlay") },
                    { key: "Q", desc: qsTr("Quit") }
                ]
                delegate: RowLayout {
                    required property var modelData
                    Layout.fillWidth: true
                    spacing: 12

                    Rectangle {
                        Layout.preferredWidth: 196
                        implicitHeight: 26
                        color: "#0e1015"
                        border.width: 1
                        border.color: "#2b3140"
                        radius: Math.min(4, theme.radius)

                        Label {
                            id: keyLbl
                            anchors.centerIn: parent
                            text: modelData.key
                            font.pixelSize: 11
                            font.family: "monospace"
                            color: theme.accent
                        }
                    }

                    Label {
                        Layout.fillWidth: true
                        text: modelData.desc
                        font.pixelSize: 12
                        color: "#d4d9e3"
                    }
                }
            }
        }
    }
}
