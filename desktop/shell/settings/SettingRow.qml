import QtQuick
import Iolite.Theme

// One row: icon in a tonal circle, title, detail, and on the right a switch,
// a chevron, a spinner or a custom item.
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
    property alias trailing: trail.data
    signal switched(bool on)

    width: parent ? parent.width : 400
    height: Math.max(72, texts.implicitHeight + 28)
    restRadius: 6
    pressedRadius: 20

    // the group's outer corners: round when first / last visible row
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
    color: emphasized ? Theme.m3primaryContainer
         : pressed ? Theme.m3surfaceContainerHighest : Theme.m3surfaceContainer

    Rectangle {
        id: badge
        visible: row.icon !== ""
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
        x: badge.visible ? 72 : 20
        width: parent.width - x - trailBox.width - 16
        anchors.verticalCenter: parent.verticalCenter
        spacing: 2
        Text {
            width: parent.width
            text: row.title
            color: row.emphasized ? Theme.m3onPrimaryContainer : Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontTitle
            font.weight: Font.Medium
            elide: Text.ElideRight
        }
        Text {
            width: parent.width
            visible: text !== ""
            text: row.detail
            color: row.emphasized ? Theme.alpha(Theme.m3onPrimaryContainer, 0.8) : row.detailColor
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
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
