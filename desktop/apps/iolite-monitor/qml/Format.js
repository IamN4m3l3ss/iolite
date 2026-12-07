.pragma library

function bytes(b) {
    if (b === undefined || b < 0) return "–"
    const u = ["B", "KB", "MB", "GB", "TB"]
    let i = 0
    while (b >= 1000 && i < u.length - 1) { b /= 1024; i++ }
    return (b >= 100 || i === 0 ? Math.round(b) : b.toFixed(1)) + " " + u[i]
}

function rate(b) { return bytes(b) + "/s" }

function percent(x) {
    if (x === undefined || x < 0) return "–"
    return Math.round(x * 100) + "%"
}

function duration(s) {
    s = Math.max(0, Math.floor(s))
    const d = Math.floor(s / 86400), h = Math.floor(s % 86400 / 3600), m = Math.floor(s % 3600 / 60)
    if (d) return d + " d " + h + " h"
    if (h) return h + " h " + m + " min"
    if (m) return m + " min"
    return s + " s"
}
