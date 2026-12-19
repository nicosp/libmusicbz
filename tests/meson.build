# SPDX-License-Identifier: LGPL-2.1-or-later

# The tests link libmusicbz's objects, to reach what testing.h declares,
# which is not exported.
mb5_dump_c = custom_target('mb5_dump.c',
  output: 'mb5_dump.c',
  command: [python, generate, 'mb5_dump.c', '@OUTPUT@'],
  depend_files: gen_depends)

test_args = ['-DMBZ_STATIC']
test_deps = [cjson_dep, curl_dep, threads_dep, m_dep]
test_inc = [inc, build_inc, include_directories('../src')]
lib_objects = libmusicbz.extract_all_objects(recursive: true)

test_dump = executable('test_dump', 'test_dump.c', mb5_dump_c,
  mb5_compat_h, entities_h, version_h, classes_h,
  objects: lib_objects,
  include_directories: test_inc,
  c_args: test_args,
  dependencies: test_deps,
  override_options: strict_options)

data_dir = meson.current_source_dir() / 'data'
dumps = {
  'disc': ['discid', 'I5l9cCSFccLKFEKS.7wqSZAorPU-'],
  'release': ['release', '8e061dc4-790e-4587-ba53-011e7852f88d'],
  'artist': ['artist', '5b11f4ce-a62d-471e-81fc-a69a8278c7da'],
  'recording': ['recording', '5fb524f1-8cc8-4c04-a921-e34c0a911ea7'],
  'label': ['label', '0fadc2ce-f7de-4e27-bbe6-612b317e716b'],
  'releasegroup': ['release-group', '1b022e01-4da6-387b-8658-8678046e4cef'],
}
foreach name, what : dumps
  test('dump ' + name, test_dump, args: [data_dir, name] + what,
       suite: 'parse')
endforeach

test_query = executable('test_query', 'test_query.c',
  entities_h, version_h, classes_h,
  objects: lib_objects,
  include_directories: test_inc,
  c_args: test_args,
  dependencies: test_deps,
  override_options: strict_options)
test('query', test_query, suite: 'query')

test_compat = executable('test_compat', 'test_compat.c',
  mb5_compat_h, entities_h, version_h, classes_h,
  objects: lib_objects,
  include_directories: test_inc,
  c_args: test_args,
  dependencies: test_deps,
  override_options: strict_options)
test('compat', test_compat, suite: 'query')
