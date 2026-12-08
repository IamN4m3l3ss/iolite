# d2s mainline bring-up log

> Paths are relative to the iolite repo root; `../src`, `../build`, `../ref` and
> `../private` are the workspace folders next to it (see the README). Entries before
> 2026-12-07 were written with the old flat layout and have been rewritten.

## Current layout (since 2026-12-05 17:40) — project name: **PenGuin**

| Slot | Contents | How to boot it |
|---|---|---|
| **BOOT** (sda14) | uniLoader + mainline 7.2-rc7 (`d2s-m2`) + initramfs (`../build/out/boot-d2s.img`): blue PenGuin splash, USB gadget, then **Arch Linux ARM root over NBD** from the PC (`switch_root` into systemd). Without the NBD server it stays in the busybox rescue shell. | normal power-on / `reboot` |
| **RECOVERY** (sda15) | **PenGuin flasher**: Samsung stock 4.14 kernel (from the BOOT backup) + busybox init (`platform/flasher/init`, `platform/flasher/build.sh` → `../build/out/flasher-recovery.img`). No Android, mounts nothing. Ready in ~15 s: 3 buzzes + 3 camera-LED flashes. | power off, hold **Vol-Up + Power** (USB in) |
| everything else | untouched (Android system/vendor/userdata still on UFS, unused) | |

Backups: `../private/backups/n10bk/` (stock boot, recovery, misc, EFS, …). Rooted Android can be restored to RECOVERY with `../build/out/android-in-recovery.img` via Heimdall if ever needed.

## Iteration loop

1. `platform/boot/build.sh` (or `SKIP_KERNEL=1 platform/boot/build.sh`) → `../build/out/boot-d2s.img`. Recovery: `platform/flasher/build.sh`.
2. Power off (from Arch: `poweroff`; else hold Vol-Down+Power), then **Vol-Up + Power** → flasher (wait for the 3 buzzes).
3. `dev/flash-net.sh boot ../build/out/boot-d2s.img --reboot` (streams over USB, sha256 on the phone, writes only boot/recovery identified by PARTNAME, reads back; long buzz = verified).
4. PC side for Arch (after a PC reboot, start it again): `nbd-server -C ~/note10-rootfs/nbd-server.conf` (image `~/note10-rootfs/arch-d2s.img`, built by `system/rootfs/build-rootfs.sh`). Then `ssh root@172.16.42.1`. NetworkManager `d2s-usb` (shared) gives NAT+DNS; ufw allows `enp0s20f0u10`.
5. Shells: `dev/ssh.sh` (Arch, root, known_hosts in `../private/state/`), `dev/serlogin.py` (Arch serial getty, root/root), `dev/rsh.py` (telnet, flasher/rescue), `dev/sersh.py` (`/dev/ttyACM0`; udev rule `/etc/udev/rules.d/70-d2s-phone.rules` makes it 0666).

## Rules learned the hard way

- **Never `adb reboot recovery`.** It writes `boot-recovery` into `misc`, and only a real recovery clears it, so the phone keeps booting that slot. If it happens: Download mode, `heimdall flash --RECOVERY ../private/backups/n10bk/recovery.img --no-reboot` (Grimler heimdall 2.2.2), stock recovery, "Reboot system now". The first Heimdall attempt ended with "Failed to receive session end confirmation" and the write did **not** stick; `--no-reboot` gave a clean exit.
- `adb shell su -c "a; b"` runs only `a` as root. Push a script and run `su -c 'sh script'`.
- Samsung 4.14 without Android: `tz_worker` threads wait forever for tzdaemon and `HUNG_TASK_PANIC=y` resets the phone after ~240 s. The flasher sets `hung_task_panic=0` first thing.
- Samsung 4.14 DECON: `write()` to `/dev/fb0` gives ENODEV and **closing fb0 turns the panel off**. Never open fb0 in the flasher. A real recovery screen needs the S3CFB_WIN_CONFIG ioctl (HWC-style) — TODO.
- Samsung 4.14 names the NCM netdev `ncm0`, not `usb0`: read `functions/ncm.usb0/ifname`.
- busybox `nc -l` started from a telnet one-shot dies with the session: start it with `setsid … </dev/null &` and `sleep 1` before exiting. busybox `sleep` has no fractions (use `usleep`).
- busybox `nbd-client` returns before the device is usable: wait for `/sys/block/nbd0/size` > 0 and a successful read before mounting.
- Kill every initramfs background loop before `switch_root`, or it spins on "sleep: not found" over the console.
- Download-mode status: OEM LOCK OFF(U), FRP OFF, no KG line, so custom binaries are accepted. Do not rely on Heimdall auto-reboot.

## Fixes vs Eithan 796981b (local commit on `d2s-m2`)

1. **Vendor reserved-memory** (uH el2_code @0x86fff000, el2_earlymem @0xa_fc800000 (12 GB), secure_camera, ECT, modem, dss…). With this, `mm_core_init` completes and the kernel reaches userspace. Laurence's d2s stalls/resets there without it.
2. **PSCI**: `arm,psci` (0.1) + `method = "smc"` + vendor IDs (cpu_on 0xc4000003). With `psci-0.2`/`hvc` the call lands in uH, so the version is garbage and every CPU_ON returns -22. Now 8/8 CPUs.
3. UFS disabled in DT, and `SCSI_UFS_EXYNOS` is off in config (safety). USB gadget is built in. `panic=0 d2s_wdt=0 nokaslr fbcon=font:TER16x32`.

## Boot results

| Boot | Result |
|---|---|
| 1 (recovery slot, 16:48) | userspace in ~55 s, 11.43 GiB RAM, USB NCM+ACM OK, **1 CPU** (PSCI via hvc) |
| 3 (BOOT slot, 17:08) | userspace in ~50 s, **8 CPUs** |
| 6 (BOOT slot, 17:40) | **Arch Linux ARM over NBD: systemd `running` ~60 s after reboot**, ssh, internet via PC NAT, NTP synced, `pacman -Sy` OK (`DisableSandbox` until Landlock is in the kernel; queued in `bringup.config`) |

Open issues: max77705-muic probe -EIO (USB works anyway); hsi2c_10 (touch @0x48) tx timeouts (touch not powered); earlyfb ioremap WARN (ioremap of RAM). No UFS, PCIe, Wi-Fi, display driver (simplefb only).

## UFS (started 2026-12-05 ~18:00)

Kernel commit `3cbef9fef` on `d2s-m2`: Laurence's PRDT length fix (16*N+16 with the 128-byte FMP stride) + **`ufshcd.d2s_readonly` write guard (default Y)**: only read-only SCSI opcodes reach the device (others complete with DATA PROTECT), descriptor writes refused, attribute writes refused except wExceptionEventControl, flag changes refused except fDeviceInit (so fPermanentWPEn & co can't be set). `CONFIG_SCSI_UFS_BSG` off (no raw UPIU/RPMB path). `ufs_0`/`ufs_0_phy` re-enabled in the DT. Image `boot-d2s.img` efc04ff3 (also has Landlock).
Gate test: `dev/ufs-readtest.sh` (compares mainline reads with the Samsung-kernel backups of sdb..sde and sda head, and with the images in boot/recovery; repeatability, idle/hibern8). **First result (boot 18:00, kernel 3cbef9fef, `../private/bringup/ufs-boot1-dmesg.txt`, `../private/bringup/ufs-readtest-1.txt`):**
- Link + device OK: HS G3 2-lane, all 5 LUNs (sda 477 GiB, sdb/sdc 4 MiB, sdd/sde 8 MiB; boot LUNs report Write Protect on). Guard active (`d2s_readonly=Y`), refused bkops CLEAR_FLAG and bActiveICCLevel write (non-fatal). Nothing written.
- **Data reads work at first**: at 23.9 s the partition scan read the GPT (`sda: sda1 … sda2x`, `sdd: sdd1`). First evidence of mainline UFS reads on d2s.
- At ~24 s an `INQUIRY` EVPD (CDB `12 01 00 00 24 00`) to sde never completes → 30 s timeout → `ufshcd_abort` at 54.3 s → error handler / host reset → **after that every READ fails with DID_ERROR (hostbyte 0x07)**. All reads from the read test failed.
- So two bugs: (a) that INQUIRY-VPD hang (check small data-in transfers: 36 bytes, PRDT/byte-granular length, alignment); (b) host reset / re-init path does not restore a working link (compare with Samsung 4.14 `exynos_ufs` reset + PHY recalibration).
- Next experiments: `scsi_mod.scan=none`-style avoidance or `sd`/udev VPD probing off to see if reads keep working without the hang; dump UTRD/PRDT for the hanging tag; test single vs multi-segment reads early (before 54 s).
Reboot-to-flasher idea: mainline writes `boot-recovery` into misc (needs a narrow guard exception for misc only), flasher clears it at start.

