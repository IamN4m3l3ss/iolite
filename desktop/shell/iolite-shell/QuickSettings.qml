import QtQuick
import Quickshell
import Quickshell.Wayland
import Quickshell.Networking
import Quickshell.Bluetooth
import Iolite.Theme
import Iolite.Shell

// Quick settings: a sheet that drops from the status bar. Time and date,
// Settings and power buttons, Wi-Fi / Bluetooth / keyboard / battery tiles,
// brightness, notifications. Tap outside or swipe it up to close.
PanelWindow {
    id: qs
    required property var shell
    required property var notifications

    property bool mapped: false
    property bool shown: false
    visible: mapped

    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "iolite-quick"

    Connections {
        target: qs.shell
        function onQuickOpenChanged() {
            if (qs.shell.quickOpen) {
                hideLater.stop()
                qs.mapped = true
                showNext.restart()
            } else {
                qs.shown = false
                hideLater.restart()
            }
        }
    }
    Timer { id: showNext; interval: 1; onTriggered: qs.shown = true }
    Timer { id: hideLater; interval: 220; onTriggered: qs.mapped = false }

    function close() { shell.quickOpen = false }

    readonly property var wifiDev: Networking.devices.values.find(d => d.type === DeviceType.Wifi) ?? null
    readonly property var wifiNet: wifiDev ? (wifiDev.networks.values.find(n => n.connected) ?? null) : null
    readonly property var adapter: Bluetooth.defaultAdapter
    readonly property var btDevice: adapter ? (adapter.devices.values.find(d => d.connected) ?? null) : null
    readonly property var notes: notifications.trackedNotifications.values

    SystemClock { id: clock; precision: SystemClock.Minutes }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: qs.shown ? 0.55 : 0
        Behavior on opacity { NumberAnimation { duration: qs.shown ? 220 : 180; easing.type: Easing.OutCubic } }
    }
    MouseArea { anchors.fill: parent; onClicked: qs.close() }

    Rectangle {
        id: sheet
        x: 10
        width: parent.width - 20
        height: Math.min(parent.height - 70, body.implicitHeight + 40)
        y: qs.shown ? 50 + drag.y : -height - 30
        radius: 34
        color: Theme.m3surfaceContainer
        border.width: 1
        border.color: Theme.alpha(Theme.m3outlineVariant, 0.6)
        Behavior on y {
            enabled: !dragArea.pressed
            NumberAnimation {
                duration: qs.shown ? 380 : 200
                easing.type: qs.shown ? Easing.OutBack : Easing.InCubic
                easing.overshoot: 0.8
            }
        }

        QtObject { id: drag; property real y: 0 }
        MouseArea {     // swallow taps; swipe up closes
            id: dragArea
            anchors.fill: parent
            property real startY
            onPressed: m => startY = m.y
            onPositionChanged: m => drag.y = Math.min(0, m.y - startY) * 0.9 + Math.max(0, m.y - startY) * 0.15
            onReleased: { if (drag.y < -70) qs.close(); drag.y = 0 }
        }

        Flickable {
            anchors.fill: parent
            anchors.margins: 18
            anchors.topMargin: 20
            contentHeight: body.implicitHeight
            clip: true
            boundsBehavior: Flickable.StopAtBounds
            interactive: contentHeight > height

            Column {
                id: body
                width: parent.width
                spacing: 14

                // ---- header: clock + date, settings and power ----
                Item {
                    width: parent.width
                    height: 64
                    Column {
                        anchors.verticalCenter: parent.verticalCenter
                        Text {
                            text: Qt.formatTime(clock.date, "HH:mm")
                            color: Theme.m3onSurface
                            font.family: Theme.fontFamily
                            font.pixelSize: 38
                            font.weight: Font.Medium
                            font.features: { "tnum": 1 }
                        }
                        Text {
                            text: Qt.formatDate(clock.date, "dddd d MMMM")
                            color: Theme.m3onSurfaceVariant
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                    }
                    Row {
                        anchors.right: parent.right
                        anchors.rightMargin: 34       // dead corner
                        anchors.bottom: parent.bottom
                        spacing: 10
                        RoundButton { icon: "settings"; onClicked: { qs.close(); System.openSettings() } }
                        RoundButton { icon: "power_settings_new"; onClicked: { qs.close(); System.run(["iolite-power"]) } }
                    }
                }

                // ---- tiles ----
                Grid {
                    width: parent.width
                    columns: 2
                    spacing: 10
                    readonly property real tileW: (width - spacing) / 2

                    Tile {
                        width: parent.tileW
                        icon: !Networking.wifiEnabled ? "signal_wifi_off" : qs.wifiNet ? "wifi" : "signal_wifi_0_bar"
                        label: "Wi-Fi"
                        detail: !Networking.wifiEnabled ? "Off" : qs.wifiNet ? qs.wifiNet.name : "On"
                        active: Networking.wifiEnabled
                        onToggle: Networking.wifiEnabled = !Networking.wifiEnabled
                        onMore: { qs.close(); System.openSettings("wifi") }
                    }
                    Tile {
                        width: parent.tileW
                        icon: qs.btDevice ? "bluetooth_connected" : qs.adapter && qs.adapter.enabled ? "bluetooth" : "bluetooth_disabled"
                        label: "Bluetooth"
                        detail: !qs.adapter ? "Unavailable" : !qs.adapter.enabled ? "Off" : qs.btDevice ? qs.btDevice.name : "On"
                        active: qs.adapter !== null && qs.adapter.enabled
                        onToggle: if (qs.adapter) qs.adapter.enabled = !qs.adapter.enabled
                        onMore: { qs.close(); System.openSettings("bluetooth") }
                    }
                    Tile {
                        width: parent.tileW
                        icon: "keyboard"
                        label: "Keyboard"
                        detail: ""
                        active: false
                        hasMore: false
                        onToggle: { qs.close(); System.toggleKeyboard() }
                    }
                    Tile {
                        width: parent.tileW
                        icon: System.charging ? "battery_charging_full"
                            : System.battery > 85 ? "battery_full" : System.battery > 50 ? "battery_5_bar"
                            : System.battery > 20 ? "battery_3_bar" : "battery_alert"
                        label: System.battery >= 0 ? System.battery + "%" : "Battery"
                        detail: System.charging ? "Charging" : System.chargerStatus === "Full" ? "Full"
                              : System.pluggedIn ? "Plugged in" : "On battery"
                        active: System.charging
                        onToggle: { qs.close(); System.openSettings("battery") }
                        onMore: { qs.close(); System.openSettings("battery") }
                    }
                }

                Slider {
                    width: parent.width
                    icon: "light_mode"
                    value: System.brightness
                    onMoved: v => System.setBrightness(v)
                }

                // ---- notifications ----
                Item {
                    width: parent.width
                    height: 36
                    visible: qs.notes.length > 0
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        x: 4
                        text: "Notifications"
                        color: Theme.m3onSurfaceVariant
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontBody
                        font.weight: Font.DemiBold
                    }
                    RoundButton {
                        anchors.right: parent.right
                        anchors.verticalCenter: parent.verticalCenter
                        size: 36
                        icon: "clear_all"
                        onClicked: { for (const n of qs.notes.slice()) n.dismiss() }
                    }
                }
                Column {
                    width: parent.width
                    spacing: 8
                    Repeater {
                        model: qs.notes.slice().reverse()
                        NotificationCard { required property var modelData; notification: modelData }
                    }
                }

                Rectangle {     // grab handle
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 40
                    height: 5
                    radius: 3
                    color: Theme.m3outline
                }
            }
        }
    }

    component RoundButton: Pressable {
        property string icon
        property int size: 48
        width: size
        height: size
        restRadius: size * 0.34
        color: pressed ? Theme.m3secondaryContainer : Theme.m3surfaceContainerHighest
        MaterialIcon {
            anchors.centerIn: parent
            text: parent.icon
            size: parent.size * 0.48
            color: Theme.m3onSurface
        }
    }

    // A quick-settings tile: tap the body to toggle, the chevron for more.
    component Tile: Pressable {
        id: tile
        property string icon
        property string label
        property string detail
        property bool active
        property bool hasMore: true
        signal toggle
        signal more

        height: 72
        restRadius: active ? 26 : 22
        color: active ? Theme.m3primary : Theme.m3surfaceContainerHighest
        onClicked: toggle()

        Rectangle {
            x: 10
            anchors.verticalCenter: parent.verticalCenter
            width: 46
            height: 46
            radius: tile.active ? 23 : 15
            color: tile.active ? Theme.alpha(Theme.m3onPrimary, 0.16) : Theme.m3surfaceContainerHigh
            Behavior on radius { NumberAnimation { duration: 260; easing.type: Easing.OutBack } }
            MaterialIcon {
                anchors.centerIn: parent
                text: tile.icon
                size: 22
                color: tile.active ? Theme.m3onPrimary : Theme.m3onSurface
            }
        }
        Column {
            x: 66
            width: parent.width - x - (tile.hasMore ? 34 : 10)
            anchors.verticalCenter: parent.verticalCenter
            spacing: 1
            Text {
                width: parent.width
                text: tile.label
                color: tile.active ? Theme.m3onPrimary : Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody + 1
                font.weight: Font.DemiBold
                elide: Text.ElideRight
            }
            Text {
                width: parent.width
                visible: text !== ""
                text: tile.detail
                color: tile.active ? Theme.alpha(Theme.m3onPrimary, 0.8) : Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall + 1
                elide: Text.ElideRight
            }
        }
        MaterialIcon {
            visible: tile.hasMore
            anchors.right: parent.right
            anchors.rightMargin: 10
            anchors.verticalCenter: parent.verticalCenter
            text: "chevron_right"
            size: 22
            color: tile.active ? Theme.m3onPrimary : Theme.m3onSurfaceVariant
            MouseArea {
                anchors.fill: parent
                anchors.margins: -14
                onClicked: tile.more()
            }
        }
    }
}
