# iolite desktop: compositor, shell and apps, built natively on the phone (dev.sh).
project('iolite-desktop', 'c',
  version: '0.1.0',
  license: 'MIT',
  default_options: ['c_std=c11', 'warning_level=2', 'werror=false'])

add_project_arguments(
  '-DWLR_USE_UNSTABLE',
  '-D_POSIX_C_SOURCE=200809L',
  '-Wno-unused-parameter',
  language: 'c')

cc = meson.get_compiler('c')
wayland_protos = dependency('wayland-protocols')
scanner = find_program(dependency('wayland-scanner', native: true)
  .get_variable('wayland_scanner'))
wp_dir = wayland_protos.get_variable('pkgdatadir')
proto_dir = meson.current_source_dir() / 'protocol'

xdg_shell_xml = wp_dir / 'stable/xdg-shell/xdg-shell.xml'
background_effect_xml = wp_dir / 'staging/ext-background-effect/ext-background-effect-v1.xml'
layer_shell_xml = proto_dir / 'wlr-layer-shell-unstable-v1.xml'
foreign_toplevel_xml = proto_dir / 'wlr-foreign-toplevel-management-unstable-v1.xml'

subdir('compositor')
subdir('shell/iolite-home')
subdir('apps/iolite-monitor')
