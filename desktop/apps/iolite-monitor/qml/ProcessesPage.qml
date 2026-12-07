import QtQuick
import Iolite.Theme
import "Format.js" as F

// Running processes, Windows style: search, filters, sortable columns with
// load-tinted cells. Tapping a row pins that process in a card above the
// list, so it stays put while the list keeps re-sorting.
Item {
    id: page
    signal message(string text, bool error)

    property int pinnedPid: -1
    property var pinned: ({})          // Processes.get(pinnedPid), refreshed with the list
    property bool armed: false         // "Force stop" tapped once, waiting for the second tap

    function pin(pid) {
        pinnedPid = pid
        armed = false
        pinned = pid >= 0 ? Processes.get(pid) : ({})
    }
    Connections {
        target: Processes
        function onRefreshed() {
            if (page.pinnedPid < 0) return
            const p = Processes.get(page.pinnedPid)
            page.pinned = p.pid === undefined ? Object.assign({}, page.pinned, { gone: true }) : p
        }
    }
    Timer { id: disarm; interval: 3000; onTriggered: page.armed = false }

    // ---- search + filters ----
    Column {
        id: top
        x: Theme.pad
        y: Theme.gap
        width: parent.width - Theme.pad * 2
        spacing: Theme.gap

        Rectangle {
            width: parent.width
            height: Theme.touch
            radius: height / 2
            color: Theme.m3surfaceContainerHigh
            border.width: search.activeFocus ? 2 : 0
            border.color: Theme.m3primary
            // magnifier
            Item {
                x: 16; anchors.verticalCenter: parent.verticalCenter
                width: 16; height: 16
                Rectangle { width: 11; height: 11; radius: 6; color: "transparent"; border.width: 2; border.color: Theme.m3onSurfaceVariant }
                Rectangle { x: 9; y: 11; width: 7; height: 2; radius: 1; rotation: 45; color: Theme.m3onSurfaceVariant }
            }
            TextInput {
                id: search
                anchors.left: parent.left
                anchors.leftMargin: 44
                anchors.right: clear.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.m3onSurface
                selectionColor: Theme.m3primaryContainer
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                clip: true
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                onTextChanged: ProcessList.search = text
                Text {
                    visible: !search.text
                    text: "Search by name, command or PID"
                    color: Theme.m3onSurfaceVariant
                    font: search.font
                }
            }
            Text {
                id: clear
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                visible: search.text !== ""
                text: "✕"
                color: Theme.m3onSurfaceVariant
                font.pixelSize: Theme.fontBody
                MouseArea { anchors.fill: parent; anchors.margins: -12; onClicked: search.text = "" }
            }
        }

        Flickable {
            width: parent.width
            height: 36
            contentWidth: chips.width
            boundsBehavior: Flickable.StopAtBounds
            clip: true
            Row {
                id: chips
                spacing: Theme.gap
                Repeater {
                    model: [["mine", "My apps"], ["others", "Other users"], ["kernel", "Kernel"], ["all", "Everything"]]
                    delegate: Chip {
                        required property var modelData
                        text: modelData[1]
                        selected: ProcessList.scope === modelData[0]
                        onClicked: ProcessList.scope = modelData[0]
                    }
                }
                Rectangle { width: 1; height: 24; anchors.verticalCenter: parent.verticalCenter; color: Theme.m3outlineVariant }
                Chip { text: "Active"; selected: ProcessList.activeOnly; onClicked: ProcessList.activeOnly = !selected }
                Chip { text: "Using GPU"; selected: ProcessList.gpuOnly; onClicked: ProcessList.gpuOnly = !selected }
            }
        }
    }

    // ---- the pinned process ----
    Rectangle {
        id: card
        x: Theme.pad
        anchors.top: top.bottom
        anchors.topMargin: Theme.gap
        width: parent.width - Theme.pad * 2
        height: page.pinnedPid >= 0 ? cardCol.height + Theme.pad * 2 : 0
        radius: Theme.radiusLarge
        color: Theme.m3surfaceContainerHigh
        border.width: 1
        border.color: Theme.alpha(Theme.m3primary, 0.5)
        clip: true
        opacity: page.pinnedPid >= 0 ? 1 : 0
        Behavior on height { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: Theme.durationShort } }

        Column {
            id: cardCol
            x: Theme.pad
            y: Theme.pad
            width: parent.width - Theme.pad * 2
            spacing: Theme.gap
            Item {
                width: parent.width
                height: titleCol.height
                Column {
                    id: titleCol
                    width: parent.width - 48
                    spacing: 2
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: page.pinned.name || ""
                        color: Theme.m3onSurface
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontTitle + 2
                        font.weight: Font.Bold
                    }
                    Text {
                        text: page.pinned.gone ? "exited" : (page.pinned.user || "") + " · PID " + (page.pinned.pid || "")
                              + " · " + (page.pinned.state || "")
                        color: page.pinned.gone ? Theme.m3error : Theme.m3onSurfaceVariant
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }
                }
                Rectangle {
                    anchors.right: parent.right
                    width: 36; height: 36; radius: 18
                    color: closeArea.pressed ? Theme.m3surfaceContainerHighest : "transparent"
                    Text { anchors.centerIn: parent; text: "✕"; color: Theme.m3onSurfaceVariant; font.pixelSize: Theme.fontTitle }
                    MouseArea { id: closeArea; anchors.fill: parent; anchors.margins: -6; onClicked: page.pin(-1) }
                }
            }
            StatGrid {
                width: parent.width
                model: [
                    ["CPU", page.pinned.cpu !== undefined ? (page.pinned.cpu * 100).toFixed(1) + "%" : "–"],
                    ["Memory", F.bytes(page.pinned.mem)],
                    ["GPU", page.pinned.gpu !== undefined ? (page.pinned.gpu * 100).toFixed(1) + "%" : "–"],
                    ["Threads", String(page.pinned.threads || "–")],
                    ["Running for", page.pinned.start !== undefined ? F.duration(System.uptime - page.pinned.start) : "–"],
                ].concat(page.pinned.gpuMem > 0 ? [["Graphics memory", F.bytes(page.pinned.gpuMem)]] : [])
            }
            Text {
                width: parent.width
                wrapMode: Text.WrapAnywhere
                maximumLineCount: 3
                elide: Text.ElideRight
                text: page.pinned.command || ""
                color: Theme.m3onSurfaceVariant
                font.family: Theme.monoFamily
                font.pixelSize: Theme.fontSmall
            }
            Row {
                visible: !page.pinned.kernel && !page.pinned.gone
                spacing: Theme.gap
                Button {
                    text: "End"
                    onClicked: {
                        const err = Processes.stop(page.pinnedPid, false)
                        page.message(err === "" ? "Asked " + page.pinned.name + " to quit" : err, err !== "")
                        Processes.refresh()
                    }
                }
                Button {
                    text: page.armed ? "Tap again to force stop" : "Force stop"
                    fill: page.armed ? Theme.m3error : Theme.m3errorContainer
                    ink: page.armed ? Theme.m3onError : Theme.m3error
                    onClicked: {
                        if (!page.armed) {
                            page.armed = true
                            disarm.restart()
                            return
                        }
                        page.armed = false
                        const err = Processes.stop(page.pinnedPid, true)
                        page.message(err === "" ? "Stopped " + page.pinned.name : err, err !== "")
                        Processes.refresh()
                    }
                }
            }
            Text {
                visible: !!page.pinned.kernel
                text: "Kernel thread: part of the system, can't be stopped."
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
            }
        }
    }

    // ---- column headers: tap to sort, tap again to reverse ----
    Item {
        id: columns
        x: Theme.pad
        anchors.top: card.bottom
        anchors.topMargin: page.pinnedPid >= 0 ? Theme.gap * 1.5 : 0
        width: parent.width - Theme.pad * 2
        height: 36

        component Header: Item {
            id: h
            property string key
            property string label
            property int align: Text.AlignRight
            readonly property bool current: ProcessList.sortKey === key
            height: parent.height
            Text {
                anchors.fill: parent
                anchors.leftMargin: h.align === Text.AlignLeft ? Theme.pad : 0
                anchors.rightMargin: h.align === Text.AlignRight ? 10 : 0
                horizontalAlignment: h.align
                verticalAlignment: Text.AlignVCenter
                text: h.label + (h.current ? (ProcessList.descending ? " ▾" : " ▴") : "")
                color: h.current ? Theme.m3primary : Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                font.weight: h.current ? Font.DemiBold : Font.Normal
            }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (h.current) ProcessList.descending = !ProcessList.descending
                    else ProcessList.sortKey = h.key
                }
            }
        }
        Header { key: "name"; label: "Name (" + ProcessList.count + ")"; align: Text.AlignLeft; x: 0; width: parent.width - 222 }
        Header { key: "cpu"; label: "CPU"; x: parent.width - 222; width: 66 }
        Header { key: "gpu"; label: "GPU"; x: parent.width - 154; width: 66 }
        Header { key: "mem"; label: "Memory"; x: parent.width - 86; width: 86 }
    }

    // ---- the list ----
    ListView {
        id: list
        anchors.top: columns.bottom
        anchors.bottom: parent.bottom
        width: parent.width
        clip: true
        model: ProcessList
        spacing: 2
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 600
        displaced: Transition { NumberAnimation { properties: "y"; duration: Theme.duration; easing.type: Easing.OutCubic } }

        delegate: Rectangle {
            id: row
            required property int pid
            required property string name
            required property string user
            required property bool kernel
            required property real cpu
            required property real mem
            required property real gpu
            readonly property bool pinned: page.pinnedPid === pid

            x: Theme.pad
            width: ListView.view.width - Theme.pad * 2
            height: 54
            radius: Theme.radiusSmall + 4
            color: pinned ? Theme.m3primaryContainer : (tap.pressed ? Theme.m3surfaceContainerHigh : Theme.m3surfaceContainer)

            MouseArea {
                id: tap
                anchors.fill: parent
                onClicked: page.pin(row.pinned ? -1 : row.pid)
            }
            Column {
                x: Theme.pad
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 222 - Theme.pad
                spacing: 1
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: row.name
                    color: row.pinned ? Theme.m3onPrimaryContainer : (row.kernel ? Theme.m3onSurfaceVariant : Theme.m3onSurface)
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: row.user + " · " + row.pid
                    color: Theme.m3onSurfaceVariant
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                }
            }
            // load-tinted cells, like Windows: the busier, the warmer
            component Cell: Rectangle {
                property alias text: label.text
                height: parent.height - 8
                anchors.verticalCenter: parent.verticalCenter
                radius: Theme.radiusSmall
                Text {
                    id: label
                    anchors.right: parent.right
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    color: Theme.m3onSurface
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                }
            }
            function pct(x) { return x >= 0.0005 ? (x * 100).toFixed(x < 0.1 ? 1 : 0) + "%" : "0%" }
            Cell {
                x: parent.width - 222
                width: 64
                color: Theme.alpha(Theme.m3tertiary, Math.min(0.55, row.cpu * 4))
                text: row.pct(row.cpu)
            }
            Cell {
                x: parent.width - 154
                width: 64
                color: Theme.alpha(Theme.m3primary, Math.min(0.55, row.gpu * 3))
                text: row.pct(row.gpu)
            }
            Cell {
                x: parent.width - 86
                width: 84
                color: Theme.alpha(Theme.m3secondary, System.memTotal > 0 ? Math.min(0.55, row.mem / System.memTotal * 12) : 0)
                text: row.mem > 0 ? F.bytes(row.mem) : "–"
            }
        }

        footer: Item { width: 1; height: Theme.pad }

        Text {
            anchors.centerIn: parent
            visible: list.count === 0
            text: "Nothing matches"
            color: Theme.m3onSurfaceVariant
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
        }
    }
}
