import QtQuick
import Iolite.Theme

// Two columns of label-over-value pairs. model: [[label, value], ...]
Grid {
    id: grid
    property var model: []
    columns: 2
    columnSpacing: Theme.pad
    rowSpacing: Theme.pad * 0.75
    width: parent ? parent.width : 0
    Repeater {
        model: grid.model
        delegate: Column {
            required property var modelData
            width: (grid.width - grid.columnSpacing) / 2
            spacing: 2
            Text {
                text: modelData[0]
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
            }
            Text {
                width: parent.width
                wrapMode: Text.WordWrap
                text: modelData[1]
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontTitle
                font.weight: Font.DemiBold
            }
        }
    }
}
