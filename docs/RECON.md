# RECON — Note10+ (SM-N975F / d2s) mainline bring-up, milestone 0 + 1

Date: 2026-12-05. All phone access was read-only, apart from writing backups to `/sdcard`. Nothing was written to any block device.

## 1. Device facts (measured on this phone)

| Item | Value | Source |
|---|---|---|
| Model / board | SM-N975F, "Samsung D2 EUR OPEN 24 board based on EXYNOS9825", hw rev 24 | live DT, getprop |
| Bootloader | N975FXXS9HWG9 | getprop / S-Boot log |
| RAM | **12 GB** (8 banks, incl. 0x8_8000_0000–0xa_ffff_ffff) | live DT `memory@*`, S-Boot "12288MB" |
| ROM | aosp_d2s Android 14, Samsung 4.14.336 kernel, Magisk root | getprop |
| Bootloader state | unlocked (`ulcnt=1`, cmdline `verifiedbootstate=orange`, `warranty_bit=1`); the `ro.boot.*` props are spoofed to green/locked | /proc/cmdline vs getprop |
| UFS | `13d60000.ufs`, 5 LUNs: sda (main, 32 partitions), sdb/sdc 4 MiB (boot LUNs), sdd (cpefs), sde | /sys/class/block |
| Boot image format | **header v1**, page 2048, kernel 0x10008000, ramdisk 0x11000000, tags 0x10000100 (= base 0x10000000 + 0x8000/0x01000000/0x100). Recovery carries a 1.97 MB recovery_dtbo | parsed `boot.img`/`recovery.img` |
| DTB / DTBO | `dtb` partition: DT table, 1 entry. `dtbo`: 10 entries, S-Boot picks **idx 9** (rev 24) | xxd, S-Boot log |
| Framebuffer | **0xca000000**, 1440×3040, 32 bpp (fb0 virtual 1440×6080, double-buffered). Same as uniLoader beyond1lte | cmdline `s3cfb.bootloaderfb=0xca000000` |
| Display | DECON_F @ 0x19030000, DSIM0 @ 0x19080000, panel **s6e3ha9** (same DDI family as S10+ "beyondx"), ID 81 04 12 | iomem, S-Boot log, live DT |
| Touch | `sec,sec_ts` @ hsi2c 0x48, firmware `tsp_sec/y771_d2.bin` (Y771 IC) | live DT |
| PMIC / PD | `pmic_info=43`, MAX77705 (fuel gauge/charger seen in log) | cmdline, last_kmsg |
| UART | none exposed; `sec_atd.tty=/dev/ttySAC0` (internal) | cmdline |

### Wi-Fi / BT (the milestone 4–5 targets)

| Item | Value |
|---|---|
| PCIe | RC **144d:ecec** → EP **14e4:4475 rev 05** (BCM4375 B1), bound to downstream `pcieh` (bcmdhd 101.16.90) |
| PCIe0 node | `pcie0@13ED0000`, dbi 0x13f00000, ip-ver 0x982000, Gen1 x1, INTx SPI 253 (0xfd), no MSI, sysmmu + IA in use downstream |
| PCIe pins | CLKREQ **gpf2-0** (func 2), PERST **gpf2-2** (output) |
| WLAN_REG_ON | **gpg0-5** (gpio148, output, currently high), `cfg_wlanen`. **This confirms the report's "unverified" guess** |
| WLAN_HOST_WAKE | **gpa0-7** (gpio7, EINT, pull-down) |
| BT pins | BT_EN **gpa0-6**, BT_WAKE **gpg2-0**, BT_HOSTWAKE **gpa2-3**. **These differ from the S10**, which uses `gpm8-0` for shutdown |
| Module (CID) | `/sys/wifi/cid` = **`semco_sem_e43_cs53`** (Semco). `.cid.info` does not exist on this ROM |
| NVRAM in use | **`nvram.txt_CS01_semco_b1`** ("#BCM4375B1 SWB-E43 R03 SEMCO nvram_GN10_190716 … For_D2X-EUR") |
| Firmware | `bcmdhd_sta.bin_b1` (18.41.117, Jul 2022, "B1 Network/rsdb"), `bcmdhd_clm.blob` |
| BT patch | likely `bcm4375B1_semco_sem.hcd` (matches `semco_sem`) |
| MAC | in `/mnt/vendor/efs/wifi/.mac.info` (not `/efs/wifi`). Value recorded in `../private/recon/wifi_ids2.txt` |

## 2. Backups (done, verified)

`../private/backups/n10bk/`: 34 images, 482 MB, read-only on the PC, sha256 verified on the phone and the PC (`SHA256SUMS`). A copy also remains in `/sdcard/n10bk/` on the phone. **Move a copy off this machine too.**

