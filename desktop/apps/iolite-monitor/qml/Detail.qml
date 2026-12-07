import QtQuick
import Iolite.Theme

// Full view of one resource: big value, 60 s graph, stats, extra content.
Flickable {
    id: d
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

    contentHeight: col.height + Theme.pad * 2
    boundsBehavior: Flickable.StopAtBounds
    clip: true

    Column {
        id: col
        x: Theme.pad
        y: Theme.gap
        width: d.width - Theme.pad * 2
        spacing: Theme.pad
        Column {
            spacing: 2
            Text {
                text: d.value
                color: d.accent
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontDisplay
                font.weight: Font.Bold
            }
            Text {
                visible: text !== ""
                text: d.caption
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
            }
        }
        FramedGraph {
            id: graph
            visible: d.showGraph
            width: parent.width
            height: 220
            color: d.accent
            length: System.historyLength
        }
        Rectangle {
            width: parent.width
            height: stats.height + Theme.pad * 2
            radius: Theme.radiusLarge
            color: Theme.m3surfaceContainer
            visible: d.stats.length > 0
            StatGrid {
                id: stats
                x: Theme.pad
                y: Theme.pad
                width: parent.width - Theme.pad * 2
                model: d.stats
            }
        }
        Column {
            id: extra
            width: parent.width
            spacing: Theme.pad
        }
    }
}
