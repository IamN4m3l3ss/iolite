import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Iolite.Theme
import Iolite.Shell

// Power menu, part of the shell process. iolite-wm sends "power" on the
// shell socket when the power key is held. A drawer slides out of the right
// edge with big icon buttons; Restart widens it into the restart targets.
// Tap outside: back, then close.
Scope {
    id: pm
    property string level: "main"      // main | restart
    property string busy: ""           // action started: iolite-reboot <busy>
    property bool mapped: false        // the window exists
    property bool shown: false         // drives the slide and the scrim
    signal opened

    function open() {
        level = Quickshell.env("IOLITE_POWER_LEVEL") || "main"     // testing
        busy = ""
        unmapLater.stop()
        mapped = true
        waitForSize.restart()
    }
    function close() {
        shown = false
        unmapLater.restart()
    }
    function back() {
        if (level !== "main") level = "main"
        else close()
    }
    function act(what) {
        busy = what
        run.command = ["iolite-reboot", what]
        run.running = true
    }

    // slide in only once the layer surface has its real size: animating
    // from a 0-wide window put the first open off-centre
    Timer {
        id: waitForSize
        interval: 8
        repeat: true
        onTriggered: {
            if (win.width <= 0 || win.height <= 0)
                return
            stop()
            pm.shown = true
            pm.opened()
        }
    }
    Timer { id: unmapLater; interval: 200 * System.slow; onTriggered: pm.mapped = false }

    Process {
        id: run
        onExited: (code, status) => { if (code !== 0) pm.busy = "" }
    }

    PanelWindow {
        id: win
        visible: pm.mapped
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        color: "transparent"
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "iolite-power"
        WlrLayershell.keyboardFocus: pm.mapped ? WlrKeyboardFocus.Exclusive : WlrKeyboardFocus.None

        // ---- scrim, with a glow from the edge the drawer comes out of ----
        Rectangle {
            anchors.fill: parent
            color: "black"
            opacity: !pm.shown ? 0 : pm.busy !== "" ? 0.85 : 0.6
            Behavior on opacity { NumberAnimation { duration: (pm.shown ? 200 : 150) * System.slow; easing.type: Easing.OutCubic } }
        }
        Rectangle {
            anchors.fill: parent
            opacity: pm.shown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: (pm.shown ? 260 : 150) * System.slow} }
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.35; color: "transparent" }
                GradientStop { position: 1.0; color: Theme.alpha(pm.busy === "off" ? Theme.m3error : Theme.m3primary, 0.22) }
            }
        }
        MouseArea {
            anchors.fill: parent
            enabled: pm.busy === ""
            onClicked: pm.back()
        }
        Item {
            anchors.fill: parent
            focus: pm.mapped
            Keys.onEscapePressed: pm.back()
            Keys.onBackPressed: pm.back()
        }

        // ---- the drawer ----
        Rectangle {
            id: drawer
            readonly property int edgeInset: 30     // the panel's curved edge
            readonly property int radiusOut: 36
            readonly property bool wide: pm.level !== "main"
            // explicit target sizes: the box grows first and clips its rows,
            // so the restart targets never show outside it
            readonly property int contentW: wide ? 250 : 76
            readonly property int contentH: wide ? 3 * 64 + 2 * 14 : 2 * 76 + 14
            // 0 = off screen, 1 = out; only this animates the slide, so the
            // width changing never restarts (and stalls) it
            property real slide: pm.shown ? 1 : 0

            anchors.right: parent.right
            anchors.rightMargin: -radiusOut
            width: 20 + contentW + edgeInset + radiusOut
            height: contentH + 40
            y: Math.round(parent.height * 0.56 - height / 2)
            radius: radiusOut
            color: Theme.m3surfaceContainer
            border.width: 1
            border.color: Theme.alpha(Theme.m3outlineVariant, 0.6)
            clip: true
            transform: Translate { x: (1 - drawer.slide) * (drawer.width + 20) }

            Behavior on slide {
                NumberAnimation {
                    duration: (pm.shown ? 320 : 180) * System.slow
                    easing.type: pm.shown ? Easing.OutBack : Easing.InCubic
                    easing.overshoot: 0.8
                }
            }
            Behavior on width { NumberAnimation { duration: (280) * System.slow; easing.type: Easing.OutCubic } }
            Behavior on height { NumberAnimation { duration: (280) * System.slow; easing.type: Easing.OutCubic } }

            MouseArea { anchors.fill: parent }      // taps on the drawer don't close it

            Column {
                id: content
                x: 20
                y: 20
                spacing: 14

                Repeater {
                    model: drawer.wide
                           ? [["normal", "restart_alt", "Restart"], ["options", "tune", "Boot options"], ["recovery", "build", "Recovery"]]
                           : [["restart", "restart_alt", ""], ["off", "power_settings_new", ""]]
                    delegate: Row {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property string action: modelData[0]
                        spacing: 16

                        IconButton {
                            icon: row.modelData[1]
                            size: drawer.wide ? 64 : 76
                            delay: row.index * 40
                            danger: row.action === "off"
                            active: pm.busy === row.action
                            spinning: pm.busy === row.action
                            dimmed: pm.busy !== "" && pm.busy !== row.action
                            onClicked: row.action === "restart" ? pm.level = "restart" : pm.act(row.action)
                        }
                        Text {
                            id: label
                            visible: text !== ""
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.modelData[2]
                            color: pm.busy !== "" && pm.busy !== row.action ? Theme.m3onSurfaceVariant : Theme.m3onSurface
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontTitle + 3
                            font.weight: Font.DemiBold
                            opacity: 0
                            // in step with the box growing: start once it is a third open
                            SequentialAnimation on opacity {
                                running: label.visible
                                PauseAnimation { duration: (90 + row.index * 40) * System.slow}
                                NumberAnimation { to: 1; duration: (180) * System.slow; easing.type: Easing.OutCubic }
                            }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -10
                                enabled: pm.busy === ""
                                onClicked: pm.act(row.action)
                            }
                        }
                    }
                }
            }
        }
    }

    // Rounded square that morphs rounder when pressed or chosen; pops in when
    // created and each time the menu opens, a column of them cascades.
    component IconButton: Item {
        id: b
        property string icon
        property int size: 72
        property int delay: 0
        property bool danger: false
        property bool active: false
        property bool spinning: false
        property bool dimmed: false
        signal clicked

        width: size
        height: size
        scale: 0.4
        opacity: 0
        Component.onCompleted: enter.restart()
        Connections { target: pm; function onOpened() { b.scale = 0.4; b.opacity = 0; enter.restart() } }

        SequentialAnimation {
            id: enter
            PauseAnimation { duration: (40 + b.delay) * System.slow}
            ParallelAnimation {
                NumberAnimation { target: b; property: "scale"; to: 1; duration: (280) * System.slow; easing.type: Easing.OutBack; easing.overshoot: 1.8 }
                NumberAnimation { target: b; property: "opacity"; to: 1; duration: (140) * System.slow}
            }
        }

        Rectangle {
            anchors.centerIn: parent
            width: b.size * (tap.pressed ? 0.9 : 1)
            height: width
            radius: tap.pressed || b.active ? width / 2 : width * 0.3
            color: b.active ? (b.danger ? Theme.m3error : Theme.m3primary)
                 : b.danger ? Theme.m3errorContainer
                 : Theme.m3surfaceContainerHighest
            opacity: b.dimmed ? 0.4 : 1
            Behavior on width { NumberAnimation { duration: (160) * System.slow; easing.type: Easing.OutBack; easing.overshoot: 3 } }
            Behavior on radius { NumberAnimation { duration: (220) * System.slow; easing.type: Easing.OutBack; easing.overshoot: 1.4 } }
            Behavior on color { ColorAnimation { duration: (150) * System.slow} }
            Behavior on opacity { NumberAnimation { duration: (150) * System.slow} }
        }
        MaterialIcon {
            anchors.centerIn: parent
            text: b.spinning ? "progress_activity" : b.icon
            size: b.size * 0.42
            color: b.active ? (b.danger ? Theme.m3onError : Theme.m3onPrimary)
                 : b.danger ? Theme.m3error
                 : Theme.m3onSurface
            opacity: b.dimmed ? 0.4 : 1
            RotationAnimation on rotation {
                running: b.spinning
                loops: Animation.Infinite
                from: 0; to: 360; duration: (900) * System.slow
            }
        }
        MouseArea {
            id: tap
            anchors.fill: parent
            anchors.margins: -6
            enabled: !b.dimmed && !b.spinning
            onClicked: b.clicked()
        }
    }
}
