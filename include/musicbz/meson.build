# SPDX-License-Identifier: LGPL-2.1-or-later

v = meson.project_version().split('.')
version_conf = configuration_data({
  'VERSION': meson.project_version(),
  'MAJOR': v[0], 'MINOR': v[1], 'MICRO': v[2],
})
version_h = configure_file(input: 'version.h.in', output: 'version.h',
                           configuration: version_conf)

entities_h = custom_target('entities.h',
  output: 'entities.h',
  command: [python, generate, 'entities.h', '@OUTPUT@'],
  depend_files: gen_depends,
  install: true,
  install_dir: get_option('includedir') / 'musicbz')

mb5_compat_h = custom_target('mb5_compat.h',
  output: 'mb5_compat.h',
  command: [python, generate, 'mb5_compat.h', '@OUTPUT@'],
  depend_files: gen_depends,
  install: true,
  install_dir: get_option('includedir') / 'musicbz')

install_headers('musicbz.h', 'export.h', version_h, subdir: 'musicbz')
