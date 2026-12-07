import QtQuick
import Iolite.Monitor
import Iolite.Theme

// History graph: newest sample at the right. values (and optional values2)
// are sample lists; maxValue 0 scales to the largest sample. Built in C++
// (HistoryGraph, scene graph): nothing per sample runs in JavaScript.
HistoryGraph {
    implicitHeight: 84
    color: Theme.m3primary
    color2: Theme.m3secondary
    gridColor: Theme.alpha(Theme.m3outline, 0.5)
    gridLines: 0
    lineWidth: 2.5
}
