import QtQuick
import Iolite.Theme

// Two columns of small tiles, label over value. model: [[label, value], ...].
// Delegates are kept while only the values change (one per index).
Grid {
    id: grid
    property var model: []
    columns: 2
    spacing: 8
    width: parent ? parent.width : 0
    Repeater {
        model: grid.model.length
        delegate: Rectangle {
            required property int index
            readonly property var pair: grid.model[index] || ["", ""]
            width: (grid.width - grid.spacing) / 2
            height: Math.max(64, col.height + 24)
            radius: Theme.radiusInner
            color: Theme.m3surfaceContainerHigh
            Column {
                id: col
                x: 14
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 28
                spacing: 3
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: pair[0]
                    color: Theme.m3onSurfaceVariant
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                }
                Text {
                    width: parent.width
                    wrapMode: Text.WordWrap
                    text: pair[1]
                    color: Theme.m3onSurface
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    font.features: { "tnum": 1 }
                }
            }
        }
    }
}
