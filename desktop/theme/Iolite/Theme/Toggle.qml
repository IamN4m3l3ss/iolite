import QtQuick

// Material 3 switch: the thumb grows when on and squashes while pressed.
Item {
    id: t
    property bool checked: false
    property bool enabled: true
    signal toggled(bool on)

    implicitWidth: 56
    implicitHeight: 34
    opacity: enabled ? 1 : 0.4

    Rectangle {
        anchors.fill: parent
        radius: height / 2
        color: t.checked ? Theme.m3primary : Theme.m3surfaceContainerHighest
        border.width: t.checked ? 0 : 2
        border.color: Theme.m3outline
        Behavior on color { ColorAnimation { duration: Theme.duration } }
    }
    Rectangle {
        id: thumb
        readonly property real d: area.pressed ? 30 : t.checked ? 26 : 18
        width: area.pressed ? d + 4 : d
        height: d
        radius: d / 2
        anchors.verticalCenter: parent.verticalCenter
        x: t.checked ? t.width - width - 4 : 4 + (26 - d) / 2
        color: t.checked ? Theme.m3onPrimary : Theme.m3outline
        Behavior on x { NumberAnimation { duration: 260; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }
        Behavior on width { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Behavior on height { NumberAnimation { duration: 160; easing.type: Easing.OutCubic } }
        Behavior on color { ColorAnimation { duration: Theme.duration } }
    }
    MouseArea {
        id: area
        anchors.fill: parent
        anchors.margins: -8
        enabled: t.enabled
        onClicked: t.toggled(!t.checked)
    }
}
