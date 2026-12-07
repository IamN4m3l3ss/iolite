# Kernel (Linux 7.2 for the Galaxy Note10+, SM-N975F "d2s")

`patches/` is our series on top of Eithan Asulin's Exynos 9825 tree:

- base: <https://github.com/EithanAsulin/exynos-9825-mainline-linux>, branch `testing`,
  commit `796981b62` ("Step 1")
- highlights: d2s device tree, UFS read-only guard, PS_HOLD power-off,
  panfrost on the Mali-G76, simpledrm fixes, the `exynos9825-decon` display
  driver (drivers/gpu/drm/tiny), see `../../docs/BRINGUP.md`

Set up the working tree (next to this repo, as `dev/env.sh` expects):

    git clone -b testing https://github.com/EithanAsulin/exynos-9825-mainline-linux ../src/linux-d2s
    git -C ../src/linux-d2s checkout -b d2s 796981b62
    git -C ../src/linux-d2s am "$PWD"/platform/kernel/patches/*.patch
    mkdir -p ../build/kernel && cp platform/kernel/config/d2s.config ../build/kernel/.config

`platform/boot/build.sh` then builds the kernel, initramfs and BOOT image.
After committing kernel changes in `../src/linux-d2s`, refresh the series with
`dev/export-patches.sh`.

`config/d2s.config` is the full `.config` the images are built with;
`config/d2s-bringup.config` is the original bring-up fragment, kept for reference.

License: GPL-2.0, like the kernel.
