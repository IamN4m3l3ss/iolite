import QtQuick
import Iolite.Theme

// A settings page: back button and a large title, then a scrolling column.
// The window's top-right corner stays empty (dead panel pixels).
Item {
    id: page
    property var nav
    property string title
    property bool canGoBack: true
    default property alias content: body.data
    property alias flick: flick

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: body.y + body.implicitHeight + 60
        boundsBehavior: Flickable.DragOverBounds

        Pressable {
            visible: page.canGoBack
            x: 14
            y: 14
            width: 48
            height: 48
            restRadius: 24
            color: pressed ? Theme.m3surfaceContainerHigh : "transparent"
            onClicked: page.nav.back()
            MaterialIcon { anchors.centerIn: parent; text: "arrow_back"; size: 26; color: Theme.m3onSurface }
        }
        Text {
            id: heading
            x: 24
            y: page.canGoBack ? 74 : 40
            text: page.title
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: 36
            font.weight: Font.Medium
            font.letterSpacing: -0.5
        }
        Column {
            id: body
            x: 16
            y: heading.y + heading.height + 22
            width: page.width - 32
            spacing: 18
        }
    }
}
