import QtQuick

// Page scaffold: a top bar with a back button, a large title that shrinks
// into the bar as the page scrolls, and a scrolling column for the content.
// The app's Back (key or edge gesture) calls closeOverlay() first, then
// emits backRequested (the back button does too). The window's top-right
// corner stays empty (dead panel pixels): actions sit left of it.
FocusScope {
    id: page
    property string title
    property bool canGoBack: true
    property int bodySpacing: Theme.s5
    property int bottomPadding: 60
    property alias actions: actionsRow.data
    property alias flick: flick
    default property alias content: body.data
    signal backRequested

    focus: true

    // an open Sheet or Dialog on this page (topmost first): close it
    function closeOverlay() {
        for (let i = children.length - 1; i >= 0; i--) {
            const c = children[i]
            if (c.opened === true && typeof c.back === "function") {
                c.back()
                return true
            }
        }
        return false
    }

    readonly property real collapse: Math.max(0, Math.min(1, (flick.contentY - flick.originY) / 64))

    Flickable {
        id: flick
        anchors.fill: parent
        contentHeight: body.y + body.implicitHeight + page.bottomPadding
        boundsBehavior: Flickable.DragOverBounds

        Text {
            id: heading
            x: 24
            y: 72
            width: page.width - 48
            text: page.title
            color: Theme.m3onSurface
            opacity: 1 - page.collapse
            elide: Text.ElideRight
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontDisplay
            font.weight: Font.Medium
            font.letterSpacing: -0.6
        }
        Column {
            id: body
            x: 16
            y: heading.y + heading.height + Theme.s5
            width: page.width - 32
            spacing: page.bodySpacing
        }
    }

    // fixed top bar: back, the small title once the large one has scrolled away
    Rectangle {
        id: bar
        width: parent.width
        height: 64
        color: Theme.alpha(Theme.m3surfaceContainerLow, page.collapse)
        IconButton {
            id: backBtn
            visible: page.canGoBack
            x: 8
            anchors.verticalCenter: parent.verticalCenter
            icon: "arrow_back"
            onClicked: page.backRequested()
        }
        Text {
            x: page.canGoBack ? 64 : 24
            anchors.verticalCenter: parent.verticalCenter
            width: actionsRow.x - x - 8
            text: page.title
            opacity: page.collapse
            elide: Text.ElideRight
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontTitleLarge
            font.weight: Font.Medium
        }
        Row {
            id: actionsRow
            anchors.right: parent.right
            anchors.rightMargin: Theme.deadCornerWidth
            anchors.verticalCenter: parent.verticalCenter
            spacing: 4
        }
    }
}
