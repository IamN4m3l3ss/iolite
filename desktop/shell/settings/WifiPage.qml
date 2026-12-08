import QtQuick
import Quickshell
import Quickshell.Networking
import Iolite.Theme
import Iolite.Shell

SettingsPage {
    id: page
    title: "Wi-Fi"

    readonly property var dev: Networking.devices.values.find(d => d.type === DeviceType.Wifi) ?? null
    readonly property var nets: dev ? dev.networks.values.filter(n => n.name !== "") : []
    readonly property var current: nets.find(n => n.connected) ?? null
    readonly property var saved: nets.filter(n => n.known && !n.connected).sort((a, b) => b.signalStrength - a.signalStrength)
    readonly property var others: nets.filter(n => !n.known && !n.connected).sort((a, b) => b.signalStrength - a.signalStrength)

    property var asking: null           // network waiting for its password
    property var failed: ({})           // name -> reason text

    // scan while the page is open
    Binding { target: page.dev; property: "scannerEnabled"; value: true; when: page.dev !== null && Networking.wifiEnabled }
    Component.onDestruction: if (dev) dev.scannerEnabled = false

    function signalIcon(n) {
        const s = n.signalStrength
        return s > 0.75 ? "signal_wifi_4_bar" : s > 0.5 ? "network_wifi_3_bar"
             : s > 0.25 ? "network_wifi_2_bar" : "network_wifi_1_bar"
    }
    function secured(n) { return n.security !== WifiSecurityType.Open && n.security !== WifiSecurityType.Owe }
    function securityText(n) {
        switch (n.security) {
        case WifiSecurityType.Open: return "Open"
        case WifiSecurityType.Owe: return "Enhanced open"
        case WifiSecurityType.Sae: return "WPA3"
        case WifiSecurityType.Wpa2Psk: return "WPA2"
        case WifiSecurityType.WpaPsk: return "WPA"
        case WifiSecurityType.Wpa2Eap: case WifiSecurityType.WpaEap: case WifiSecurityType.Wpa3SuiteB192: return "Enterprise"
        default: return "Secured"
        }
    }
    function reasonText(r) {
        switch (r) {
        case ConnectionFailReason.NoSecrets: return "Password needed"
        case ConnectionFailReason.WifiAuthTimeout: return "Wrong password"
        case ConnectionFailReason.WifiNetworkLost: return "Out of range"
        default: return "Couldn't connect"
        }
    }
    function connectTo(n) {
        const f = Object.assign({}, failed); delete f[n.name]; failed = f
        if (n.known || !secured(n))
            n.connect()
        else
            ask(n)
    }
    function ask(n) {
        asking = n
        pw.text = ""
        pw.forceActiveFocus()
        System.showKeyboard()
    }
    function submit() {
        if (!asking || pw.text.length < 8)
            return
        asking.connectWithPsk(pw.text)
        asking = null
        System.hideKeyboard()
    }

    Repeater {      // failure reasons per network
        model: page.nets
        Item {
            required property var modelData
            Connections {
                target: modelData
                function onConnectionFailed(reason) {
                    const f = Object.assign({}, page.failed)
                    f[modelData.name] = page.reasonText(reason)
                    page.failed = f
                    if (reason === ConnectionFailReason.NoSecrets || reason === ConnectionFailReason.WifiAuthTimeout)
                        page.ask(modelData)
                }
            }
        }
    }

    Group {
        SettingRow {
            emphasized: Networking.wifiEnabled
            icon: Networking.wifiEnabled ? "wifi" : "wifi_off"
            title: "Use Wi-Fi"
            toggle: true
            checked: Networking.wifiEnabled
            onSwitched: on => Networking.wifiEnabled = on
            onClicked: Networking.wifiEnabled = !Networking.wifiEnabled
        }
    }

    Group {
        title: "Connected"
        visible: page.current !== null
        SettingRow {
            icon: page.current ? page.signalIcon(page.current) : "wifi"
            title: page.current ? page.current.name : ""
            detail: page.current ? page.securityText(page.current) + " · " + Math.round(page.current.signalStrength * 100) + "%" : ""
            busy: page.current !== null && page.current.stateChanging
            trailing: Row {
                spacing: 6
                IconButton { icon: "link_off"; onClicked: page.current.disconnect() }
                IconButton { icon: "delete"; onClicked: page.current.forget() }
            }
        }
    }

    Group {
        title: "Saved"
        visible: Networking.wifiEnabled && page.saved.length > 0
        Repeater {
            model: page.saved
            NetRow { required property var modelData; net: modelData }
        }
    }

    Group {
        title: "Available"
        visible: Networking.wifiEnabled
        Repeater {
            model: page.others
            NetRow { required property var modelData; net: modelData }
        }
        SettingRow {
            visible: page.others.length === 0
            icon: "wifi_find"
            title: "Searching"
            busy: true
        }
    }

    // ---- password sheet ----
    Item {
        parent: page
        anchors.fill: parent
        visible: page.asking !== null
        z: 10
        Rectangle {
            anchors.fill: parent
            color: "black"
            opacity: 0.5
            MouseArea { anchors.fill: parent; onClicked: { page.asking = null; System.hideKeyboard() } }
        }
        Rectangle {
            id: sheet
            anchors.left: parent.left
            anchors.right: parent.right
            anchors.bottom: parent.bottom
            anchors.margins: 10
            height: sheetCol.implicitHeight + 44
            radius: 34
            color: Theme.m3surfaceContainerHigh
            MouseArea { anchors.fill: parent }
            Column {
                id: sheetCol
                x: 22
                y: 22
                width: parent.width - 44
                spacing: 16
                Text {
                    width: parent.width
                    text: page.asking ? page.asking.name : ""
                    color: Theme.m3onSurface
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontHeadline
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Rectangle {
                    width: parent.width
                    height: 56
                    radius: 18
                    color: Theme.m3surfaceContainerHighest
                    border.width: pw.activeFocus ? 2 : 0
                    border.color: Theme.m3primary
                    MaterialIcon {
                        x: 16
                        anchors.verticalCenter: parent.verticalCenter
                        text: "key"
                        size: 22
                        color: Theme.m3onSurfaceVariant
                    }
                    TextInput {
                        id: pw
                        x: 50
                        width: parent.width - 104
                        anchors.verticalCenter: parent.verticalCenter
                        echoMode: reveal.on ? TextInput.Normal : TextInput.Password
                        color: Theme.m3onSurface
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontTitle + 1
                        clip: true
                        Keys.onReturnPressed: page.submit()
                        Keys.onEscapePressed: page.asking = null
                    }
                    MaterialIcon {
                        id: reveal
                        property bool on: false
                        anchors.right: parent.right
                        anchors.rightMargin: 16
                        anchors.verticalCenter: parent.verticalCenter
                        text: on ? "visibility_off" : "visibility"
                        size: 22
                        color: Theme.m3onSurfaceVariant
                        MouseArea { anchors.fill: parent; anchors.margins: -12; onClicked: reveal.on = !reveal.on }
                    }
                    MouseArea {
                        anchors.fill: parent
                        anchors.rightMargin: 50
                        onClicked: { pw.forceActiveFocus(); System.showKeyboard() }
                    }
                }
                Row {
                    anchors.right: parent.right
                    spacing: 10
                    TextButton { text: "Cancel"; onClicked: { page.asking = null; System.hideKeyboard() } }
                    TextButton { text: "Connect"; filled: true; enabled: pw.text.length >= 8; onClicked: page.submit() }
                }
            }
        }
    }

    component NetRow: SettingRow {
        property var net
        icon: net ? page.signalIcon(net) : "wifi"
        title: net ? net.name : ""
        detail: !net ? "" : page.failed[net.name] ? page.failed[net.name]
              : net.state === ConnectionState.Connecting ? "Connecting"
              : page.securityText(net) + " · " + Math.round(net.signalStrength * 100) + "%"
        detailColor: net && page.failed[net.name] ? Theme.m3error : Theme.m3onSurfaceVariant
        busy: net !== null && net.stateChanging
        trailing: MaterialIcon {
            visible: net !== null && page.secured(net) && !net.stateChanging
            text: "lock"
            size: 18
            color: Theme.m3onSurfaceVariant
        }
        onClicked: page.connectTo(net)
        onPressAndHold: if (net && net.known) net.forget()
    }

    component IconButton: Pressable {
        property string icon
        width: 44
        height: 44
        restRadius: 22
        color: pressed ? Theme.m3secondaryContainer : Theme.m3surfaceContainerHighest
        MaterialIcon { anchors.centerIn: parent; text: parent.icon; size: 20; color: Theme.m3onSurface }
    }

    component TextButton: Pressable {
        id: tb
        property string text
        property bool filled: false
        property bool enabled: true
        width: label.implicitWidth + 44
        height: 48
        restRadius: 24
        pressedRadius: 14
        opacity: enabled ? 1 : 0.4
        area.enabled: enabled
        color: filled ? Theme.m3primary : (pressed ? Theme.m3surfaceContainerHighest : "transparent")
        Text {
            id: label
            anchors.centerIn: parent
            text: tb.text
            color: tb.filled ? Theme.m3onPrimary : Theme.m3primary
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody + 2
            font.weight: Font.DemiBold
        }
    }
}
