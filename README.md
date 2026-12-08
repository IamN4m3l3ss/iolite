# iolite

Arch Linux ARM on a mainline kernel for the Samsung Galaxy Note10+ (SM-N975F,
"d2s", Exynos 9825), with its own desktop: a wlroots/scenefx compositor and,
next, a Quickshell shell.

Status, findings and the full bring-up log: [`docs/BRINGUP.md`](docs/BRINGUP.md).

## Layout

The repo is grouped by layer, from the hardware up:

| Path | What |
|---|---|
| `platform/kernel/` | Linux 7.2 patch series (DT, UFS guard, display driver, GPU fixes) + `.config` |
| `platform/bootloader/` | uniLoader patch series (the shim S-Boot boots) |
| `platform/boot/` | BOOT image build (`build.sh`), initramfs, boot menu, splash |
| `platform/flasher/` | RECOVERY "flasher": stock 4.14 kernel + our init for flashing over USB |
| `platform/tools/` | on-phone debug tools (register reads, framebuffer viewer, ...) |
| `system/rootfs/` | Arch root: build script and overlay (units, snapshot hook) |
| `desktop/compositor/` | iolite-wm: the compositor (C, wlroots 0.20 + scenefx) |
| `desktop/shell/` | Quickshell: iolite-shell (bar, quick settings, notifications, home, drawer, running apps), Settings, power menu |
| `desktop/apps/` | iolite-ui (status/performance screen) |
| `dev/` | PC-side: ssh/serial/telnet helpers, flashing, patch export |
| `docs/` | bring-up log, device recon, Wi-Fi plan |
| `third_party/` | vendored headers shared by the boot menu and desktop (stb_truetype) |

Planned: `system/services/` (Rust daemons), `desktop/keyboard/` (Rust
on-screen keyboard), `desktop/theme/` (Matugen theming for the shell and apps).

## Workspace

The repo expects sibling folders (see `dev/env.sh`, every path can be overridden):

    note10/
    ├── iolite/    this repo
    ├── src/       linux-d2s, uniLoader, uniLoader-d2s working trees
    ├── ref/       reference clones (Samsung kernel, community drivers, Mesa)
    ├── build/     kernel objects and images (build/out)
    ├── dl/        busybox, Arch Linux ARM tarball
    └── private/   stock images, backups, recon dumps, logs (never published)

Setting up `src/`: see `platform/kernel/README.md` and `platform/bootloader/README.md`.

## Everyday commands

    platform/boot/build.sh                          # kernel + initramfs + BOOT image -> ../build/out
    dev/ssh.sh 'systemctl reboot --reboot-argument=recovery'
    dev/flash-net.sh boot ../build/out/boot-d2s.img --reboot
    desktop/dev.sh run                              # build the desktop on the phone, restart it

Safety rules (which partitions may be written, panel commands never sent) are
at the top of `docs/BRINGUP.md`.

## Licenses

Kernel and uniLoader patches: GPL-2.0, as their projects. The desktop
(`desktop/`) is MIT, as declared in its meson project.
