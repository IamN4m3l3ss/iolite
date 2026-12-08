import QtQuick
import QtQml.Models

// Pages side by side that follow the finger: swipe left / right between
// them. position is fractional while dragging (for a tab indicator).
// Pages stay alive (cacheBuffer), so switching does not rebuild them.
ListView {
    id: pager
    default property alias pages: om.children
    readonly property real position: width > 0 ? (contentX - originX) / width : 0
    function show(i) { currentIndex = i }

    orientation: ListView.Horizontal
    snapMode: ListView.SnapOneItem
    highlightRangeMode: ListView.StrictlyEnforceRange
    highlightMoveDuration: Theme.durationLong
    boundsBehavior: Flickable.StopAtBounds
    flickDeceleration: 4000
    maximumFlickVelocity: 6000
    cacheBuffer: Math.max(0, width * (count - 1))
    reuseItems: false
    model: ObjectModel { id: om }

    // size every page to the pager
    function fit() {
        for (let i = 0; i < om.count; i++) {
            const p = om.get(i)
            p.width = Qt.binding(() => pager.width)
            p.height = Qt.binding(() => pager.height)
        }
    }
    Component.onCompleted: fit()
    onCountChanged: fit()
}
