import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Networking
import Quickshell.Bluetooth
import Iolite.Theme
import Iolite.Shell

// Status bar in the camera strip (iolite-wm keeps the top 130 panel px out
// of app windows). Clock left; Wi-Fi, Bluetooth and battery right, clear of
// the camera hole (x ~225..255) and the dead corner (x > ~415).
// Tap or pull it down for quick settings.
PanelWindow {
    id: bar
    required property var shell
    required property var notifications

    anchors { top: true; left: true; right: true }
    implicitHeight: 44
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Top
    WlrLayershell.namespace: "iolite-bar"

    readonly property var wifiDev: Networking.devices.values.find(d => d.type === DeviceType.Wifi) ?? null
    readonly property var wifiNet: wifiDev ? (wifiDev.networks.values.find(n => n.connected) ?? null) : null
    readonly property var adapter: Bluetooth.defaultAdapter
    readonly property bool btConnected: adapter ? adapter.devices.values.some(d => d.connected) : false

    function wifiIcon(s) {
        return s > 0.75 ? "signal_wifi_4_bar" : s > 0.5 ? "network_wifi_3_bar"
             : s > 0.25 ? "network_wifi_2_bar" : "network_wifi_1_bar"
    }

    SystemClock { id: clock; precision: SystemClock.Minutes }

    Item {
        anchors.fill: parent
        opacity: bar.shell.quickOpen ? 0 : 1
        Behavior on opacity { NumberAnimation { duration: Theme.durationShort } }

        Row {
            x: 28
            anchors.verticalCenter: parent.verticalCenter
            spacing: 10
            Text {
                anchors.verticalCenter: parent.verticalCenter
                text: Qt.formatTime(clock.date, "HH:mm")
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: 15
                font.weight: Font.DemiBold
                font.features: { "tnum": 1 }
            }
            MaterialIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: bar.notifications.trackedNotifications.values.length > 0
                text: "notifications"
                size: 16
                color: Theme.m3onSurfaceVariant
            }
        }

        Row {
            anchors.right: parent.right
            anchors.rightMargin: 66
            anchors.verticalCenter: parent.verticalCenter
            spacing: 7

            MaterialIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: bar.adapter !== null && bar.adapter.enabled
                text: bar.btConnected ? "bluetooth_connected" : "bluetooth"
                size: 17
                color: bar.btConnected ? Theme.m3onSurface : Theme.m3onSurfaceVariant
            }
            MaterialIcon {
                anchors.verticalCenter: parent.verticalCenter
                visible: Networking.wifiEnabled
                text: bar.wifiNet ? bar.wifiIcon(bar.wifiNet.signalStrength) : "signal_wifi_0_bar"
                size: 17
                color: bar.wifiNet ? Theme.m3onSurface : Theme.m3onSurfaceVariant
            }
            Battery { anchors.verticalCenter: parent.verticalCenter }
        }
    }

    MouseArea {
        anchors.fill: parent
        property real startY: 0
        onPressed: m => startY = m.y
        onReleased: m => bar.shell.quickOpen = true
    }

    component Battery: Row {
        spacing: 5
        readonly property int level: System.battery
        readonly property color tint: System.charging ? Theme.m3secondary
                                    : level >= 0 && level <= 15 ? Theme.m3error : Theme.m3onSurface
        Text {
            anchors.verticalCenter: parent.verticalCenter
            text: parent.level >= 0 ? parent.level : ""
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: 13
            font.weight: Font.DemiBold
            font.features: { "tnum": 1 }
        }
        Item {
            anchors.verticalCenter: parent.verticalCenter
            width: 27
            height: 14
            Rectangle {
                width: 24
                height: 14
                radius: 4.5
                color: "transparent"
                border.width: 1.5
                border.color: Theme.alpha(Theme.m3onSurface, 0.45)
                Rectangle {
                    x: 2.5
                    y: 2.5
                    height: parent.height - 5
                    width: Math.max(2, (parent.width - 5) * Math.max(0, battRow.level) / 100)
                    radius: 2.5
                    color: battRow.tint
                    Behavior on width { NumberAnimation { duration: Theme.durationLong } }
                }
            }
            Rectangle {
                x: 25
                anchors.verticalCenter: parent.verticalCenter
                width: 2
                height: 5
                radius: 1
                color: Theme.alpha(Theme.m3onSurface, 0.45)
            }
            MaterialIcon {
                visible: System.charging
                x: 4
                anchors.verticalCenter: parent.verticalCenter
                text: "bolt"
                size: 14
                color: Theme.m3background
                style: Text.Outline
                styleColor: battRow.tint
            }
        }
        id: battRow
    }
}
