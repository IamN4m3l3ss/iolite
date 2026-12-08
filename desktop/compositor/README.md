# iolite-wm

The iolite compositor for the Galaxy Note10+ (d2s): wlroots 0.20, C, about 2500 lines
with comments. Apps run full screen, one at a time; the shell (gestures, home,
switching, the look) lives in `src/shell.c`.

## Layout

| file | what |
|---|---|
| `src/shell.c` | **the shell: make this yours.** Hooks for touch, keys, app map/unmap, panel size |
| `src/shell.h` | the hook contract the core calls |
| `src/view.c` | app windows: full-screen policy, focus order, popups |
| `src/layer.c` | layer-shell clients (bars, keyboards, wallpapers as separate programs), exclusive zones |
| `src/input.c` | touch routing (shell first, then the surface under the finger), keys, optional pointer |
| `src/output.c` | the panel: mode, scale, frame loop, `IOLITE_DEBUG_FPS` |
| `src/main.c` | setup, protocols, `spawn()` |
| `dist/iolite-wm.service` | runs it as `alarm` in a logind session on tty1 |

Scene stacking (bottom to top, `enum iol_layer`): layer-shell background,
**shell back** (wallpaper/home), layer-shell bottom, apps, layer-shell top,
layer-shell overlay, **shell front** (gesture feedback, switcher).

## Develop

Edit on the PC; the phone builds natively.

    ./dev.sh          # sync, build on the phone, install /usr/local/bin/iolite-wm
    ./dev.sh run      # ... and restart the service, follow the log
    ./dev.sh log      # follow the log

On the phone: `systemctl start|stop iolite-wm` (stopping it does not bring the
old status screen back: `systemctl start iolite-screen`). It is not enabled at
boot yet: `systemctl enable iolite-wm` when it should be the default.

Options: `-s CMD` (repeatable) runs apps at start, `-S SCALE` or `IOLITE_SCALE`
(default 3: the 1440x3040 panel is 480x1013 logical), `-d` debug log.
It starts on the home screen; `IOLITE_START=foot` opens an app at start.
Local overrides go in `/etc/iolite-wm.env` on the phone (`IOLITE_START`,
`IOLITE_SCALE`, `PAN_MESA_DEBUG`, `WLR_*`).

Gestures (shell.c), on the pill at the bottom (the strip under it is the
shell's; apps and the keyboard sit above it):
- quick flick up = home; longer, slower swipe up (pill turns light) = running apps
- sideways along the bar = previous / older app
- tap = on-screen keyboard (wvkbd, started hidden)

The shell is `../shell/iolite-shell` (Quickshell): status bar, quick settings
(tap the bar), notifications, home, app drawer, running apps. The compositor
starts it and, on the gestures above, hides the apps and writes `home` or
`recents` to `$XDG_RUNTIME_DIR/iolite-shell.sock` (restarting the shell if
the socket is dead). Home: clock and a dock (`~/.config/iolite/home-dock`,
desktop ids one per line, long press in the drawer pins); swipe up = drawer,
which lists installed apps live (DesktopEntries). Running apps: tap a card to
switch, fling it up to close. `~/.config/iolite/home-hidden` leaves apps out.
`iolite-shell home|drawer|recents|quick` drives it from a shell.
Settings (Wi-Fi via NetworkManager+iwd, Bluetooth, display, battery, about)
is `../shell/settings`: `iolite-settings [page]`.

## The display

The panel is simpledrm (the bootloader's framebuffer): one XRGB8888 plane,
no vsync, brightness or blanking. wlroots renders on the GPU (panfrost; Mesa
picks it for `card0` through GBM) and simpledrm copies each frame to the
panel. Expect some tearing until a real display driver (DECON) exists; the
compositor will not need to change for that.

## Not there yet

- automatic keyboard show/hide: needs `text-input-v3` + `input-method-v2` (wlroots has both);
  today the bar tap toggles wvkbd, which types through `virtual-keyboard-v1`
- screen off / brightness / idle (needs the display driver; the shell can fake "off" with a black rect)
- rotation, xdg-decoration, XWayland, session lock

## Where this is going (2026-12-07)

- **Compositor stays C**: iolite-wm on wlroots 0.20 + scenefx (blur,
  rounded corners, shadows). No Smithay rewrite.
- **Shell in Quickshell/QML**: status bar, home, app drawer, running apps,
  quick panel: `../shell/iolite-shell` (in place since 2026-12-08).
- **Rust** for the on-screen keyboard (wvkbd is the stopgap) and
  background services.
- Look: Caelestia-like desktop shell, not basic mobile. The panel's
  top-right corner is physically damaged: keep UI out of it.

Order: real display driver first (exynos9825-decon, see ../BRINGUP.md),
then the Quickshell shell, then shared Matugen theming for the shell and
all our Qt apps (check whether qtengine is the right tool), then a Qt/QML
task manager (CPU, RAM, GPU, processes with kill, battery/thermals).
