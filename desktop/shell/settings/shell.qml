import QtQuick
import QtQuick.Controls
import Quickshell
import Quickshell.Io
import Iolite.Theme
import Iolite.Shell

// iolite Settings: Wi-Fi, Bluetooth, display, battery, about. An ordinary
// app window. `iolite-settings [wifi|bluetooth|display|battery|about]` opens
// a page; a second launch reuses this process and brings the window back.
ShellRoot {
    id: app

    readonly property var pages: ({
        main: "MainPage.qml", wifi: "WifiPage.qml", bluetooth: "BluetoothPage.qml",
        display: "DisplayPage.qml", battery: "BatteryPage.qml", about: "AboutPage.qml"
    })
    property bool showing: true

    function open(page) {
        stack.clear(StackView.Immediate)
        stack.push(pages.main, { nav: app }, StackView.Immediate)
        if (page && page in pages && page !== "main")
            stack.push(pages[page], { nav: app }, StackView.Immediate)
        if (win.visible) {          // map again so the compositor puts it in front
            showing = false
            remap.restart()
        }
    }
    function push(page) { stack.push(pages[page], { nav: app }) }
    // Back: one page up; on the first page, close the app (like Android)
    function back() {
        System.hideKeyboard()
        const p = stack.currentItem
        if (p && typeof p.closeOverlay === "function" && p.closeOverlay())
            return
        if (stack.depth > 1)
            stack.pop()
        else
            Qt.quit()
    }

    Timer { id: remap; interval: 30; onTriggered: app.showing = true }

    IpcHandler {
        target: "settings"
        function open(page: string): void { app.open(page) }
        // the Wi-Fi page asking for a network's password (testing the sheet)
        function wifiPassword(name: string): void {
            app.open("wifi")
            const p = stack.currentItem
            const n = p.nets.find(x => x.name === name)
            if (n) p.ask(n)
        }
    }

    FloatingWindow {
        id: win
        title: "Settings"
        visible: app.showing
        color: Theme.m3surface
        implicitWidth: 480
        implicitHeight: 900

        // closed by the user (running apps): end the process
        onVisibleChanged: if (!visible && app.showing) Qt.quit()

        Component.onCompleted: {
            Theme.load()
            app.open(Quickshell.env("IOLITE_SETTINGS_PAGE"))
        }

        // Back key / edge gesture (KEY_BACK) wherever the focus is
        Shortcut {
            sequences: ["Back", "Esc"]
            context: Qt.ApplicationShortcut
            onActivated: app.back()
        }

        StackView {
            id: stack
            anchors.fill: parent
            focus: true

            pushEnter: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "x"; from: stack.width * 0.35; to: 0; duration: 320; easing.type: Easing.OutCubic }
                    NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 220 }
                }
            }
            pushExit: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "x"; from: 0; to: -stack.width * 0.15; duration: 320; easing.type: Easing.OutCubic }
                    NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 200 }
                }
            }
            popEnter: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "x"; from: -stack.width * 0.15; to: 0; duration: 300; easing.type: Easing.OutCubic }
                    NumberAnimation { property: "opacity"; from: 0; to: 1; duration: 220 }
                }
            }
            popExit: Transition {
                ParallelAnimation {
                    NumberAnimation { property: "x"; from: 0; to: stack.width * 0.35; duration: 260; easing.type: Easing.InCubic }
                    NumberAnimation { property: "opacity"; from: 1; to: 0; duration: 200 }
                }
            }
        }
    }
}
