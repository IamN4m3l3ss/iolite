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
        pwSheet.open()
        pw.forceActiveFocus()
        System.showKeyboard()
    }
    function submit() {
        if (!asking || pw.text.length < 8)
            return
        asking.connectWithPsk(pw.text)
        pwSheet.close()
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

    ListGroup {
        ListItem {
            emphasized: Networking.wifiEnabled
            icon: Networking.wifiEnabled ? "wifi" : "wifi_off"
            title: "Use Wi-Fi"
            toggle: true
            checked: Networking.wifiEnabled
            onSwitched: on => Networking.wifiEnabled = on
            onClicked: Networking.wifiEnabled = !Networking.wifiEnabled
        }
    }

    ListGroup {
        title: "Connected"
        visible: page.current !== null
        ListItem {
            icon: page.current ? page.signalIcon(page.current) : "wifi"
            title: page.current ? page.current.name : ""
            detail: page.current ? page.securityText(page.current) + " · " + Math.round(page.current.signalStrength * 100) + "%" : ""
            busy: page.current !== null && page.current.stateChanging
            trailing: Row {
                spacing: 6
                IconButton { tonal: true; icon: "link_off"; onClicked: page.current.disconnect() }
                IconButton { tonal: true; icon: "delete"; onClicked: page.current.forget() }
            }
        }
    }

    ListGroup {
        title: "Saved"
        visible: Networking.wifiEnabled && page.saved.length > 0
        Repeater {
            model: page.saved
            NetRow { required property var modelData; net: modelData }
        }
    }

    ListGroup {
        title: "Available"
        visible: Networking.wifiEnabled
        Repeater {
            model: page.others
            NetRow { required property var modelData; net: modelData }
        }
        ListItem {
            visible: page.others.length === 0
            icon: "wifi_find"
            title: "Searching"
            busy: true
        }
    }

    // ---- password sheet ----
    Sheet {
        id: pwSheet
        parent: page
        title: page.asking ? page.asking.name : ""
        onDismissed: { page.asking = null; System.hideKeyboard() }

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
                font.pixelSize: Theme.fontBodyLarge
                clip: true
                Keys.onReturnPressed: page.submit()
            }
            IconButton {
                id: reveal
                property bool on: false
                anchors.right: parent.right
                anchors.rightMargin: 4
                anchors.verticalCenter: parent.verticalCenter
                icon: on ? "visibility_off" : "visibility"
                iconColor: Theme.m3onSurfaceVariant
                onClicked: on = !on
            }
            MouseArea {
                anchors.fill: parent
                anchors.rightMargin: 52
                onClicked: { pw.forceActiveFocus(); System.showKeyboard() }
            }
        }
        Row {
            anchors.right: parent.right
            spacing: 8
            Button { kind: "text"; text: "Cancel"; onClicked: pwSheet.close() }
            Button { kind: "filled"; text: "Connect"; enabled: pw.text.length >= 8; onClicked: page.submit() }
        }
    }

    component NetRow: ListItem {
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
}
