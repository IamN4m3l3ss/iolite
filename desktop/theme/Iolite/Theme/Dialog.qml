import QtQuick

// Centered confirmation dialog. Back or tapping outside cancels.
FocusScope {
    id: dlg
    property bool opened: false
    property string title: ""
    property string text: ""
    property string acceptText: "OK"
    property string rejectText: "Cancel"
    property bool danger: false
    default property alias content: extra.data
    signal accepted
    signal rejected

    function open() { opened = true; forceActiveFocus() }
    function close() { opened = false }

    anchors.fill: parent
    z: 110
    visible: opened || card.opacity > 0
    Keys.onBackPressed: e => { close(); rejected(); e.accepted = true }
    Keys.onEscapePressed: e => { close(); rejected(); e.accepted = true }

    Rectangle {
        anchors.fill: parent
        color: "black"
        opacity: dlg.opened ? 0.55 : 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration } }
        MouseArea { anchors.fill: parent; enabled: dlg.opened; onClicked: { dlg.close(); dlg.rejected() } }
    }
    Rectangle {
        id: card
        anchors.centerIn: parent
        width: Math.min(parent.width - 48, 400)
        height: col.implicitHeight + 48
        radius: 32
        color: Theme.m3surfaceContainerHigh
        opacity: dlg.opened ? 1 : 0
        scale: dlg.opened ? 1 : 0.92
        Behavior on opacity { NumberAnimation { duration: Theme.duration } }
        Behavior on scale { NumberAnimation { duration: Theme.durationLong; easing.type: Easing.OutBack; easing.overshoot: 1.2 } }
        MouseArea { anchors.fill: parent }
        Column {
            id: col
            x: 24
            y: 24
            width: parent.width - 48
            spacing: Theme.s4
            Text {
                visible: dlg.title !== ""
                width: parent.width
                text: dlg.title
                wrapMode: Text.Wrap
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontTitleLarge
                font.weight: Font.DemiBold
            }
            Text {
                visible: dlg.text !== ""
                width: parent.width
                text: dlg.text
                wrapMode: Text.Wrap
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontBody
            }
            Column { id: extra; width: parent.width; spacing: Theme.s3 }
            Row {
                anchors.right: parent.right
                spacing: 8
                Button { kind: "text"; text: dlg.rejectText; onClicked: { dlg.close(); dlg.rejected() } }
                Button { kind: "filled"; danger: dlg.danger; text: dlg.acceptText; onClicked: { dlg.close(); dlg.accepted() } }
            }
        }
    }
}
