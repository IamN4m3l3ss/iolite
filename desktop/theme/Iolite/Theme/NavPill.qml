import QtQuick

// Floating tab pill: one segment per tab, an indicator that slides with
// the pager (position may be fractional while the finger drags).
Rectangle {
    id: pill
    property var tabs: []            // [[icon, label], ...]
    property real position: 0
    property int current: Math.round(position)
    signal picked(int index)

    readonly property real segW: (width - 12) / Math.max(1, tabs.length)
    implicitWidth: tabs.length * 150 + 12
    height: 60
    radius: height / 2
    color: Theme.m3surfaceContainerHigh
    border.width: 1
    border.color: Theme.alpha(Theme.m3outline, 0.5)

    Rectangle {
        id: indicator
        x: 6 + pill.position * pill.segW
        y: 6
        width: pill.segW
        height: pill.height - 12
        radius: height / 2
        color: Theme.m3primary
    }
    Repeater {
        model: pill.tabs
        delegate: Item {
            id: seg
            required property var modelData
            required property int index
            // how much this segment is under the indicator, 0..1
            readonly property real on: Math.max(0, 1 - Math.abs(pill.position - index))
            x: 6 + index * pill.segW
            y: 6
            width: pill.segW
            height: pill.height - 12
            Row {
                anchors.centerIn: parent
                spacing: 8
                MaterialIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    text: seg.modelData[0]
                    size: 22
                    color: Qt.tint(Theme.m3onSurfaceVariant, Theme.alpha(Theme.m3onPrimary, seg.on))
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    text: seg.modelData[1]
                    color: Qt.tint(Theme.m3onSurfaceVariant, Theme.alpha(Theme.m3onPrimary, seg.on))
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }
            }
            MouseArea { anchors.fill: parent; onClicked: pill.picked(seg.index) }
        }
    }
}
