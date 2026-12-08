import QtQuick
import Iolite.Theme
import "Format.js" as F

// Running processes: search, a scope switch, sortable CPU / GPU / memory
// columns with load bars. Tapping a row pins that process in a card above
// the list, so it stays put while the list keeps re-sorting.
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

    // A stable tonal colour per name, for the letter avatars
    readonly property var avatarColors: [Theme.m3primary, Theme.m3secondary, Theme.m3tertiary]
    function avatarColor(name) {
        let h = 0
        for (let i = 0; i < name.length; i++) h = (h * 31 + name.charCodeAt(i)) | 0
        return avatarColors[Math.abs(h) % avatarColors.length]
    }
    function pct(x) { return x >= 0.0005 ? (x * 100).toFixed(x < 0.1 ? 1 : 0) + "%" : "0%" }

    // column positions, right-aligned values
    readonly property real colMem: 72
    readonly property real colGpu: 58
    readonly property real colCpu: 58

    // ---- search + scope ----
    Column {
        id: top
        x: Theme.pad
        y: Theme.gap
        width: parent.width - Theme.pad * 2
        spacing: 10

        Rectangle {
            width: parent.width
            height: 52
            radius: 26
            color: Theme.m3surfaceContainerHigh
            border.width: search.activeFocus ? 2 : 0
            border.color: Theme.m3primary
            MaterialIcon {
                x: 18
                anchors.verticalCenter: parent.verticalCenter
                text: "search"
                size: 22
                color: Theme.m3onSurfaceVariant
            }
            TextInput {
                id: search
                anchors.left: parent.left
                anchors.leftMargin: 52
                anchors.right: clear.left
                anchors.rightMargin: 8
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.m3onSurface
                selectionColor: Theme.m3primaryContainer
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody + 1
                clip: true
                inputMethodHints: Qt.ImhNoPredictiveText | Qt.ImhNoAutoUppercase
                onTextChanged: ProcessList.search = text
                Text {
                    visible: !search.text
                    text: "Search"
                    color: Theme.m3onSurfaceVariant
                    font: search.font
                }
            }
            MaterialIcon {
                id: clear
                anchors.right: parent.right
                anchors.rightMargin: 16
                anchors.verticalCenter: parent.verticalCenter
                visible: search.text !== ""
                text: "close"
                size: 20
                color: Theme.m3onSurfaceVariant
                MouseArea { anchors.fill: parent; anchors.margins: -12; onClicked: search.text = "" }
            }
        }

        Segmented {
            width: parent.width
            options: [["mine", "My apps"], ["others", "Other users"], ["kernel", "Kernel"], ["all", "All"]]
            current: ProcessList.scope
            onPicked: key => ProcessList.scope = key
        }
    }

    // ---- the pinned process ----
    Card {
        id: card
        x: Theme.pad
        anchors.top: top.bottom
        anchors.topMargin: page.pinnedPid >= 0 ? 12 : 0
        width: parent.width - Theme.pad * 2
        height: page.pinnedPid >= 0 ? cardCol.height + 32 : 0
        color: Theme.m3surfaceContainer
        clip: true
        opacity: page.pinnedPid >= 0 ? 1 : 0
        Behavior on height { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
        Behavior on opacity { NumberAnimation { duration: Theme.durationShort } }
        Behavior on anchors.topMargin { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }

        Column {
            id: cardCol
            x: 16
            y: 16
            width: parent.width - 32
            spacing: 12
            Item {
                width: parent.width
                height: 52
                Avatar {
                    id: bigAvatar
                    size: 52
                    name: page.pinned.name || ""
                    kernel: page.pinned.kernel || false
                    hue: page.avatarColor(name)
                }
                Column {
                    anchors.left: bigAvatar.right
                    anchors.leftMargin: 14
                    anchors.right: closeBtn.left
                    anchors.rightMargin: 8
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: 2
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: page.pinned.name || ""
                        color: Theme.m3onSurface
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontTitle + 3
                        font.weight: Font.Bold
                    }
                    Text {
                        width: parent.width
                        elide: Text.ElideRight
                        text: page.pinned.gone ? "exited" : (page.pinned.user || "") + " · PID " + (page.pinned.pid || "")
                              + " · " + (page.pinned.state || "")
                        color: page.pinned.gone ? Theme.m3error : Theme.m3onSurfaceVariant
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                    }
                }
                Rectangle {
                    id: closeBtn
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    width: 40; height: 40; radius: 20
                    color: closeArea.pressed ? Theme.m3surfaceContainerHighest : Theme.m3surfaceContainerHigh
                    MaterialIcon { anchors.centerIn: parent; text: "close"; size: 20; color: Theme.m3onSurfaceVariant }
                    MouseArea { id: closeArea; anchors.fill: parent; anchors.margins: -6; onClicked: page.pin(-1) }
                }
            }
            StatGrid {
                width: parent.width
                model: [
                    ["CPU", page.pinned.cpu !== undefined ? (page.pinned.cpu * 100).toFixed(1) + "%" : "–"],
                    ["Memory", F.bytes(page.pinned.mem)],
                    ["GPU", page.pinned.gpu !== undefined ? (page.pinned.gpu * 100).toFixed(1) + "%" : "–"],
                    ["Running for", page.pinned.start !== undefined ? F.duration(System.uptime - page.pinned.start) : "–"],
                    ["Threads", String(page.pinned.threads || "–")],
                    ["Graphics memory", page.pinned.gpuMem > 0 ? F.bytes(page.pinned.gpuMem) : "–"],
                ]
            }
            Rectangle {
                width: parent.width
                height: cmd.height + 20
                radius: Theme.radiusInner
                color: Theme.m3surfaceContainerHigh
                visible: (page.pinned.command || "") !== ""
                Text {
                    id: cmd
                    x: 14; y: 10
                    width: parent.width - 28
                    wrapMode: Text.WrapAnywhere
                    maximumLineCount: 3
                    elide: Text.ElideRight
                    text: page.pinned.command || ""
                    color: Theme.m3onSurfaceVariant
                    font.family: Theme.monoFamily
                    font.pixelSize: Theme.fontSmall
                }
            }
            Row {
                visible: !page.pinned.kernel && !page.pinned.gone
                spacing: 8
                PillButton {
                    text: "End"
                    icon: "close"
                    fill: Theme.m3secondaryContainer
                    ink: Theme.m3onSurface
                    onClicked: {
                        const err = Processes.stop(page.pinnedPid, false)
                        page.message(err === "" ? "Asked " + page.pinned.name + " to quit" : err, err !== "")
                        Processes.refresh()
                    }
                }
                PillButton {
                    text: page.armed ? "Confirm" : "Force stop"
                    icon: page.armed ? "warning" : "dangerous"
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
        }
    }

    // ---- column headers: tap to sort, tap again to reverse ----
    Item {
        id: columns
        x: Theme.pad
        anchors.top: card.bottom
        anchors.topMargin: 10
        width: parent.width - Theme.pad * 2
        height: 34

        component Header: Item {
            id: h
            property string key
            property string label
            property bool leading: false
            readonly property bool current: ProcessList.sortKey === key
            height: parent.height
            Rectangle {
                anchors.verticalCenter: parent.verticalCenter
                anchors.right: h.leading ? undefined : parent.right
                anchors.left: h.leading ? parent.left : undefined
                width: hRow.implicitWidth + 18
                height: 28
                radius: 14
                color: h.current ? Theme.alpha(Theme.m3primary, 0.16) : "transparent"
                Behavior on color { ColorAnimation { duration: Theme.durationShort } }
                Row {
                    id: hRow
                    anchors.centerIn: parent
                    spacing: 2
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: h.label
                        color: h.current ? Theme.m3primary : Theme.m3onSurfaceVariant
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontSmall
                        font.weight: h.current ? Font.Bold : Font.Medium
                        font.features: { "tnum": 1 }
                    }
                    MaterialIcon {
                        visible: h.current
                        anchors.verticalCenter: parent.verticalCenter
                        text: ProcessList.descending ? "arrow_downward" : "arrow_upward"
                        size: 14
                        color: Theme.m3primary
                    }
                }
            }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (h.current) ProcessList.descending = !ProcessList.descending
                    else ProcessList.sortKey = h.key
                }
            }
        }
        Header { key: "name"; label: "Name · " + ProcessList.count; leading: true; x: 0; width: parent.width - page.colCpu - page.colGpu - page.colMem - 12 }
        Header { key: "cpu"; label: "CPU"; x: parent.width - page.colMem - page.colGpu - page.colCpu - 12; width: page.colCpu }
        Header { key: "gpu"; label: "GPU"; x: parent.width - page.colMem - page.colGpu - 12; width: page.colGpu }
        Header { key: "mem"; label: "Memory"; x: parent.width - page.colMem - 12; width: page.colMem + 12 }
    }

    // ---- the list: one rounded group, tight gaps between rows ----
    property alias listView: list      // for --autoscroll
    ListView {
        id: list
        anchors.top: columns.bottom
        anchors.topMargin: 4
        anchors.bottom: parent.bottom
        width: parent.width
        clip: true
        model: ProcessList
        spacing: 3
        boundsBehavior: Flickable.StopAtBounds
        cacheBuffer: 600
        displaced: Transition { NumberAnimation { properties: "y"; duration: Theme.duration; easing.type: Easing.OutCubic } }

        delegate: Rectangle {
            id: row
            required property int index
            required property int pid
            required property string name
            required property string user
            required property bool kernel
            required property real cpu
            required property real mem
            required property real gpu
            readonly property bool pinned: page.pinnedPid === pid
            readonly property real outer: 24
            readonly property real inner: 8

            x: Theme.pad
            width: ListView.view.width - Theme.pad * 2
            height: 62
            topLeftRadius: index === 0 ? outer : inner
            topRightRadius: topLeftRadius
            bottomLeftRadius: index === list.count - 1 ? outer : inner
            bottomRightRadius: bottomLeftRadius
            color: pinned ? Theme.m3primaryContainer : (tap.pressed ? Theme.m3surfaceContainerHigh : Theme.m3surfaceContainer)
            Behavior on color { ColorAnimation { duration: Theme.durationShort } }

            MouseArea {
                id: tap
                anchors.fill: parent
                onClicked: page.pin(row.pinned ? -1 : row.pid)
            }
            Avatar {
                id: avatar
                x: 12
                anchors.verticalCenter: parent.verticalCenter
                name: row.name
                kernel: row.kernel
                hue: page.avatarColor(row.name)
            }
            Column {
                anchors.left: avatar.right
                anchors.leftMargin: 12
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - 12 - avatar.width - 12 - page.colCpu - page.colGpu - page.colMem - 16
                spacing: 2
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: row.name
                    color: row.pinned ? Theme.m3onPrimaryContainer : (row.kernel ? Theme.m3onSurfaceVariant : Theme.m3onSurface)
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody + 1
                    font.weight: Font.DemiBold
                }
                Text {
                    width: parent.width
                    elide: Text.ElideRight
                    text: row.user + " · " + row.pid
                    color: Theme.m3onSurfaceVariant
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    font.features: { "tnum": 1 }
                }
            }
            Value {
                x: parent.width - page.colMem - page.colGpu - page.colCpu - 12
                width: page.colCpu
                text: page.pct(row.cpu)
                level: row.cpu * 4
                accent: Theme.m3primary
            }
            Value {
                x: parent.width - page.colMem - page.colGpu - 12
                width: page.colGpu
                text: page.pct(row.gpu)
                level: row.gpu * 3
                accent: Theme.m3tertiary
            }
            Value {
                x: parent.width - page.colMem - 12
                width: page.colMem
                text: row.mem > 0 ? F.bytes(row.mem) : "–"
                level: System.memTotal > 0 ? row.mem / System.memTotal * 12 : 0
                accent: Theme.m3secondary
            }
        }

        footer: Item { width: 1; height: 100 }      // clear of the floating nav bar

        Text {
            anchors.centerIn: parent
            visible: list.count === 0
            text: "Nothing matches"
            color: Theme.m3onSurfaceVariant
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
        }
    }

    // value over a short load bar, both right-aligned
    component Value: Item {
        id: v
        property alias text: vText.text
        property real level: 0
        property color accent
        height: 62
        Text {
            id: vText
            anchors.right: parent.right
            y: 17
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
            font.weight: Font.Medium
            font.features: { "tnum": 1 }
        }
        Rectangle {
            anchors.right: parent.right
            y: 39
            width: parent.width - 10
            height: 4
            radius: 2
            color: Theme.alpha(v.accent, 0.15)
            Rectangle {
                anchors.right: parent.right
                height: parent.height
                radius: 2
                width: v.level > 0.002 ? Math.max(4, Math.min(1, v.level) * parent.width) : 0
                color: v.accent
            }
        }
    }

    // first letter on a tonal squircle; kernel threads get a gear
    component Avatar: Rectangle {
        id: a
        property string name
        property bool kernel
        property int size: 40
        property color hue: Theme.m3primary
        readonly property color tone: kernel ? Theme.m3onSurfaceVariant : hue
        width: size
        height: size
        radius: size * 0.34
        color: Theme.alpha(tone, 0.16)
        Text {
            visible: !a.kernel
            anchors.centerIn: parent
            text: a.name.replace(/^[^A-Za-z0-9]+/, "").charAt(0).toUpperCase()
            color: a.tone
            font.family: Theme.fontFamily
            font.pixelSize: a.size * 0.45
            font.weight: Font.Bold
        }
        MaterialIcon {
            visible: a.kernel
            anchors.centerIn: parent
            text: "settings"
            size: a.size * 0.5
            color: a.tone
        }
    }
}
