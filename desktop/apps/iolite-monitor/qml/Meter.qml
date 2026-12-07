import QtQuick
import Iolite.Theme

// Horizontal bar: value (0..1) in color, optional value2 stacked after it.
// Not animated: values change every second, and every animated frame is a
// frame the compositor has to draw too.
Rectangle {
    property real value: 0
    property real value2: 0
    property color barColor: Theme.m3primary
    property color barColor2: Theme.alpha(Theme.m3primary, 0.35)

    implicitHeight: 8
    radius: height / 2
    color: Theme.m3surfaceContainerHighest
    clip: true

    Rectangle {
        id: first
        height: parent.height
        width: Math.max(0, Math.min(1, parent.value)) * parent.width
        radius: parent.radius
        color: parent.barColor
    }
    Rectangle {
        x: first.width
        height: parent.height
        width: Math.max(0, Math.min(1 - parent.value, parent.value2)) * parent.width
        color: parent.barColor2
    }
}
