import QtQuick
import Quickshell
import Iolite.Theme

// An app's icon from its desktop entry's icon name; apps without one get a
// tonal squircle with their initial.
Item {
    id: ic
    property string icon: ""
    property string name: ""
    property real size: 56

    implicitWidth: size
    implicitHeight: size
    readonly property string path: icon === "" ? "" : icon.startsWith("/") ? "file://" + icon : Quickshell.iconPath(icon, true)

    Image {
        id: img
        anchors.fill: parent
        source: ic.path
        sourceSize: Qt.size(ic.size, ic.size)
        asynchronous: true
        smooth: true
        mipmap: true
        visible: status === Image.Ready
    }
    Rectangle {
        anchors.fill: parent
        visible: img.status !== Image.Ready
        radius: width * 0.32
        color: Theme.m3primaryContainer
        Text {
            anchors.centerIn: parent
            text: ic.name.length ? ic.name[0].toUpperCase() : "?"
            color: Theme.m3onPrimaryContainer
            font.family: Theme.fontFamily
            font.pixelSize: ic.size * 0.44
            font.weight: Font.DemiBold
        }
    }
}
