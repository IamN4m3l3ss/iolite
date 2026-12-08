import QtQuick
import QtQuick.Shapes
import Iolite.Theme
import Iolite.Shell

// Battery level as a thick ring with the percentage inside.
Item {
    id: ring
    property real size: 84
    property real thickness: size * 0.11
    readonly property real level: Math.max(0, System.battery) / 100
    readonly property color tint: System.charging ? Theme.m3secondary
                                : System.battery >= 0 && System.battery <= 15 ? Theme.m3error : Theme.m3primary
    width: size
    height: size

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            fillColor: "transparent"
            strokeColor: Theme.alpha(Theme.m3onSurface, 0.12)
            strokeWidth: ring.thickness
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: ring.size / 2; centerY: ring.size / 2
                radiusX: (ring.size - ring.thickness) / 2; radiusY: radiusX
                startAngle: 0; sweepAngle: 360
            }
        }
        ShapePath {
            fillColor: "transparent"
            strokeColor: ring.tint
            strokeWidth: ring.thickness
            capStyle: ShapePath.RoundCap
            PathAngleArc {
                centerX: ring.size / 2; centerY: ring.size / 2
                radiusX: (ring.size - ring.thickness) / 2; radiusY: radiusX
                startAngle: -90
                sweepAngle: 360 * ring.level
                Behavior on sweepAngle { NumberAnimation { duration: 600; easing.type: Easing.OutCubic } }
            }
        }
    }
    Column {
        anchors.centerIn: parent
        MaterialIcon {
            anchors.horizontalCenter: parent.horizontalCenter
            visible: System.charging
            text: "bolt"
            size: ring.size * 0.2
            color: ring.tint
        }
        Text {
            anchors.horizontalCenter: parent.horizontalCenter
            text: System.battery >= 0 ? System.battery + "%" : "–"
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: ring.size * 0.22
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
        }
    }
}
