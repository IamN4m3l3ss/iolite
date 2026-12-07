project('iolite-wm', 'c',
  version: '0.1.0',
  license: 'MIT',
  default_options: ['c_std=c11', 'warning_level=2', 'werror=false'])

add_project_arguments(
  '-DWLR_USE_UNSTABLE',
  '-D_POSIX_C_SOURCE=200809L',
  '-Wno-unused-parameter',
  language: 'c')

wlroots = dependency('wlroots-0.20')
scenefx = dependency('scenefx-0.5')
wayland_server = dependency('wayland-server')
wayland_client = dependency('wayland-client')
wayland_protos = dependency('wayland-protocols')
xkbcommon = dependency('xkbcommon')
pixman = dependency('pixman-1')

scanner = find_program(dependency('wayland-scanner', native: true)
  .get_variable('wayland_scanner'))
wp_dir = wayland_protos.get_variable('pkgdatadir')

protocols = [
  wp_dir / 'stable/xdg-shell/xdg-shell.xml',
  wp_dir / 'staging/ext-background-effect/ext-background-effect-v1.xml',
  'protocol/wlr-layer-shell-unstable-v1.xml',
]
protocol_headers = []
foreach xml : protocols
  protocol_headers += custom_target(
    xml.underscorify() + '_h',
    input: xml,
    output: '@BASENAME@-protocol.h',
    command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
endforeach
# protocols wlroots does not implement need their interface code here
protocol_headers += custom_target('ext_background_effect_c',
  input: wp_dir / 'staging/ext-background-effect/ext-background-effect-v1.xml',
  output: '@BASENAME@-protocol.c',
  command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

executable('iolite-wm',
  'src/main.c', 'src/output.c', 'src/view.c', 'src/layer.c',
  'src/input.c', 'src/shell.c', 'src/effects.c',
  protocol_headers,
  dependencies: [wlroots, scenefx, pixman, wayland_server, xkbcommon],
  install: true)

# iolite-home: home screen, app drawer, running apps (a layer-shell client)
client_protocols = [
  wp_dir / 'stable/xdg-shell/xdg-shell.xml',
  'protocol/wlr-layer-shell-unstable-v1.xml',
  'protocol/wlr-foreign-toplevel-management-unstable-v1.xml',
]
client_src = []
foreach xml : client_protocols
  client_src += custom_target(
    xml.underscorify() + '_client_h',
    input: xml,
    output: '@BASENAME@-client-protocol.h',
    command: [scanner, 'client-header', '@INPUT@', '@OUTPUT@'])
  client_src += custom_target(
    xml.underscorify() + '_client_c',
    input: xml,
    output: '@BASENAME@-protocol.c',
    command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])
endforeach

cc = meson.get_compiler('c')
executable('iolite-home',
  'home/iolite-home.c',
  client_src,
  c_args: ['-Wno-sign-compare', '-Wno-unused-function'],
  dependencies: [wayland_client, dependency('cairo'), dependency('librsvg-2.0'),
                 cc.find_library('m')],
  install: true)
