# SPDX-License-Identifier: LGPL-2.1-or-later

classes_h = custom_target('classes.h',
  output: 'classes.h',
  command: [python, generate, 'classes.h', '@OUTPUT@'],
  depend_files: gen_depends)

entities_c = custom_target('entities.c',
  output: 'entities.c',
  command: [python, generate, 'entities.c', '@OUTPUT@'],
  depend_files: gen_depends)

# The public headers from where they are written and where they are made
# (version.h, entities.h), as <musicbz/...>.
inc = include_directories('../include')
build_inc = include_directories('.')

lib_args = ['-DMBZ_BUILDING']
static_args = []
if get_option('default_library') == 'static'
  lib_args += '-DMBZ_STATIC'
  static_args += '-DMBZ_STATIC'
endif

lib_sources = files('node.c', 'query.c', 'extra.c', 'util.c')
libmusicbz = library('musicbz',
  lib_sources, entities_c, classes_h, entities_h, version_h,
  include_directories: [inc, build_inc],
  c_args: lib_args,
  dependencies: [cjson_dep, curl_dep, threads_dep, m_dep],
  gnu_symbol_visibility: 'hidden',
  version: meson.project_version(),
  soversion: '0',
  override_options: strict_options,
  install: true)

libmusicbz_dep = declare_dependency(
  link_with: libmusicbz,
  include_directories: inc,
  sources: [entities_h, version_h, mb5_compat_h],
  compile_args: static_args)
meson.override_dependency('libmusicbz', libmusicbz_dep)

pkg = import('pkgconfig')
pkg.generate(libmusicbz,
  name: 'libmusicbz',
  description: 'MusicBrainz\'s web service from C, with libmusicbrainz5\'s C interface',
  extra_cflags: static_args)
