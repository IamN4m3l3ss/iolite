import QtQuick

// Surface card. clickable: dips on press and springs back.
Rectangle {
    id: card
    property bool clickable: false
    readonly property alias pressed: area.pressed
    signal clicked
    signal pressAndHold

    radius: Theme.radiusCard
    color: area.pressed ? Theme.m3surfaceContainerHigh : Theme.m3surfaceContainer
    scale: area.pressed ? 0.97 : 1
    Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack; easing.overshoot: 2.5 } }
    Behavior on color { ColorAnimation { duration: Theme.durationShort } }

    MouseArea {
        id: area
        anchors.fill: parent
        enabled: card.clickable
        onClicked: card.clicked()
        onPressAndHold: card.pressAndHold()
    }
}
