# SPDX-License-Identifier: LGPL-2.1-or-later

project('libmusicbz', 'c',
  version: '0.1.0',
  license: 'LGPL-2.1-or-later',
  meson_version: '>= 1.3.0',
  default_options: [
    'c_std=c11',
    'warning_level=3',
    'buildtype=debugoptimized',
  ],
)

cc = meson.get_compiler('c')

# Every warning that points at unportable or undefined C, on top of
# warning_level=3 (-Wall -Wextra -Wpedantic; /W4 for MSVC).  They apply to
# libmusicbz's own code: add_project_arguments() does not reach
# subprojects.
add_project_arguments(cc.get_supported_arguments(
  '-Wconversion', '-Wdouble-promotion', '-Wfloat-equal',
  '-Wcast-qual', '-Wcast-align=strict',
  '-Wpointer-arith',
  '-Wnull-dereference',
  '-Wstrict-prototypes', '-Wmissing-prototypes', '-Wold-style-definition',
  '-Wredundant-decls', '-Wnested-externs', '-Wshadow',
  '-Wundef', '-Wformat=2',
  '-Wvla',
  '-Wwrite-strings', '-Wimplicit-fallthrough',
), language: 'c')
# -Dstrict: Meson's own werror, on libmusicbz's targets only (each passes
# strict_options), so that the libraries in subprojects/ are left alone.
strict_options = get_option('strict') ? ['werror=true'] : []

if cc.get_argument_syntax() == 'msvc'
  add_project_arguments('-D_CRT_SECURE_NO_WARNINGS',
                        '-D_CRT_NONSTDC_NO_WARNINGS', language: 'c')
endif
# MinGW: C99's printf (%zu, %lld), which the old MSVCRT lacks.
if host_machine.system() == 'windows' and cc.get_argument_syntax() != 'msvc'
  add_project_arguments('-D__USE_MINGW_ANSI_STDIO=1', language: 'c')
endif

cjson_dep = dependency('libcjson', version: '>= 1.7.10',
                       default_options: ['tests=false'])
# libcurl 7.84 or newer, whose global set-up is thread-safe: each query
# takes it and gives it back, from whatever thread makes and frees it.
curl_dep = dependency('', required: false)
mac_curl_found = false
if host_machine.system() == 'darwin'
  # macOS's own libcurl: Apple's TLS and the system's certificates, which a
  # curl built here would have neither of.  The SDK has no pkg-config file
  # for it, so it is found as a library.
  mac_curl = cc.find_library('curl', has_headers: ['curl/curl.h'],
                             required: false)
  if mac_curl.found() and cc.compute_int('LIBCURL_VERSION_NUM',
                                         prefix: '#include <curl/curl.h>',
                                         dependencies: mac_curl) >= 0x075400
    curl_dep = mac_curl
    mac_curl_found = true
  endif
endif
# Elsewhere the system's, or the wrap's: only HTTP(S), without the curl tool
# and tests, and on Windows with its TLS (Schannel).
curl_tls = []
if host_machine.system() == 'windows'
  curl_tls = ['openssl=disabled', 'schannel=enabled']
endif
if not curl_dep.found()
  curl_dep = dependency('libcurl', version: '>= 7.84.0',
    default_options: ['tool=disabled', 'tests=disabled', 'unittests=disabled',
                      'brotli=disabled', 'zstd=disabled', 'psl=disabled',
                      'idn=disabled', 'ssh=disabled', 'ldap=disabled',
                      'ldaps=disabled', 'gss-api=disabled'] + curl_tls)
endif
# The libraries' headers as system headers: their warnings are theirs.
cjson_dep = cjson_dep.as_system()
if not mac_curl_found
  curl_dep = curl_dep.as_system()
endif
threads_dep = dependency('threads')
m_dep = cc.find_library('m', required: false)

# The classes, their getters and mb5_compat.h, from gen/spec.py.
python = import('python').find_installation()
generate = files('gen/generate.py')
gen_depends = files('gen/spec.py')

subdir('include/musicbz')
subdir('src')

if get_option('tests')
  subdir('tests')
endif

summary({
  'Library': get_option('default_library'),
  'libcurl': mac_curl_found ? 'macOS\'s' : curl_dep.type_name(),
  'Tests': get_option('tests'),
}, section: 'libmusicbz')
