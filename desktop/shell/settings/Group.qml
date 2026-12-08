import QtQuick
import Iolite.Theme

// A titled group of rows in one rounded container; rows are split by 2 px
// gaps, so the group reads as a column of connected tiles.
Column {
    id: g
    property string title: ""
    default property alias rows: box.data
    width: parent ? parent.width : 400
    spacing: 8

    Text {
        visible: g.title !== ""
        x: 8
        text: g.title
        color: Theme.m3primary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        font.weight: Font.DemiBold
    }
    Column {
        id: box
        width: parent.width
        spacing: 2
    }
}
