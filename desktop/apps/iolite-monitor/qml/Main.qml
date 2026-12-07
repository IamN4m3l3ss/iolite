import QtQuick
import QtQuick.Window
import Iolite.Theme

Window {
    id: win
    visible: true
    width: 480
    height: 950
    color: Theme.m3background
    title: "System Monitor"

    // 0 overview, 1 processes ("iolite-monitor --processes" opens the list)
    property int page: Qt.application.arguments.indexOf("--processes") >= 0 ? 1 : 0

    Binding { target: Processes; property: "active"; value: win.page === 1 }

    // start options (also for testing): --processes, --detail=cpu|gpu|..., --pin=PID
    function arg(name) {
        for (const a of Qt.application.arguments)
            if (a.startsWith("--" + name + "=")) return a.slice(name.length + 3)
        return ""
    }
    // --autoscroll=SECONDS: scroll the process list up and down and print
    // frames per second and the longest gap between frames, each second
    property int frames: 0
    property real lastFrame: 0
    property real worstGap: 0
    Connections {
        target: win
        enabled: win.arg("autoscroll") !== ""
        function onFrameSwapped() {
            const t = Date.now()
            if (win.lastFrame) win.worstGap = Math.max(win.worstGap, t - win.lastFrame)
            win.lastFrame = t
            win.frames++
        }
    }
    Timer {
        running: win.arg("autoscroll") !== ""
        interval: 1000; repeat: true
        onTriggered: { console.info("frames", win.frames, "worst-gap-ms", win.worstGap); win.frames = 0; win.worstGap = 0 }
    }
    SequentialAnimation {
        running: win.arg("autoscroll") !== ""
        loops: Animation.Infinite
        NumberAnimation { target: procs.listView; property: "contentY"; from: 0; to: Math.max(0, procs.listView.contentHeight - procs.listView.height); duration: 3000; easing.type: Easing.InOutSine }
        NumberAnimation { target: procs.listView; property: "contentY"; to: 0; duration: 3000; easing.type: Easing.InOutSine }
    }

    Component.onCompleted: {
        if (arg("autoscroll")) page = 1
        if (arg("detail")) perf.detail = arg("detail")
        if (arg("pin")) { page = 1; Processes.refresh(); procs.pin(parseInt(arg("pin"))) }
    }

    readonly property bool inDetail: win.page === 0 && perf.detail !== ""

    // ---- header (left side only: the panel's top-right corner is dead) ----
    Item {
        id: header
        x: Theme.pad
        y: Theme.pad
        width: parent.width - Theme.pad * 2 - Theme.deadCornerWidth
        height: titles.height

        Rectangle {
            id: back
            visible: win.inDetail
            anchors.verticalCenter: titles.verticalCenter
            width: 44; height: 44; radius: 22
            color: backArea.pressed ? Theme.m3surfaceContainerHigh : Theme.m3surfaceContainer
            // arrow
            Rectangle { x: 14; y: 21; width: 17; height: 2.5; radius: 1.25; color: Theme.m3onSurface }
            Rectangle { x: 13; y: 16.5; width: 10; height: 2.5; radius: 1.25; rotation: -45; transformOrigin: Item.Left; color: Theme.m3onSurface }
            Rectangle { x: 13; y: 23; width: 10; height: 2.5; radius: 1.25; rotation: 45; transformOrigin: Item.Left; color: Theme.m3onSurface }
            MouseArea { id: backArea; anchors.fill: parent; anchors.margins: -6; onClicked: perf.detail = "" }
        }
        Column {
            id: titles
            x: win.inDetail ? back.width + Theme.gap * 1.5 : 4
            width: parent.width - x
            spacing: 2
            Behavior on x { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
            Text {
                text: win.page === 1 ? "Processes" : (win.inDetail ? perf.detailTitle : "Performance")
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontDisplay - 6
                font.weight: Font.Bold
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: win.page === 1 ? System.processCount + " processes"
                      : win.inDetail ? perf.detailSubtitle
                      : "up " + Math.floor(System.uptime / 3600) + " h " + Math.floor(System.uptime % 3600 / 60) + " min"
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
            }
        }
    }

    // ---- pages ----
    Item {
        id: pages
        anchors.top: header.bottom
        anchors.topMargin: Theme.gap
        anchors.bottom: nav.top
        width: parent.width

        Binding { target: System; property: "live"; value: perf.visible }
        PerformancePage {
            id: perf
            anchors.fill: parent
            opacity: win.page === 0 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.duration } }
        }
        ProcessesPage {
            id: procs
            anchors.fill: parent
            opacity: win.page === 1 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.duration } }
            onMessage: (text, error) => toast.show(text, error)
        }
    }

    // ---- toast ----
    Rectangle {
        id: toast
        property bool error
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: nav.top
        anchors.bottomMargin: Theme.gap
        width: Math.min(parent.width - Theme.pad * 2, toastText.implicitWidth + Theme.pad * 2)
        height: toastText.height + Theme.pad
        radius: Theme.radius
        color: error ? Theme.m3errorContainer : Theme.m3surfaceContainerHighest
        opacity: 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration } }
        Text {
            id: toastText
            anchors.centerIn: parent
            width: Math.min(implicitWidth, win.width - Theme.pad * 4)
            wrapMode: Text.WordWrap
            color: toast.error ? Theme.m3error : Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontBody
        }
        Timer { id: toastTimer; interval: 2600; onTriggered: toast.opacity = 0 }
        function show(text, isError) {
            toastText.text = text
            error = isError
            opacity = 1
            toastTimer.restart()
        }
    }

    // ---- bottom navigation (thumb reach) ----
    Rectangle {
        id: nav
        anchors.bottom: parent.bottom
        width: parent.width
        height: 72
        color: Theme.m3surfaceContainerLow

        component NavItem: Item {
            id: item
            property int index
            property string label
            property bool selected: win.page === index
            default property alias icon: iconBox.data
            width: nav.width / 2
            height: nav.height
            Rectangle {
                id: pill
                anchors.horizontalCenter: parent.horizontalCenter
                y: 10
                width: item.selected ? 64 : 40
                height: 30
                radius: height / 2
                color: item.selected ? Theme.m3primaryContainer : "transparent"
                Behavior on width { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
                Behavior on color { ColorAnimation { duration: Theme.duration } }
                Item {
                    id: iconBox
                    anchors.centerIn: parent
                    width: 20
                    height: 16
                }
            }
            Text {
                anchors.horizontalCenter: parent.horizontalCenter
                anchors.top: pill.bottom
                anchors.topMargin: 4
                text: item.label
                color: item.selected ? Theme.m3onSurface : Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontSmall
                font.weight: item.selected ? Font.DemiBold : Font.Normal
            }
            MouseArea {
                anchors.fill: parent
                onClicked: {
                    if (win.page === item.index && item.index === 0) perf.detail = ""   // again: back to the list
                    win.page = item.index
                }
            }
        }

        Row {
            NavItem {
                index: 0
                label: "Performance"
                // bar chart
                Repeater {
                    model: [0.45, 1.0, 0.7]
                    delegate: Rectangle {
                        required property real modelData
                        required property int index
                        x: index * 7
                        y: 16 - height
                        width: 5
                        height: 16 * modelData
                        radius: 1.5
                        color: win.page === 0 ? Theme.m3onPrimaryContainer : Theme.m3onSurfaceVariant
                    }
                }
            }
            NavItem {
                index: 1
                label: "Processes"
                // list
                Repeater {
                    model: 3
                    delegate: Item {
                        required property int index
                        y: index * 6
                        width: 20
                        height: 4
                        Rectangle { width: 4; height: 4; radius: 2; color: win.page === 1 ? Theme.m3onPrimaryContainer : Theme.m3onSurfaceVariant }
                        Rectangle { x: 7; width: 13; height: 4; radius: 2; color: win.page === 1 ? Theme.m3onPrimaryContainer : Theme.m3onSurfaceVariant }
                    }
                }
            }
        }
    }
}
