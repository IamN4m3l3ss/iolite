import QtQuick
import Iolite.Theme

// One resource on the Performance list: name, value, detail line and a small
// live graph. Tap for the full view.
Rectangle {
    id: tile
    property string name
    property string value
    property string detail
    property color accent: Theme.m3primary
    property var values: []
    property var values2: []
    property real maxValue: 1
    property bool available: true
    signal clicked

    width: parent ? parent.width : 0
    height: 96
    radius: Theme.radiusLarge
    color: area.pressed ? Theme.m3surfaceContainerHigh : Theme.m3surfaceContainer
    Behavior on color { ColorAnimation { duration: Theme.durationShort } }

    Column {
        anchors.left: parent.left
        anchors.leftMargin: Theme.pad
        anchors.right: mini.left
        anchors.rightMargin: Theme.gap
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            text: tile.name
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
        }
        Text {
            text: tile.value
            color: tile.available ? tile.accent : Theme.m3onSurfaceVariant
            font.family: Theme.fontFamily
            font.pixelSize: tile.available ? Theme.fontHeadline - 2 : Theme.fontBody
            font.weight: tile.available ? Font.Bold : Font.Normal
        }
        Text {
            width: parent.width
            elide: Text.ElideRight
            text: tile.detail
            color: Theme.m3onSurfaceVariant
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
        }
    }
    FramedGraph {
        id: mini
        anchors.right: parent.right
        anchors.rightMargin: Theme.pad
        anchors.verticalCenter: parent.verticalCenter
        width: 156
        height: 64
        labels: false
        values: tile.values
        values2: tile.values2
        maxValue: tile.maxValue
        color: tile.accent
        color2: Theme.m3secondary
        opacity: tile.available ? 1 : 0.35
    }
    MouseArea { id: area; anchors.fill: parent; onClicked: tile.clicked() }
}
