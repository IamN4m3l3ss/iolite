import QtQuick
import Quickshell
import Quickshell.Io
import Quickshell.Services.Notifications
import Iolite.Theme
import Iolite.Shell

// The iolite shell: status bar, quick settings, home (clock + dock), the app
// drawer, running apps and notification popups. iolite-wm starts it and
// sends one-word commands on $XDG_RUNTIME_DIR/iolite-shell.sock:
//   home      apps hidden, show home      recents   show running apps
//   drawer    the app drawer             quick     toggle quick settings
//   power     open the power menu        back      one step back (edge swipe)
ShellRoot {
    id: root

    property string view: "home"        // home | drawer | recents
    property bool quickOpen: false
    property bool editingDock: false
    signal homeShown

    function command(c) {
        switch (c.trim()) {
        case "home":
            quickOpen = false
            view = "home"
            homeShown()
            break
        case "recents":
            quickOpen = false
            view = "recents"
            break
        case "drawer":
            quickOpen = false
            view = "drawer"
            break
        case "quick":
            quickOpen = !quickOpen
            break
        case "power":
            quickOpen = false
            power.open()
            break
        case "back":
            back()
            break
        }
    }

    // the back gesture / key, innermost surface first
    function back() {
        if (power.mapped) power.back()
        else if (quickOpen) quickOpen = false
        else if (view !== "home") command("home")
    }

    Component.onCompleted: {
        Theme.load()
        if (Quickshell.env("IOLITE_POWER_OPEN") === "1") power.open()
        Quickshell.execDetached(["mkdir", "-p", Quickshell.env("HOME") + "/.config/iolite"])
    }

    SocketServer {
        active: true
        path: Quickshell.env("XDG_RUNTIME_DIR") + "/iolite-shell.sock"
        handler: Socket {
            parser: SplitParser { onRead: line => root.command(line) }
        }
    }

    IpcHandler {
        target: "shell"
        function home(): void { root.command("home") }
        function recents(): void { root.command("recents") }
        function quick(): void { root.command("quick") }
        function drawer(): void { root.command("drawer") }
        function power(): void { root.command("power") }
        function back(): void { root.command("back") }
        function powerRestart(): void { root.command("power"); power.level = "restart" }
        // start an app by desktop id, the same way the drawer does
        function launch(id: string): void {
            const e = DesktopEntries.heuristicLookup(id)
            if (e) e.execute()
        }
    }

    NotificationServer {
        id: notifications
        keepOnReload: false
        actionsSupported: true
        imageSupported: true
        bodyMarkupSupported: false
        persistenceSupported: true
        onNotification: n => {
            n.tracked = true
            if (!root.quickOpen)
                toasts.show(n)
        }
    }

    PowerMenu { id: power }

    Home { shell: root }
    Bar { shell: root; notifications: notifications }
    QuickSettings { shell: root; notifications: notifications }
    Toasts { id: toasts; shell: root }
}
