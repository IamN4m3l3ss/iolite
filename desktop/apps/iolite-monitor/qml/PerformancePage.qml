import QtQuick
import Iolite.Theme
import "Format.js" as F

// Windows-style performance: a list of resources with live mini graphs; tap
// one for its full view. Temperature and battery are always listed and fill
// in when their kernel drivers exist.
Item {
    id: perf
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
        case "battery": return System.batteries.length ? System.batteries[0].name : "no battery driver"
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
                value: F.percent(System.cpuUsage)
                detail: System.cpuCount + " cores · " + System.processCount + " processes"
                values: System.cpuHistory
                accent: Theme.m3primary
                onClicked: perf.detail = "cpu"
            }
            Tile {
                name: "GPU"
                value: System.gpuBusy >= 0 ? F.percent(System.gpuBusy) : F.bytes(System.gpuMemory)
                detail: System.gpuBusy >= 0 ? System.gpuName : "graphics memory · " + System.gpuName
                values: System.gpuBusy >= 0 ? System.gpuHistory : System.gpuMemHistory
                maxValue: System.gpuBusy >= 0 ? 1 : 0
                accent: Theme.m3tertiary
                onClicked: perf.detail = "gpu"
            }
            Tile {
                name: "Memory"
                value: F.bytes(System.memUsed) + " / " + F.bytes(System.memTotal)
                detail: F.percent(perf.memShare) + " in use · " + F.bytes(System.memCached) + " cached"
                values: System.memHistory
                accent: Theme.m3secondary
                onClicked: perf.detail = "memory"
            }
            Tile {
                name: "Network"
                value: "↓ " + F.rate(System.netRx)
                detail: (System.netInterface || "no interface") + " · ↑ " + F.rate(System.netTx)
                values: System.netRxHistory
                values2: System.netTxHistory
                maxValue: 0
                accent: Theme.m3primary
                onClicked: perf.detail = "network"
            }
            Tile {
                name: "Disk"
                value: F.percent(System.diskBusy)
                detail: "UFS · R " + F.rate(System.diskRead) + " · W " + F.rate(System.diskWrite)
                values: System.diskHistory
                accent: Theme.m3secondary
                onClicked: perf.detail = "disk"
            }
            Tile {
                name: "Temperature"
                available: System.thermals.length > 0
                value: available ? perf.hottest.toFixed(0) + " °C" : "No sensors yet"
                detail: available ? "hottest of " + System.thermals.length + " sensors" : "needs the Exynos thermal (TMU) driver"
                values: System.thermalHistory
                maxValue: 100
                accent: Theme.m3tertiary
                onClicked: perf.detail = "temperature"
            }
            Tile {
                name: "Battery"
                available: perf.battery !== null && perf.battery.capacity >= 0
                value: available ? Math.round(perf.battery.capacity) + "%" : "No battery data yet"
                detail: available ? perf.battery.status : "needs the fuel-gauge driver"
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

    component Note: Text {
        width: parent ? parent.width : 0
        wrapMode: Text.WordWrap
        color: Theme.m3onSurfaceVariant
        font.family: Theme.fontFamily
        font.pixelSize: Theme.fontBody
        lineHeight: 1.15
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
                ["Speed", System.cpuFreqKnown ? "see cores" : "no cpufreq driver yet"],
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
                ["Clock speed", "no devfreq driver yet"],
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
            Note {
                visible: System.gpuBusy < 0
                text: "Everything on screen is drawn by this GPU through the panfrost driver. "
                      + "How busy it is can only be measured when panfrost times every GPU job, "
                      + "which it does with its \"profiling\" switch on. That is off for now."
            }
            Note {
                text: "Usage is the time the GPU spends on jobs (panfrost times each one). "
                      + "Graphics memory counts the apps of your session."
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
            Note {
                text: "Solid: in use by apps. Light: cache, which the system hands back as soon as an app needs it. Rest: free."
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
                ["Wi-Fi", "no driver yet"],
            ]
            Note { text: "Purple: received. Teal: sent. Scaled to the busiest second shown." }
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
            Note { text: "Purple: read. Amber: write." }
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
            value: System.thermals.length ? perf.hottest.toFixed(1) + " °C" : "No sensors yet"
            caption: System.thermals.length ? "Hottest sensor" : ""
            showGraph: System.thermals.length > 0
            values: System.thermalHistory
            maxValue: 100
            topLabel: "100 °C"
            accent: Theme.m3tertiary
            Note {
                visible: System.thermals.length === 0
                text: "The mainline kernel has no thermal driver for the Exynos 9825 yet (the TMU). "
                      + "Once it is enabled, every sensor shows up here: CPU clusters, GPU, ISP and more."
            }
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
                            text: modelData.name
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
            value: known ? Math.round(perf.battery.capacity) + "%" : "No battery data yet"
            caption: known ? perf.battery.status : ""
            showGraph: known
            values: System.batteryHistory
            maxValue: 100
            accent: Theme.m3secondary
            stats: known ? [
                ["Status", perf.battery.status],
                ["Power", perf.battery.power >= 0 ? perf.battery.power.toFixed(2) + " W" : "–"],
            ] : []
            Note {
                visible: !known
                text: "The battery is measured by a fuel gauge in the phone's power chips, which the "
                      + "mainline kernel does not drive yet. Charge level, charging state and power "
                      + "draw appear here once it does."
            }
        }
    }
}
