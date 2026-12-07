import QtQuick
import Iolite.Theme

// History graph: newest sample at the right. values (and optional values2)
// are arrays; maxValue 0 scales to the largest sample.
Canvas {
    id: g
    property var values: []
    property var values2: []
    property int length: 60
    property real maxValue: 1
    property color color: Theme.m3primary
    property color color2: Theme.m3secondary

    implicitHeight: 84
    antialiasing: true
    onValuesChanged: requestPaint()
    onValues2Changed: requestPaint()
    onWidthChanged: requestPaint()
    onColorChanged: requestPaint()

    function scaleMax() {
        if (maxValue > 0) return maxValue
        let m = 0
        for (const v of values) m = Math.max(m, v)
        for (const v of values2) m = Math.max(m, v)
        return m > 0 ? m * 1.15 : 1
    }

    function series(ctx, vals, c, max) {
        if (!vals || vals.length < 2) return
        const step = width / (length - 1)
        const x0 = width - (vals.length - 1) * step
        const y = v => height - 1 - Math.min(v / max, 1) * (height - 2)
        ctx.beginPath()
        ctx.moveTo(x0, height)
        for (let i = 0; i < vals.length; i++) ctx.lineTo(x0 + i * step, y(vals[i]))
        ctx.lineTo(width, height)
        ctx.closePath()
        const grad = ctx.createLinearGradient(0, 0, 0, height)
        grad.addColorStop(0, Qt.rgba(c.r, c.g, c.b, 0.35))
        grad.addColorStop(1, Qt.rgba(c.r, c.g, c.b, 0.02))
        ctx.fillStyle = grad
        ctx.fill()
        ctx.beginPath()
        for (let i = 0; i < vals.length; i++) {
            if (i === 0) ctx.moveTo(x0, y(vals[0]))
            else ctx.lineTo(x0 + i * step, y(vals[i]))
        }
        ctx.strokeStyle = c
        ctx.lineWidth = 2
        ctx.lineJoin = "round"
        ctx.stroke()
    }

    onPaint: {
        const ctx = getContext("2d")
        ctx.reset()
        ctx.strokeStyle = Theme.m3outlineVariant
        ctx.lineWidth = 1
        for (let i = 1; i < 4; i++) {
            const yy = Math.round(height * i / 4) + 0.5
            ctx.beginPath(); ctx.moveTo(0, yy); ctx.lineTo(width, yy); ctx.stroke()
        }
        const max = scaleMax()
        series(ctx, values2, color2, max)
        series(ctx, values, color, max)
    }
}
