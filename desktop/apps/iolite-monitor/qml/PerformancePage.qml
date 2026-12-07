import QtQuick
import Iolite.Theme
import "Format.js" as F

// Windows-style performance: a list of resources with live mini graphs; tap
// one for its full view. Temperature and battery are always listed and fill
// in when their kernel drivers exist.
Item {
    id: perf
    readonly property var zoneNames: ({
        "cpucl0-thermal": "Cortex-A55 cores", "cpucl1-thermal": "Cortex-A75 cores",
        "cpucl2-thermal": "Mongoose M4 cores", "g3d-thermal": "GPU", "isp-thermal": "Camera ISP",
    })
    function zoneName(n) { return zoneNames[n] || n.replace(/-thermal$/, "") }
    property string detail: ""          // "" = the list, else cpu|gpu|memory|network|disk|temperature|battery
    readonly property var titles: ({
        cpu: "CPU", gpu: "GPU", memory: "Memory", network: "Network",
        disk: "Disk", temperature: "Temperature", battery: "Battery"
    })
    readonly property string detailTitle: titles[detail] || ""
    readonly property string detailSubtitle: {
        switch (detail) {
        case "cpu": return "Exynos 9825 · " + System.cpuCount + " cores"
        case "gpu": return System.gpuName
        case "memory": return F.bytes(System.memTotal) + " RAM"
        case "network": return System.netInterface === "" ? "no interface" : System.netInterface
        case "disk": return "UFS · " + System.diskName
        case "temperature": return System.thermals.length + " sensors"
        case "battery": return System.batteries.length ? System.batteries[0].name : ""
        }
        return ""
    }

    readonly property real memShare: System.memTotal > 0 ? System.memUsed / System.memTotal : 0
    readonly property real hottest: {
        let m = -1000
        for (const t of System.thermals) m = Math.max(m, t.temp)
        return m
    }
    readonly property var battery: System.batteries.length ? System.batteries[0] : null

    // ---------------- the list ----------------
    Flickable {
        id: list
        anchors.fill: parent
        contentHeight: tiles.height + Theme.pad * 2
        boundsBehavior: Flickable.StopAtBounds
        clip: true
        opacity: perf.detail === "" ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration } }

        Column {
            id: tiles
            x: Theme.pad
            y: Theme.gap
            width: list.width - Theme.pad * 2
            spacing: Theme.gap
            Tile {
                name: "CPU"
                device: "Exynos 9825"
                value: F.percent(System.cpuUsage)
                detail: System.cpuCount + " cores · " + System.processCount + " processes"
                values: System.cpuHistory
                accent: Theme.m3primary
                onClicked: perf.detail = "cpu"
            }
            Tile {
                name: "GPU"
                value: System.gpuBusy >= 0 ? F.percent(System.gpuBusy) : F.bytes(System.gpuMemory)
                device: "Mali-G76 MP12"
                detail: F.bytes(System.gpuMemory) + " graphics memory"
                values: System.gpuBusy >= 0 ? System.gpuHistory : System.gpuMemHistory
                maxValue: System.gpuBusy >= 0 ? 1 : 0
                accent: Theme.m3tertiary
                onClicked: perf.detail = "gpu"
            }
            Tile {
                name: "Memory"
                device: "LPDDR4X"
                value: F.bytes(System.memUsed) + " / " + F.bytes(System.memTotal)
                detail: F.percent(perf.memShare) + " in use · " + F.bytes(System.memCached) + " cached"
                values: System.memHistory
                accent: Theme.m3secondary
                onClicked: perf.detail = "memory"
            }
            Tile {
                name: "Network"
                value: "↓ " + F.rate(System.netRx)
                device: System.netInterface
                detail: "↑ " + F.rate(System.netTx)
                values: System.netRxHistory
                values2: System.netTxHistory
                maxValue: 0
                accent: Theme.m3primary
                onClicked: perf.detail = "network"
            }
            Tile {
                name: "Disk"
                value: F.percent(System.diskBusy)
                device: "UFS 3.0"
                detail: "R " + F.rate(System.diskRead) + " · W " + F.rate(System.diskWrite)
                values: System.diskHistory
                accent: Theme.m3secondary
                onClicked: perf.detail = "disk"
            }
            Tile {
                name: "Temperature"
                available: System.thermals.length > 0
                value: available ? perf.hottest.toFixed(0) + " °C" : "–"
                detail: available ? "hottest of " + System.thermals.length + " sensors" : ""
                values: System.thermalHistory
                maxValue: 100
                accent: Theme.m3tertiary
                onClicked: perf.detail = "temperature"
            }
            Tile {
                name: "Battery"
                available: perf.battery !== null && perf.battery.capacity >= 0
                value: available ? Math.round(perf.battery.capacity) + "%" : "–"
                detail: available ? perf.battery.status : ""
                values: System.batteryHistory
                maxValue: 100
                accent: Theme.m3secondary
                onClicked: perf.detail = "battery"
            }
        }
    }

    // ---------------- the full views ----------------
    Loader {
        id: view
        anchors.fill: parent
        active: perf.detail !== ""
        opacity: perf.detail !== "" ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration } }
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

    component Section: Text {
        color: Theme.m3onSurface
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontTitle
        font.weight: Font.DemiBold
    }

    Component {
        id: cpuView
        Detail {
            value: F.percent(System.cpuUsage)
            caption: "Utilisation"
            values: System.cpuHistory
            accent: Theme.m3primary
            stats: [
                ["Processes", String(System.processCount)],
                ["Threads", String(System.threadCount)],
                ["Up time", F.duration(System.uptime)],
                ["Load average", System.loadAverage],
                ["Cores", System.clusters.map(c => c.cores.length + "× " + c.name).join("\n")],
                ["Speed", System.cpuFreqKnown ? "see cores" : "–"],
            ]
            Section { text: "Cores" }
            Repeater {
                model: System.clusters
                delegate: Column {
                    required property var modelData
                    width: parent.width
                    spacing: 6
                    Text {
                        text: modelData.name + " · " + F.percent(modelData.usage)
                              + (modelData.cores[0].freq > 0 ? " · " + Math.round(modelData.cores[0].freq) + " MHz" : "")
                        color: Theme.m3onSurfaceVariant
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }
                    Grid {
                        width: parent.width
                        columns: 2
                        columnSpacing: Theme.gap
                        rowSpacing: Theme.gap
                        Repeater {
                            model: modelData.cores
                            delegate: Item {
                                required property var modelData
                                width: (parent.width - Theme.gap) / 2
                                height: 72
                                FramedGraph {
                                    anchors.fill: parent
                                    labels: false
                                    values: System.coreHistory[modelData.cpu] || []
                                    length: System.historyLength
                                    color: Theme.m3primary
                                }
                                Text {
                                    x: 8; y: 6
                                    text: "cpu" + modelData.cpu + "  " + F.percent(modelData.usage)
                                          + (modelData.freq > 0 ? " · " + Math.round(modelData.freq) + " MHz" : "")
                                    color: Theme.m3onSurface
                                    font.family: Theme.fontFamily
                                    font.pixelSize: Theme.fontSmall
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
            value: System.gpuBusy >= 0 ? F.percent(System.gpuBusy) : F.bytes(System.gpuMemory)
            caption: System.gpuBusy >= 0 ? "Utilisation" : "Graphics memory in use"
            values: System.gpuBusy >= 0 ? System.gpuHistory : System.gpuMemHistory
            maxValue: System.gpuBusy >= 0 ? 1 : 0
            topLabel: System.gpuBusy >= 0 ? "100%" : ""
            accent: Theme.m3tertiary
            stats: [
                ["Utilisation", System.gpuBusy >= 0 ? F.percent(System.gpuBusy) : "not measured"],
                ["Graphics memory", F.bytes(System.gpuMemory)],
                ["Apps using the GPU", String(System.gpuClients)],
                ["Clock speed", "–"],
            ]
            Section { visible: System.gpuBusy >= 0; text: "Graphics memory" }
            FramedGraph {
                visible: System.gpuBusy >= 0
                width: parent.width
                height: 120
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
            value: F.bytes(System.memUsed)
            caption: "In use, of " + F.bytes(System.memTotal)
            values: System.memHistory
            accent: Theme.m3secondary
            topLabel: F.bytes(System.memTotal)
            stats: [
                ["In use", F.bytes(System.memUsed)],
                ["Available", F.bytes(System.memAvailable)],
                ["Cached", F.bytes(System.memCached)],
                ["Free", F.bytes(System.memFree)],
                ["Swap", System.swapTotal > 0 ? F.bytes(System.swapUsed) + " of " + F.bytes(System.swapTotal) : "none"],
                ["Graphics memory", F.bytes(System.gpuMemory)],
            ]
            Section { text: "Composition" }
            Meter {
                width: parent.width
                height: 18
                radius: 6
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
            value: "↓ " + F.rate(System.netRx)
            caption: "↑ " + F.rate(System.netTx) + " · " + (System.netInterface || "no interface")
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
                height: 120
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
                height: 14
                value: System.rootTotal > 0 ? System.rootUsed / System.rootTotal : 0
                barColor: Theme.m3secondary
            }
        }
    }

    Component {
        id: temperatureView
        Detail {
            value: System.thermals.length ? perf.hottest.toFixed(1) + " °C" : "–"
            caption: System.thermals.length ? "Hottest sensor" : ""
            showGraph: System.thermals.length > 0
            values: System.thermalHistory
            maxValue: 100
            topLabel: "100 °C"
            accent: Theme.m3tertiary
            Repeater {
                model: System.thermals
                delegate: Column {
                    required property var modelData
                    width: parent.width
                    spacing: 4
                    Item {
                        width: parent.width
                        height: zone.height
                        Text {
                            id: zone
                            text: perf.zoneName(modelData.name)
                            color: Theme.m3onSurface
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                        }
                        Text {
                            anchors.right: parent.right
                            text: modelData.temp.toFixed(1) + " °C"
                            color: modelData.temp >= 70 ? Theme.m3error : Theme.m3onSurface
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontBody
                            font.weight: Font.DemiBold
                        }
                    }
                    Meter {
                        width: parent.width
                        value: modelData.temp / 100
                        barColor: modelData.temp >= 70 ? Theme.m3error : Theme.m3tertiary
                    }
                }
            }
        }
    }

    Component {
        id: batteryView
        Detail {
            readonly property bool known: perf.battery !== null && perf.battery.capacity >= 0
            value: known ? Math.round(perf.battery.capacity) + "%" : "–"
            caption: known ? perf.battery.status : ""
            showGraph: known
            values: System.batteryHistory
            maxValue: 100
            accent: Theme.m3secondary
            function num(v, digits, unit) { return v === undefined ? "–" : v.toFixed(digits) + unit }
            stats: known ? [
                ["Status", perf.battery.status],
                ["Power", perf.battery.hasPower ? perf.battery.power.toFixed(2) + " W" : "–"],
                ["Voltage", num(perf.battery.voltage, 2, " V")],
                ["Current", perf.battery.current === undefined ? "–" : Math.round(perf.battery.current * 1000) + " mA"],
                ["Temperature", num(perf.battery.temp, 1, " °C")],
                ["Health", perf.battery.health || "–"],
                ["Capacity", perf.battery.full === undefined ? "–"
                    : Math.round(perf.battery.full) + (perf.battery.design ? " / " + Math.round(perf.battery.design) : "") + " mAh"],
                ["Cycles", perf.battery.cycles === undefined ? "–" : String(perf.battery.cycles)],
            ] : []
        }
    }
}
