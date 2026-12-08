import QtQuick

// A titled group of ListItems with 2 px seams between them.
Column {
    id: group
    property string title: ""
    default property alias rows: box.data
    width: parent ? parent.width : 400
    spacing: 8

    Text {
        visible: group.title !== ""
        x: 20
        text: group.title
        color: Theme.m3primary
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        font.weight: Font.DemiBold
    }
    Column {
        id: box
        width: parent.width
        spacing: 2
    }
}
