import QtQuick
import QtQuick.Shapes
import Iolite.Theme

// 270° gauge, open at the bottom, round caps. value 0..1; children are
// centred inside it.
Item {
    id: g
    property real value: 0
    property color color: Theme.m3primary
    property real thickness: 12
    default property alias content: inner.data

    // no easing between samples: a 280 ms sweep every second kept the app
    // (and the compositor) drawing ~17 frames a second while idle
    readonly property real shown: Math.max(0, Math.min(1, value))
    readonly property real r: (Math.min(width, height) - thickness) / 2

    Shape {
        anchors.fill: parent
        preferredRendererType: Shape.CurveRenderer
        ShapePath {
            strokeColor: Theme.m3surfaceContainerHighest
            strokeWidth: g.thickness
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc { centerX: g.width / 2; centerY: g.height / 2; radiusX: g.r; radiusY: g.r; startAngle: 135; sweepAngle: 270 }
        }
        ShapePath {
            strokeColor: g.shown > 0.004 ? g.color : "transparent"
            strokeWidth: g.thickness
            fillColor: "transparent"
            capStyle: ShapePath.RoundCap
            PathAngleArc { centerX: g.width / 2; centerY: g.height / 2; radiusX: g.r; radiusY: g.r; startAngle: 135; sweepAngle: 270 * g.shown }
        }
    }
    Item { id: inner; anchors.fill: parent }
}
