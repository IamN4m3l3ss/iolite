import QtQuick
import Iolite.Theme
import Iolite.Shell

SettingsPage {
    id: page
    title: "Battery"

    readonly property var bat: System.batteryInfo.bat
    readonly property var chg: System.batteryInfo.chg
    readonly property var usb: System.batteryInfo.usb

    Timer { interval: 3000; running: true; repeat: true; triggeredOnStart: true; onTriggered: System.refreshBatteryInfo() }

    function num(o, k) { return o && o[k] !== undefined ? Number(o[k]) : NaN }
    function fmt(v, digits, unit) { return isNaN(v) ? "–" : v.toFixed(digits) + unit }

    readonly property real full: num(bat, "CHARGE_FULL") / 1000
    readonly property real design: num(bat, "CHARGE_FULL_DESIGN") / 1000
    readonly property real currentMa: num(bat, "CURRENT_NOW") / 1000
    readonly property string usbType: usb && usb.USB_TYPE ? (usb.USB_TYPE.match(/\[(\w+)\]/) || ["", ""])[1] : ""

    Rectangle {
        width: parent.width
        height: 210
        radius: 34
        color: Theme.m3surfaceContainer
        BatteryRing {
            x: 26
            anchors.verticalCenter: parent.verticalCenter
            size: 150
        }
        Column {
            x: 200
            width: parent.width - x - 20
            anchors.verticalCenter: parent.verticalCenter
            spacing: 6
            Text {
                text: System.charging ? "Charging" : System.chargerStatus === "Full" ? "Full"
                    : System.pluggedIn ? "Plugged in" : "On battery"
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontHeadline
                font.weight: Font.DemiBold
            }
            Text {
                visible: System.pluggedIn
                width: parent.width
                wrapMode: Text.Wrap
                text: (page.usbType === "PD" ? "USB-C PD" : "USB") + " · " +
                      page.fmt(page.num(page.usb, "VOLTAGE_NOW") / 1e6, 0, " V")
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody + 1
            }
            Text {
                text: page.fmt(Math.abs(page.currentMa), 0, " mA") + (page.currentMa >= 0 ? " in" : " out")
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody + 1
            }
        }
    }

    Grid {
        width: parent.width
        columns: 2
        spacing: 10
        readonly property real cellW: (width - spacing) / 2
        Stat { width: parent.cellW; icon: "health_and_safety"; label: "Health"; value: page.fmt(page.full / page.design * 100, 0, "%") }
        Stat { width: parent.cellW; icon: "autorenew"; label: "Cycles"; value: page.fmt(page.num(page.bat, "CYCLE_COUNT"), 0, "") }
        Stat { width: parent.cellW; icon: "thermostat"; label: "Temperature"; value: page.fmt(page.num(page.bat, "TEMP") / 10, 1, " °C") }
        Stat { width: parent.cellW; icon: "bolt"; label: "Voltage"; value: page.fmt(page.num(page.bat, "VOLTAGE_NOW") / 1e6, 2, " V") }
        Stat { width: parent.cellW; icon: "battery_full"; label: "Capacity"; value: page.fmt(page.full, 0, " mAh") }
        Stat { width: parent.cellW; icon: "battery_profile"; label: "Design"; value: page.fmt(page.design, 0, " mAh") }
        Stat { width: parent.cellW; icon: "electrical_services"; label: "Charge current"; value: page.fmt(page.num(page.chg, "CONSTANT_CHARGE_CURRENT") / 1e6, 2, " A") }
        Stat { width: parent.cellW; icon: "input"; label: "Input limit"; value: page.fmt(page.num(page.chg, "INPUT_CURRENT_LIMIT") / 1e6, 2, " A") }
    }

    component Stat: Rectangle {
        property string icon
        property string label
        property string value
        height: 96
        radius: Theme.radiusLarge
        color: Theme.m3surfaceContainer
        MaterialIcon {
            x: 16
            y: 16
            text: parent.icon
            size: 22
            color: Theme.m3primary
        }
        Column {
            x: 16
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 14
            Text {
                text: parent.parent.value
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontTitle + 3
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
            }
            Text {
                text: parent.parent.label
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall + 1
            }
        }
    }
}