Contents: recovery, boot, dtb, dtbo, vbmeta, efs, sec_efs, cpefs, param, up_param, persistent, steady, keystorage, keydata, keyrefuge, misc, nad_refer, omr, spu, uh, uhcfg, bota0-3, radio, cp_debug, dqmdbg, whole LUNs sdb/sdc/sdd/sde (bootloader LUNs), and the first 1 MiB of sda (GPT).
Not backed up: system(super), vendor, product, cache, userdata (large; restorable from firmware).

Still to do yourself: download the stock N975F firmware for **N975FXXS9HWG9** (AP/BL/CP/CSC) for an Odin/Heimdall restore.

## 3. Community repos — verified state (fetched into `trees/`)

| Repo / branch | Tip | What it really contains |
|---|---|---|
| chiffathefox `exynos9820-7.2-rc2` | 2026-09-16 | S10 base (clk, pinctrl, UFS, PMU, ACPM, S2MPS19, MAX77705) |
| chiffathefox **`bcm4375`** | 2026-11-30 | **4 clean commits, +992 lines**: `pcie-exynos9820.c` (482), `phy-exynos9820-pcie.c` (246), brcmfmac BCM4375 (+34), bindings. **No DTS.** This is the port source for Link 1 + 2 |
| omnipha `main` | **2026-12-05 (today)** | S10/S10+ with working PCIe Wi-Fi. Has `pcie_wifi: pcie@13f00000` (dtsi) + beyond1lte board nodes; latest commit fixes D3-resume reset/watchdog, so suspend is still being stabilised |
| pulpoff `main` | 2026-11-29 | S10e, own `pcie-exynos9820.c`, BCM4375 IDs, modem work |
| Redminote11tech `main` | 2026-12-02 | S10+, BCM4375 IDs, Android-oriented |
| EithanAsulin `testing` | 2026-08-21, **single squashed commit "Step 1"** | 7.2-rc7. Adds `exynos9825.dtsi`, `exynos9825-pinctrl.dtsi`, `exynos9825-d2s.dts`, `exynos9825-d2s_defconfig`, `phy-exynos9825-usbdrd.c`, `earlyfb.c`, sec_ts binding. **No PCIe host driver, no BCM4375**. Clock driver does have the PCIe clocks |
| LaurenceGuws `note10-mainline` | 2026-11-28 | Eithan's tree + 79 commits, almost all **early-boot breadcrumb markers** |
| LaurenceGuws/note10-mainline (integration) | 2026-11-28 | uniLoader-in-**BOOT** packaging, Zig initramfs, extensive "proof" docs |

### Key finding A — the 9825 "boots to a shell" claim has NOT been reproduced

Laurence built **Eithan's unmodified snapshot 796981b** and flashed it through BOOT + uniLoader (2026-09-26). Result: uniLoader shows `Booting kernel...`, then the phone **resets in a loop**. No initramfs and no USB. Two months later their "current proven boundary" is still inside `mm_core_init` page-metadata init ("Global totalram zero, slab unavailable, IRQs masked"), with no console and no shell. Eithan's README claims a pmOS shell over USB networking, but no second person has confirmed it. Treat the 9825 fork as a DTS/driver *source*, not as a known-booting kernel.

### Key finding B — probable cause: missing vendor `reserved-memory` (12 GB layout)

S-Boot loads Samsung's **uH hypervisor at EL2 before the kernel** (`f_load_hypervisor … Verify_Signature 0x86fff000`) and leaves TrustZone/CP carve-outs in place. The **working S10 trees** (omnipha, Redminote11tech) reserve all of these in `exynos9820-common.dtsi`. **Both 9825 DTSes reserve only the framebuffer and ramoops.** Live values on this phone:

```
sec_debug_magic  0x0_80000000 0x1000        kaslr        0x0_80001000 0x1000
el2_code         0x0_87000000 0x200000      (uH image verified at 0x86fff000)
secure_camera    0x0_96000000 0x2200000     camera_contig 0x0_98200000 0xe00000 (vendor; optional)
ect (parameter_address) 0x0_95000000 (S10 uses size 0x3a000)
seclog_mem       0x0_c0000000 0x80000       framebuffer  0x0_ca000000 (1440*3040*4)
modem_spare      0x0_d0000000 0x1600000     modem_if     0x0_f0000000 0xb900000
cp_ram_logging   0x0_fb900000 0x2000000     sec_rdx_bootdev 0x8_80000000 0xad00000
debug_snapshot   0xeb308000.. / 0xfd900000..0xffffffff (13 sub-regions, see ../private/recon/reserved_memory.txt)
el2_earlymem     0xa_fc800000 0x3800000     <-- 12 GB-specific! S10 (8 GB) has 0x9_fd800000 0x2800000
```

