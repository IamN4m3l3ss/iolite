# Iolite.Theme

One QML module for the colours, type and spacing of every iolite Qt app and
(later) the Quickshell shell. Installed to `/usr/local/share/iolite/qml`;
apps add that import path and `import Iolite.Theme`.

Colours use Material 3 role names with an `m3` prefix (`Theme.m3onSurface`; QML would
read `onSurface` as a signal handler), so Matugen output maps onto them 1:1.
`~/.config/iolite/colors.json` (an object of role -> "#rrggbb") overrides the
built-in dark palette; Matugen will write that file from the wallpaper.
Reading it needs `QML_XHR_ALLOW_FILE_READ=1` in the app's environment.

Layout facts every app must respect (d2s, this panel):
- the compositor keeps the top 130 panel px (camera) out of app windows;
- the panel is dead in the top-right corner down to panel y ~240, which is the
  first ~37 logical px of a window at scale 3, x > ~417: keep
  `Theme.deadCornerWidth` x `Theme.deadCornerHeight` at the window's top-right empty.
