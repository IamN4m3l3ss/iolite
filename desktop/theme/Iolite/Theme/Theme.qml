pragma Singleton
import QtQuick
import QtCore

// iolite design tokens. Colours are Material 3 roles (what Matugen generates)
// with an "m3" prefix: QML reads a property named onSurface as a signal
// handler. ~/.config/iolite/colors.json overrides any of them; its keys may be
// onSurface, on_surface (Matugen) or m3onSurface.
QtObject {
    id: theme

    // --- colours (dark default: iolite violet on near-black) ---
    property color m3background: "#0a0b0e"
    property color m3surface: "#0f1014"
    property color m3surfaceContainerLow: "#15161b"
    property color m3surfaceContainer: "#1b1c23"
    property color m3surfaceContainerHigh: "#24252e"
    property color m3surfaceContainerHighest: "#2e2f3a"
    property color m3onSurface: "#e9e6df"
    property color m3onSurfaceVariant: "#9b9aa6"
    property color m3outline: "#3a3b46"
    property color m3outlineVariant: "#26272f"
    property color m3primary: "#7b6cf0"
    property color m3onPrimary: "#ffffff"
    property color m3primaryContainer: "#2e2763"
    property color m3onPrimaryContainer: "#d9d3ff"
    property color m3secondary: "#4fc1b0"
    property color m3onSecondary: "#00201c"
    property color m3secondaryContainer: "#163d38"
    property color m3tertiary: "#e6a65d"
    property color m3onTertiary: "#2a1700"
    property color m3tertiaryContainer: "#45300f"
    property color m3error: "#ef6b6b"
    property color m3onError: "#2d0000"
    property color m3errorContainer: "#4d1717"

    // --- type ---
    property string fontFamily: "Inter"                 // inter-font
    property string monoFamily: "JetBrains Mono"        // ttf-jetbrains-mono
    // sized for a 480 px wide phone held at arm's length
    property int fontLabel: 12          // chips, captions, units
    property int fontSmall: 13          // supporting text
    property int fontBody: 15           // default reading size
    property int fontBodyLarge: 17
    property int fontTitle: 18          // list item titles, card titles
    property int fontTitleLarge: 22     // sheet / dialog titles
    property int fontHeadline: 28       // collapsed page titles, hero numbers
    property int fontDisplay: 40        // large page titles

    // --- shape and spacing (logical px) ---
    property int radiusSmall: 8
    property int radius: 16
    property int radiusLarge: 24
    property int radiusCard: 28     // cards, drawers
    property int radiusInner: 18    // tiles inside a card
    property int gap: 8
    property int pad: 16
    // spacing scale: use these, not ad-hoc numbers
    property int s1: 4
    property int s2: 8
    property int s3: 12
    property int s4: 16
    property int s5: 20
    property int s6: 24
    property int s8: 32
    property int touch: 48          // minimum touch target (~9 mm on d2s)
    property int rowHeight: 64      // one-line list item; two lines grow from here
    property int edgeGesture: 22    // screen-edge strip the back gesture owns

    // --- motion ---
    property int durationShort: 120
    property int duration: 220
    property int durationLong: 300

    // --- this panel: dead pixels at a window's top-right ---
    property int deadCornerWidth: 64
    property int deadCornerHeight: 40

    function alpha(c, a) { return Qt.rgba(c.r, c.g, c.b, a) }

    function load() {
        const url = StandardPaths.writableLocation(StandardPaths.ConfigLocation) + "/iolite/colors.json"
        const xhr = new XMLHttpRequest()
        try {
            xhr.open("GET", url, false)
            xhr.send()
            if (!xhr.responseText)
                return
            const o = JSON.parse(xhr.responseText)
            for (const k in o) {
                if (typeof o[k] !== "string")
                    continue
                let name = k.replace(/^m3/, "").replace(/_([a-z])/g, (m, c) => c.toUpperCase())
                name = "m3" + name
                if (name in theme)
                    theme[name] = o[k]
            }
        } catch (e) {
            // no file, or not readable: keep the defaults
        }
    }

    Component.onCompleted: load()
}
