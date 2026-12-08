import QtQuick
import Iolite.Theme
import Iolite.Shell

SettingsPage {
    id: page
    title: "Display"

    ListGroup {
        title: "Brightness"
        Rectangle {
            readonly property bool isRow: true
            width: parent.width
            height: 112
            radius: Theme.radiusCard
            color: Theme.m3surfaceContainer
            Text {
                x: 22
                y: 16
                text: Math.round(System.brightness * 100) + "%"
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontTitle + 2
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
            }
            Slider {
                x: 18
                y: 50
                width: parent.width - 36
                icon: "light_mode"
                value: System.brightness
                onMoved: v => System.setBrightness(v)
            }
        }
    }
}
