import QtQuick
import Quickshell
import Iolite.Theme
import Iolite.Shell

// One notification: app icon (or image), summary, body. Swipe it sideways to
// dismiss; tap runs its default action.
Item {
    id: card
    required property var notification
    property bool compact: false
    signal gone

    width: parent ? parent.width : 300
    height: box.height
    readonly property var entry: notification ? DesktopEntries.heuristicLookup(notification.desktopEntry || notification.appName) : null

    function dismiss(dir) {
        flyOut.to = dir * (width + 40)
        flyOut.start()
    }

    Rectangle {
        id: box
        width: parent.width
        height: content.height + 28
        radius: Theme.radiusInner + 4
        color: Theme.m3surfaceContainerHigh
        opacity: 1 - Math.min(1, Math.abs(x) / card.width) * 0.8

        NumberAnimation on x {
            id: flyOut
            running: false
            duration: 200
            easing.type: Easing.InCubic
            onFinished: { card.gone(); if (card.notification) card.notification.dismiss() }
        }
        NumberAnimation on x { id: snapBack; running: false; to: 0; duration: 260; easing.type: Easing.OutBack }

        Row {
            id: content
            x: 14
            y: 14
            width: parent.width - 28
            spacing: 12
            Item {
                width: 40
                height: 40
                Image {
                    id: picture
                    anchors.fill: parent
                    source: card.notification && card.notification.image ? card.notification.image : ""
                    fillMode: Image.PreserveAspectCrop
                    visible: status === Image.Ready
                    sourceSize: Qt.size(40, 40)
                }
                AppIcon {
                    visible: picture.status !== Image.Ready
                    size: 40
                    icon: card.entry ? card.entry.icon : (card.notification ? card.notification.appIcon : "")
                    name: card.notification ? card.notification.appName : ""
                }
            }
            Column {
                width: parent.width - 52
                spacing: 2
                Text {
                    width: parent.width
                    text: card.notification ? card.notification.summary : ""
                    color: Theme.m3onSurface
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody + 1
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    visible: text !== ""
                    text: card.notification ? card.notification.body : ""
                    color: Theme.m3onSurfaceVariant
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBody
                    wrapMode: Text.Wrap
                    maximumLineCount: card.compact ? 2 : 4
                    elide: Text.ElideRight
                }
            }
        }

        MouseArea {
            anchors.fill: parent
            drag.target: box
            drag.axis: Drag.XAxis
            drag.threshold: 10
            onReleased: {
                if (Math.abs(box.x) > card.width * 0.3)
                    card.dismiss(box.x > 0 ? 1 : -1)
                else
                    snapBack.start()
            }
            onClicked: {
                const n = card.notification
                if (!n)
                    return
                const a = n.actions.find(x => x.identifier === "default") ?? n.actions[0]
                if (a)
                    a.invoke()
                card.dismiss(1)
            }
        }
    }
}
