import QtQuick

// Pill button. kind: filled | tonal | outlined | text. Optional leading icon.
Pressable {
    id: b
    property string text
    property string icon: ""
    property string kind: "filled"
    property bool danger: false
    property bool enabled: true
    readonly property color fg: kind === "filled" ? (danger ? Theme.m3onError : Theme.m3onPrimary)
                              : kind === "tonal" ? (danger ? Theme.m3error : Theme.m3onPrimaryContainer)
                              : (danger ? Theme.m3error : Theme.m3primary)
    implicitWidth: row.implicitWidth + 48
    implicitHeight: Theme.touch
    restRadius: height / 2
    pressedRadius: height * 0.3
    opacity: enabled ? 1 : 0.38
    area.enabled: enabled
    color: kind === "filled" ? (danger ? Theme.m3error : Theme.m3primary)
         : kind === "tonal" ? (danger ? Theme.m3errorContainer : Theme.m3primaryContainer)
         : pressed ? Theme.alpha(fg, 0.12) : "transparent"
    border.width: kind === "outlined" ? 1 : 0
    border.color: Theme.m3outline
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        MaterialIcon { visible: b.icon !== ""; text: b.icon; size: 20; color: b.fg; anchors.verticalCenter: parent.verticalCenter }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: b.text
            color: b.fg
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            font.weight: Font.DemiBold
        }
    }
}
