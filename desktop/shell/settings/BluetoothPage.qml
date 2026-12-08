import QtQuick
import Quickshell
import Quickshell.Bluetooth
import Iolite.Theme
import Iolite.Shell

SettingsPage {
    id: page
    title: "Bluetooth"

    readonly property var adapter: Bluetooth.defaultAdapter
    readonly property bool on: adapter !== null && adapter.enabled
    readonly property var devices: adapter ? adapter.devices.values : []
    readonly property var paired: devices.filter(d => d.paired || d.bonded)
        .sort((a, b) => (b.connected - a.connected) || a.name.localeCompare(b.name))
    readonly property var found: devices.filter(d => !d.paired && !d.bonded && d.deviceName !== "")
        .sort((a, b) => a.name.localeCompare(b.name))

    // look for devices while the page is open
    Binding { target: page.adapter; property: "discovering"; value: true; when: page.on }
    Component.onDestruction: if (adapter && adapter.enabled) adapter.discovering = false

    function deviceIcon(d) {
        const i = d.icon || ""
        return i.startsWith("audio-head") ? "headphones" : i.startsWith("audio") ? "speaker"
             : i === "input-keyboard" ? "keyboard" : i === "input-mouse" ? "mouse"
             : i === "input-gaming" ? "sports_esports" : i === "input-tablet" ? "stylus"
             : i === "phone" ? "smartphone" : i === "computer" ? "computer"
             : i.startsWith("video") ? "tv" : "bluetooth"
    }
    function stateText(d) {
        let s = d.pairing ? "Pairing"
              : d.state === BluetoothDeviceState.Connecting ? "Connecting"
              : d.state === BluetoothDeviceState.Disconnecting ? "Disconnecting"
              : d.connected ? "Connected" : d.paired ? "Paired" : ""
        if (d.connected && d.batteryAvailable)
            s += " · " + Math.round(d.battery * 100) + "%"
        return s
    }
    // pair, trust (so it reconnects), connect
    function use(d) {
        if (d.connected)
            d.disconnect()
        else if (d.paired || d.bonded)
            d.connect()
        else {
            d.pair()
            pending = d
        }
    }
    property var pending: null
    Connections {
        target: page.pending
        function onPairedChanged() {
            if (page.pending && page.pending.paired) {
                page.pending.trusted = true
                page.pending.connect()
                page.pending = null
            }
        }
    }

    ListGroup {
        ListItem {
            emphasized: page.on
            icon: page.on ? "bluetooth" : "bluetooth_disabled"
            title: "Use Bluetooth"
            detail: page.adapter ? page.adapter.name : "No adapter"
            toggle: page.adapter !== null
            checked: page.on
            onSwitched: on => page.adapter.enabled = on
            onClicked: if (page.adapter) page.adapter.enabled = !page.adapter.enabled
        }
    }

    ListGroup {
        title: "Paired devices"
        visible: page.on && page.paired.length > 0
        Repeater {
            model: page.paired
            ListItem {
                id: prow
                required property var modelData
                icon: page.deviceIcon(modelData)
                title: modelData.name
                detail: page.stateText(modelData)
                detailColor: modelData.connected ? Theme.m3primary : Theme.m3onSurfaceVariant
                busy: modelData.pairing || modelData.state === BluetoothDeviceState.Connecting
                      || modelData.state === BluetoothDeviceState.Disconnecting
                trailing: Pressable {
                    width: 44
                    height: 44
                    restRadius: 22
                    color: pressed ? Theme.m3errorContainer : Theme.m3surfaceContainerHighest
                    onClicked: prow.modelData.forget()
                    MaterialIcon { anchors.centerIn: parent; text: "delete"; size: 20; color: Theme.m3onSurface }
                }
                onClicked: page.use(modelData)
            }
        }
    }

    ListGroup {
        title: "Available devices"
        visible: page.on
        Repeater {
            model: page.found
            ListItem {
                required property var modelData
                icon: page.deviceIcon(modelData)
                title: modelData.name
                detail: page.stateText(modelData)
                busy: modelData.pairing
                onClicked: page.use(modelData)
            }
        }
        ListItem {
            visible: page.found.length === 0
            icon: "bluetooth_searching"
            title: "Searching"
            busy: true
        }
    }
}
