import QtQuick
import Iolite.Theme

// A Graph in a frame with Windows-style scale labels: the top value at the
// top right, "60 seconds" and "0" under it.
Item {
    id: fg
    property alias values: graph.values
    property alias values2: graph.values2
    property alias maxValue: graph.maxValue
    property alias color: graph.color
    property alias color2: graph.color2
    property alias length: graph.length
    property string topLabel: "100%"
    property bool labels: true

    implicitHeight: 200
    Rectangle {
        id: frame
        anchors.fill: parent
        anchors.bottomMargin: fg.labels ? 18 : 0
        radius: Theme.radiusSmall
        color: Theme.alpha(graph.color, 0.05)
        border.width: 1
        border.color: Theme.alpha(graph.color, 0.45)
        Graph {
            id: graph
            anchors.fill: parent
            anchors.margins: 1
            implicitHeight: 0
        }
        Text {
            visible: fg.labels && fg.topLabel !== ""
            anchors.right: parent.right
            anchors.top: parent.top
            anchors.margins: 6
            text: fg.topLabel
            color: Theme.m3onSurfaceVariant
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall - 1
        }
    }
    Text {
        visible: fg.labels
        anchors.left: parent.left
        anchors.bottom: parent.bottom
        text: graph.length + " seconds"
        color: Theme.m3onSurfaceVariant
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall - 1
    }
    Text {
        visible: fg.labels
        anchors.right: parent.right
        anchors.bottom: parent.bottom
        text: "0"
        color: Theme.m3onSurfaceVariant
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall - 1
    }
}
