pragma Singleton
import QtQuick
import Quickshell
import Quickshell.Io

// Phone state shared by the shell and Settings: battery, charger, screen
// brightness, the on-screen keyboard and app launching. Polls sysfs (it
// sends no change events) every few seconds.
Singleton {
    // IOLITE_ANIM_SLOW=8 stretches shell animations 8x (capturing them for checks)
    readonly property real slow: Math.max(1, Number(Quickshell.env("IOLITE_ANIM_SLOW") || 1))
    id: sys

    readonly property string batteryDir: "/sys/class/power_supply/max170xx_battery/"
    readonly property string chargerDir: "/sys/class/power_supply/max77705-charger/"
    readonly property string usbcDir: "/sys/class/power_supply/max77705-usbc/"
    readonly property string backlightDir: "/sys/class/backlight/panel/"

    // battery
    property int battery: -1                  // percent
    property string chargerStatus: ""         // Charging, Discharging, Full, Not charging
    property bool pluggedIn: false
    readonly property bool charging: chargerStatus === "Charging"
    property var batteryInfo: ({ bat: {}, chg: {}, usb: {} })   // for Settings

    // brightness 0..1
    property real brightness: 0.4
    property int maxBrightness: 255
    readonly property real minBrightness: 0.02

    function setBrightness(v) {
        v = Math.max(minBrightness, Math.min(1, v))
        brightness = v
        brightnessFile.setText(String(Math.round(v * maxBrightness)))
    }

    // keyboard: wvkbd shows on SIGUSR2, hides on SIGUSR1
    function showKeyboard() { Quickshell.execDetached(["pkill", "-USR2", "-x", "wvkbd-mobintl"]) }
    function hideKeyboard() { Quickshell.execDetached(["pkill", "-USR1", "-x", "wvkbd-mobintl"]) }
    function toggleKeyboard() { Quickshell.execDetached(["sh", "-c", "pkill -RTMIN -x wvkbd-mobintl || exec wvkbd-mobintl"]) }

    function run(cmd) { Quickshell.execDetached(cmd) }
    function openSettings(page) { Quickshell.execDetached(["iolite-settings"].concat(page ? [page] : [])) }

    function readAll() {
        capacity.reload(); status.reload(); online.reload(); brightnessFile.reload()
    }

    Timer {
        interval: 5000
        running: true
        repeat: true
        triggeredOnStart: true
        onTriggered: sys.readAll()
    }

    FileView {
        id: capacity
        path: sys.batteryDir + "capacity"
        printErrors: false
        onLoaded: sys.battery = parseInt(text())
    }
    FileView {
        id: status
        path: sys.chargerDir + "status"
        printErrors: false
        onLoaded: sys.chargerStatus = text().trim()
    }
    FileView {
        id: online
        path: sys.usbcDir + "online"
        printErrors: false
        onLoaded: sys.pluggedIn = text().trim() === "1"
    }
    FileView {
        id: brightnessFile
        path: sys.backlightDir + "brightness"
        atomicWrites: false
        printErrors: false
        onLoaded: sys.brightness = parseInt(text()) / sys.maxBrightness
    }
    FileView {
        path: sys.backlightDir + "max_brightness"
        printErrors: false
        onLoaded: sys.maxBrightness = parseInt(text()) || 255
    }

    // every attribute of the battery ("bat"), charger ("chg") and USB-C
    // port ("usb"): { bat: { CAPACITY: "85", ... }, ... }
    function refreshBatteryInfo() { uevents.running = true }
    Process {
        id: uevents
        command: ["sh", "-c", "for s in bat:" + sys.batteryDir + " chg:" + sys.chargerDir + " usb:" + sys.usbcDir +
                  "; do echo \"@${s%%:*}\"; cat \"${s#*:}uevent\"; done"]
        stdout: StdioCollector {
            onStreamFinished: {
                const o = { bat: {}, chg: {}, usb: {} }
                let cur = o.bat
                for (const line of text.split("\n")) {
                    if (line.startsWith("@")) {
                        cur = o[line.slice(1)] ?? {}
                        continue
                    }
                    const i = line.indexOf("=")
                    if (i > 0)
                        cur[line.slice(0, i).replace(/^POWER_SUPPLY_/, "")] = line.slice(i + 1)
                }
                sys.batteryInfo = o
            }
        }
    }
}
