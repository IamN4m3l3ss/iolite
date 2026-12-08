import QtQuick

// Modal bottom sheet: slides up over a scrim, drag it down (or tap the
// scrim, or Back) to dismiss. Put it last in a window so it stacks on top.
FocusScope {
    id: sheet
    property bool opened: false
    property string title: ""
    default property alias content: col.data
    signal dismissed

    function open() { opened = true; forceActiveFocus() }
    function close() { if (opened) { opened = false; dismissed() } }

    anchors.fill: parent
    z: 100
    visible: opened || panel.offset < panel.height + 30
    Keys.onBackPressed: e => { close(); e.accepted = true }
    Keys.onEscapePressed: e => { close(); e.accepted = true }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: sheet.opened ? 0.5 * (1 - panel.offset / Math.max(1, panel.height)) : 0
        Behavior on opacity { enabled: !drag.active; NumberAnimation { duration: Theme.duration } }
        MouseArea { anchors.fill: parent; enabled: sheet.opened; onClicked: sheet.close() }
    }
    Rectangle {
        id: panel
        property real pull: 0                    // finger drag, px down
        readonly property real offset: sheet.opened ? pull : height + 40
        anchors.left: parent.left
        anchors.right: parent.right
        anchors.margins: 8
        height: Math.min(sheet.height - 80, col.implicitHeight + (sheet.title !== "" ? 92 : 48))
        y: sheet.height - height - 8 + offset
        radius: 32
        color: Theme.m3surfaceContainerHigh
        Behavior on y { enabled: !drag.active; NumberAnimation { duration: Theme.durationLong; easing.type: Easing.OutCubic } }
        MouseArea { anchors.fill: parent }       // taps inside don't reach the scrim

        Rectangle {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 12
            width: 40
            height: 5
            radius: 2.5
            color: Theme.m3outline
        }
        Text {
            id: titleText
            visible: sheet.title !== ""
            x: 24
            y: 34
            width: parent.width - 48
            text: sheet.title
            elide: Text.ElideRight
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontTitleLarge
            font.weight: Font.DemiBold
        }
        Column {
            id: col
            x: 16
            y: sheet.title !== "" ? 78 : 34
            width: parent.width - 32
            spacing: Theme.s3
        }
        DragHandler {
            id: drag
            target: null
            xAxis.enabled: false
            onTranslationChanged: panel.pull = Math.max(0, translation.y)
            onActiveChanged: if (!active) {
                if (panel.pull > Math.min(140, panel.height * 0.3)) sheet.close()
                panel.pull = 0
            }
        }
    }
}
