# iolite-home: home screen, app drawer, running apps (layer-shell client).
# Stopgap until the Quickshell shell replaces it.
client_protocols = [xdg_shell_xml, layer_shell_xml, foreign_toplevel_xml]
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

executable('iolite-home',
  'iolite-home.c',
  client_src,
  c_args: ['-Wno-sign-compare', '-Wno-unused-function'],
  dependencies: [dependency('wayland-client'), dependency('cairo'),
                 dependency('librsvg-2.0'), cc.find_library('m')],
  install: true)