## Power, reboot modes, screens (2026-12-05 late)

- **Power-off works** (kernel `b53bddc54`): `syscon-poweroff` PMU 0x30c bit 8 → 0 (PS_HOLD), from disassembling Samsung's `sec_power_off` (`../private/bringup/dis-*.txt`, tool `platform/tools/disfn.py`). Stays off even with USB connected.
- **`systemctl reboot --reboot-argument=recovery`** → flasher: `syscon-reboot-mode` INFORM3 (0x80c) = 0x12345674 (normal 0x12345670, download 0x12345671), from `sec_reboot`. A second reboot-mode node (INFORM2 'N' marker) can't register on 7.2 (sysfs name clash) and isn't needed.
- Samsung's own power-off reboots into charging mode when a charger is connected (INFORM3=0x12345670 + sw reset).
- Project name **iolite** (violet ring mark; design + name in `platform/boot/splash/make-splash.py`).
  - Flasher: `tools/fbsplash` (static) mmaps Samsung DECON fb0 + FBIOPAN_DISPLAY and stays open (write() → ENODEV; closing fb0 blanks the panel). Draws RECOVERY at start.
  - Mainline: uniLoader draws the BOOTING screen from a run-length table (`../src/uniLoader-d2s/board/samsung/d2s_splash.h`, generated by build.sh) and no longer has a text console; kernel uses `fbcon=map:1` (no fb console). Debug output: serial/pstore/dmesg.
  - Arch: `iolite-screen.service` (from `system/rootfs/overlay/`) draws READY / SHUTTING DOWN.

## GPU (2026-12-06, in progress)

