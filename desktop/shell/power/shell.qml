import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Iolite.Theme

// Power menu, started by iolite-wm when the power key is held. A drawer
// slides out of the right screen edge with big icon buttons; Restart widens
// it into the restart targets. Tap outside: back, then close.
ShellRoot {
    id: root
    property string level: "main"      // main | restart
    property string busy: ""           // action started: iolite-reboot <busy>
    property bool shown: false

    function act(what) {
        busy = what
        run.command = ["iolite-reboot", what]
        run.running = true
    }
    function close() {
        shown = false
        quitLater.start()
    }

    Timer { id: quitLater; interval: 260; onTriggered: Qt.quit() }
    Timer { interval: 16; running: true; onTriggered: root.shown = true }
    Component.onCompleted: if (Quickshell.env("IOLITE_POWER_LEVEL")) level = Quickshell.env("IOLITE_POWER_LEVEL")   // testing

    Process {
        id: run
        onExited: (code, status) => { if (code !== 0) root.busy = "" }
    }

    PanelWindow {
        id: win
        anchors { top: true; bottom: true; left: true; right: true }
        exclusionMode: ExclusionMode.Ignore
        color: "transparent"
        WlrLayershell.layer: WlrLayer.Overlay
        WlrLayershell.namespace: "iolite-power"
        WlrLayershell.keyboardFocus: WlrKeyboardFocus.Exclusive

        Component.onCompleted: Theme.load()

        // ---- scrim, with a glow from the edge the drawer comes out of ----
        Rectangle {
            anchors.fill: parent
            color: "black"
            opacity: !root.shown ? 0 : root.busy !== "" ? 0.85 : 0.6
            Behavior on opacity { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
        }
        Rectangle {
            anchors.fill: parent
            opacity: root.shown ? 1 : 0
            Behavior on opacity { NumberAnimation { duration: 420 } }
            gradient: Gradient {
                orientation: Gradient.Horizontal
                GradientStop { position: 0.35; color: "transparent" }
                GradientStop { position: 1.0; color: Theme.alpha(root.busy === "off" ? Theme.m3error : Theme.m3primary, 0.22) }
            }
        }
        MouseArea {
            anchors.fill: parent
            enabled: root.busy === ""
            onClicked: root.level === "main" ? root.close() : root.level = "main"
        }
        Item {
            anchors.fill: parent
            focus: true
            Keys.onEscapePressed: root.level === "main" ? root.close() : root.level = "main"
        }

        // ---- the drawer ----
        Rectangle {
            id: drawer
            readonly property int edgeInset: 30     // the panel's curved edge
            readonly property int radiusOut: 36
            readonly property int contentW: root.level === "main" ? 76 : 250
            width: 20 + contentW + edgeInset + radiusOut
            height: content.height + 40
            x: root.shown ? parent.width - width + radiusOut : parent.width + 40
            y: Math.round(parent.height * 0.56 - height / 2)
            radius: radiusOut
            color: Theme.m3surfaceContainer
            border.width: 1
            border.color: Theme.alpha(Theme.m3outlineVariant, 0.6)
            Behavior on x { NumberAnimation { duration: 460; easing.type: Easing.OutBack; easing.overshoot: 1.1 } }
            Behavior on width { NumberAnimation { duration: 420; easing.type: Easing.OutBack; easing.overshoot: 0.9 } }
            Behavior on height { NumberAnimation { duration: 420; easing.type: Easing.OutBack; easing.overshoot: 0.9 } }

            MouseArea { anchors.fill: parent }      // taps on the drawer don't close it

            Column {
                id: content
                x: 20
                y: 20
                spacing: 14

                Repeater {
                    model: root.level === "main"
                           ? [["restart", "restart_alt", ""], ["off", "power_settings_new", ""]]
                           : [["normal", "restart_alt", "Restart"], ["options", "tune", "Boot options"], ["recovery", "build", "Recovery"]]
                    delegate: Row {
                        id: row
                        required property var modelData
                        required property int index
                        readonly property string action: modelData[0]
                        spacing: 16

                        IconButton {
                            icon: row.modelData[1]
                            size: root.level === "main" ? 76 : 64
                            delay: row.index * 55
                            danger: row.action === "off"
                            active: root.busy === row.action || (row.action === "restart" && root.level !== "main")
                            spinning: root.busy === row.action
                            dimmed: root.busy !== "" && root.busy !== row.action
                            onClicked: row.action === "restart" ? root.level = "restart" : root.act(row.action)
                        }
                        Text {
                            visible: text !== ""
                            anchors.verticalCenter: parent.verticalCenter
                            text: row.modelData[2]
                            color: root.busy !== "" && root.busy !== row.action ? Theme.m3onSurfaceVariant : Theme.m3onSurface
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontTitle + 3
                            font.weight: Font.DemiBold
                            opacity: 0
                            Component.onCompleted: fadeIn.start()
                            NumberAnimation on opacity { id: fadeIn; running: false; to: 1; duration: 260; easing.type: Easing.OutCubic }
                            MouseArea {
                                anchors.fill: parent
                                anchors.margins: -10
                                enabled: root.busy === ""
                                onClicked: root.act(row.action)
                            }
                        }
                    }
                }
            }
        }
    }

    // Rounded square that morphs rounder when pressed or chosen, pops in with
    // a short delay so a column of them cascades.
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
        scale: 0.3
        opacity: 0
        Component.onCompleted: enter.start()

        SequentialAnimation {
            id: enter
            PauseAnimation { duration: 140 + b.delay }
            ParallelAnimation {
                NumberAnimation { target: b; property: "scale"; to: 1; duration: 480; easing.type: Easing.OutBack; easing.overshoot: 2.2 }
                NumberAnimation { target: b; property: "opacity"; to: 1; duration: 200 }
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
            Behavior on width { NumberAnimation { duration: 220; easing.type: Easing.OutBack; easing.overshoot: 3 } }
            Behavior on radius { NumberAnimation { duration: 320; easing.type: Easing.OutBack; easing.overshoot: 1.6 } }
            Behavior on color { ColorAnimation { duration: 220 } }
            Behavior on opacity { NumberAnimation { duration: 220 } }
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
                from: 0; to: 360; duration: 900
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
