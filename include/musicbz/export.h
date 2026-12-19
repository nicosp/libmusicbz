/* SPDX-License-Identifier: LGPL-2.1-or-later */
/**
 * @file export.h
 *
 * @def MBZ_API
 * Marks the functions libmusicbz exports. Windows needs dllexport while
 * building the DLL and dllimport when using it; a static libmusicbz needs
 * neither, and its users define MBZ_STATIC (the pkg-config file and the
 * Meson dependency do it for them). Elsewhere it is the default
 * visibility, as libmusicbz is built with the rest hidden.
 */
#ifndef MUSICBZ_EXPORT_H
#define MUSICBZ_EXPORT_H

#if defined(_WIN32) || defined(__CYGWIN__)
#if defined(MBZ_STATIC)
#define MBZ_API
#elif defined(MBZ_BUILDING)
#define MBZ_API __declspec(dllexport)
#else
#define MBZ_API __declspec(dllimport)
#endif
#elif defined(__GNUC__) && __GNUC__ >= 4
#define MBZ_API __attribute__((visibility("default")))
#else
#define MBZ_API
#endif

#endif
