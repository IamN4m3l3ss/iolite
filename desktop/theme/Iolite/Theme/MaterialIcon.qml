import QtQuick

// A Material Symbols Rounded glyph by name ("power_settings_new"), filled by
// default. ttf-material-symbols-variable provides the font.
Text {
    property real size: 24
    property real fill: 1
    property int weight: 500
    font.family: "Material Symbols Rounded"
    font.pixelSize: size
    font.variableAxes: ({ "FILL": fill, "wght": weight, "opsz": Math.max(20, Math.min(48, size)) })
    horizontalAlignment: Text.AlignHCenter
    verticalAlignment: Text.AlignVCenter
}
