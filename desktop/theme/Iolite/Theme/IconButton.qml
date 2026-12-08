import QtQuick

// Round icon button, 48 px. tonal: filled with a container colour at rest.
Pressable {
    id: b
    property string icon
    property bool tonal: false
    property bool danger: false
    property color iconColor: danger ? Theme.m3error : Theme.m3onSurface
    property int iconSize: 24
    width: Theme.touch
    height: Theme.touch
    restRadius: width / 2
    pressedRadius: width * 0.3
    color: pressed ? Theme.m3surfaceContainerHighest
         : tonal ? (danger ? Theme.m3errorContainer : Theme.m3surfaceContainerHigh) : "transparent"
    MaterialIcon { anchors.centerIn: parent; text: b.icon; size: b.iconSize; color: b.iconColor }
}
