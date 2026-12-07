import QtQuick
import Iolite.Theme

// Material Symbol on a tonal squircle in the accent colour.
Rectangle {
    id: badge
    property string icon
    property color accent: Theme.m3primary
    property int size: 40
    property bool filled: false        // solid accent, icon in the background colour

    width: size
    height: size
    radius: size * 0.36
    color: filled ? accent : Theme.alpha(accent, 0.16)
    Behavior on color { ColorAnimation { duration: Theme.duration } }
    MaterialIcon {
        anchors.centerIn: parent
        text: badge.icon
        size: badge.size * 0.55
        color: badge.filled ? Theme.m3background : badge.accent
    }
}
