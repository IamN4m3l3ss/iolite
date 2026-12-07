# Bootloader shim (uniLoader)

S-Boot only boots Samsung-style images, so BOOT holds [uniLoader](https://github.com/ivoszbg/uniLoader)
with our kernel, DTB and initramfs inside. It draws the iolite splash, passes
S-Boot's boot mode on (`iolite.bootmode=normal|lpm|fwup|unknown`) and jumps
to the kernel.

- base: <https://github.com/ivoszbg/uniLoader>, `master` at `667b769`
- config: `beyond1lte_defconfig` (framebuffer 0xca000000, DECON_F 0x19030000)

Set up the working tree:

    git clone https://github.com/ivoszbg/uniLoader ../src/uniLoader
    git -C ../src/uniLoader worktree add -b d2s ../uniLoader-d2s 667b769
    git -C ../src/uniLoader-d2s am "$PWD"/platform/bootloader/patches/*.patch

License: GPL-2.0, like uniLoader.
