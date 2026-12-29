import QtQuick
import QtQuick.Controls
import QtQuick.Controls.Material
import QtQuick.Layouts

ApplicationWindow {
    id: win
    width: 1140
    height: 760
    minimumWidth: 840
    minimumHeight: 560
    visible: true
    title: qsTr("Display Setup")
    color: "#0d0e11"

    Material.theme: Material.Dark
    Material.accent: theme.accent
    Material.roundedScale: theme.radius

    property bool helpVisible: false
    property bool profilesVisible: false
    property bool issuesVisible: false
    property bool quitConfirmVisible: false
    readonly property bool typingInField: activeFocusItem !== null
                                          && activeFocusItem.cursorPosition !== undefined
                                          && !activeFocusItem.readOnly

    function requestQuit() {
        if (backend.pendingConfirm) {
            backend.revertPreview()
            Qt.quit()
            return
        }
        if (backend.hasChanges) {
            quitConfirmVisible = true
            return
        }
        Qt.quit()
    }

    onClosing: (close) => {
        if (backend.pendingConfirm) {
            backend.revertPreview()
            return
        }
        if (backend.hasChanges && !quitConfirmVisible) {
            close.accepted = false
            quitConfirmVisible = true
        }
    }

    Shortcut { sequence: "?"; context: Qt.ApplicationShortcut; enabled: !win.typingInField; onActivated: win.helpVisible = !win.helpVisible }
    Shortcut { sequence: "Q"; context: Qt.ApplicationShortcut; enabled: !win.typingInField; onActivated: win.requestQuit() }
    Shortcut {
        sequence: "Space"
        context: Qt.ApplicationShortcut
        enabled: !win.profilesVisible && !win.typingInField
        onActivated: backend.identifyDisplays()
    }
    Shortcut {
        sequence: "P"
        context: Qt.ApplicationShortcut
        enabled: !win.profilesVisible && !win.typingInField
        onActivated: win.profilesVisible = true
    }
    Shortcut {
        sequence: "Ctrl+R"
        context: Qt.ApplicationShortcut
        onActivated: backend.refresh()
    }
    Shortcut {
        sequences: [StandardKey.Undo]
        context: Qt.ApplicationShortcut
        enabled: backend.canUndo
        onActivated: backend.undo()
    }
    Shortcut {
        sequences: [StandardKey.Redo]
        context: Qt.ApplicationShortcut
        enabled: backend.canRedo
        onActivated: backend.redo()
    }
    Shortcut {
        sequences: ["Ctrl+Return", "Ctrl+Enter", "Ctrl+S"]
        context: Qt.ApplicationShortcut
        onActivated: {
            if (backend.pendingConfirm) backend.confirmApply()
            else if (backend.canApply) backend.applyPreview()
        }
    }
    Shortcut {
        sequence: "Return"
        context: Qt.ApplicationShortcut
        enabled: backend.pendingConfirm
        onActivated: backend.confirmApply()
    }
    Shortcut {
        sequence: "Escape"
        context: Qt.ApplicationShortcut
        onActivated: {
            if (backend.identifyVisible) backend.dismissIdentify()
            else if (backend.pendingConfirm) backend.revertPreview()
            else if (win.quitConfirmVisible) win.quitConfirmVisible = false
            else if (win.helpVisible) win.helpVisible = false
            else if (win.profilesVisible) win.profilesVisible = false
            else if (win.issuesVisible) win.issuesVisible = false
        }
    }
    Shortcut { sequence: "Left"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(-1, 0) }
    Shortcut { sequence: "Right"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(1, 0) }
    Shortcut { sequence: "Up"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(0, -1) }
    Shortcut { sequence: "Down"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(0, 1) }
    Shortcut { sequence: "Shift+Left"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(-10, 0) }
    Shortcut { sequence: "Shift+Right"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(10, 0) }
    Shortcut { sequence: "Shift+Up"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(0, -10) }
    Shortcut { sequence: "Shift+Down"; context: Qt.ApplicationShortcut; enabled: !win.profilesVisible && !win.typingInField; onActivated: backend.nudgeSelected(0, 10) }

    IdentifyOverlay {}

    Item {
        anchors.fill: parent
        LayoutMirroring.enabled: Qt.application.layoutDirection === Qt.RightToLeft
        LayoutMirroring.childrenInherit: true

        ColumnLayout {
            anchors.fill: parent
            spacing: 0

            // Top Toolbar
            Rectangle {
                Layout.fillWidth: true
                height: 54
                color: "#111319"

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: "#232732"
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 14
                    spacing: 12

                    // Subtle geometric mark
                    Item {
                        width: 22
                        height: 22
                        Rectangle {
                            x: 0; y: 4; width: 14; height: 11
                            radius: Math.min(2, theme.radius)
                            color: "transparent"
                            border.width: 2
                            border.color: theme.accent
                        }
                        Rectangle {
                            x: 16; y: 2; width: 6; height: 16
                            radius: Math.min(2, theme.radius)
                            color: theme.accent
                            opacity: 0.75
                        }
                    }

                    Label {
                        text: qsTr("Display Setup")
                        font.pixelSize: 15
                        font.weight: Font.Bold
                        color: "#f4f5f8"
                    }

                    Rectangle {
                        height: 22
                        width: summaryText.implicitWidth + 14
                        radius: Math.min(4, theme.radius)
                        color: "#1a1d26"
                        border.width: 1
                        border.color: "#292f3d"

                        Label {
                            id: summaryText
                            anchors.centerIn: parent
                            text: translator.language !== ""
                                ? qsTr("%n displays", "", backend.connectedCount)
                                  + (backend.offlineCount > 0 ? " · " + qsTr("%n offline", "", backend.offlineCount) : "")
                                  + " · GDK_SCALE " + backend.previewGdkScale
                                : ""
                            font.pixelSize: 11
                            font.family: "monospace"
                            color: "#98a1b2"
                        }
                    }

                    Item { Layout.fillWidth: true }

                    UiButton {
                        text: qsTr("Identify")
                        subtle: true
                        implicitHeight: 32
                        onClicked: backend.identifyDisplays()
                    }

                    UiButton {
                        text: backend.profiles.length > 0
                            ? qsTr("Profiles (%1)").arg(backend.profiles.length)
                            : qsTr("Profiles")
                        subtle: true
                        implicitHeight: 32
                        onClicked: win.profilesVisible = true
                    }

                    UiButton {
                        text: qsTr("Refresh")
                        subtle: true
                        implicitHeight: 32
                        onClicked: backend.refresh()
                    }

                    Rectangle { width: 1; height: 18; color: "#272c38" }

                    UiButton {
                        text: qsTr("Undo")
                        subtle: true
                        implicitHeight: 32
                        enabled: backend.canUndo
                        onClicked: backend.undo()
                    }

                    UiButton {
                        text: qsTr("Redo")
                        subtle: true
                        implicitHeight: 32
                        enabled: backend.canRedo
                        onClicked: backend.redo()
                    }

                    UiButton {
                        text: "?"
                        subtle: true
                        implicitWidth: 32
                        implicitHeight: 32
                        fontSize: 13
                        fontWeightValue: Font.Bold
                        hPad: 0
                        onClicked: win.helpVisible = !win.helpVisible
                    }
                }
            }

            // Safe-apply countdown banner
            Rectangle {
                Layout.fillWidth: true
                Layout.preferredHeight: backend.pendingConfirm ? 56 : 0
                visible: backend.pendingConfirm
                color: Qt.rgba(Qt.color(theme.accent).r, Qt.color(theme.accent).g, Qt.color(theme.accent).b, 0.16)
                clip: true

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: theme.accent
                }

                Rectangle {
                    anchors.bottom: parent.bottom
                    anchors.left: parent.left
                    height: 3
                    width: parent.width * Math.max(0, Math.min(1, backend.revertSecondsLeft / 15.0))
                    color: theme.accent
                    Behavior on width { NumberAnimation { duration: 250 } }
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 16
                    spacing: 12

                    Label {
                        text: qsTr("Keep these display settings?")
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: "#f7f8fa"
                    }

                    Label {
                        text: translator.language !== ""
                            ? qsTr("Reverting in %n s", "", backend.revertSecondsLeft)
                            : ""
                        font.pixelSize: 12
                        font.family: "monospace"
                        color: theme.accent
                    }

                    Item { Layout.fillWidth: true }

                    UiButton {
                        text: qsTr("Revert now")
                        implicitHeight: 34
                        onClicked: backend.revertPreview()
                    }

                    UiButton {
                        text: qsTr("Keep changes")
                        primary: true
                        implicitHeight: 34
                        hPad: 16
                        onClicked: backend.confirmApply()
                    }
                }
            }

            // Main content split
            RowLayout {
                Layout.fillWidth: true
                Layout.fillHeight: true
                spacing: 0

                MonitorCanvas {
                    Layout.fillWidth: true
                    Layout.fillHeight: true
                }

                InspectorPanel {
                    Layout.preferredWidth: 368
                    Layout.minimumWidth: 320
                    Layout.fillHeight: true
                }
            }

            // Bottom status & apply bar
            Rectangle {
                Layout.fillWidth: true
                height: 54
                color: "#111319"

                Rectangle {
                    anchors.top: parent.top
                    anchors.left: parent.left
                    anchors.right: parent.right
                    height: 1
                    color: "#232732"
                }

                RowLayout {
                    anchors.fill: parent
                    anchors.leftMargin: 18
                    anchors.rightMargin: 16
                    spacing: 10

                    Rectangle {
                        width: 8
                        height: 8
                        radius: 4
                        color: backend.statusKind === "error" ? "#f87171"
                             : (backend.statusKind === "warn" ? "#fbbf24"
                             : (backend.statusKind === "ok" ? "#4ade80" : "#6482bf"))
                    }

                    Label {
                        Layout.fillWidth: true
                        text: backend.statusMessage
                        font.pixelSize: 12
                        color: "#c5cbd6"
                        elide: Text.ElideRight
                    }

                    UiButton {
                        visible: backend.errorCount > 0 || backend.warningCount > 0
                        text: backend.errorCount > 0
                            ? qsTr("%1 errors").arg(backend.errorCount)
                            : qsTr("%n warnings", "", backend.warningCount)
                        subtle: true
                        implicitHeight: 30
                        fontSize: 11
                        textColor: backend.errorCount > 0 ? "#f87171" : "#fbbf24"
                        onClicked: win.issuesVisible = !win.issuesVisible
                    }

                    UiButton {
                        visible: backend.lastBackupAvailable
                        text: qsTr("Restore backup")
                        subtle: true
                        implicitHeight: 32
                        onClicked: backend.restoreLastBackup()
                    }

                    UiButton {
                        text: qsTr("Discard")
                        subtle: true
                        implicitHeight: 34
                        enabled: backend.hasChanges || backend.pendingConfirm
                        onClicked: backend.discardChanges()
                    }

                    UiButton {
                        text: backend.hasChanges
                            ? qsTr("Apply (%1)").arg(backend.changeCount)
                            : qsTr("Apply")
                        primary: backend.canApply
                        enabled: backend.canApply
                        implicitHeight: 36
                        hPad: 18
                        onClicked: backend.applyPreview()
                    }
                }
            }
        }

        // Issues drawer popup
        Rectangle {
            visible: win.issuesVisible
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.rightMargin: 18
            anchors.bottomMargin: 62
            width: 400
            implicitHeight: Math.min(280, issueCol.implicitHeight + 28)
            color: "#171a23"
            border.width: 1
            border.color: "#2e3444"
            radius: theme.radius
            z: 180

            ColumnLayout {
                id: issueCol
                anchors.fill: parent
                anchors.margins: 14
                spacing: 8

                RowLayout {
                    Layout.fillWidth: true
                    Label {
                        text: qsTr("Validation & Warnings")
                        font.pixelSize: 13
                        font.weight: Font.DemiBold
                        color: "#f4f5f8"
                        Layout.fillWidth: true
                    }
                    UiButton {
                        text: qsTr("Close")
                        subtle: true
                        implicitHeight: 26
                        fontSize: 11
                        onClicked: win.issuesVisible = false
                    }
                }

                Repeater {
                    model: backend.issues
                    delegate: RowLayout {
                        required property var modelData
                        Layout.fillWidth: true
                        spacing: 8
                        Rectangle {
                            width: 6
                            height: 6
                            radius: 3
                            color: modelData.severity === "error" ? "#f87171" : "#fbbf24"
                        }
                        Label {
                            Layout.fillWidth: true
                            wrapMode: Text.WordWrap
                            font.pixelSize: 12
                            color: "#cfd5e1"
                            text: modelData.message
                        }
                    }
                }
            }
        }

        // Profiles modal
        ProfilesDialog {
            anchors.fill: parent
            visible: win.profilesVisible
            onCloseRequested: win.profilesVisible = false
        }

        // Shortcuts overlay
        HelpOverlay {
            anchors.fill: parent
            visible: win.helpVisible
            onCloseRequested: win.helpVisible = false
        }

        // Quit confirmation overlay
        Rectangle {
            anchors.fill: parent
            visible: win.quitConfirmVisible
            color: Qt.rgba(0, 0, 0, 0.64)
            z: 220

            MouseArea { anchors.fill: parent }

            Rectangle {
                width: 390
                implicitHeight: quitCol.implicitHeight + 36
                anchors.centerIn: parent
                color: "#151820"
                border.width: 1
                border.color: "#2c3140"
                radius: theme.radius

                ColumnLayout {
                    id: quitCol
                    anchors.fill: parent
                    anchors.margins: 18
                    spacing: 14

                    Label {
                        text: qsTr("Discard unsaved changes?")
                        font.pixelSize: 16
                        font.weight: Font.Bold
                        color: "#f4f5f8"
                    }
                    Label {
                        Layout.fillWidth: true
                        wrapMode: Text.WordWrap
                        font.pixelSize: 12
                        color: "#98a1b2"
                        text: qsTr("You have unapplied changes in the layout. Quit without writing monitors.lua?")
                    }
                    RowLayout {
                        Layout.fillWidth: true
                        spacing: 8
                        Item { Layout.fillWidth: true }
                        UiButton {
                            text: qsTr("Cancel")
                            subtle: true
                            implicitHeight: 34
                            onClicked: win.quitConfirmVisible = false
                        }
                        UiButton {
                            text: qsTr("Quit")
                            primary: true
                            implicitHeight: 34
                            hPad: 16
                            onClicked: {
                                win.quitConfirmVisible = false
                                Qt.quit()
                            }
                        }
                    }
                }
            }
        }
    }
}
