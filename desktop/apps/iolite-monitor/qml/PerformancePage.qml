import QtQuick
import Iolite.Theme
import "Format.js" as F

// Performance: a bento grid of live cards (CPU wide with its clusters, gauges
// for GPU and memory, sparklines for the rest); tap one for its full view.
// One card per network interface (Wi-Fi with its network and signal, the
// USB link, ...) and per attached drive, as they come and go.
Item {
    id: perf
    readonly property var zoneNames: ({
        "cpucl0-thermal": "Cortex-A55 cores", "cpucl1-thermal": "Cortex-A75 cores",
        "cpucl2-thermal": "Mongoose M4 cores", "g3d-thermal": "GPU", "isp-thermal": "Camera ISP", "max170xx_battery": "Battery",
    })
    function zoneName(n) { return zoneNames[n] || n.replace(/-thermal$/, "") }
    // "" = the grid, else cpu|gpu|memory|disk|temperature|battery|net:IFNAME|drive:DEV
    property string detail: ""
    readonly property var titles: ({
        cpu: "CPU", gpu: "GPU", memory: "Memory",
        disk: "Disk", temperature: "Temperature", battery: "Battery"
    })
    readonly property var detailNet: detail.startsWith("net:") ? netByName(detail.slice(4)) : null
    readonly property var detailDrive: detail.startsWith("drive:") ? driveByDev(detail.slice(6)) : null
    readonly property string detailTitle: detailNet ? detailNet.label : detailDrive ? driveTitle(detailDrive) : titles[detail] || ""
    readonly property string detailSubtitle: {
        if (detailNet) return netSub(detailNet)
        if (detailDrive) return detailDrive.label + " · " + F.bytes(detailDrive.size)
        switch (detail) {
        case "cpu": return "Exynos 9825 · " + System.cpuCount + " cores"
        case "gpu": return System.gpuName
        case "memory": return "LPDDR4X · " + F.bytes(System.memTotal)
        case "disk": return "UFS 3.0 · " + System.diskName
        case "temperature": return System.thermals.length + " sensors"
        case "battery": return System.batteries.length ? System.batteries[0].name : ""
        }
        return ""
    }

    readonly property real memShare: System.memTotal > 0 ? System.memUsed / System.memTotal : 0
    readonly property var hottestZone: {
        let best = null
        for (const t of System.thermals) if (!best || t.temp > best.temp) best = t
        return best
    }
    readonly property real hottest: hottestZone ? hottestZone.temp : -1000
    readonly property var battery: System.batteries.length ? System.batteries[0] : null
    readonly property bool batteryKnown: battery !== null && battery.capacity >= 0
    readonly property bool charging: batteryKnown && battery.status === "Charging"

    // network interfaces and drives (lists from the sampler)
    function netByName(n) { for (const x of System.networks) if (x.name === n) return x; return null }
    function driveByDev(d) { for (const x of System.drives) if (x.dev === d) return x; return null }
    function isWifi(n) { return n.kind === "wifi" }
    function wifiOn(n) { return n.kind === "wifi" && n.connected === true }
    function signalPct(dbm) { return Math.max(0, Math.min(100, Math.round(2 * (dbm + 100)))) }
    function band(mhz) { return mhz >= 5925 ? "6 GHz" : mhz >= 4900 ? "5 GHz" : "2.4 GHz" }
    function netIcon(n) {
        if (n.kind === "wifi") {
            if (!wifiOn(n)) return "signal_wifi_off"
            const s = n.signal || -100
            return s >= -55 ? "network_wifi" : s >= -67 ? "network_wifi_3_bar" : s >= -75 ? "network_wifi_2_bar" : "network_wifi_1_bar"
        }
        return n.kind === "usb-gadget" ? "usb" : n.kind === "virtual" ? "vpn_lock" : "lan"
    }
    function netSub(n) {
        if (n.kind === "wifi") return wifiOn(n) ? n.ssid : (n.up ? "Not connected" : "Off")
        return n.ip !== "" ? n.ip : (n.up ? n.name : "Disconnected")
    }
    readonly property var noNet: ({ name: "", kind: "", label: "", ip: "", up: false, rx: 0, tx: 0, rxHist: [], txHist: [] })
    function driveTitle(d) { return d.kind === "sd" ? "microSD" : "USB drive" }

    function shortCore(n) { return n.replace(/^Cortex-/, "").replace(/^Mongoose /, "") }
    function ghz(mhz) { return mhz >= 1000 ? (mhz / 1000).toFixed(2) + " GHz" : Math.round(mhz) + " MHz" }

    // ---------------- the grid ----------------
    Flickable {
        id: list
        anchors.fill: parent
        contentHeight: grid.height + Theme.s8
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        opacity: perf.detail === "" ? 1 : 0
        scale: perf.detail === "" ? 1 : 0.96
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }

        Column {
            id: grid
            x: Theme.pad
            y: Theme.gap
            width: list.width - Theme.pad * 2
            spacing: 12
            readonly property real half: (width - 12) / 2

            // CPU: wide, graph and the three clusters' clocks
            Card {
                width: parent.width
                height: 214
                clickable: true
                onClicked: perf.detail = "cpu"
                CardTitle {
                    x: 16; y: 16
                    width: parent.width - 32 - cpuValue.width
                    icon: "memory"; title: "CPU"; sub: "Exynos 9825 · " + System.cpuCount + " cores"
                    accent: Theme.m3primary
                }
                BigValue {
                    id: cpuValue
                    anchors.right: parent.right; anchors.rightMargin: 18
                    y: 14
                    text: F.percent(System.cpuUsage)
                    color: Theme.m3primary
                }
                Graph {
                    x: 16; y: 70
                    width: parent.width - 32
                    height: 84
                    values: System.cpuHistory
                    length: System.historyLength
                    color: Theme.m3primary
                }
                Row {
                    x: 16
                    anchors.bottom: parent.bottom; anchors.bottomMargin: 16
                    spacing: 6
                    Repeater {
                        model: System.clusters.length
                        delegate: Pill {
                            required property int index
                            readonly property var c: System.clusters[index]
                            text: c ? perf.shortCore(c.name) + "  " + (c.cores[0].freq > 0 ? perf.ghz(c.cores[0].freq) : F.percent(c.usage)) : ""
                            accent: Theme.m3primary
                        }
                    }
                }
            }

            Row {
                spacing: 12
                GaugeCard {
                    width: grid.half
                    icon: "deployed_code"; title: "GPU"; sub: "Mali-G76 MP12"
                    accent: Theme.m3tertiary
                    value: System.gpuBusy >= 0 ? System.gpuBusy : 0
                    big: System.gpuBusy >= 0 ? F.percent(System.gpuBusy) : "–"
                    small: System.gpuFreq > 0 ? Math.round(System.gpuFreq) + " MHz" : F.bytes(System.gpuMemory)
                    onClicked: perf.detail = "gpu"
                }
                GaugeCard {
                    width: grid.half
                    icon: "memory_alt"; title: "Memory"; sub: "LPDDR4X"
                    accent: Theme.m3secondary
                    value: perf.memShare
                    big: F.percent(perf.memShare)
                    small: F.bytes(System.memUsed) + " / " + F.bytes(System.memTotal)
                    onClicked: perf.detail = "memory"
                }
            }
            // network interfaces, the disk, sensors and attached drives:
            // half-width cards that flow (their number changes)
            Flow {
                width: parent.width
                spacing: 12
                Repeater {
                    model: System.networks.length
                    // Wi-Fi first (always, also when off)
                    delegate: NetCard {
                        required property int index
                        n: System.networks[index] || perf.noNet
                        visible: perf.isWifi(n)
                    }
                }
                SparkCard {
                    width: grid.half
                    icon: "hard_drive"; title: "Disk"; sub: "UFS 3.0"
                    accent: Theme.m3secondary
                    big: F.percent(System.diskBusy)
                    small: "R " + F.rate(System.diskRead) + " · W " + F.rate(System.diskWrite)
                    values: System.diskHistory
                    onClicked: perf.detail = "disk"
                }
                SparkCard {
                    width: grid.half
                    icon: "thermostat"; title: "Temperature"
                    sub: perf.hottestZone ? perf.zoneName(perf.hottestZone.name) : ""
                    accent: perf.hottest >= 70 ? Theme.m3error : Theme.m3tertiary
                    big: perf.hottestZone ? perf.hottest.toFixed(0) + " °C" : "–"
                    small: System.thermals.length ? "hottest of " + System.thermals.length : ""
                    values: System.thermalHistory
                    maxValue: 100
                    onClicked: perf.detail = "temperature"
                }
                Card {
                    width: grid.half
                    height: 196
                    clickable: true
                    onClicked: perf.detail = "battery"
                    CardTitle {
                        x: 16; y: 16; width: parent.width - 32
                        icon: perf.charging ? "battery_charging_full" : "battery_full"
                        title: "Battery"; sub: perf.batteryKnown ? perf.battery.status : ""
                        accent: Theme.m3secondary
                    }
                    BigValue {
                        x: 16; y: 72
                        text: perf.batteryKnown ? Math.round(perf.battery.capacity) + "%" : "–"
                        color: Theme.m3secondary
                    }
                    // the cell: a capsule that fills up
                    Rectangle {
                        x: 16
                        anchors.bottom: parent.bottom; anchors.bottomMargin: 18
                        width: parent.width - 32
                        height: 40
                        radius: 14
                        color: Theme.m3surfaceContainerHighest
                        Rectangle {
                            x: 4; y: 4
                            height: parent.height - 8
                            width: Math.max(height, (parent.width - 8) * (perf.batteryKnown ? perf.battery.capacity / 100 : 0))
                            visible: perf.batteryKnown
                            radius: 10
                            color: Theme.m3secondary
                        }
                        MaterialIcon {
                            visible: perf.charging
                            anchors.centerIn: parent
                            text: "bolt"
                            size: 22
                            color: Theme.m3onSecondary
                        }
                    }
                }
                // at the end: what is plugged in. Other interfaces (the USB link
                // to a PC, USB/wired Ethernet, VPNs) only while connected,
                // then attached drives
                Repeater {
                    model: System.networks.length
                    delegate: NetCard {
                        required property int index
                        n: System.networks[index] || perf.noNet
                        visible: !perf.isWifi(n) && n.up
                    }
                }
                Repeater {
                    model: System.drives.length
                    delegate: SparkCard {
                        required property int index
                        readonly property var d: System.drives[index] || ({ dev: "", label: "", kind: "usb", size: 0, used: 0, total: 0, mounts: [], read: 0, write: 0, hist: [] })
                        width: grid.half
                        icon: d.kind === "sd" ? "sd_card" : "usb"
                        title: perf.driveTitle(d); sub: d.label
                        accent: Theme.m3tertiary
                        big: d.total > 0 ? F.percent(d.used / d.total) : F.bytes(d.size)
                        small: d.total > 0 ? F.bytes(d.used) + " / " + F.bytes(d.total) : "Not mounted"
                        values: d.hist
                        maxValue: 0
                        onClicked: perf.detail = "drive:" + d.dev
                    }
                }
            }
        }
    }

    // ---------------- card kinds ----------------
    component BigValue: Text {
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontHeadline + 4
        font.weight: Font.Bold
        font.features: { "tnum": 1 }
    }
    component Small: Text {
        color: Theme.m3onSurfaceVariant
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        font.features: { "tnum": 1 }
        elide: Text.ElideRight
    }
    component Pill: Rectangle {
        property alias text: pillText.text
        property color accent: Theme.m3primary
        width: pillText.implicitWidth + 22
        height: 28
        radius: 14
        color: Theme.alpha(accent, 0.14)
        Text {
            id: pillText
            anchors.centerIn: parent
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
            font.weight: Font.Medium
            font.features: { "tnum": 1 }
        }
    }
    component GaugeCard: Card {
        id: gauge
        property string icon
        property string title
        property string sub
        property color accent
        property real value
        property string big
        property string small
        height: 212
        clickable: true
        CardTitle { x: 16; y: 16; width: parent.width - 32; icon: gauge.icon; title: gauge.title; sub: gauge.sub; accent: gauge.accent }
        ArcGauge {
            anchors.horizontalCenter: parent.horizontalCenter
            y: 70
            width: 128; height: 128
            value: gauge.value
            color: gauge.accent
            BigValue {
                anchors.centerIn: parent
                text: gauge.big
                color: Theme.m3onSurface
                font.pixelSize: Theme.fontHeadline
            }
            Small {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.bottom: parent.bottom
                anchors.bottomMargin: 2
                width: parent.width
                horizontalAlignment: Text.AlignHCenter
                text: gauge.small
            }
        }
    }
    component NetCard: SparkCard {
        property var n: perf.noNet
        width: grid.half
        icon: perf.netIcon(n); title: n.label; sub: perf.netSub(n)
        accent: perf.isWifi(n) ? Theme.m3primary : Theme.m3secondary
        dim: perf.isWifi(n) && !perf.wifiOn(n)
        big: "↓ " + F.rate(n.rx)
        small: "↑ " + F.rate(n.tx) + (perf.wifiOn(n) ? "  ·  " + perf.band(n.freq) + "  ·  " + n.signal + " dBm" : "")
        values: n.rxHist
        values2: n.txHist
        maxValue: 0
        onClicked: perf.detail = "net:" + n.name
    }
    component SparkCard: Card {
        id: sparkCard
        property string icon
        property string title
        property string sub
        property color accent
        property string big
        property string small
        property alias values: spark.values
        property alias values2: spark.values2
        property alias maxValue: spark.maxValue
        property bool dim: false        // e.g. an interface that is down
        height: 196
        clickable: true
        opacity: dim ? 0.55 : 1
        CardTitle { x: 16; y: 16; width: parent.width - 32; icon: sparkCard.icon; title: sparkCard.title; sub: sparkCard.sub; accent: sparkCard.accent }
        Column {
            x: 16; y: 68
            width: parent.width - 32
            BigValue { width: parent.width; elide: Text.ElideRight; text: sparkCard.big; color: sparkCard.accent; font.pixelSize: Theme.fontHeadline }
            Small { width: parent.width; text: sparkCard.small }
        }
        Graph {
            id: spark
            x: 14
            anchors.bottom: parent.bottom; anchors.bottomMargin: 14
            width: parent.width - 28
            height: 52
            length: System.historyLength
            color: sparkCard.accent
            color2: Theme.m3tertiary
        }
    }
    component Section: Text {
        topPadding: 8
        color: Theme.m3onSurfaceVariant
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontSmall
        font.weight: Font.DemiBold
        font.letterSpacing: 1.4
        font.capitalization: Font.AllUppercase
    }

    // ---------------- the full views ----------------
    Loader {
        id: view
        anchors.fill: parent
        active: perf.detail !== ""
        opacity: perf.detail !== "" ? 1 : 0
        scale: perf.detail !== "" ? 1 : 1.04
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
        Behavior on scale { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
        sourceComponent: {
            switch (perf.detail) {
            case "cpu": return cpuView
            case "gpu": return gpuView
            case "memory": return memoryView
            case "disk": return diskView
            case "temperature": return temperatureView
            case "battery": return batteryView
            }
            if (perf.detail.startsWith("net:")) return networkView
            if (perf.detail.startsWith("drive:")) return driveView
            return null
        }
    }

    Component {
        id: cpuView
        Detail {
            icon: "memory"
            value: F.percent(System.cpuUsage)
            caption: "Utilisation"
            values: System.cpuHistory
            accent: Theme.m3primary
            stats: [
                ["Processes", String(System.processCount)],
                ["Threads", String(System.threadCount)],
                ["Up time", F.duration(System.uptime)],
                ["Load average", System.loadAverage],
            ]
            Section { text: "Clusters" }
            Repeater {
                model: System.clusters.length
                delegate: Card {
                    id: cluster
                    required property int index
                    readonly property var c: System.clusters[index] || ({ name: "", usage: 0, cores: [] })
                    width: parent.width
                    height: cl.height + 32
                    Column {
                        id: cl
                        x: 16; y: 16
                        width: parent.width - 32
                        spacing: 12
                        Item {
                            width: parent.width
                            height: 28
                            Text {
                                anchors.verticalCenter: parent.verticalCenter
                                text: cluster.c.name
                                color: Theme.m3onSurface
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontTitle
                                font.weight: Font.DemiBold
                            }
                            Row {
                                anchors.right: parent.right
                                spacing: 6
                                Pill { visible: cluster.c.cores.length > 0 && cluster.c.cores[0].freq > 0; text: visible ? perf.ghz(cluster.c.cores[0].freq) : "" }
                                Pill { text: F.percent(cluster.c.usage); accent: Theme.m3secondary }
                            }
                        }
                        Grid {
                            width: parent.width
                            columns: 2
                            spacing: 8
                            Repeater {
                                model: cluster.c.cores.length
                                delegate: FramedGraph {
                                    required property int index
                                    readonly property var core: cluster.c.cores[index] || ({ cpu: 0, usage: 0 })
                                    width: (parent.width - 8) / 2
                                    height: 76
                                    labels: false
                                    values: System.coreHistory[core.cpu] || []
                                    length: System.historyLength
                                    color: Theme.m3primary
                                    Text {
                                        x: 12; y: 8
                                        text: "cpu" + parent.core.cpu
                                        color: Theme.m3onSurfaceVariant
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSmall
                                    }
                                    Text {
                                        anchors.right: parent.right; anchors.rightMargin: 12
                                        y: 8
                                        text: F.percent(parent.core.usage)
                                        color: Theme.m3onSurface
                                        font.family: Theme.fontFamily
                                        font.pixelSize: Theme.fontSmall
                                        font.weight: Font.DemiBold
                                        font.features: { "tnum": 1 }
                                    }
                                }
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: gpuView
        Detail {
            icon: "deployed_code"
            value: System.gpuBusy >= 0 ? F.percent(System.gpuBusy) : F.bytes(System.gpuMemory)
            caption: System.gpuBusy >= 0 ? "Utilisation" : "Graphics memory in use"
            values: System.gpuBusy >= 0 ? System.gpuHistory : System.gpuMemHistory
            maxValue: System.gpuBusy >= 0 ? 1 : 0
            topLabel: System.gpuBusy >= 0 ? "100%" : ""
            accent: Theme.m3tertiary
            stats: [
                ["Utilisation", System.gpuBusy >= 0 ? F.percent(System.gpuBusy) : "–"],
                ["Graphics memory", F.bytes(System.gpuMemory)],
                ["Apps using it", String(System.gpuClients)],
                ["Clock speed", System.gpuFreq > 0 ? Math.round(System.gpuFreq) + " MHz" : "–"],
            ]
            Section { visible: System.gpuBusy >= 0; text: "Graphics memory" }
            FramedGraph {
                visible: System.gpuBusy >= 0
                width: parent.width
                height: 140
                values: System.gpuMemHistory
                maxValue: 0
                topLabel: ""
                length: System.historyLength
                color: Theme.m3tertiary
            }
        }
    }

    Component {
        id: memoryView
        Detail {
            icon: "memory_alt"
            value: F.bytes(System.memUsed)
            caption: "in use of " + F.bytes(System.memTotal)
            values: System.memHistory
            accent: Theme.m3secondary
            topLabel: F.bytes(System.memTotal)
            stats: [
                ["In use", F.bytes(System.memUsed)],
                ["Available", F.bytes(System.memAvailable)],
                ["Cached", F.bytes(System.memCached)],
                ["Free", F.bytes(System.memFree)],
                ["Swap (zram)", System.swapTotal > 0 ? F.bytes(System.swapUsed) + " / " + F.bytes(System.swapTotal) : "off"],
                ["Graphics memory", F.bytes(System.gpuMemory)],
            ]
            Section { text: "Composition" }
            Meter {
                width: parent.width
                height: 22
                value: perf.memShare
                value2: System.memTotal > 0 ? System.memCached / System.memTotal : 0
                barColor: Theme.m3secondary
                barColor2: Theme.alpha(Theme.m3secondary, 0.35)
            }
        }
    }

    Component {
        id: networkView
        Detail {
            readonly property var n: perf.detailNet || ({ name: "", kind: "", label: "", ip: "", up: false, rx: 0, tx: 0, rxHist: [], txHist: [] })
            readonly property bool wifi: perf.isWifi(n)
            readonly property bool joined: perf.wifiOn(n)
            icon: perf.netIcon(n)
            value: "↓ " + F.rate(n.rx)
            caption: "↑ " + F.rate(n.tx)
            values: n.rxHist
            values2: n.txHist
            maxValue: 0
            topLabel: ""
            accent: wifi ? Theme.m3primary : Theme.m3secondary
            stats: wifi && joined ? [
                ["Network", n.ssid],
                ["Signal", n.signal + " dBm · " + perf.signalPct(n.signal) + "%"],
                ["Band", perf.band(n.freq) + " · " + Math.round(n.freq) + " MHz"],
                ["Link speed", "↓ " + Math.round(n.rxBitrate || 0) + " · ↑ " + Math.round(n.txBitrate || 0) + " Mbit/s"],
                ["IP address", n.ip || "–"],
                ["Interface", n.name],
            ] : [
                ["State", wifi ? perf.netSub(n) : (n.up ? "Connected" : "Disconnected")],
                ["IP address", n.ip || "–"],
                ["Receive", F.rate(n.rx)],
                ["Send", F.rate(n.tx)],
                ["Interface", n.name],
            ]
        }
    }

    Component {
        id: driveView
        Detail {
            readonly property var d: perf.detailDrive || ({ dev: "", label: "", kind: "usb", size: 0, used: 0, total: 0, mounts: [], read: 0, write: 0, hist: [] })
            icon: d.kind === "sd" ? "sd_card" : "usb"
            value: d.total > 0 ? F.bytes(d.used) : F.bytes(d.size)
            caption: d.total > 0 ? "used of " + F.bytes(d.total) : "Not mounted"
            values: d.hist
            maxValue: 0
            topLabel: ""
            accent: Theme.m3tertiary
            stats: [
                ["Read", F.rate(d.read)],
                ["Write", F.rate(d.write)],
                ["Size", F.bytes(d.size)],
                ["Mounted at", d.mounts.length ? d.mounts.join(", ") : "–"],
                ["Model", d.label],
                ["Device", "/dev/" + d.dev],
            ]
            Section { visible: d.total > 0; text: "Space" }
            Meter {
                visible: d.total > 0
                width: parent.width
                height: 22
                value: d.total > 0 ? d.used / d.total : 0
                barColor: Theme.m3tertiary
            }
        }
    }

    Component {
        id: diskView
        Detail {
            icon: "hard_drive"
            value: F.percent(System.diskBusy)
            caption: "Active time"
            values: System.diskHistory
            accent: Theme.m3secondary
            stats: [
                ["Read", F.rate(System.diskRead)],
                ["Write", F.rate(System.diskWrite)],
                ["Root used", F.bytes(System.rootUsed)],
                ["Root size", F.bytes(System.rootTotal)],
            ]
            Section { text: "Transfer rate" }
            FramedGraph {
                width: parent.width
                height: 140
                values: System.diskReadHistory
                values2: System.diskWriteHistory
                maxValue: 0
                topLabel: ""
                length: System.historyLength
                color: Theme.m3primary
                color2: Theme.m3tertiary
            }
            Section { text: "Space" }
            Meter {
                width: parent.width
                height: 22
                value: System.rootTotal > 0 ? System.rootUsed / System.rootTotal : 0
                barColor: Theme.m3secondary
            }
        }
    }

    Component {
        id: temperatureView
        Detail {
            icon: "thermostat"
            value: System.thermals.length ? perf.hottest.toFixed(1) + " °C" : "–"
            caption: perf.hottestZone ? perf.zoneName(perf.hottestZone.name) : ""
            showGraph: System.thermals.length > 0
            values: System.thermalHistory
            maxValue: 100
            topLabel: "100 °C"
            accent: perf.hottest >= 70 ? Theme.m3error : Theme.m3tertiary
            Section { visible: System.thermals.length > 0; text: "Sensors" }
            Card {
                visible: System.thermals.length > 0
                width: parent.width
                height: zones.height + 24
                Column {
                    id: zones
                    x: 16; y: 12
                    width: parent.width - 32
                    Repeater {
                        model: System.thermals.length
                        delegate: Item {
                            required property int index
                            readonly property var zone: System.thermals[index] || ({ name: "", temp: 0 })
                            readonly property bool hot: zone.temp >= 70
                            width: parent.width
                            height: 58
                            Text {
                                y: 10
                                text: perf.zoneName(parent.zone.name)
                                color: Theme.m3onSurface
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontBody
                                font.weight: Font.Medium
                            }
                            Text {
                                anchors.right: parent.right
                                y: 8
                                text: parent.zone.temp.toFixed(1) + " °C"
                                color: parent.hot ? Theme.m3error : Theme.m3onSurface
                                font.family: Theme.fontFamily
                                font.pixelSize: Theme.fontTitle
                                font.weight: Font.DemiBold
                                font.features: { "tnum": 1 }
                            }
                            Meter {
                                y: 38
                                width: parent.width
                                height: 8
                                value: parent.zone.temp / 100
                                barColor: parent.hot ? Theme.m3error : Theme.m3tertiary
                            }
                        }
                    }
                }
            }
        }
    }

    Component {
        id: batteryView
        Detail {
            readonly property bool known: perf.batteryKnown
            icon: perf.charging ? "battery_charging_full" : "battery_full"
            value: known ? Math.round(perf.battery.capacity) + "%" : "–"
            caption: known ? perf.battery.status : ""
            showGraph: known
            values: System.batteryHistory
            maxValue: 100
            accent: Theme.m3secondary
            function num(v, digits, unit) { return v === undefined ? "–" : v.toFixed(digits) + unit }
            stats: known ? [
                ["Power", perf.battery.hasPower ? perf.battery.power.toFixed(2) + " W" : "–"],
                ["Current", perf.battery.current === undefined ? "–" : Math.round(perf.battery.current * 1000) + " mA"],
                ["Voltage", num(perf.battery.voltage, 2, " V")],
                ["Temperature", num(perf.battery.temp, 1, " °C")],
                ["Capacity", perf.battery.full === undefined ? "–"
                    : Math.round(perf.battery.full) + (perf.battery.design ? " / " + Math.round(perf.battery.design) : "") + " mAh"],
                ["Health", perf.battery.health || "–"],
                ["Cycles", perf.battery.cycles === undefined ? "–" : String(perf.battery.cycles)],
                ["Status", perf.battery.status],
            ] : []
        }
    }
}
