import QtQuick
import Iolite.Theme

// Connected button group (M3 expressive): the chosen segment turns into a
// full pill in the primary colour, the others keep tight inner corners.
Row {
    id: seg
    property var options: []          // [[key, label], ...]
    property string current
    signal picked(string key)
    spacing: 3
    height: 44

    Repeater {
        model: seg.options
        delegate: Rectangle {
            id: s
            required property var modelData
            required property int index
            readonly property bool chosen: seg.current === modelData[0]
            readonly property real round: height / 2
            readonly property real tight: 8
            width: (seg.width - seg.spacing * (seg.options.length - 1)) / seg.options.length
            height: seg.height
            topLeftRadius: chosen || index === 0 ? round : tight
            bottomLeftRadius: topLeftRadius
            topRightRadius: chosen || index === seg.options.length - 1 ? round : tight
            bottomRightRadius: topRightRadius
            color: chosen ? Theme.m3primary : tap.pressed ? Theme.m3surfaceContainerHighest : Theme.m3surfaceContainerHigh
            scale: tap.pressed ? 0.95 : 1
            Behavior on topLeftRadius { NumberAnimation { duration: 260; easing.type: Easing.OutBack; easing.overshoot: 1.5 } }
            Behavior on topRightRadius { NumberAnimation { duration: 260; easing.type: Easing.OutBack; easing.overshoot: 1.5 } }
            Behavior on color { ColorAnimation { duration: 160 } }
            Behavior on scale { NumberAnimation { duration: 160; easing.type: Easing.OutBack; easing.overshoot: 2 } }
            Text {
                anchors.centerIn: parent
                width: parent.width - 8
                horizontalAlignment: Text.AlignHCenter
                elide: Text.ElideRight
                text: s.modelData[1]
                color: s.chosen ? Theme.m3onPrimary : Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.weight: s.chosen ? Font.DemiBold : Font.Medium
            }
            MouseArea { id: tap; anchors.fill: parent; onClicked: seg.picked(s.modelData[0]) }
        }
    }
}
