import QtQuick
import QtQuick.Controls

AbstractButton {
    id: btn

    property bool primary: false
    property bool active: false
    property bool subtle: false
    property color textColor: "transparent"
    property int fontSize: 12
    property int fontWeightValue: (primary || active) ? Font.DemiBold : Font.Normal
    property int hPad: subtle ? 9 : 12
    property int vPad: 0
    property int radiusOverride: -1
    property bool showBorder: !subtle || active || primary || hovered

    readonly property int effectiveRadius: radiusOverride >= 0 ? radiusOverride : Math.min(4, theme.radius)
    readonly property color resolvedFg: {
        if (!enabled)
            return "#555d6d"
        if (primary || active)
            return theme.accentForeground
        if (textColor.a > 0)
            return textColor
        return hovered ? "#ffffff" : "#cfd5e1"
    }

    implicitHeight: 32
    implicitWidth: Math.max(implicitHeight, labelItem.implicitWidth)
    hoverEnabled: true
    focusPolicy: Qt.TabFocus

    background: Rectangle {
        radius: btn.effectiveRadius
        color: {
            if (!btn.enabled)
                return btn.primary ? "#1f2430" : "transparent"
            if (btn.primary || btn.active)
                return btn.pressed ? Qt.darker(theme.accent, 1.18)
                     : (btn.hovered ? Qt.lighter(theme.accent, 1.1) : theme.accent)
            if (btn.subtle)
                return btn.pressed ? "#282e3c" : (btn.hovered ? "#1e2330" : "transparent")
            return btn.pressed ? "#2a3040" : (btn.hovered ? "#222734" : "#181c26")
        }
        border.width: btn.showBorder && !(btn.primary || btn.active) ? 1 : 0
        border.color: !btn.enabled ? "#252935" : (btn.hovered ? "#495368" : "#2f3646")
    }

    contentItem: Label {
        id: labelItem
        text: btn.text
        font.pixelSize: btn.fontSize
        font.weight: btn.fontWeightValue
        color: btn.resolvedFg
        horizontalAlignment: Text.AlignHCenter
        verticalAlignment: Text.AlignVCenter
        leftPadding: btn.hPad
        rightPadding: btn.hPad
        topPadding: btn.vPad
        bottomPadding: btn.vPad
        elide: Text.ElideRight
    }
}
