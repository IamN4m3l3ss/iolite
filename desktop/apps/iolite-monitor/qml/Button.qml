import QtQuick
import Iolite.Theme

// Filled or tonal action button.
Rectangle {
    id: b
    property string text
    property color fill: Theme.m3surfaceContainerHighest
    property color ink: Theme.m3onSurface
    signal clicked

    implicitWidth: label.implicitWidth + 36
    implicitHeight: Theme.touch
    radius: height / 2
    color: area.pressed ? Qt.lighter(fill, 1.25) : fill
    Behavior on color { ColorAnimation { duration: Theme.durationShort } }
    Text {
        id: label
        anchors.centerIn: parent
        text: b.text
        color: b.ink
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        font.weight: Font.DemiBold
    }
    MouseArea { id: area; anchors.fill: parent; onClicked: b.clicked() }
}