Touching secure/EL2-owned memory during page init would fit both the reset loop and Laurence's stall in `mm_core_init`. **This is a hypothesis, not proven**, but it is cheap to test, and it is the first thing to put in our d2s DTS.

### Key finding C — the S10 Wi-Fi wiring is identical on d2s

The PCIe block, CLKREQ/PERST pins, REG_ON pin and SPI 253 all match omnipha's beyond1lte nodes exactly. So `&pcie_wifi` + `wlan_pwr` regulator + `pcie0_clkreq/perst` pinctrl can be copied verbatim. Only the Bluetooth GPIOs differ (see table above).

## 4. Constraints discovered for milestone 2 (uniLoader)

- uniLoader beyond1lte layout: TEXT_BASE 0x89000000, kernel 0x90000000, ramdisk 0x84000000. With `el2_code` at 0x87000000 and `secure_camera` at 0x96000000:
  **initramfs must be < 48 MiB, kernel Image < 96 MiB.** S-Boot itself places the Android ramdisk at 0x89000000 (live `linux,initrd-start`).
- uniLoader upstream master is 667b769. Laurence pins f45d73b plus a marker patch. A d2s board is a copy of `board-beyond1lte.c` (verified: DECON_F 0x19030000, fb 0xca000000, 1440×3040).
- Pixel order: uniLoader says ARGB8888 and TWRP d2s says ABGR_8888. Settle it visually (red/blue swapped or not) on first boot.
- Eithan's d2s DTS sets `pmos_root=/dev/sda32` (**userdata**) and enables `&ufs_0`. For our builds: **disable `ufs_0`/`ufs_0_phy`** and drop `pmos_root` until reads are proven, so nothing can write to UFS.
- Eithan's DTS uses `earlycon=exynos4210,0x10440000 console=ttySAC0`. There is no physical UART access, so these do nothing but are harmless.

## 5. Go / no-go

**Milestone 2: GO, with changes to the plan:**

1. Base our kernel on **Eithan 796981b** (squash, 7.2-rc7) for 9825 DTS/USB, plus **cherry-pick chiffathefox `bcm4375` (4 commits)** later for milestone 4/5. Do *not* start from Laurence's marker branch.
2. Write our own `exynos9825-d2s.dts` = Eithan's + **full live reserved-memory list above** + UFS disabled + no `pmos_root`.
3. uniLoader `board-d2s.c` = beyond1lte copy. Package as header v1 with `--recovery_dtbo` from the backed-up recovery image, and flash **RECOVERY only**.
4. Test ladder: (a) uniLoader splash only (no kernel jump) → (b) kernel with `earlyfb`/simplefb + busybox initramfs → (c) USB gadget.
5. Get in touch with Laurence (GitHub) and Eithan (Discord via XDA thread) about the reserved-memory hypothesis. It may already be what Eithan does differently.

**Unknowns that remain:** whether S-Boot accepts a RECOVERY image whose kernel is uniLoader (Laurence only used BOOT); whether Eithan's USB gadget works on this hw rev 24 unit; the fb pixel order.

## 5b. Build check (milestone 1)

Eithan 796981b with `exynos9825-d2s_defconfig` and Arch `aarch64-linux-gnu-gcc` 16.2.0: **`exynos9825-d2s.dtb` builds** (8 memory nodes, matching the live DT). The `Image` build stopped at `timeconst.h` because host **`bc` is missing** (`sudo pacman -S bc`). All other host tools are present. The defconfig enables module signing (it generates its own key in O=), with no LTO and no BTF.

## 6. Files

- `../private/recon/` — cmdline, iomem, getprop, dmesg, `last_kmsg.txt` (contains the full **S-Boot log**, extracted to `sboot_log.txt`), `live.fdt`/`live.dts` (decompiled live DT), `live_dt.tar`, `reserved_memory.txt`, `pci.txt`, `sec_wlan.txt`, `wifi_ids2.txt`, `cid_search.txt`, `fw/` (Wi-Fi/BT blobs), interrupts, buses.
- `../private/backups/n10bk/` — partition images + SHA256SUMS.
- `../ref/linux` — one blobless/shallow repo with remotes chiff, eithan, laurence, pulpoff, omnipha, redmi.
- `../src/uniLoader`, `../ref/note10-mainline`, `../src/linux-d2s` (depth-1 build checkout), `../build/kernel/` (O= build dir).
