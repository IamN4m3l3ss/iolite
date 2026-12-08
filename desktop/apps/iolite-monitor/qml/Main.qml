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
    property alias page: pager.currentIndex

    // the process list samples while it is (partly) on screen
    Binding { target: Processes; property: "active"; value: pager.position > 0.02 }

    // start options (also for testing): --processes, --detail=cpu|gpu|..., --pin=PID,
    // --autoscroll=1, --autoswipe=1, --gpulog=1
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
    // --autoswipe=1: switch tabs every 1.2 s and print the GPU load each
    // second (measuring what a tab swipe costs); --gpulog=1 prints it alone
    Timer {
        running: win.arg("autoswipe") !== ""
        interval: 1200; repeat: true
        onTriggered: pager.show(1 - pager.currentIndex)
    }
    Timer {
        running: win.arg("autoswipe") !== "" || win.arg("gpulog") !== ""
        interval: 1000; repeat: true
        onTriggered: console.info("gpu", Math.round(System.gpuBusy * 100), "cpu", Math.round(System.cpuUsage * 100))
    }
    SequentialAnimation {
        running: win.arg("autoscroll") !== ""
        loops: Animation.Infinite
        NumberAnimation { target: procs.listView; property: "contentY"; from: 0; to: Math.max(0, procs.listView.contentHeight - procs.listView.height); duration: 3000; easing.type: Easing.InOutSine }
        NumberAnimation { target: procs.listView; property: "contentY"; to: 0; duration: 3000; easing.type: Easing.InOutSine }
    }

    Component.onCompleted: {
        if (Qt.application.arguments.indexOf("--processes") >= 0) {
            pager.positionViewAtIndex(1, ListView.Beginning)
            page = 1
        }
        if (arg("autoscroll")) page = 1
        if (arg("detail")) perf.detail = arg("detail")
        if (arg("pin")) { page = 1; Processes.refresh(); procs.pin(parseInt(arg("pin"))) }
    }

    readonly property bool inDetail: win.page === 0 && perf.detail !== ""

    // Back key / edge gesture (KEY_BACK): detail -> overview -> Performance -> close
    Shortcut {
        sequences: ["Back", "Esc"]
        context: Qt.ApplicationShortcut
        onActivated: {
            if (win.inDetail) perf.detail = ""
            else if (win.page !== 0) win.page = 0
            else Qt.quit()
        }
    }

    // ---- header (left side only: the panel's top-right corner is dead) ----
    Item {
        id: header
        x: Theme.pad
        y: Theme.pad
        width: parent.width - Theme.pad * 2 - Theme.deadCornerWidth
        height: titles.height

        Rectangle {
            id: back
            anchors.verticalCenter: titles.verticalCenter
            width: 48; height: 48
            radius: backArea.pressed ? 16 : 24
            color: backArea.pressed ? Theme.m3surfaceContainerHighest : Theme.m3surfaceContainerHigh
            opacity: win.inDetail ? 1 : 0
            scale: win.inDetail ? 1 : 0.6
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.durationShort } }
            Behavior on scale { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutBack; easing.overshoot: 2 } }
            Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack; easing.overshoot: 2 } }
            MaterialIcon { anchors.centerIn: parent; text: "arrow_back"; size: 24; color: Theme.m3onSurface }
            MouseArea { id: backArea; anchors.fill: parent; anchors.margins: -6; onClicked: perf.detail = "" }
        }
        Column {
            id: titles
            x: win.inDetail ? back.width + 14 : 4
            width: parent.width - x
            spacing: 0
            Behavior on x { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: win.inDetail ? perf.detailTitle : "System"
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontDisplay - 4
                font.weight: Font.Bold
                font.letterSpacing: -0.5
            }
            Text {
                width: parent.width
                elide: Text.ElideRight
                text: win.inDetail ? perf.detailSubtitle
                      : "up " + Math.floor(System.uptime / 3600) + " h " + Math.floor(System.uptime % 3600 / 60) + " min  ·  "
                        + System.processCount + " processes"
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
                font.features: { "tnum": 1 }
            }
        }
    }

    // ---- tabs under the header; the pages follow the finger ----
    NavPill {
        id: tabs
        x: Theme.pad
        anchors.top: header.bottom
        anchors.topMargin: Theme.s4
        width: parent.width - Theme.pad * 2
        height: 48
        tabs: [["monitoring", "Performance"], ["view_list", "Processes"]]
        position: pager.position
        onPicked: i => {
            if (i === 0) perf.detail = ""
            pager.show(i)
        }
    }

    Pager {
        id: pager
        anchors.top: tabs.bottom
        anchors.topMargin: Theme.s3
        anchors.bottom: parent.bottom
        width: parent.width
        interactive: !win.inDetail
        clip: true

        PerformancePage { id: perf }
        ProcessesPage {
            id: procs
            onMessage: (text, error) => toast.show(text, error)
        }
    }
    // graphs update only while the performance page shows
    Binding { target: System; property: "live"; value: pager.position < 0.98 }

    // ---- toast ----
    Rectangle {
        id: toast
        property bool error
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: Theme.s6
        width: Math.min(parent.width - Theme.pad * 2, toastRow.implicitWidth + 36)
        height: Math.max(48, toastText.height + 24)
        radius: 24
        color: error ? Theme.m3errorContainer : Theme.m3surfaceContainerHighest
        opacity: 0
        scale: opacity > 0 ? 1 : 0.9
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration } }
        Behavior on scale { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutBack } }
        Row {
            id: toastRow
            anchors.centerIn: parent
            spacing: 10
            MaterialIcon {
                anchors.verticalCenter: parent.verticalCenter
                text: toast.error ? "error" : "check_circle"
                size: 20
                color: toast.error ? Theme.m3error : Theme.m3secondary
            }
            Text {
                id: toastText
                anchors.verticalCenter: parent.verticalCenter
                width: Math.min(implicitWidth, win.width - Theme.pad * 2 - 66)
                wrapMode: Text.WordWrap
                color: toast.error ? Theme.m3error : Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
            }
        }
        Timer { id: toastTimer; interval: 2600; onTriggered: toast.opacity = 0 }
        function show(text, isError) {
            toastText.text = text
            error = isError
            opacity = 1
            toastTimer.restart()
        }
    }
}
