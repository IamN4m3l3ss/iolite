# iolite-wm: the compositor (wlroots 0.20 + scenefx)
server_protocols = [xdg_shell_xml, background_effect_xml, layer_shell_xml]
server_src = []
foreach xml : server_protocols
  server_src += custom_target(
    xml.underscorify() + '_h',
    input: xml,
    output: '@BASENAME@-protocol.h',
    command: [scanner, 'server-header', '@INPUT@', '@OUTPUT@'])
endforeach
# protocols wlroots does not implement need their interface code here
server_src += custom_target('ext_background_effect_c',
  input: background_effect_xml,
  output: '@BASENAME@-protocol.c',
  command: [scanner, 'private-code', '@INPUT@', '@OUTPUT@'])

executable('iolite-wm',
  'src/main.c', 'src/output.c', 'src/view.c', 'src/layer.c',
  'src/input.c', 'src/shell.c', 'src/effects.c',
  server_src,
  dependencies: [dependency('wlroots-0.20'), dependency('scenefx-0.5'),
                 dependency('pixman-1'), dependency('wayland-server'),
                 dependency('xkbcommon'), cc.find_library('m')],
  install: true)
