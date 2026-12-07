import QtQuick
import Iolite.Theme

// A Graph on an inner tile, with the scale (top value, time span) inside it.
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
        anchors.fill: parent
        radius: Theme.radiusInner
        color: Theme.m3surfaceContainerHigh
    }

    Graph {
        id: graph
        anchors.fill: parent
        anchors.margins: 12
        anchors.topMargin: fg.labels ? 26 : 12
        anchors.bottomMargin: fg.labels ? 24 : 12
        gridLines: 3
        implicitHeight: 0
    }
    component ScaleLabel: Text {
        color: Theme.m3onSurfaceVariant
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall - 1
        font.features: { "tnum": 1 }
    }
    ScaleLabel { visible: fg.labels && fg.topLabel !== ""; anchors.right: parent.right; anchors.rightMargin: 12; y: 7; text: fg.topLabel }
    ScaleLabel { visible: fg.labels; x: 12; anchors.bottom: parent.bottom; anchors.bottomMargin: 6; text: graph.length + " s" }
    ScaleLabel { visible: fg.labels; anchors.right: parent.right; anchors.rightMargin: 12; anchors.bottom: parent.bottom; anchors.bottomMargin: 6; text: "now" }
}
