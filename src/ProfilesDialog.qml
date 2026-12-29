import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

Rectangle {
    id: overlay
    color: Qt.rgba(0, 0, 0, 0.64)
    visible: false
    z: 200

    property string renamingName: ""
    signal closeRequested()

    MouseArea {
        anchors.fill: parent
        onClicked: overlay.closeRequested()
    }

    Rectangle {
        width: Math.min(580, parent.width - 48)
        height: Math.min(540, parent.height - 64)
        anchors.centerIn: parent
        color: "#151820"
        border.width: 1
        border.color: "#2c3140"
        radius: theme.radius

        MouseArea { anchors.fill: parent }

        ColumnLayout {
            anchors.fill: parent
            anchors.margins: 20
            spacing: 14

            RowLayout {
                Layout.fillWidth: true
                spacing: 12
                ColumnLayout {
                    spacing: 2
                    Label {
                        text: qsTr("Layout Profiles")
                        font.pixelSize: 18
                        font.weight: Font.Bold
                        color: "#f4f5f8"
                    }
                    Label {
                        text: qsTr("Save and switch desk, docked, or adapter setups in one click.")
                        font.pixelSize: 12
                        color: "#80899a"
                    }
                }
                Item { Layout.fillWidth: true }
                UiButton {
                    text: qsTr("Close")
                    subtle: true
                    implicitHeight: 32
                    Layout.alignment: Qt.AlignTop
                    onClicked: overlay.closeRequested()
                }
            }

            // Save current layout row
            Rectangle {
                Layout.fillWidth: true
                implicitHeight: saveCol.implicitHeight + 20
                color: "#101218"
                border.width: 1
                border.color: "#252935"
                radius: Math.min(4, theme.radius)

                ColumnLayout {
                    id: saveCol
                    anchors.fill: parent
                    anchors.margins: 10
                    spacing: 8

                    Label {
                        text: qsTr("Save current layout as profile")
                        font.pixelSize: 11
                        font.weight: Font.DemiBold
                        color: "#a7b0c0"
                    }

                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8

                        TextField {
                            id: nameField
                            Layout.fillWidth: true
                            implicitHeight: 38
                            placeholderText: qsTr("e.g. Desk 3-Monitor")
                            Material.roundedScale: Math.min(4, theme.radius)
                            onAccepted: {
                                if (backend.saveProfile(nameField.text, notesField.text)) {
                                    nameField.text = ""
                                    notesField.text = ""
                                }
                            }
                        }

                        UiButton {
                            text: qsTr("Save")
                            primary: true
                            enabled: nameField.text.trim().length > 0
                            implicitHeight: 38
                            hPad: 16
                            onClicked: {
                                if (backend.saveProfile(nameField.text, notesField.text)) {
                                    nameField.text = ""
                                    notesField.text = ""
                                }
                            }
                        }
                    }

                    TextField {
                        id: notesField
                        Layout.fillWidth: true
                        implicitHeight: 34
                        font.pixelSize: 12
                        placeholderText: qsTr("Optional note (e.g. direct HDMI 144Hz)")
                        Material.roundedScale: Math.min(4, theme.radius)
                    }
                }
            }

            // Profile list
            ListView {
                id: listView
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                spacing: 8
                model: backend.profiles

                Label {
                    anchors.centerIn: parent
                    visible: listView.count === 0
                    text: qsTr("No saved profiles yet.")
                    font.pixelSize: 13
                    color: "#6b7384"
                }

                delegate: Rectangle {
                    required property var modelData
                    width: listView.width
                    implicitHeight: rowCol.implicitHeight + 18
                    color: "#1b1f29"
                    border.width: 1
                    border.color: "#282e3c"
                    radius: Math.min(4, theme.radius)

                    ColumnLayout {
                        id: rowCol
                        anchors.fill: parent
                        anchors.margins: 10
                        spacing: 6

                        RowLayout {
                            Layout.fillWidth: true
                            spacing: 8

                            ColumnLayout {
                                Layout.fillWidth: true
                                spacing: 2
                                visible: overlay.renamingName !== modelData.name

                                Label {
                                    text: modelData.name
                                    font.pixelSize: 14
                                    font.weight: Font.DemiBold
                                    color: "#f2f3f6"
                                }
                                Label {
                                    Layout.fillWidth: true
                                    text: modelData.summary
                                    font.pixelSize: 11
                                    font.family: "monospace"
                                    color: "#8993a6"
                                    wrapMode: Text.WordWrap
                                }
                                Label {
                                    visible: modelData.notes && modelData.notes.length > 0
                                    text: modelData.notes
                                    font.pixelSize: 11
                                    color: "#6f7889"
                                    elide: Text.ElideRight
                                }
                            }

                            RowLayout {
                                Layout.fillWidth: true
                                visible: overlay.renamingName === modelData.name
                                spacing: 6
                                TextField {
                                    id: renameField
                                    Layout.fillWidth: true
                                    implicitHeight: 34
                                    text: modelData.name
                                    Material.roundedScale: Math.min(4, theme.radius)
                                    onAccepted: {
                                        if (backend.renameProfile(modelData.name, text))
                                            overlay.renamingName = ""
                                    }
                                }
                                UiButton {
                                    text: qsTr("Save")
                                    primary: true
                                    implicitHeight: 34
                                    onClicked: {
                                        if (backend.renameProfile(modelData.name, renameField.text))
                                            overlay.renamingName = ""
                                    }
                                }
                            }

                            UiButton {
                                text: qsTr("Load")
                                primary: true
                                implicitHeight: 32
                                hPad: 14
                                visible: overlay.renamingName !== modelData.name
                                onClicked: {
                                    if (backend.loadProfile(modelData.name))
                                        overlay.closeRequested()
                                }
                            }

                            UiButton {
                                text: qsTr("Rename")
                                subtle: true
                                implicitHeight: 32
                                fontSize: 11
                                visible: overlay.renamingName !== modelData.name
                                onClicked: overlay.renamingName = modelData.name
                            }

                            UiButton {
                                text: qsTr("Delete")
                                subtle: true
                                implicitHeight: 32
                                fontSize: 11
                                textColor: "#f87171"
                                visible: overlay.renamingName !== modelData.name
                                onClicked: backend.deleteProfile(modelData.name)
                            }
                        }
                    }
                }
            }
        }
    }
}
