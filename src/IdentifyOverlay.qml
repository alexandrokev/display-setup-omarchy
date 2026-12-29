import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Window

Item {
    id: root

    Instantiator {
        model: backend.identifyVisible ? Qt.application.screens : []

        delegate: Window {
            required property var modelData
            screen: modelData
            visible: true
            flags: Qt.FramelessWindowHint | Qt.WindowStaysOnTopHint
            color: "transparent"
            x: modelData.virtualX
            y: modelData.virtualY
            width: modelData.width
            height: modelData.height
            title: "display-setup-identify-" + modelData.name

            Rectangle {
                anchors.centerIn: parent
                width: badgeCol.implicitWidth + 72
                height: badgeCol.implicitHeight + 48
                color: Qt.rgba(0.06, 0.07, 0.09, 0.92)
                border.width: 3
                border.color: theme.accent
                radius: theme.radius

                Column {
                    id: badgeCol
                    anchors.centerIn: parent
                    spacing: 8

                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: modelData.name
                        font.pixelSize: 56
                        font.weight: Font.Bold
                        color: theme.accent
                    }

                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: modelData.width + "×" + modelData.height
                              + (modelData.model && modelData.model.length > 0 ? "  ·  " + modelData.model : "")
                        font.pixelSize: 18
                        font.family: "monospace"
                        color: "#e6e9f0"
                    }

                    Label {
                        anchors.horizontalCenter: parent.horizontalCenter
                        text: qsTr("Click anywhere or press Esc to dismiss")
                        font.pixelSize: 12
                        color: "#80899a"
                    }
                }
            }

            MouseArea {
                anchors.fill: parent
                onClicked: backend.dismissIdentify()
            }
        }
    }
}
