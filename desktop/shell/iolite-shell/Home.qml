import QtQuick
import QtQuick.Shapes
import Quickshell
import Quickshell.Io
import Quickshell.Wayland
import Iolite.Theme
import Iolite.Shell

// Home, app drawer and running apps, under the app windows (iolite-wm hides
// the apps to show it).
//   home     clock, date, dock; swipe up (it follows the finger) for the drawer
//   drawer   every app, search; long press pins/unpins to the dock; pull down
//            at the top to go back
//   recents  one card per open window: tap to switch, swipe up to close
PanelWindow {
    id: home
    required property var shell

    anchors { top: true; bottom: true; left: true; right: true }
    exclusionMode: ExclusionMode.Ignore
    color: Theme.m3background
    WlrLayershell.layer: WlrLayer.Bottom
    WlrLayershell.namespace: "iolite-home"
    WlrLayershell.keyboardFocus: shell.view === "drawer" ? WlrKeyboardFocus.OnDemand : WlrKeyboardFocus.None

    readonly property int topSafe: 44
    readonly property string cfg: Quickshell.env("HOME") + "/.config/iolite/"

    // ---------------------------------------------------------------- apps
    readonly property var defaultHidden: ["foot-server", "footclient", "org.gnupg.pinentry-qt",
                                          "org.quickshell", "xdg-desktop-portal-gtk"]
    property var hiddenIds: defaultHidden
    property var dockIds: []
    property bool dockLoaded: false
    property string query: ""

    FileView {
        path: home.cfg + "home-hidden"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: home.hiddenIds = text().split("\n").map(s => s.trim()).filter(s => s !== "")
    }
    FileView {
        id: dockFile
        path: home.cfg + "home-dock"
        watchChanges: true
        printErrors: false
        onFileChanged: reload()
        onLoaded: { home.dockIds = text().split("\n").map(s => s.trim()).filter(s => s !== ""); home.dockLoaded = true }
        onLoadFailed: { home.dockIds = ["foot", "iolite-settings", "iolite-monitor", "firefox"]; home.dockLoaded = true }
    }
    function saveDock(ids) {
        dockIds = ids
        dockFile.setText(ids.join("\n") + "\n")
    }
    function togglePin(id) {
        saveDock(dockIds.includes(id) ? dockIds.filter(x => x !== id) : dockIds.concat([id]).slice(-5))
    }

    readonly property var apps: DesktopEntries.applications.values
        .filter(e => !e.noDisplay && !e.runInTerminal && !hiddenIds.includes(e.id))
        .sort((a, b) => a.name.localeCompare(b.name))
    readonly property var shownApps: {
        const q = query.trim().toLowerCase()
        if (q === "")
            return apps
        return apps.filter(e => (e.name + " " + e.genericName + " " + e.keywords.join(" ")).toLowerCase().includes(q))
    }
    readonly property var dockApps: dockIds.map(id => apps.find(e => e.id === id)).filter(e => e !== undefined)

    function launch(e) {
        e.execute()
        closeDrawer()
    }

    // ------------------------------------------------------------ drawer state
    property real drawerPos: 0          // 0 = home, 1 = drawer open
    property bool dragging: false
    NumberAnimation {
        id: drawerAnim
        target: home
        property: "drawerPos"
        duration: 420
        easing.type: Easing.OutBack
        easing.overshoot: 0.5
    }
    function openDrawer() {
        drawerAnim.to = 1
        drawerAnim.duration = 420
        drawerAnim.restart()
        shell.view = "drawer"
    }
    // after a pull on the open drawer: close if pulled far or fast enough
    function settleDrawer(speed) {
        if (drawerPos < 0.8 || speed > 0.6)
            closeDrawer()
        else
            openDrawer()
    }
    function closeDrawer() {
        drawerAnim.to = 0
        drawerAnim.duration = 300
        drawerAnim.restart()
        if (shell.view === "drawer")
            shell.view = "home"
        search.text = ""
        search.focus = false
        System.hideKeyboard()
        grid.positionViewAtBeginning()
    }
    Connections {
        target: home.shell
        function onViewChanged() {
            if (home.shell.view === "drawer" && home.drawerPos < 1 && !home.dragging)
                home.openDrawer()
            else if (home.shell.view !== "drawer" && home.drawerPos > 0)
                home.closeDrawer()
        }
        function onHomeShown() { home.closeDrawer() }
    }

    // ------------------------------------------------------------ background
    Item {
        anchors.fill: parent
        Shape {
            anchors.fill: parent
            preferredRendererType: Shape.CurveRenderer
            ShapePath {
                strokeWidth: 0
                fillGradient: RadialGradient {
                    centerX: home.width * 0.15; centerY: home.height * 0.18
                    focalX: centerX; focalY: centerY
                    centerRadius: home.width * 1.1
                    GradientStop { position: 0; color: Theme.alpha(Theme.m3primaryContainer, 0.9) }
                    GradientStop { position: 1; color: "transparent" }
                }
                PathRectangle { x: 0; y: 0; width: home.width; height: home.height }
            }
            ShapePath {
                strokeWidth: 0
                fillGradient: RadialGradient {
                    centerX: home.width * 0.95; centerY: home.height * 0.85
                    focalX: centerX; focalY: centerY
                    centerRadius: home.width * 0.9
                    GradientStop { position: 0; color: Theme.alpha(Theme.m3tertiaryContainer, 0.7) }
                    GradientStop { position: 1; color: "transparent" }
                }
                PathRectangle { x: 0; y: 0; width: home.width; height: home.height }
            }
        }
        FileView {      // only load the wallpaper image when there is one
            id: wallpaperFile
            path: home.cfg + "wallpaper"
            blockLoading: false
            printErrors: false
            property bool exists: false
            onLoaded: exists = true
            onLoadFailed: exists = false
        }
        Image {
            anchors.fill: parent
            source: wallpaperFile.exists ? "file://" + home.cfg + "wallpaper" : ""
            fillMode: Image.PreserveAspectCrop
            asynchronous: true
            visible: status === Image.Ready
            sourceSize: Qt.size(home.width, home.height)
        }
    }

    // ------------------------------------------------------------ home
    Item {
        id: homeView
        anchors.fill: parent
        opacity: home.shell.view === "recents" ? 0 : 1 - home.drawerPos
        scale: 1 - home.drawerPos * 0.06
        Behavior on opacity { enabled: !home.dragging && drawerAnim.running === false; NumberAnimation { duration: Theme.duration } }

        SystemClock { id: clock; precision: SystemClock.Minutes }

        Column {
            x: 32
            y: home.topSafe + 70
            spacing: 4
            Text {
                text: Qt.formatTime(clock.date, "HH:mm")
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: 96
                font.weight: Font.Light
                font.letterSpacing: -3
                font.features: { "tnum": 1 }
            }
            Text {
                x: 4
                text: Qt.formatDate(clock.date, "dddd d MMMM")
                color: Theme.m3onSurfaceVariant
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontTitle + 2
                font.weight: Font.Medium
            }
        }

        // swipe up anywhere on home: the drawer follows the finger
        MouseArea {
            anchors.fill: parent
            property real startY
            property real lastY
            property real lastT
            property real speed
            onPressed: m => { startY = lastY = m.y; lastT = Date.now(); speed = 0; drawerAnim.stop() }
            onPositionChanged: m => {
                const dy = startY - m.y
                if (!home.dragging && dy > 12)
                    home.dragging = true
                if (home.dragging)
                    home.drawerPos = Math.max(0, Math.min(1, dy / (home.height * 0.55)))
                const t = Date.now()
                if (t > lastT) speed = (lastY - m.y) / (t - lastT)
                lastY = m.y
                lastT = t
            }
            onReleased: {
                if (!home.dragging)
                    return
                home.dragging = false
                if (home.drawerPos > 0.3 || speed > 0.5)
                    home.openDrawer()
                else
                    home.closeDrawer()
            }
        }

        // dock
        Rectangle {
            id: dock
            visible: home.dockApps.length > 0
            anchors.horizontalCenter: parent.horizontalCenter
            anchors.bottom: parent.bottom
            anchors.bottomMargin: 34
            width: dockRow.width + 24
            height: 88
            radius: 34
            color: Theme.alpha(Theme.m3surfaceContainer, 0.85)
            border.width: 1
            border.color: Theme.alpha(Theme.m3outlineVariant, 0.5)
            Row {
                id: dockRow
                anchors.centerIn: parent
                spacing: 14
                Repeater {
                    model: home.dockApps
                    AppButton {
                        required property var modelData
                        entry: modelData
                        iconSize: 60
                        showName: false
                        onLaunched: home.launch(modelData)
                        onHeld: home.togglePin(modelData.id)
                    }
                }
            }
        }
    }

    // ------------------------------------------------------------ drawer
    Rectangle {
        id: drawer
        width: parent.width
        height: parent.height - home.topSafe
        y: home.topSafe + (1 - home.drawerPos) * (parent.height - home.topSafe + 40)
        visible: home.drawerPos > 0.001
        topLeftRadius: 34
        topRightRadius: 34
        color: Theme.alpha(Theme.m3surfaceContainerLow, 0.97)

        Rectangle {     // grab handle
            anchors.horizontalCenter: parent.horizontalCenter
            y: 10
            width: 40
            height: 5
            radius: 3
            color: Theme.m3outline
        }

        Rectangle {
            id: searchBox
            x: 18
            y: 28
            width: parent.width - 36
            height: 52
            radius: 26
            color: Theme.m3surfaceContainerHigh
            MaterialIcon {
                x: 16
                anchors.verticalCenter: parent.verticalCenter
                text: "search"
                size: 22
                color: Theme.m3onSurfaceVariant
            }
            TextInput {
                id: search
                x: 50
                width: parent.width - 100
                anchors.verticalCenter: parent.verticalCenter
                color: Theme.m3onSurface
                font.family: Theme.fontFamily
                font.pixelSize: Theme.fontTitle
                selectionColor: Theme.m3primary
                clip: true
                onTextChanged: home.query = text
                onActiveFocusChanged: if (activeFocus) System.showKeyboard()
                Keys.onReturnPressed: if (home.shownApps.length > 0) home.launch(home.shownApps[0])
                Keys.onEscapePressed: home.closeDrawer()
            }
            MaterialIcon {
                visible: search.text !== ""
                anchors.right: parent.right
                anchors.rightMargin: 14
                anchors.verticalCenter: parent.verticalCenter
                text: "close"
                size: 22
                color: Theme.m3onSurfaceVariant
            }
        }

        // the header (handle, search) drags the drawer too
        Item {
            z: 2
            width: parent.width
            height: 90
            TapHandler {
                onTapped: (pt) => {
                    if (search.text !== "" && pt.position.x > searchBox.x + searchBox.width - 56)
                        search.text = ""
                    else {
                        search.forceActiveFocus()
                        System.showKeyboard()
                    }
                }
            }
            DragHandler {
                id: headerDrag
                target: null
                xAxis.enabled: false
                grabPermissions: PointerHandler.CanTakeOverFromAnything
                onTranslationChanged: if (active) {
                    drawerAnim.stop()
                    home.dragging = true
                    home.drawerPos = Math.max(0, Math.min(1, 1 - translation.y / (home.height * 0.6)))
                }
                onActiveChanged: if (!active && home.dragging) {
                    home.dragging = false
                    home.settleDrawer(centroid.velocity.y / 1000)
                }
            }
        }
        GridView {
            id: grid
            anchors.top: searchBox.bottom
            anchors.topMargin: 12
            anchors.bottom: parent.bottom
            x: 8
            width: parent.width - 16
            cellWidth: width / 4
            cellHeight: 104
            clip: true
            model: home.shownApps
            // past the top the apps stay put and the pull moves the whole
            // drawer instead (verticalOvershoot), then it settles open/closed
            boundsBehavior: Flickable.DragOverBounds
            boundsMovement: Flickable.StopAtBounds
            bottomMargin: 30
            // the finger, seen passively while the grid owns the drag
            property real pullStartY: 0
            property real pullSpeed: 0      // px/ms, + = downwards
            function followFinger() {
                const fy = finger.point.scenePosition.y
                if (!home.dragging) {
                    pullStartY = fy
                    drawerAnim.stop()
                    home.dragging = true
                }
                pullSpeed = finger.point.velocity.y / 1000
                home.drawerPos = Math.max(0, Math.min(1, 1 - (fy - pullStartY) / (home.height * 0.6)))
            }
            onVerticalOvershootChanged: if (draggingVertically && verticalOvershoot < 0) followFinger()
            onDraggingVerticallyChanged: if (!draggingVertically && home.dragging) {
                home.dragging = false
                home.settleDrawer(pullSpeed)
                pullSpeed = 0
            }
            PointHandler {
                id: finger
                target: null
                onPointChanged: if (grid.draggingVertically && home.dragging) grid.followFinger()
            }
            delegate: Item {
                required property var modelData
                required property int index
                width: grid.cellWidth
                height: grid.cellHeight
                AppButton {
                    anchors.horizontalCenter: parent.horizontalCenter
                    y: 8
                    entry: parent.modelData
                    pinned: home.dockIds.includes(parent.modelData.id)
                    onLaunched: home.launch(parent.modelData)
                    onHeld: home.togglePin(parent.modelData.id)
                }
            }
        }
    }

    // ------------------------------------------------------------ recents
    Item {
        id: recents
        anchors.fill: parent
        readonly property bool on: home.shell.view === "recents"
        opacity: on ? 1 : 0
        visible: opacity > 0
        Behavior on opacity { NumberAnimation { duration: Theme.duration } }
        readonly property var tops: ToplevelManager.toplevels.values
        // nothing (left) to show: back home (the last card swiped away, or
        // opened with no apps running)
        function leaveIfEmpty() { if (on && tops.length === 0) home.shell.command("home") }
        onTopsChanged: leaveIfEmpty()
        onOnChanged: leaveIfEmpty()

        // a dim layer over home: the list reads as a layer above it
        Rectangle {
            anchors.fill: parent
            color: Theme.alpha(Theme.m3background, 0.78)
        }
        MouseArea { anchors.fill: parent; onClicked: home.shell.command("home") }

        Column {
            id: taskPanel
            x: Theme.s4
            width: parent.width - Theme.s4 * 2
            anchors.bottom: parent.bottom
            anchors.bottomMargin: Theme.s6
            spacing: Theme.s3
            transform: Translate {
                y: recents.on ? 0 : 32
                Behavior on y { NumberAnimation { duration: 320; easing.type: Easing.OutCubic } }
            }

            Item {
                width: parent.width
                height: Theme.touch
                Row {
                    x: Theme.s2
                    anchors.verticalCenter: parent.verticalCenter
                    spacing: Theme.s3
                    Text {
                        anchors.verticalCenter: parent.verticalCenter
                        text: "Running"
                        color: Theme.m3onSurface
                        font.family: Theme.fontFamily
                        font.pixelSize: Theme.fontTitleLarge
                        font.weight: Font.DemiBold
                    }
                    Rectangle {
                        anchors.verticalCenter: parent.verticalCenter
                        width: Math.max(height, countText.implicitWidth + 14)
                        height: 24
                        radius: 12
                        color: Theme.m3primaryContainer
                        Text {
                            id: countText
                            anchors.centerIn: parent
                            text: taskList.count
                            color: Theme.m3onPrimaryContainer
                            font.family: Theme.fontFamily
                            font.pixelSize: Theme.fontSmall
                            font.weight: Font.DemiBold
                            font.features: { "tnum": 1 }
                        }
                    }
                }
                Button {
                    anchors.right: parent.right
                    anchors.verticalCenter: parent.verticalCenter
                    visible: taskList.count > 1
                    kind: "tonal"
                    icon: "clear_all"
                    text: "Close all"
                    onClicked: { for (const t of recents.tops.slice()) t.close() }
                }
            }

            // oldest at the top, newest at the bottom (nearest the thumb)
            ListView {
                id: taskList
                width: parent.width
                height: Math.min(contentHeight, recents.height - home.topSafe - 140)
                interactive: contentHeight > height
                clip: interactive
                spacing: 3
                model: ToplevelManager.toplevels
                onCountChanged: positionViewAtEnd()
                Connections {
                    target: recents
                    function onOnChanged() { if (recents.on) taskList.positionViewAtEnd() }
                }
                add: Transition { NumberAnimation { property: "opacity"; from: 0; to: 1; duration: Theme.duration } }
                remove: Transition { NumberAnimation { property: "opacity"; to: 0; duration: 140 } }
                displaced: Transition { NumberAnimation { property: "y"; duration: 260; easing.type: Easing.OutCubic } }
                delegate: TaskRow {}
            }
        }
    }

    // ------------------------------------------------------------ running app row
    component TaskRow: Item {
        id: row
        required property var modelData
        required property int index
        readonly property var entry: DesktopEntries.heuristicLookup(modelData.appId === "org.quickshell" ? modelData.title : modelData.appId)
        readonly property string appName: entry ? entry.name : modelData.appId
        readonly property bool first: index === 0
        readonly property bool last: index === ListView.view.count - 1
        readonly property real big: 22
        readonly property real small: 6
        readonly property real swipe: Math.min(1, Math.abs(face.x) / 110)
        width: ListView.view.width
        height: 72

        // staggered rise when running apps opens, newest (bottom) first
        property real enter: 1
        SequentialAnimation {
            id: enterAnim
            PropertyAction { target: row; property: "enter"; value: 0 }
            PauseAnimation { duration: (row.ListView.view.count - 1 - row.index) * 30 }
            NumberAnimation { target: row; property: "enter"; to: 1; duration: 300; easing.type: Easing.OutCubic }
        }
        Connections {
            target: recents
            function onOnChanged() { if (recents.on) enterAnim.restart() }
        }
        opacity: enter
        transform: Translate { y: (1 - row.enter) * 18 }

        // under the row while it is swiped: closing
        Rectangle {
            anchors.fill: parent
            topLeftRadius: row.first ? row.big : row.small
            topRightRadius: topLeftRadius
            bottomLeftRadius: row.last ? row.big : row.small
            bottomRightRadius: bottomLeftRadius
            color: Theme.alpha(Theme.m3error, 0.22 * row.swipe)
            MaterialIcon {
                anchors.verticalCenter: parent.verticalCenter
                x: face.x > 0 ? 22 : parent.width - width - 22
                text: "close"
                size: 24
                color: Theme.m3error
                opacity: row.swipe
            }
        }

        Rectangle {
            id: face
            width: parent.width
            height: parent.height
            topLeftRadius: row.first ? row.big : row.small
            topRightRadius: topLeftRadius
            bottomLeftRadius: row.last ? row.big : row.small
            bottomRightRadius: bottomLeftRadius
            color: swipeArea.pressed && !swipeArea.drag.active ? Theme.m3surfaceContainerHighest : Theme.m3surfaceContainerHigh
            opacity: 1 - row.swipe * 0.5
            Behavior on color { ColorAnimation { duration: 120 } }

            AppIcon {
                x: Theme.s4
                anchors.verticalCenter: parent.verticalCenter
                size: 40
                icon: row.entry ? row.entry.icon : ""
                name: row.appName
            }
            Column {
                x: Theme.s4 + 40 + Theme.s4
                anchors.verticalCenter: parent.verticalCenter
                width: parent.width - x - closeBtn.width - Theme.s3
                spacing: 1
                Text {
                    width: parent.width
                    text: row.appName
                    color: Theme.m3onSurface
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontBodyLarge
                    font.weight: Font.DemiBold
                    elide: Text.ElideRight
                }
                Text {
                    width: parent.width
                    visible: text !== "" && text !== row.appName
                    text: row.modelData.title
                    color: Theme.m3onSurfaceVariant
                    font.family: Theme.fontFamily
                    font.pixelSize: Theme.fontSmall
                    elide: Text.ElideRight
                }
            }

            NumberAnimation on x { id: flyOut; running: false; duration: 180; easing.type: Easing.InCubic; onFinished: row.modelData.close() }
            NumberAnimation on x { id: settle; running: false; to: 0; duration: 260; easing.type: Easing.OutBack }

            MouseArea {
                id: swipeArea
                anchors.fill: parent
                anchors.rightMargin: closeBtn.width + Theme.s2
                drag.target: face
                drag.axis: Drag.XAxis
                drag.threshold: 14
                drag.filterChildren: true
                onReleased: {
                    if (Math.abs(face.x) > 110) {
                        flyOut.to = face.x > 0 ? row.width : -row.width
                        flyOut.start()
                    } else if (face.x !== 0) {
                        settle.start()
                    }
                }
                onClicked: {
                    row.modelData.activate()
                    home.shell.view = "home"    // the app comes up; home next time
                }
            }
            IconButton {
                id: closeBtn
                anchors.right: parent.right
                anchors.rightMargin: Theme.s2
                anchors.verticalCenter: parent.verticalCenter
                icon: "close"
                iconColor: Theme.m3onSurfaceVariant
                onClicked: {
                    flyOut.to = row.width
                    flyOut.start()
                }
            }
        }
    }

    // ------------------------------------------------------------ app button
    component AppButton: Item {
        id: ab
        property var entry
        property real iconSize: 58
        property bool showName: true
        property bool pinned: false
        signal launched
        signal held

        width: Math.max(iconSize + 8, 86)
        height: iconSize + (showName ? 34 : 0)

        Item {
            id: iconBox
            anchors.horizontalCenter: parent.horizontalCenter
            width: ab.iconSize
            height: ab.iconSize
            scale: area.pressed ? 0.86 : 1
            Behavior on scale { NumberAnimation { duration: 180; easing.type: Easing.OutBack; easing.overshoot: 3 } }
            AppIcon {
                anchors.fill: parent
                size: ab.iconSize
                icon: ab.entry ? ab.entry.icon : ""
                name: ab.entry ? ab.entry.name : ""
            }
            Rectangle {
                visible: ab.pinned
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.margins: -4
                width: 22
                height: 22
                radius: 11
                color: Theme.m3primary
                MaterialIcon { anchors.centerIn: parent; text: "keep"; size: 14; color: Theme.m3onPrimary }
            }
            SequentialAnimation {
                id: bounce
                NumberAnimation { target: iconBox; property: "rotation"; to: -8; duration: 70 }
                NumberAnimation { target: iconBox; property: "rotation"; to: 8; duration: 90 }
                NumberAnimation { target: iconBox; property: "rotation"; to: 0; duration: 160; easing.type: Easing.OutBack }
            }
        }
        Text {
            visible: ab.showName
            anchors.top: iconBox.bottom
            anchors.topMargin: 8
            anchors.horizontalCenter: parent.horizontalCenter
            width: parent.width
            horizontalAlignment: Text.AlignHCenter
            text: ab.entry ? ab.entry.name : ""
            color: Theme.m3onSurface
            font.family: Theme.fontFamily
            font.pixelSize: Theme.fontSmall + 1
            elide: Text.ElideRight
        }
        MouseArea {
            id: area
            anchors.fill: parent
            pressAndHoldInterval: 450
            onClicked: ab.launched()
            onPressAndHold: { bounce.restart(); ab.held() }
        }
    }
}
