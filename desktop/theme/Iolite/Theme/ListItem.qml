import QtQuick

// One list row: icon in a tonal circle, title, supporting text, and on the
// right a switch, a chevron, a spinner or a custom item. Inside a ListGroup
// the first and last rows round the group's outer corners.
Pressable {
    id: row
    property string icon: ""
    property string title: ""
    property string detail: ""
    property color detailColor: Theme.m3onSurfaceVariant
    property bool toggle: false          // show a switch
    property bool checked: false
    property bool chevron: false
    property bool busy: false
    property bool emphasized: false
    property bool selected: false
    property alias leading: lead.data    // replaces the icon badge
    property alias trailing: trail.data
    signal switched(bool on)

    width: parent ? parent.width : 400
    height: Math.max(Theme.rowHeight, texts.implicitHeight + 26)
    restRadius: 6
    pressedRadius: 20

    readonly property bool isRow: true
    readonly property var rowsHere: parent ? parent.visibleChildren.filter(c => c.isRow === true) : []
    readonly property bool isFirst: rowsHere.length > 0 && rowsHere[0] === row
    readonly property bool isLast: rowsHere.length > 0 && rowsHere[rowsHere.length - 1] === row
    readonly property real outer: pressed ? pressedRadius : Theme.radiusCard
    readonly property real inner: pressed ? pressedRadius : restRadius
    topLeftRadius: isFirst ? outer : inner
    topRightRadius: isFirst ? outer : inner
    bottomLeftRadius: isLast ? outer : inner
    bottomRightRadius: isLast ? outer : inner
    color: emphasized || selected ? Theme.m3primaryContainer
         : pressed ? Theme.m3surfaceContainerHighest : Theme.m3surfaceContainer

    readonly property bool customLeading: lead.children.length > 0
    readonly property real leadW: customLeading ? lead.childrenRect.width : icon !== "" ? 44 : 0
    Item {
        id: lead
        x: 14
        anchors.verticalCenter: parent.verticalCenter
        width: childrenRect.width
        height: childrenRect.height
    }
    Rectangle {
        visible: row.icon !== "" && !row.customLeading
        x: 14
        anchors.verticalCenter: parent.verticalCenter
        width: 44
        height: 44
        radius: 22
        color: row.emphasized ? Theme.m3primary : Theme.m3surfaceContainerHighest
        MaterialIcon {
            anchors.centerIn: parent
            text: row.icon
            size: 22
            color: row.emphasized ? Theme.m3onPrimary : Theme.m3onSurface
        }
    }
    Column {
        id: texts
        x: row.leadW > 0 ? 14 + row.leadW + 14 : 20
        width: parent.width - x - trailBox.width - 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            text: row.title
            color: row.emphasized || row.selected ? Theme.m3onPrimaryContainer : Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBodyLarge
            font.weight: Font.Medium
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: row.detail
            color: row.emphasized || row.selected ? Theme.alpha(Theme.m3onPrimaryContainer, 0.8) : row.detailColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            elide: Text.ElideRight
        }
    }
    Item {
        id: trailBox
        anchors.right: parent.right
        anchors.rightMargin: 16
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(sw.visible ? sw.width : 0, chev.visible ? 24 : 0, spin.visible ? 26 : 0, trail.childrenRect.width)
        height: parent.height
        Toggle {
            id: sw
            visible: row.toggle && !row.busy
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            checked: row.checked
            onToggled: on => row.switched(on)
        }
        MaterialIcon {
            id: chev
            visible: row.chevron && !row.busy
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: "chevron_right"
            size: 24
            color: Theme.m3onSurfaceVariant
        }
        MaterialIcon {
            id: spin
            visible: row.busy
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            text: "progress_activity"
            size: 24
            color: Theme.m3primary
            RotationAnimation on rotation { running: row.busy; loops: Animation.Infinite; from: 0; to: 360; duration: 900 }
        }
        Item {
            id: trail
            anchors.right: parent.right
            anchors.verticalCenter: parent.verticalCenter
            width: childrenRect.width
            height: childrenRect.height
        }
    }
}
