import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Networking
import Quickshell.Bluetooth
import Iolite.Theme
import Iolite.Shell

SettingsPage {
    id: page
    title: "Settings"
    canGoBack: false

    readonly property var wifiDev: Networking.devices.values.find(d => d.type === DeviceType.Wifi) ?? null
    readonly property var wifiNet: wifiDev ? (wifiDev.networks.values.find(n => n.connected) ?? null) : null
    readonly property var adapter: Bluetooth.defaultAdapter
    readonly property var btConnected: adapter ? adapter.devices.values.filter(d => d.connected) : []
    property string kernel: ""

    Process {
        running: true
        command: ["uname", "-r"]
        stdout: StdioCollector { onStreamFinished: page.kernel = text.trim() }
    }

    // ---- device card ----
    Rectangle {
        width: parent.width
        height: 132
        radius: 34
        color: Theme.m3primaryContainer
        Column {
            x: 24
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
            Text {
                text: "Galaxy Note10+"
                color: Theme.m3onPrimaryContainer
                font.family: Theme.fontFamily
                font.pixelSize: 26
                font.weight: Font.DemiBold
            }
            Text {
                text: "Arch Linux ARM · iolite"
                color: Theme.alpha(Theme.m3onPrimaryContainer, 0.8)
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody + 1
            }
            Text {
                text: page.kernel
                color: Theme.alpha(Theme.m3onPrimaryContainer, 0.65)
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontSmall + 1
            }
        }
        BatteryRing {
            anchors.right: parent.right
            anchors.rightMargin: 22
            anchors.verticalCenter: parent.verticalCenter
            size: 84
        }
    }

    Group {
        title: "Connections"
        SettingRow {
            icon: Networking.wifiEnabled ? "wifi" : "wifi_off"
            title: "Wi-Fi"
            detail: !Networking.wifiEnabled ? "Off" : page.wifiNet ? page.wifiNet.name : "Not connected"
            toggle: true
            checked: Networking.wifiEnabled
            onSwitched: on => Networking.wifiEnabled = on
            onClicked: page.nav.push("wifi")
        }
        SettingRow {
            icon: page.adapter && page.adapter.enabled ? "bluetooth" : "bluetooth_disabled"
            title: "Bluetooth"
            detail: !page.adapter ? "Unavailable" : !page.adapter.enabled ? "Off"
                  : page.btConnected.length ? page.btConnected.map(d => d.name).join(", ") : "On"
            toggle: page.adapter !== null
            checked: page.adapter !== null && page.adapter.enabled
            onSwitched: on => page.adapter.enabled = on
            onClicked: page.nav.push("bluetooth")
        }
    }

    Group {
        title: "Device"
        SettingRow {
            icon: "light_mode"
            title: "Display"
            detail: "Brightness " + Math.round(System.brightness * 100) + "%"
            chevron: true
            onClicked: page.nav.push("display")
        }
        SettingRow {
            icon: System.charging ? "battery_charging_full" : "battery_full"
            title: "Battery"
            detail: (System.battery >= 0 ? System.battery + "%" : "") +
                    (System.charging ? " · Charging" : System.chargerStatus === "Full" ? " · Full" : "")
            chevron: true
            onClicked: page.nav.push("battery")
        }
        SettingRow {
            icon: "info"
            title: "About"
            detail: "Exynos 9825"
            chevron: true
            onClicked: page.nav.push("about")
        }
    }
}
