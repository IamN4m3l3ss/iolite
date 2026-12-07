import QtQuick
import Iolite.Theme

// Full view of one resource: a hero card (icon, big value, 60 s graph), the
// stats as tiles, then any extra content.
Flickable {
    id: d
    property string icon
    property string value
    property string caption
    property color accent: Theme.m3primary
    property alias values: graph.values
    property alias values2: graph.values2
    property alias maxValue: graph.maxValue
    property alias topLabel: graph.topLabel
    property bool showGraph: true
    property var stats: []
    default property alias content: extra.data

    contentHeight: col.height + 110        // clear of the floating nav bar
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    Column {
        id: col
        x: Theme.pad
        y: Theme.gap
        width: d.width - Theme.pad * 2
        spacing: 12

        Card {
            width: parent.width
            height: hero.height + 32
            Column {
                id: hero
                x: 16
                y: 16
                width: parent.width - 32
                spacing: 14
                Row {
                    spacing: 14
                    IconBadge { id: badge; icon: d.icon; accent: d.accent; size: 52; filled: true }
                    Column {
                        anchors.verticalCenter: badge.verticalCenter
                        Text {
                            text: d.value
                            color: d.accent
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontDisplay + 2
                            font.weight: Font.Bold
                            font.features: { "tnum": 1 }
                        }
                        Text {
                            visible: text !== ""
                            text: d.caption
                            color: Theme.m3onSurfaceVariant
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                    }
                }
                FramedGraph {
                    id: graph
                    visible: d.showGraph
                    width: parent.width
                    height: 200
                    color: d.accent
                    length: System.historyLength
                }
            }
        }
        StatGrid {
            visible: d.stats.length > 0
            width: parent.width
            model: d.stats
        }
        Column {
            id: extra
            width: parent.width
            spacing: 12
        }
    }
}
