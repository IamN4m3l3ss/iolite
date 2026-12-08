import QtQuick

// Material 3 expressive slider: a thick track with the icon inside the
// filled part and a bar-shaped handle. value is 0..1; moved() fires while
// dragging, released() once at the end.
Item {
    id: s
    property real value: 0.5
    property string icon: ""
    property int trackHeight: 48
    signal moved(real value)
    signal released(real value)

    implicitHeight: trackHeight
    implicitWidth: 300

    readonly property real shown: area.pressed ? area.dragValue : value
    readonly property real handleX: 6 + shown * (width - 12)

    Rectangle {             // inactive part
        anchors.verticalCenter: parent.verticalCenter
        x: s.handleX + 6
        width: Math.max(0, s.width - x)
        height: s.trackHeight * 0.66
        radius: 10
        topLeftRadius: 4
        bottomLeftRadius: 4
        color: Theme.m3surfaceContainerHighest
    }
    Rectangle {             // active part
        anchors.verticalCenter: parent.verticalCenter
        width: Math.max(height, s.handleX - 6)
        height: s.trackHeight
        radius: 18
        topRightRadius: 4
        bottomRightRadius: 4
        color: Theme.m3primary
        MaterialIcon {
            visible: s.icon !== ""
            anchors.verticalCenter: parent.verticalCenter
            x: 14
            text: s.icon
            size: 22
            color: Theme.m3onPrimary
            opacity: parent.width > 50 ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: Theme.durationShort } }
        }
    }
    Rectangle {             // handle
        anchors.verticalCenter: parent.verticalCenter
        x: s.handleX - width / 2
        width: area.pressed ? 3 : 5
        height: s.trackHeight + 12
        radius: 3
        color: Theme.m3primary
        Behavior on width { NumberAnimation { duration: Theme.durationShort } }
    }
    MouseArea {
        id: area
        property real dragValue: 0
        anchors.fill: parent
        anchors.margins: -10
        preventStealing: true
        function at(mx) { return Math.max(0, Math.min(1, (mx - 16) / (s.width - 12))) }
        onPressed: m => { dragValue = at(m.x); s.moved(dragValue) }
        onPositionChanged: m => { dragValue = at(m.x); s.moved(dragValue) }
        onReleased: s.released(dragValue)
    }
}
