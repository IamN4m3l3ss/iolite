// Frame-rate probe: a full-screen list that scrolls by itself, like the
// process list in iolite-monitor. Prints frames per second (frameSwapped)
// and the worst frame gap once a second.
//   qml6 scroll-fps.qml  (as the session user, on the phone)
import QtQuick
import QtQuick.Window

Window {
    id: w
    visible: true
    color: "#0c0d10"
    property int frames: 0
    property double last: 0
    property double worst: 0
    property var report: []

    Connections {
        target: w
        function onFrameSwapped() {
            const now = Date.now()
            if (w.last) w.worst = Math.max(w.worst, now - w.last)
            w.last = now
            w.frames++
        }
    }
    Timer {
        interval: 1000; repeat: true; running: true
        onTriggered: { console.log("fps", w.frames, "worst-gap-ms", w.worst); w.frames = 0; w.worst = 0 }
    }
    ListView {
        id: list
        anchors.fill: parent
        model: 400
        spacing: 2
        delegate: Rectangle {
            required property int index
            width: ListView.view.width - 32; x: 16; height: 54; radius: 12
            color: "#1b1d23"
            Text { x: 16; anchors.verticalCenter: parent.verticalCenter; text: "process " + parent.index; color: "#e9e6df"; font.pixelSize: 13 }
            Rectangle { x: parent.width - 160; width: 64; height: 46; radius: 8; anchors.verticalCenter: parent.verticalCenter; color: Qt.rgba(0.9, 0.65, 0.36, (parent.index % 7) / 14) }
        }
        NumberAnimation on contentY { from: 0; to: 12000; duration: 20000; loops: Animation.Infinite }
    }
}
