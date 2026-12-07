import QtQuick
import Iolite.Theme
import "Format.js" as F

// Performance: a bento grid of live cards (CPU wide with its clusters, gauges
// for GPU and memory, sparklines for the rest); tap one for its full view.
// Temperature and battery fill in when their kernel drivers exist.
Item {
    id: perf
    readonly property var zoneNames: ({
        "cpucl0-thermal": "Cortex-A55 cores", "cpucl1-thermal": "Cortex-A75 cores",
        "cpucl2-thermal": "Mongoose M4 cores", "g3d-thermal": "GPU", "isp-thermal": "Camera ISP", "max170xx_battery": "Battery",
    })
    function zoneName(n) { return zoneNames[n] || n.replace(/-thermal$/, "") }
    property string detail: ""          // "" = the grid, else cpu|gpu|memory|network|disk|temperature|battery
    readonly property var titles: ({
        cpu: "CPU", gpu: "GPU", memory: "Memory", network: "Network",
        disk: "Disk", temperature: "Temperature", battery: "Battery"
    })
    readonly property string detailTitle: titles[detail] || ""
    readonly property string detailSubtitle: {
        switch (detail) {
        case "cpu": return "Exynos 9825 · " + System.cpuCount + " cores"
        case "gpu": return System.gpuName
        case "memory": return "LPDDR4X · " + F.bytes(System.memTotal)
        case "network": return System.netInterface === "" ? "no interface" : System.netInterface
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

    function shortCore(n) { return n.replace(/^Cortex-/, "").replace(/^Mongoose /, "") }
    function ghz(mhz) { return mhz >= 1000 ? (mhz / 1000).toFixed(2) + " GHz" : Math.round(mhz) + " MHz" }

    // ---------------- the grid ----------------
    Flickable {
        id: list
        anchors.fill: parent
        contentHeight: grid.height + 110        // clear of the floating nav bar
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
            Row {
                spacing: 12
                SparkCard {
                    width: grid.half
                    icon: "swap_vert"; title: "Network"; sub: System.netInterface || "offline"
                    accent: Theme.m3primary
                    big: "↓ " + F.rate(System.netRx)
                    small: "↑ " + F.rate(System.netTx)
                    values: System.netRxHistory
                    values2: System.netTxHistory
                    maxValue: 0
                    onClicked: perf.detail = "network"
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
            }
            Row {
                spacing: 12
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
        height: 196
        clickable: true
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
            case "network": return networkView
            case "disk": return diskView
            case "temperature": return temperatureView
            case "battery": return batteryView
            }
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
            icon: "swap_vert"
            value: "↓ " + F.rate(System.netRx)
            caption: "↑ " + F.rate(System.netTx)
            values: System.netRxHistory
            values2: System.netTxHistory
            maxValue: 0
            topLabel: ""
            accent: Theme.m3primary
            stats: [
                ["Receive", F.rate(System.netRx)],
                ["Send", F.rate(System.netTx)],
                ["Interface", System.netInterface || "none"],
                ["Wi-Fi", "–"],
            ]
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
