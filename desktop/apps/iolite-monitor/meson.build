# iolite-monitor: performance overview + task manager (Qt 6 Quick, C++ backend)
qt6 = import('qt6')
qt6_dep = dependency('qt6', modules: ['Core', 'Gui', 'Qml', 'Quick'], required: false)
if qt6_dep.found()
  add_languages('cpp', native: false)
  monitor_moc = qt6.compile_moc(headers: ['src/sysmon.h', 'src/procmodel.h', 'src/historygraph.h'], dependencies: qt6_dep)
  monitor_res = qt6.compile_resources(sources: 'iolite-monitor.qrc')
  executable('iolite-monitor',
    'src/main.cpp', 'src/sysmon.cpp', 'src/procmodel.cpp', 'src/historygraph.cpp',
    monitor_moc, monitor_res,
    dependencies: qt6_dep,
    override_options: ['cpp_std=c++17'],
    install: true)
else
  warning('Qt 6 not found: not building iolite-monitor')
endif
