import QtQuick
import Iolite.Theme

// Pill button with an optional leading Material Symbol.
Rectangle {
    id: b
    property string text
    property string icon
    property color fill: Theme.m3surfaceContainerHighest
    property color ink: Theme.m3onSurface
    signal clicked

    implicitWidth: row.implicitWidth + 40
    implicitHeight: 48
    radius: tap.pressed ? 14 : height / 2
    color: tap.pressed ? Qt.lighter(fill, 1.2) : fill
    Behavior on color { ColorAnimation { duration: Theme.durationShort } }
    Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack; easing.overshoot: 2 } }
    Row {
        id: row
        anchors.centerIn: parent
        spacing: 8
        MaterialIcon {
            visible: b.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            text: b.icon
            size: 20
            color: b.ink
        }
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: b.text
            color: b.ink
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            font.weight: Font.DemiBold
        }
    }
    MouseArea { id: tap; anchors.fill: parent; onClicked: b.clicked() }
}
