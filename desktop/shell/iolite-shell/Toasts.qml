import QtQuick
import Quickshell
import Quickshell.Wayland
import Iolite.Theme

// Notification popup: drops in under the status bar for a few seconds.
// Swipe it sideways to dismiss; it stays in quick settings until then.
PanelWindow {
    id: toasts
    required property var shell

    property var current: null
    property bool shown: false

    function show(n) {
        current = n
        shown = true
        hideTimer.restart()
    }

    visible: current !== null
    anchors { top: true; left: true; right: true }
    implicitHeight: 220
    exclusionMode: ExclusionMode.Ignore
    color: "transparent"
    WlrLayershell.layer: WlrLayer.Overlay
    WlrLayershell.namespace: "iolite-toast"
    mask: Region { item: slot }

    Timer { id: hideTimer; interval: 4500; onTriggered: toasts.shown = false }
    Timer { id: unmap; interval: 260; onTriggered: if (!toasts.shown) toasts.current = null }
    onShownChanged: if (!shown) unmap.restart()
    Connections {
        target: toasts.shell
        function onQuickOpenChanged() { if (toasts.shell.quickOpen) toasts.shown = false }
    }

    Item {
        id: slot
        x: 12
        width: parent.width - 24
        height: card.height
        y: toasts.shown ? 50 : -height - 20
        Behavior on y { NumberAnimation { duration: toasts.shown ? 380 : 220; easing.type: toasts.shown ? Easing.OutBack : Easing.InCubic; easing.overshoot: 0.9 } }

        Rectangle {     // shadow-ish rim so it reads over any app
            anchors.fill: card
            anchors.margins: -1
            radius: Theme.radiusInner + 5
            color: Theme.alpha(Theme.m3outlineVariant, 0.8)
        }
        NotificationCard {
            id: card
            width: slot.width
            compact: true
            notification: toasts.current
            onGone: toasts.shown = false
        }
    }
}