- `bringup.config`: `EXYNOS9820_G3D_PD=y` (Eithan's G3D power-domain driver), `DRM_PANFROST=y`, `DRM_SIMPLEDRM=y` (FB_SIMPLE off; /dev/fb0 via fbdev emulation). Arch: `mesa 26.3.1`, `mesa-utils`, `glmark2`.
- Probe OK: `mali-g76 id 0x7211 r0p0`, 12 cores (shader_present 0x770077), `renderD128`; `eglinfo -p surfaceless` → OpenGL ES 3.1 / GL 3.1 "Mali-G76 MC12 (Panfrost)".
- **Any real GPU job hard-hangs the phone** (glmark2-es2-drm --off-screen): `GPU_SHAREABILITY_FAULT` (exception 0x88) + unhandled page faults, `AS_ACTIVE bit stuck`, soft/hard reset timeouts, then full lockup (serial dead too). Logs: `../private/bringup/gpu-hang1-pstore.txt` (12 GB), `../private/bringup/gpu-hang2-pstore.txt` (mem=2G).
- Hang 2 (mem=2G): repeated "Unhandled page fault" at GPU VAs ~0x0B288000-0x0B2A9000 (unmapped GPU VAs, the same VA as in hang 1: 0x0B2A2000), then AS_ACTIVE stuck. So the GPU walks to VAs it was never given: suspect page-table walk/format or job descriptors, not physical placement.
- Ruled out: memory above 4 GB (still hangs with `mem=2G`). panfrost's AArch64 memattr values (WB 0x8C-ish / NC 0x4C, SH_MIDGARD_INNER, non-coherent) match Samsung kbase (0x88 impl-def / 0x4C), and kbase is also non-coherent (no `system-coherency` in the stock DT).
- Open suspects: (1) GPU clock/voltage: real clock unknown (dividers left as S-Boot set them; "455 MHz" is a dummy fixed clock), no G3D voltage control (ACPM DVFS); (2) G76 r0p0 errata/quirks that kbase applies and panfrost lacks (JM_CONFIG/SHADER_CONFIG/L2_MMU_CONFIG, IDVS group size); (3) bus/SYSREG_G3D settings (only `SYSREG_G3D_BUS_COMPONENT_DRCG_EN` found in stock CAL names).
- Next: dump GPU_COHERENCY_FEATURES / L2/MMU config at runtime; measure the real G3D clock (CMU_TOP G3D switch divider); compare quirk registers with kbase for tNOx r0p0; then a minimal single-job test instead of glmark2. Vulkan (PanVK, `vulkan-panfrost`) to try once GL jobs run.
- Pending, not yet flashed: DT without `mem=2G` (the flashed BOOT image 3e8ca38e still has `mem=2G`, 1.4 GiB usable); uniLoader splash with 128-bit stores + black background (flashed in 145bb226/3e8ca38e); live status screen `system/rootfs/overlay/usr/local/bin/iolite-status` (+ updated service; needs `python-pillow ttf-dejavu` on Arch, not installed yet).
- Boot slowness: check `systemd-analyze blame`; likely `systemd-networkd-wait-online` (failed unit) delaying multi-user → READY. Disable it.
- Mystery: after a PS_HOLD power-off, the next power-on skipped Samsung's "bootloader unlocked" warning screen. Possibly because ACPM wasn't notified before PS_HOLD (Samsung calls `exynos_acpm_reboot()` first).

## Next

1. Done 2026-12-05: initramfs loop fix, Landlock kernel, `pacman -Syu` (93 pkgs, systemd 262.2). Small: disable `systemd-networkd-wait-online` (fails, usb0 unmanaged); check `/etc/pacman.conf` has no active `DisableSandbox`; PSCI 0.1 has no SYSTEM_OFF, so `poweroff` halts with the screen on (force: Vol-Down+Power).
2. UFS read/write on mainline (Eithan: reads broken; Laurence: PRDT byte-length fix in their notes), then Arch on userdata and drop Android/NBD.
3. Port chiffathefox `bcm4375` (PCIe + brcmfmac), DT from omnipha beyond1lte (identical pins), firmware `nvram.txt_CS01_semco_b1`.
4. **GPU jobs working** (see GPU section), then Vulkan; then **touchscreen** (sec_ts Y771 on hsi2c_10 @0x48: add tsp_io/tsp_avdd supplies from S2MPS19, irq gpa1-0) for the user's own Wayland compositor + shell ("path 1"); then battery, real display driver/GPU (Mali G76 → panfrost), rebase to 7.4. Tell Laurence/Eithan about reserved-memory + PSCI.


## GPU, round 2 (2026-12-06): working, one bug left

**Works**: panfrost + Mesa GLES 3.1, glmark2-es2-drm --off-screen score 563 at
1440x3040, 400 MHz. PanVK (vulkan-panfrost, vulkan-tools) installed, untested.

Fixes (eithan-9825 6f407ac8d):
1. `GPU_COHERENCY_ENABLE` (0x304) resets to 0 = ACE-Lite; panfrost computed
   COHERENCY_NONE but never wrote it -> SHAREABILITY_FAULT + full lockup.
   Now written in panfrost_gpu_init_quirks (logs "coherency: ... reset value 0, set 31").
2. GPU clock was 800 MHz (PLL_SHARED2 / G3D switch div 1) on an unmanaged
   supply -> random garbage (INSTR_INVALID_ENC, random-VA faults). DT now uses
   `cmu_top CLK_DOUT_CMU_G3D_SWITCH` at 400 MHz (switch path offers only 800/400/267/200).

Clock ladder via PLL_G3D (platform/tools/g3dclk.py, needs power/control=on;
CMU_G3D 0x120 bit4 = bus_user -> PLL_G3D, 0x1000 bit0 = 0 -> busd from bus_user):
clean up to 553 MHz, 598 MHz faults (short build scene).

Stock values (flasher, Samsung kbase bv_r32p1, ../private/bringup/stock-gpu-asv-regulators.txt):
ASV MHz->mV: 754 668.75, 650 631.25, 572 612.5, 433 587.5, 377 581.25, 325 556.25,
260/200 550, 156 537.5. G3D supply = `s_vdd_buck1` (S2MPS20 buck1), 537.5 mV idle.
Stock sysfs: /sys/devices/platform/18500000.mali/{asv_table,dvfs_table,power_policy}.
No /dev/mem or debugfs in the stock kernel.

**Open bug**: render-to-texture scenes (desktop, ideas, terrain, refract) give
DATA_INVALID_FAULT / IMPRECISE_FAULT at ANY clock (worse at 200 MHz), so not
voltage. Not THP (panfrost.transparent_hugepage=0 in bootargs, no change; can go).
kbase quirk registers equal panfrost's (JM 0xf0000, SC 0x20000, TILER 0, L2_MMU 0;
disassembly in ../private/bringup/dis-kbase_*.txt). Difference must be kbase G76 r0p0 errata
that panfrost lacks entirely: TMIX_8133, TSIX_1116, TSIX_2033, TNOX_1194,
TTRX_921, GPU2017_1336, TTRX_3464 (plus 9435). Next: read how kbase uses each
(android.googlesource.com kernel/google-modules/gpu android-12.0.0_r0.42,
mali_kbase/{mmu,backend/gpu}/*) and port them, MMU/cache-flush ones first.

Boot-time fixes same day: touch node disabled (unpowered sec_ts stalled 20 s),
UFS init blacklisted (`initcall_blacklist=exynos_ufs_pltform_init`; remove for
UFS work), quiet loglevel, uniLoader identity MMU (f9e327f), masked
mkinitcpio-generate-shutdown-ramfs + serial-getty@ttySAC0, ttyGS0 getty with
TTYReset/TTYVHangup=no (u_serial GS_CLOSE_TIMEOUT stalled PID 1 15 s). The
initramfs now waits for the PC forever (WAITING FOR PC screen). iolite 0.1:
VERSION, /etc/iolite-release, live READY screen via fbsplash.

### GPU fault hunt, round 3 (2026-12-06 evening): parked

Ruled out (per-frame fault rate unchanged, panfrost runtime knobs in
/sys/module/panfrost/parameters/d2s_*): page-table walk caching, FLUSH_MEM vs
FLUSH_PT, GPU-uncached BOs, flush reduction, single core group, GPU always
powered, serialized job slots, pre-job cache clean, RAM limited to 2 GB,
clock 100..553 MHz, THP, AFBC/CRC (PAN_MESA_DEBUG=noafbc,nocrc). Delays only
lower the frame count. Samsung's platform glue (gpexbe_*: LLC aruser/awuser,
smc_notify_power_on/off, coherency feature) is empty stubs on 9825; kbase
kernel errata used: only TTRX_921 (L2 clean before shader power-off) and
GPU2017_1336 (slow clock around L2 power) - neither helps here.
Mesa trace (PAN_MESA_DEBUG=trace,sync) shows a valid job header that the GPU
reported DATA_INVALID on. Visual: black spots in terrain grass, black flicker
in jellyfish (no fault logged).

NEXT LEAD: memory controller (MIF) frequency. omnipha/linux-samsung-s10-exynos9820
(sibling 9820 port, GitHub) needed MIF floors (676..1352 MHz; 572+ MHz GPU needs
1794-2093 MHz MIF) for stability; below them they saw corruption/SIGILL. We do
no MIF DVFS at all. Their tree also has ACPM DVFS clocks (EXYNOS9820_CLK_ACPM_DVFS_G3D)
and G3D voltage via ACPM - worth borrowing. Stock full kallsyms:
../private/bringup/stock414-kallsyms-full.txt (KASLR: _text differs per boot, use that file's _text).

Tools: platform/tools/fbview/view.sh = live panel viewer on the PC (fbgrab reads
0xca000000 via /dev/mem). On-panel GL: MESA_LOADER_DRIVER_OVERRIDE=rockchip
glmark2-es2-drm --visual-config a=0 (simpledrm takes XRGB8888 only).

### Touch, round 1 (2026-12-06 evening)
- hsi2c_10 (0x104b0000) is USI03 of PERIC0 (SW_CONF = SYSREG_PERIC0+0x101c, stock
  usi_v2_mode "i2c"). It had a fake fixed clock, so CMU_PERIC0 gates were never claimed.
  Now: usi_peric0_03 node (samsung,exynos850-usi) + exynosautov9-hsi2c child with the real
  USI03 IPCLK/PCLK. Still "tx timeout" at probe -> bus lines stuck low.
- Most likely cause: the touch rails are off and the pull-ups hang off tsp_io. Rails:
  S2MPS19 LDO19M (tsp_io 1.8 V) and LDO27M (tsp_avdd 3.0 V), stock dtbo fragment@41,
  "regulator-boot-on". The PMIC is reached through ACPM (acpm_ipc: mailbox 0x15900000,
  SRAM 0x2039000+0x30000, initdata-base 0x7000) or speedy@15970000. Mainline ACPM only
  matches gs101; s2mps19 cell exists in sec-common/sec-acpm but there is no regulator driver.
- Unclaimed gate still off: gout_peric0_usi03_usi_clk (RSTNSYNC) - try claiming it too.
- DO NOT: read MMIO of blocks with gated clocks (bus stall = hard hang), or cat a whole
  syscon regmap in debugfs (hung the phone). /dev/mem refuses driver-claimed regions (SIGBUS).
- Stock DT dumps: ../private/backups/n10bk/dtb.img (base) and dtbo.img (10 board revs).

### iolite-ui (2026-12-06)
desktop/apps/iolite-ui: C, stb_truetype, draws to fb0. Tabs status/performance (cpu total +
per core, memory, gpu busy from panfrost fdinfo, network, temps). Vol keys switch tabs,
taps on the tab bar once a touchscreen exists. Runs as iolite-screen.service.
`iolite-ui --dump f.raw --tab performance` renders a BGRX frame for previews (works on PC).
Phone has no RTC sync: clock set from the PC by hand (date -s @...).

### Touch, round 2 (2026-12-06 late): WORKING
- ACPM: exynos9820-acpm-ipc (SRAM 0x2039000, table +0x7000: 11 channels, chan 2 = PMIC,
  poll mode, mlen 16) + exynos9820-mbox (0x15900000, doorbell INTGR0 +0x8, bit 16+ch).
  Command encoding verified against stock exynos_acpm_write_reg (identical to gs101).
- S2MPS19 regulators readable/writable from Linux (s2mps11.c already had the table; it
  matches the stock kernel's descriptor table). Only ldo19m/ldo27m described in DT.
- sec_ts: the IC stayed in its bootloader because we talked to it right after power-up;
  fixed with 70 ms quiet + dvdd-before-avdd. Probes as sec_touchscreen, 4096x4096.
- Commit fd5d...+1 in eithan-9825 ("d2s: touchscreen works").

### Viewer + flash progress (2026-12-06 late)
- fbgrab --listen 9100: Arch (iolite-fbgrab.service) and flasher (recovery/init) serve the
  panel (row-diff stream, header IOLFB2). PC: platform/tools/fbview/view.sh (Tk, reconnects).
- iolite-flash in the flasher: recv/write/msg with on-panel progress bar; write only
  accepts sda14/sda15. flash-net.sh uses it when present, old path otherwise.

### UFS, round 2 (2026-12-06 night): READS WORK
- Root cause of the "INQUIRY-VPD hang": the UFS_EMBD FMP (inline crypto) clock gate was
  unclaimed, so clk_disable_unused cut it ~1 s after boot; every later UTP command (query or
  SCSI) hung. Probe-time commands worked because they ran before the cleanup. Fix: "fmp" clock
  in the ufs node (+4th freq-table entry). Commit 4cfe94663.
- bootargs: scsi_mod.scan=manual; add LUN 0 with `echo "0 0 0" > /sys/class/scsi_host/host0/scan`.
- Verified read-only: GPT, BOOT/RECOVERY = flashed images, dtb/dtbo/vbmeta/uh = backups
  (param/omr differ: bootloader rewrites them), 2 GiB repeat reads identical, 785 MB/s, 0 errors.
- Guard ufshcd.d2s_readonly still on. Debug: ufshcd_core.d2s_trace=1 logs every command.

### Flasher display (2026-12-06 night)
- Stock DECON reports BGRA but scans out RGBA -> FB_SWAP_RB=1 in recovery/init; fbsplash,
  iolite-flash, fbgrab honour it.
- DECON stops refreshing when a process closes fb0 -> `iolite-flash daemon` owns the screen,
  other modes write /tmp/iolite-progress.
- flash-net.sh timing: ~12 s for a 50 MB image; the phone leaves USB ~1 s after reboot.
  The panel keeps its last frame through S-Boot (~20 s) - that is the "stuck on BOOT OK".

### Arch on UFS userdata - STANDALONE (2026-12-06 night)
- User approved wiping Android userdata. Arch now roots from sda32 (userdata), no PC needed.
- Kernel: ufshcd_core.d2s_rw_window=2412544,122543104 (LUN 0, 4 KiB blocks) = userdata exactly;
  only WRITE(10/16) fully inside pass the guard (commit 91b2c3ed9). Device-level writes
  (bkops, ICC level, descriptors) stay refused - harmless "refused query" lines at boot.
- initramfs try_ufs: scans LUN 0, finds PARTNAME=userdata, refuses unless start/size == window,
  disables discard/write-same in sd sysfs, mounts ext4 rw,noatime,nodiscard, switch_root.
  Falls back to NBD from the PC; `iolite.root=nbd` on the cmdline forces NBD.
- Reflash the root: shrink a copy (e2fsck -f, resize2fs -M), then from the flasher
  `./flash-userdata.sh IMG --reboot` (checks PARTNAME+range, gzip stream, sha readback; ~3 min
  for 5 GB), then on the phone `resize2fs /dev/sda32` (online, ~1 s).
- Verified: 256 MB write/readback after drop_caches, file persists across reboot with
  nbd-server stopped, clean ext4 mount, 0 refused/IO errors, boot 7.3 s (kernel+userspace).
- fstrim/e2scrub timers disabled (UNMAP is refused by the guard).
- ~/note10-rootfs/arch-d2s.img (NBD) is now a STALE copy; the live system is on the phone.
- Flasher: `iolite-flash daemon` keeps the progress bar on screen (user confirmed).

### GPU round 4: ACPM DVFS (2026-12-06 night) - MIF/G3D-voltage lead DISPROVEN
- ACPM DVFS works from mainline (commit after 91b2c3ed9): channel 5, ids = stock cal_id & 0xffff
  (0 MIF, 1 INT, 2-4 CPU CL0-2, 6 DISP, 0xa G3D ...). qlen-1 channels are a single buffer:
  write TX slot 0 + doorbell, reply in RX slot 0 with our seqnum, indices never move.
  FREQ_GET unsupported (reply 0xffff/0). debugfs: /sys/kernel/debug/acpm-dvfs.
- MIF is already high under mainline (S-Boot leaves the 2093 MHz boot level, as stock shows
  before its devfreq boot lock ends): 1 big core reads 20.2 GB/s from DRAM (`mbw`).
  So low MIF is not the cause of the GPU faults. G3D voltage was already unlikely (faults at
  every clock 100..553 MHz, worse at 200).
- A hard hang happened during a fault-heavy glmark2 run right after `set 0 2093000`
  (pstore: GPU page fault "Reason: TODO" READ, then silence). Unclear if related.
  Don't issue MIF changes casually; never try a lower MIF without AP-side prep (stock
  also changes CORE_BUS mux/div 0x1a241028/0x1a241824 and CMU_MIF regs).
- Stock devfreq (flasher): MIF 421..2093 MHz, interactive, boot-locked at 2093.
- pstore console only holds loglevel<4 messages: mark test steps with `echo "<3>..." > /dev/kmsg`.
- flash-net.sh: recv wait fixed (pidof matched the screen daemon -> 45 s stall).

### btrfs root + boot menu (2026-12-06 late night): WORKING
- userdata (sda32) is btrfs (label iolite, UUID 24bf8b18-...): @ (root), @home (/home),
  @snapshots (/.snapshots), top-level iolite/last-req. Mount opts noatime,nodiscard,compress=zstd:1.
  3.6 GB -> 2.0 GB. Migrated from ext4 via NBD boot + tar (numeric owners, xattrs, ACLs);
  staging tar kept at /var/tmp/ud-stage.tar inside the NBD image (~/note10-rootfs/arch-d2s.img).
- Snapshots: `iolite-snap create|list|delete|prune` (system/rootfs/overlay/usr/local/bin), pacman hook
  /etc/pacman.d/hooks/00-iolite-snapshot.hook (before every transaction, keeps 10). Names
  YYYYMMDD-HHMMSS-reason, read-only.
- Flasher (RECOVERY) screen owner is now `iolite-menu flasher` (platform/boot/menu): Start iolite /
  Boot options / Power off + flash progress (iolite-flash msg -> /tmp/iolite-progress). Fonts in /fonts.
  "Boot options" writes "IOLREQ1 <nonce> menu" to the first 4 KiB of the cache partition (stock
  kernel writes it; mainline only reads it and stores handled nonces in userdata iolite/last-req).
- Mainline initramfs: ufs_scan -> boot_request / Vol-Down held / iolite.menu -> boot menu
  (iolite-menu pick): Start iolite, Try a snapshot (overlay on @snapshots/X, tmpfs upper,
  /etc/iolite-session), Roll back (mv @ -> @snapshots/<ts>-before-rollback (ro), snap X -> @),
  Start from PC (NBD), Rescue shell (touch /tmp/menu to return), Restart to flasher, Power off.
  iolite.root=nbd still forces NBD. fbgrab runs in the initramfs too (viewer).
- Tested by the user on the phone: flasher menu, Boot options, Try a snapshot, Roll back (marker
  file gone from @, present in the before-rollback snapshot).
- Flasher reboot stalled ~30 s: stock audio DSP/haptics/VTS request firmware with the user-helper
  fallback (60 s, holds umhelper_sem, kernel_restart -> freeze_processes waits). iolite-menu writes
  -1 to /sys/class/firmware/*/loading before rebooting; init sets timeout 1 for later requests.
- NO RTC: clock starts at the last timesyncd save, NTP fixes it later (jumped +14 min once).
  Initramfs has 1970 time -> rollback names use the timesync/clock mtime of @ (source updated,
  NOT YET FLASHED). Real fix: S2MPS19 RTC over ACPM (rtc-s5m has ACPM support for s2mpg10).
- BOOT image 56.3 / 57.7 MB. Easy 3 MB: build.sh puts the initramfs both in uniLoader and in the
  boot.img ramdisk field (only uniLoader's copy is used). The mainline-in-RECOVERY variant no
  longer fits and is skipped (RECOVERY = flasher).
- Lesson: never edit a bash script while it runs (flash-net.sh broke mid-flash -> no reboot).

### GPU round 5 (2026-12-06 late night): FAULTS FIXED - AArch64 page tables
- Cause of the render-to-texture DATA_INVALID / INSTR_INVALID_ENC / bogus-VA page faults:
  panfrost used the legacy Mali LPAE GPU page-table format. Samsung's kbase (bv_r32p1,
  mmu/backend/mali_kbase_mmu_jm.c) always programs AS_TRANSCFG ADRMODE_AARCH64_4K.
  Fix (eithan-9825 1d2c01d20): "samsung,exynos9825-mali" gets GPU_QUIRK_FORCE_AARCH64_PGTABLE.
  A/B on one boot: legacy 117 faults / 6 runs, AArch64 0 / 11 runs; full glmark2 run clean.
  Log line: "ctx pgtable aarch64-4k transcfg 0x420001c6 memattr 0x8f8f8f8f8c4c8f4c".
- Round 3's "page-table walk caching" test (d2s_ptw_nc) was a no-op: it only acts in the
  AArch64 path, which G76 never took. Knob d2s_aarch64_pt kept (forces it on other compatibles).
- Also ruled out this round: tile-buffer size (Mesa G76 entry 16384/8192 patched to 8192/4096 via
  LD_LIBRARY_PATH copy: no change); RAM corruption by other bus masters (platform/tools/ramwatch:
  16 GB idle + 7 GB under GPU faults, 0 bad words); system stalls (none >0.3 s).
- Kernel-side kbase only uses TTRX_921 + 9435 of the tNOx r0p0 errata; TMIX_8133, TSIX_1116,
  TSIX_2033, TNOX_1194, TTRX_3464 are userspace (DDK) workarounds Mesa doesn't know. Watch
  for them if rendering glitches remain. kbase source: ../ref/kbase-9820 (LineageOS sparse clone).
- glmark2-es2-drm --off-screen at exactly 1440x3040 now fails ("Could not initialize canvas"):
  the panel mode; use 1440x3039. Viewer timeout raised to 20 s (view.py).

## Display driver (2026-12-07): DECON handover, off by default

Mainline (7.2-rc7) has **no** Exynos 9 display support: Exynos DRM covers
DECON 5433/7 only, `samsung-dsim` stops at 7870, no s6e3ha9 panel driver
(only s6e3ha8, Galaxy S9). Nothing on the lists. No backlight IC: AMOLED
brightness is the panel's AOR register (DCS 0xB1).

Ported a community "handover" driver: keeps the pipeline S-Boot leaves
running (DECON0 -> GF0 IDMA -> DSIM0 -> s6e3ha9 davinci2, MIPI command mode,
psr_mode=2, HW TE trigger) and flips by writing the IDMA base address +
shadow update. Kernel commits 23165e655, ff3c25de4 in ../src/linux-d2s:
`drivers/gpu/drm/tiny/exynos9825-decon.c`, DT node `display-controller@19030000`,
256 MiB default CMA below 4 GiB, `CONFIG_DRM_EXYNOS9825_DECON=y`.

Sources (all GPL-2.0, as kernel trees and per the file's SPDX header):
- github.com/Redminote11tech/exynos9820-mainline-android @ 3327d05bfad7
  (2026-12-06), `drivers/gpu/drm/tiny/exynos9820-decon-kms.c` (S10+, s6e3ha9):
  main base. Clone: ../ref/exynos9820-mainline-android (sparse).
- github.com/pulpoff/linux-beyond0lte @ 9fe9e6211e8e (2026-11-29), same file,
  the original (S10e). Clone: ../ref/linux-beyond0lte (sparse).
- Samsung downstream (LineageOS android_kernel_samsung_exynos9820,
  ../ref/lineage-exynos9820): dpu20/cal_9820 registers (match), s6e3ha9
  davinci2 key/AOR tables.
Left out: snapshot/cold restore, AOD, DisplayPort.

Fallback: simpledrm stays built in and drives every boot. The driver probes
only with `exynos9825_decon.enable=1`, and checks the boot pipeline before
evicting simpledrm. Manual test (iolite-wm stopped):
  echo 1 > /sys/module/exynos9825_decon/parameters/enable
  echo 19030000.display-controller > /sys/bus/platform/drivers/exynos9825-decon/bind
Any trouble: reboot (registers are volatile, S-Boot re-inits). iolite-wm
picks its card by driver name (exynos9825-decon, then simpledrm).

Panel commands sent, only these (each sequence re-locks):
- on/off: 9F A5 A5, 29|28, 9F 5A 5A
- brightness: F0 5A 5A, B1 hi lo, F7 03, F0 A5 A5
  (AOR 0x0BC6 dimmest .. 0x0014 brightest, quadratic in 1..255)
Never FC (level-3 key), POC, MTP, MCD or HBM.

Fallback: simpledrm stays built in and is what the initramfs (banner,
boot menu) draws on. The driver probes only with `exynos9825_decon.enable=1`
and checks the boot pipeline before evicting simpledrm.

Live registers (../private/bringup/logs/decon-regs-2026-12-07.txt, simpledrm running):
GLOBAL_CONTROL 0x133 (run + idle), INTERRUPT_ENABLE 0x3011 (frame start/done
on), HW_SW_TRIG 0x1001 (TE trigger, unmasked), BG 1440x3040, DATA_PATH_0
0x00100000 = **window 5** on channel 0, GF0 IN_CON 0x02000000 = IDMA format
code 0 (ARGB8888) for S-Boot's a8r8g8b8 fb, so IDMA codes map 1:1 to DRM
fourccs (the community drivers' R/B swap would be wrong here). Base 0xca000000.
SysMMU dpud0 not read (register clock unproven): stock only enables it when
its DSIM driver probes (iovmm_activate), our kernel has no Exynos IOMMU, and
scanout from CMA physical addresses works, so it is in bypass.

Results (2026-12-07): iolite-wm 60.0 fps, render+commit ~1 ms, commit to
panel 15.8 ms (one frame; simpledrm was ~29 ms of CPU copy + scanout), 0
vblank IRQs while idle (panel self-refresh), brightness 0/40/160/255 and
screen off/on over DSI without errors, fbcon/fbdev updates reach the panel.
Seen on the panel (user, 2026-12-07 17:40): brightness 40/60/100 visibly
changes the screen. The sysfs file is root-only (use `echo N | sudo tee`).
Default since BOOT 93988977: the initramfs binds it in enter_arch
(`display_takeover`); "Start iolite (safe display)" in Boot options (hold
Vol-Down) or `iolite.safedisplay` skips it (/run/iolite-safe-display).
iolite-wm picks its card by driver name (it is card0 once simpledrm is gone).

Known:
- "swiotlb buffer is full" when wlroots tries direct scanout of a client's
  GPU buffer above 4 GiB: harmless fallback to compositing. Proper fix: the
  DPU SysMMU (exynos-iommu v7 + DT version) or reject such imports early.
- (fixed 2026-12-07) the PC viewer showed a stale 0xca000000 once the driver
  flipped to its own buffers. Those live in CMA = RAM, which /dev/mem may not
  map (STRICT_DEVMEM). fbgrab now captures with wlr-screencopy (copy_with_damage:
  a static screen costs 0% CPU, the old /dev/mem reader ~70% of a core) when
  built on the phone (platform/tools/fbview/build-phone.sh), and falls back to
  the decon fbdev (fbcon), then 0xca000000 (initramfs, simpledrm), then fb0 (flasher).
- Brightness is AOR only (quadratic over 0x0BC6..0x0014), not Samsung's
  calibrated gamma per nit level. No HBM.
- Not done: panel sleep (0x10/0x11) + DECON stop for real power saving,
  suspend/resume, cold init.
- Mesa 26.3 panfrost/kmsro segfaults destroying its screen; iolite-wm now
  leaves with _exit() (74be2f1).

## AFBC scanout (2026-12-08)

The GF0 IDMA reads Mali's compressed buffers (AFBC), so iolite-wm's frames
(rendered by panfrost through kmsro into decon dumb buffers) no longer go to
the panel uncompressed. The driver no longer uses the simple-display-pipe
(its plane offers only linear); it has its own plane/CRTC/encoder.

- Registers: IN_CON bit 7 (AFBC_EN), header address in BASE_ADDR_Y and _C,
  SRC_SIZE = full width/height. Nothing selects the AFBC layout.
- **Recovery is required**: the DMA common block (0x19070000, DT reg
  "dma-com") RECOVERY_NUM_CTRL resets to 0x7fffffff, and a frame the decoder
  cannot read then stalls DECON until reboot ("vblank wait timed out", "shadow
  update stuck"). The driver sets it to 663000 (Samsung: ACLK in kHz) and sets
  IDMA_RECOVERY_CTRL; a failed frame then shows IDMA_IRQ bit 22.
- Layouts, tested on the panel with `platform/tools/afbc-test` (run as root
  with iolite-wm stopped; test 0 linear reference, test n = driver candidate n):
  only **16x16 sparse** (0x0800000000000041) is right. YTR: wrong colours, no
  error. Split, 32x8 and tiled (SC): recovery every frame.
  `exynos9825_decon.afbc` (bitmask, default 1) chooses what the plane offers.
- Result while scrolling the Monitor (gpu-probe): GPU busy stays ~21 %
  because devfreq lowers the clock (359 -> 285 MHz average); the work (busy x
  clock) went down 26 %, the compositor's part 32 %.
- Client buffers (Qt picks 32x8 split) are not contiguous, so they are still
  composited, not scanned out directly (needs the DPU SysMMU).

## Boots without the "bootloader unlocked" warning = charger (LPM) boots (2026-12-07)
recon/sboot_log.txt holds two stock S-Boot runs. Both fail AVB ("orange"), but:
- charger plugged into a powered-off phone: `check_pm_status: charger is ok, LPM boot`,
  shows lpm.jpg, never loads svb_orange.jpg, jumps to the kernel at 2.4 s;
- power-key / reset boot: `normal reset, do not enter LPM mode`, shows svb_orange.jpg
  and waits ~10 s (2.16 -> 12.46 s) before booting.
So a phone powered off from Arch and then plugged in boots straight into Arch with no
warning. Not kexec, not a warm reset. Our kernel cannot tell: uniLoader replaces S-Boot's
command line (androidboot.mode=charger is lost; /proc/device-tree/chosen has only ours).
Possible later: have uniLoader pass the charger flag on, and show a charging screen
instead of starting Arch.

## Boot mode passed through + display state on both boot types (2026-12-07)
uniLoader (../src/uniLoader-d2s 29b9748, 5df70ca, 40413e0): S-Boot passes its DTB in x0 at
0x8a000000, inside the range uniLoader relocates itself over (0x89000000..0x8c262000), so
reloc.S copies it to FDT_STASH 0x8c400000 (max 2 MiB; free: above uniLoader's image, bss,
page tables, fdt_buf and stack, below the kernel at 0x90000000, away from the initramfs at
0x84000000) and mmu.c maps that block. patch_dtb() reads it only there and appends
`iolite.bootmode=lpm|fwup|normal|unknown iolite.sboot.{fdt,mode,charging_mode,pwrsrc,reset_reason}`.
First try hung on the splash: the stash was not mapped (MMU on, data abort). Recovered via
Vol-Down+Power, Vol-Up+Power -> flasher.
The initramfs mounts /run (tmpfs, moved into Arch) and writes /run/bootmode; a kmsg line
"d2s: boot mode ..." keeps one record per boot in the journal.

| | reset boot | charger boot (poweroff with USB in) |
|---|---|---|
| /run/bootmode | normal | lpm (androidboot.mode=charger) |
| charging_mode | 0x3030 | 0x3030 (same: not usable to tell them apart) |
| pwrsrc / reset_reason | 0x0000000820000000 / 7 | 0x0000100440010000 / 9 |

exynos9825-decon now checks power first (PMU DPU_STATUS 0x15861e04 bit 0, CMU_TOP
GATE_CLKCMU_DPU_BUS 0x1a242054, CMU_DPU bus/DECON/DMA/DSIM0 gates; manual+0 = forced off)
and refuses otherwise. Both boots: DPU on, top 0x00300000 (manual on), all CMU_DPU gates
0x00200000. Snapshots (../private/bringup/logs/bootstate-reset-2.txt, bootstate-lpm-1.txt) are equal in
every configuration register: run bits, INTERRUPT_ENABLE 0x3011, TE trigger 0x1001, window 5
path, 1440x3040, IDMA IN_CON/base 0xca000000, DSIM config/clock/resolution/TE control. They
differ only in state that changes within a frame: DECON idle bit (0x133 vs 0x113), DSIM link,
MIPI and D-PHY status and a FIFO-empty bit. Read as "the LPM snapshot caught a frame in
transfer"; not proven. Driver takes over on both, iolite-wm runs, vblank IRQs arrive.
Decision: same driver for both, no LPM special case; the power check is the guard.
Brightness S-Boot set is not readable (no DSI read path); the driver sets its own (160).

## Panel check: colours, camera hole, damaged corner (2026-12-07)

Test pattern on the decon fbdev (iolite-wm stopped, `fbsplash measure.bgra`),
read off a photo of the panel:
- Colours right: RED/GREEN/BLUE bars show as labelled (IDMA format 0 =
  ARGB8888 1:1 confirmed). The first 2-3 grey steps (0, 8, 16 of 255) look
  equally black at brightness 160: normal OLED black crush.
- Camera hole: panel x ~675..765, y ~30..115 (centre ~720,72, ~90 px across).
- This phone's panel is dead in the top-right corner: from x ~1290 at the top
  edge, narrowing to the right edge by y ~240; cracks reach left to x ~1250.
- Curved edges: every column is visible; the outer ~20-30 px are squeezed.
- Brightness 40/60/100 seen changing on the panel; `video` group may write
  /sys/class/backlight/panel/{brightness,bl_power} (udev 70-iolite-backlight.rules).

iolite-wm keeps the top 130 panel px out of the apps' area (IOLITE_SAFE_TOP,
0 disables): the camera ends above it. The status bar runs through that strip
around the hole (keep x ~640..800 empty). The dead corner reaches below it
(x > ~1290, y < ~240): our own apps keep that corner clear; IOLITE_SAFE_TOP=260
would keep every app out of it (tried first; the user chose 130).

Safe display checked 2026-12-07: "Start iolite (safe display)" boots to the
desktop on simpledrm (card0 simple-framebuffer, no backlight device, kmsg
"display: safe display, staying on simpledrm").

## Drivers batch 1 + slim kernel (2026-12-07): FLASHED, works

- cpufreq: cpufreq-dt on ACPM DVFS clocks (clk-acpm caches the rate; FREQ_GET is
  unsupported). Live test via /sys/kernel/debug/acpm-dvfs before: loop time scales exactly
  with the requested rate on all 3 clusters (CL1 845 -> 2400 MHz: 4740 -> 1668 ms).
  S-Boot leaves CL0 1053 / CL1 1222 / CL2 1378 MHz; those are the assigned boot rates.
  OPPs: 9820 ECT levels, stock 9825 caps 1950 / 2400 / 2080 (CL2 boost to 2912 left out).
  Stock: CL1 >= 2314 MHz wants MIF 2093 (already the boot level under mainline).
- Thermal: acpm-tmu (ACPM channel 9, polling, no TMU MMIO), zones cpucl0-2, g3d, isp;
  step_wise, CPU throttling from 80/83 C, M4 floor at 96 C, critical 110 C.
- MAX77705 MFD + charger (9820 port's fixed driver: no AICL walk-down, OTG regulator,
  WCIN) + fuel gauge (max17042, rsns 5 mOhm) on the i2c-gpio bus next to the MUIC.
  simple-battery: 4300 mAh, 4.35 V, 2.1 A cap (stock max 3.15 A). IRQ gpa1-6.
- zram: CONFIG_ZRAM + zram-generator, default zram-size = ram, `iolite-zram SIZE|off|default`.
- Kernel trimmed: the config was arm64 defconfig (52 SoC platforms built in). Only
  ARCH_EXYNOS now, plus no ACPI/Xen/KVM/NUMA/hibernation/NFS/MTD/ATA/F2FS/PCIe-Ethernet.
  Image 48.5 -> 26.8 MB, BOOT 56.5 -> 34.7 of 57.7 MB. Removed-symbol lists were checked
  for anything Exynos/Samsung/UFS/USB/btrfs/net-we-use (none).
- Modules are shipped now: build.sh builds them into build/out/modules, dev/install-modules.sh
  puts them in /lib/modules on the phone (depmod, keeps running + new, drops older iolite
  ones). 814 modules / 41 MB. Install BEFORE flashing a new kernel (release = git hash).
- BOOT partition size is fixed by the GPT/PIT: never resize it (outside the flashable set).
  Spare 3.5 MB if ever needed: the boot.img ramdisk field duplicates the initramfs that
  uniLoader already carries.
- Backups: private/backups/boot-before-drivers1.img (the BOOT that ran until now),
  private/backups/boot-drivers1-untrimmed.img (drivers, defconfig-size kernel).
- Results on the phone: schedutil reaches 1950 / 2400 / 2080 MHz under load and idles at
  the lowest level; throttling holds ~81-82 C at full load. 5 thermal zones, battery and
  charger supplies (2.1 A cap, cycles reported), zram 11G. Stock CL2 table goes to 2730
  MHz (we cap at 2080). Fuel gauge capacity was 2.5x low: Samsung's scale is
  2.5 mAh/LSB = rsns 2 mOhm, not 5 (DT fixed, 4175 mAh design; in the next BOOT).

## Power menu + restart targets (2026-12-07)

- Hold power 450 ms: iolite-wm writes "power" to $XDG_RUNTIME_DIR/iolite-shell.sock; the
  menu is part of the shell process since 2026-12-08 (desktop/shell/iolite-shell/PowerMenu.qml,
  one Quickshell process instead of two: 146 -> 124 MB PSS). If the shell isn't running,
  iolite-wm starts it with IOLITE_POWER_OPEN=1. `iolite-power` = `iolite-shell power`.
  IOLITE_ANIM_SLOW=N stretches shell animations N times, to capture them with grim.
  Apps don't get KEY_POWER; logind ignores the power key (logind.conf.d).
- iolite-reboot normal | options | recovery | off, as the user:
  - recovery: logind SetRebootParameter "recovery" -> syscon-reboot-mode INFORM3 (one-shot,
    lands in the flasher). Never the misc partition (`adb reboot recovery` is sticky).
  - options: writes /var/lib/iolite/boot-request ("menu"); the initramfs reads and deletes
    it and shows the iolite boot menu (initramfs change: in the next BOOT).
  - polkit 50-iolite-power.rules: wheel may reboot / power off / set the reboot parameter
    without a prompt (systemctl --reboot-argument writes the file itself = root only).
- Smoothness: fbgrab (PC viewer) captured with wl_shm = a glReadPixels in the compositor,
  ~100 ms frame stalls 15x a second while the viewer was connected. It now asks for a
  linear dmabuf (screencopy v3 + linux-dmabuf, gbm on renderD128): a GPU blit, the CPU
  read happens in fbgrab. Worst frame gap with the viewer on: 105 -> 20 ms.
- iolite-monitor sampled /proc on the UI thread (25-50 ms each second + 15-40 ms each
  1.5 s): sampling now runs on worker threads, graphs are a C++ scene-graph item
  (HistoryGraph), the overview only updates while visible. `--autoscroll=1` measures the
  process list: 60 fps, worst gap ~20 ms. IOLITE_MONITOR_TIMING=1 logs the costs.
- fbgrab keeps the dmabuf path across compositor restarts (only a protocol error turns it
  off); a restart used to drop it to shm for good and bring the stalls back.

## UI direction + iolite-monitor redesign (2026-12-07)

- Look: towards Caelestia / Noctalia shells. Material 3 expressive roles from Iolite.Theme,
  cards (radius 28) with Material Symbols icon badges, tonal tiles inside, connected
  segmented buttons, floating pill navigation, short spring motion (<= 300 ms), no hint text.
- Fonts: Inter (UI, tabular figures for numbers) and JetBrains Mono (inter-font,
  ttf-jetbrains-mono); icons: Material Symbols Rounded (ttf-material-symbols-variable),
  Iolite.Theme MaterialIcon.
- iolite-monitor: bento overview (CPU wide with cluster clocks, arc gauges for GPU and
  memory, sparkline cards), detail views as hero card + stat tiles, process list as one
  rounded group with letter avatars and load bars; scopes My apps / Other users / Kernel /
  All (the Active and Using GPU filters are gone: the sort columns cover them).

## GPU DVFS (2026-12-07): FLASHED, works

- ACPM DVFS domain 10 (G3D) sets PLL_G3D and the G3D rail together, like the vendor kbase
  (cal_dfs_set_rate, only while the domain is on; ours is GENPD_FLAG_ALWAYS_ON). The GPU
  core clock now comes from PLL_G3D: exynos9820-g3d with samsung,gpu-clock-pll selects
  mout_cmu_g3d_bus_user = PLL_G3D and mout_clk_g3d_busd = bus path (vendor cmucal:
  busd parents BUS_USER / SWITCH_USER). Before: G3D_SWITCH 400 MHz on S-Boot's voltage.
- S-Boot leaves PLL_G3D at 156 MHz (con0 0xa0600412: M 96, P 4, S 2).
- panfrost devfreq (simple_ondemand) on the vendor table 156/200/260/325/377/433/572/650/
  702 MHz, no opp-microvolt. Devfreq cooling from the g3d zone at 85 C.
- Tested: glmark2 pinned 156 / 433 / 702 MHz scores 343 / 730 / 899 (the clock really
  changes); no GPU faults; glmark2 --validate gives the same results at 156 and 702 MHz
  (shading/texture differ from its reference images either way, a Mesa vs reference
  difference). A 1080x1080 run on ondemand: score 612, mostly at 702 MHz, 55 C after.
- iolite-monitor shows the GPU clock (devfreq cur_freq).
- Before enabling G3D power-off: keep panfrost devfreq from setting rates while
  suspended (ACPM must not touch G3D with the domain off).

## USB-C: MAX77705 CCIC (2026-12-07): FLASHED, works

- drivers/usb/typec/max77705.c (exynos9820-mainline-android) built in, on the i2c-gpio MUIC bus
  at 0x25, MFD interrupt 3. It replaces the old MUIC bootstrap (max77705-muic, config off),
  whose CTRL1 readback was stale (read 0x51 without waiting for APCmdRes: "ctrl1=13").
  CCIC hw 0x1a fw 4A.00.
- dwc3: dr_mode otg + usb-role-switch, default peripheral; USB_ROLE_NONE (detach) maps to
  peripheral, so the initramfs gadget (ncm+acm, ssh) keeps working.
- OTG VBUS: charger regulator usb_otg_vbus, enabled by the CCIC when a sink is attached.
- PD sink: 5 V 3 A or 9 V 1.67 A (15 W), charger input limit sequenced by the driver.
  On the PC: "no PD contract: USB port, input limit 500 mA".
- Tested: device mode on the PC; forced host role for 4 s: xHCI (USB 3.1 root hub too),
  hubs found, back to device and the gadget rebinds itself. A real OTG device (stick,
  Ethernet adapter) and a PD charger still to try.
- PD charger: 9 V 3 A contract (user test). A USB-C dock (ITE 048d:5212, DP alt mode pin C,
  4 lanes, so USB 2.0 only) enumerated its hub, then everything behind it failed with -71
  and reset every few seconds: the 9825 PHY driver stayed a device port in host mode.
  Fixed with phy set_mode (vendor phy_exynos_usb_v3p1_config_host_mode: D+/D- pull-downs on,
  no forced VBUS/B-valid, no VBUSVLDEXT pull-up, host tune tx_vref 0xc = 0xC06C0507).
- Stick on an OTG adapter, debug log: attach, VBUS on, PHY host mode all fine, then every
  root-port reset ended in a connect change (port_wait_reset -EAGAIN) and the device took
  no address. Our PHY wrote the whole HSP_TUNE register (0xF06C0507), zeroing tx_rise, hsxv,
  tx_fsls and otg; the vendor read-modify-writes only the listed fields. Now RMW: host
  0xC16F3537, device 0xF16F3537. Also tried: USB 2.0 LPM off on the root port (kept).
- With the tune fixed, a USB 3 stick still failed the same way on the phone's port and on
  the dock's hub port (a reset done by the dock's hub, not our PHY), while the SS root port
  logged a port event. USB 3 devices retry SuperSpeed after each USB 2 reset when they see
  receiver termination; our driver de-isolated the USB3/DP combo PHY (PMU 0x704) but never
  trains it. Now 0x704 stays isolated (vendor: only its PIPE3 instance de-isolates it).
  USB 3 and DP alt mode need a USBDP combo PHY driver later. Stick test pending.
- dev/usb-role-test.sh: forced host role for a few seconds and back, run detached on the phone.
- Debug: CONFIG_DYNAMIC_DEBUG=y; echo "file drivers/usb/typec/max77705.c +pt" etc. into
  /proc/dynamic_debug/control (also phy-exynos9825-usbdrd.c, usb/core/hub.c).
- Config: TYPEC=y, TYPEC_MAX77705=y, USB_UAS=m, EXFAT_FS=m, NTFS3_FS=m, ISO9660_FS=m, UDF_FS=m (USB Ethernet
  RTL8152/AX88179/CDC ether/NCM were modules already).
- PARKED (2026-12-08): USB 3 sticks still fail the same way (private/logs/usb-host-dbg3.txt).
  Not tried yet: a USB 2-only device; snps,dis_u2_susphy_quirk; a real USBDP combo PHY init.
- NBD: back to built-in (the boot menu's "Start from PC" needs /dev/nbd0 in the initramfs),
  one device via nbd.nbds_max=1 in the d2s bootargs.

## Bluetooth: BCM4375 on UART_BT (2026-12-08): FLASHED, works

- New CMU_PERIC1 (clk-exynos9820.c, vendor cmucal-sfr.c offsets): UART_BT mux/div/gates and
  the block's bus gates (critical); the UART_BT reset-sync gate is critical too (no
  clk_ignore_unused on our cmdline).
- dts: SYSREG_PERIC1 0x10820000, USI UART_BT at 0x108400c0 (SW_CONF +0x1000, stock alias
  usi_uart_bt), serial_1 0x10840000 (exynos8895-uart, SPI 408), pins gpq0-0..3 fn 2 pull-up.
  d2s: BT_EN gpa0-6, BT_WAKE gpg2-0, HOST_WAKE gpa2-3 (stock; the S10+ uses gpm8-0 for EN).
- hci_bcm: + "brcm,bcm4375-bt". btbcm names it BCM4362A2 (subver table) and falls back to
  brcm/BCM.hcd. Firmware: SEMCO "sem" module (cid semco_sem_e43_cs53) ->
  bcm4375B1_semco_sem.hcd, not redistributable: dev/install-bcm4375-firmware.sh copies it from
  private/recon/fw. Log: "BCM4375B1 Davinci SEMCO BT EPA E43 Ant0 [Baseline: 0171]".
- bluez + bluez-utils, bluetooth.service enabled; a scan finds nearby devices.
- TODO: the controller runs on the chip default address 43:75:B1:00:1F:AC; the real one is
  in EFS (read only, never write).

## Haptics: not started

- The Note10+ motor is a Cirrus CS40L25 at I2C 0x40 (stock cirrus,cs40l25a), not the
  MAX77705 haptic of the S10. Motor boost enable gpg1-7.

## Wi-Fi: BCM4375 over PCIe (2026-12-08): FLASHED, connects (WPA2, ~200 Mbit/s on 5 GHz)

- New host glue drivers/pci/controller/dwc/pcie-exynos9820.c (module pcie_exynos9820):
  GEN2 x1 channel 0 in BLK_FSYS1 (stock pcie0@13ED0000, vendor "samsung,exynos-pcie" v0).
  ELBI 0x13ed0000, PHY 0x13ef0000, PCS 0x13ee0000, DBI 0x13f00000, config 0x14ffe000, MEM
  0x14000000 (16 MB), SPI 253. SYSREG_FSYS1+0x1044, PMU 0x71c bit0 (PHY isolation).
  PHY: vendor "26MHz gen2" CMN/TRSV tables (mout_fsys1_pcie_user is on oscclk), ELBI
  PCS/MAC/PHY resets, CDR reset. Link: Gen1 x1 like stock (max-link-speed 1).
  PERST gpf2-2, CLKREQ gpf2-0 fn2; WL_REG_ON gpg0-5 as the vpcie3v3 regulator (200 ms).
  Legacy INTx only: the ELBI handler acks PULSE/LEVEL/SPECIAL on the shared SPI and the
  brcmfmac handler on the same line does the work (the vendor never enabled MSI for 4375).
  ASPM is not advertised by the RC (no L1SS "IA" sequencer port yet).
  Gotchas hit: ranges needs a 1-cell parent address on our soc bus; the DWC core maps
  "elbi" itself unless pci->elbi_base is set first.
- brcmfmac: + BCM4375 (chip 0x4375, PCIe 0x4475), TCM base 0x170000 (DHD uses the 4369 base),
  WCC_SEED random seed. Samsung DHD firmware 18.41.117 boots as is.
  host_cap (pciedev_shared_t +84) MUST be written for this firmware (patch 0035): without
  it the firmware takes the posted RX buffers but never completes a data frame (events and
  ioctls still work, so scans look fine), no EAPOL arrives and every WPA handshake ends in
  an AP deauth, reason 15. We write rev | DS_NO_OOB_DW | UR_FW_NO_TRAP | H2D_ENABLE_HOSTRDY
  like the vendor DHD (bcmdhd_101_16 dhd_set_host_cap). Shared flags read 0x30040007:
  rev 7, D2H_SYNC_XORCSUM, HOSTRDY_SUPPORT, NO_OOB_DW; no DMA indices; 511 RX buffers.
  Debug without BRCMDBG: the firmware console (pcie.c console_read) and the ring r/w
  pointers show where frames stop; the kernel has no nlmon, so iwmon does not work.
- Firmware (dev/install-bcm4375-firmware.sh, from private/recon/fw): bcmdhd_sta.bin_b1,
  nvram.txt_CS01_semco_b1 (header = stock Nv_info "SWB-E43 R03 SEMCO ... D2X-EUR"),
  bcmdhd_clm.blob, as brcmfmac4375-pcie.{bin,txt,clm_blob}.
- Userspace: NetworkManager with wifi.backend=iwd (iwd EnableNetworkConfiguration=false,
  NM does DHCP; usb0 unmanaged); iwd needs CRYPTO_USER_API_HASH/SKCIPHER and
  KEY_DH_OPERATIONS. Interface wlan0. Connect from Settings -> Wi-Fi or nmcli.
  The USB uplink default route has metric 1000 (d2s-uplink.service) so Wi-Fi (600) wins.
  Power save on by default: ~40 ms avg ping vs ~11 ms with it off.
- TODO: stability over hours; L1SS/IA power saving; suspend; the
  WLAN host-wake gpa0-7 is unused.


## Gestures and the scenefx link order (2026-12-08)

- **Back:** pull in from the left or right edge (18 px strip, between the
  status bar and the gesture bar, not over the on-screen keyboard). A bubble
  follows the finger and turns violet past 64 px. iolite-wm sends `back` to
  iolite-shell while home, the drawer, running apps, quick settings or the
  power menu show; otherwise the focused app gets KEY_BACK through the
  gpio-keys keyboard (XF86Back: Firefox, Qt `Key_Back`; Iolite.Theme `Page`
  and the apps handle it).
- **Drawer:** the app grid scrolls while it isn't at the top. Pulled down
  from the top (or by the header), the whole drawer follows the finger and
  closes past 20 % or on a fast flick, otherwise it springs back.
- **scenefx must be linked before wlroots.** scenefx exports the
  `wlr_scene_*` symbols again with bigger structs; with wlroots first in
  DT_NEEDED every scene call bound to plain wlroots, and the scenefx-only
  calls (corner radius, blur) wrote past the end of wlroots' nodes. The
  rounded back bubble turned that into heap corruption (abort in free() on
  the next exit). Blur regions only really render since this fix.
- `desktop/tools/iolite-touch.c`: uinput touchscreen for injecting
  tap/swipe/hold in panel pixels (`cc -O2 -o /usr/local/bin/iolite-touch`).

## Firefox: Google "update your browser" (2026-12-08)

mobile-config-firefox (postmarketOS) sets the user agent to
`X11; Linux x86_64; Mobile; rv:N` and swaps in Firefox-for-Android for some
sites from `/usr/lib/firefox/mobile-config-autoconfig.js`. Its Google Search
rule reads `(wwww.)?google.com` (four w), so www.google.com got the hybrid
agent, which Google Search answers with "Update je browser / wordt niet meer
ondersteund". `/etc/pacman.d/hooks/90-iolite-firefox-ua.hook` runs
`/usr/local/lib/iolite/fix-firefox-ua` after every install/upgrade of the
package: www.google.<any tld> gets the Android agent, except `/maps`.
