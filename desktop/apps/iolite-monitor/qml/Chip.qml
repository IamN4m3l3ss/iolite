import QtQuick
import Iolite.Theme

// Selectable pill.
Rectangle {
    id: chip
    property string text
    property bool selected
    signal clicked

    implicitWidth: label.implicitWidth + 28
    implicitHeight: 36
    radius: height / 2
    color: selected ? Theme.m3primaryContainer : (area.pressed ? Theme.m3surfaceContainerHighest : Theme.m3surfaceContainerHigh)
    border.width: selected ? 0 : 1
    border.color: Theme.m3outlineVariant
    Behavior on color { ColorAnimation { duration: Theme.durationShort } }

    Text {
        id: label
        anchors.centerIn: parent
        text: chip.text
        color: chip.selected ? Theme.m3onPrimaryContainer : Theme.m3onSurfaceVariant
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        font.weight: chip.selected ? Font.DemiBold : Font.Normal
    }
    MouseArea {
        id: area
        anchors.fill: parent
        anchors.margins: -4          // a little more to hit
        onClicked: chip.clicked()
    }
}
