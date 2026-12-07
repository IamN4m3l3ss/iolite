import QtQuick
import Iolite.Theme

// Icon badge, name and (smaller) device name: the head of a card.
Row {
    id: t
    property string icon
    property string title
    property string sub
    property color accent: Theme.m3primary
    spacing: 12
    IconBadge { id: badge; icon: t.icon; accent: t.accent }
    Column {
        anchors.verticalCenter: badge.verticalCenter
        width: t.width > 0 ? t.width - badge.width - t.spacing : implicitWidth
        spacing: 1
        Text {
            width: parent.width
            elide: Text.ElideRight
            text: t.title
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
        }
        Text {
            visible: text !== ""
            width: parent.width
            elide: Text.ElideRight
            text: t.sub
            color: Theme.m3onSurfaceVariant
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall
        }
    }
}
