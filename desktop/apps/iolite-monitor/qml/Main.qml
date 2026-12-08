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
                text: win.page === 1 ? "Processes" : (win.inDetail ? perf.detailTitle : "Performance")
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontDisplay - 4
                font.weight: Font.Bold
                font.letterSpacing: -0.5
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
                font.features: { "tnum": 1 }
            }
        }
    }

    // ---- pages: they run under the floating nav bar ----
    Item {
        id: pages
        anchors.top: header.bottom
        anchors.topMargin: Theme.pad
        anchors.bottom: parent.bottom
        width: parent.width

        Binding { target: System; property: "live"; value: perf.visible }
        PerformancePage {
            id: perf
            width: parent.width
            height: parent.height
            x: win.page === 0 ? 0 : -32
            opacity: win.page === 0 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
            Behavior on x { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
        }
        ProcessesPage {
            id: procs
            width: parent.width
            height: parent.height
            x: win.page === 1 ? 0 : 32
            opacity: win.page === 1 ? 1 : 0
            visible: opacity > 0
            Behavior on opacity { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
            Behavior on x { NumberAnimation { duration: Theme.duration; easing.type: Easing.OutCubic } }
            onMessage: (text, error) => toast.show(text, error)
        }
    }

    // ---- toast ----
    Rectangle {
        id: toast
        property bool error
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: nav.top
        anchors.bottomMargin: 12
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

    // ---- floating navigation pill (thumb reach) ----
    Rectangle {
        id: nav
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 14
        width: navRow.width + 16
        height: 64
        radius: 32
        color: Theme.m3surfaceContainerHigh
        border.width: 1
        border.color: Theme.alpha(Theme.m3outline, 0.6)

        component NavItem: Rectangle {
            id: item
            property int index
            property string label
            property string icon
            property bool selected
            signal picked
            height: 48
            width: selected ? itemRow.implicitWidth + 36 : 64
            radius: tap.pressed ? 16 : 24
            color: selected ? Theme.m3primary : tap.pressed ? Theme.m3surfaceContainerHighest : "transparent"
            clip: true
            Behavior on width { NumberAnimation { duration: 280; easing.type: Easing.OutBack; easing.overshoot: 1.2 } }
            Behavior on color { ColorAnimation { duration: 180 } }
            Behavior on radius { NumberAnimation { duration: 200; easing.type: Easing.OutBack; easing.overshoot: 2 } }
            Row {
                id: itemRow
                anchors.centerIn: parent
                spacing: 8
                MaterialIcon {
                    anchors.verticalCenter: parent.verticalCenter
                    text: item.icon
                    size: 24
                    color: item.selected ? Theme.m3onPrimary : Theme.m3onSurfaceVariant
                }
                Text {
                    visible: item.selected
                    anchors.verticalCenter: parent.verticalCenter
                    text: item.label
                    color: Theme.m3onPrimary
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    font.weight: Font.DemiBold
                }
            }
            MouseArea { id: tap; anchors.fill: parent; onClicked: item.picked() }
        }

        Row {
            id: navRow
            anchors.centerIn: parent
            spacing: 4
            NavItem {
                index: 0; label: "Performance"; icon: "monitoring"
                selected: win.page === 0
                onPicked: { if (win.page === 0) perf.detail = ""; win.page = 0 }
            }
            NavItem {
                index: 1; label: "Processes"; icon: "view_list"
                selected: win.page === 1
                onPicked: win.page = 1
            }
        }
    }
}
