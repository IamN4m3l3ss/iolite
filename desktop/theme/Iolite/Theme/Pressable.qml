import QtQuick

// A rounded surface that squashes and rounds off while pressed.
Rectangle {
    id: p
    property real pressedRadius: Math.min(width, height) / 2
    property real restRadius: Theme.radiusLarge
    property alias pressed: area.pressed
    property alias area: area
    signal clicked
    signal pressAndHold

    radius: area.pressed ? pressedRadius : restRadius
    scale: area.pressed ? 0.96 : 1
    Behavior on radius { NumberAnimation { duration: 220; easing.type: Easing.OutBack; easing.overshoot: 1.2 } }
    Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutBack; easing.overshoot: 2.5 } }
    Behavior on color { ColorAnimation { duration: Theme.duration } }

    MouseArea {
        id: area
        anchors.fill: parent
        onClicked: p.clicked()
        onPressAndHold: p.pressAndHold()
    }
}
