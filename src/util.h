/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * What libmusicbz needs from each system: strings, numbers written the
 * same in every locale, a clock that only goes forward, sleeping, and a
 * lock.
 */
#ifndef MUSICBZ_UTIL_H
#define MUSICBZ_UTIL_H

#include <stddef.h>
#include <stdint.h>

/* A copy of @s, or NULL without memory (or @s NULL). */
char *mbz_strdup(const char *s);

/* @d as text, with '.' whatever the locale: an integer without a point. */
void mbz_format_number(char *buf, size_t size, double d);

/* Milliseconds on a clock that only goes forward, from some point. */
int64_t mbz_now_ms(void);

/* Sleeps @ms milliseconds (none if 0 or less). */
void mbz_sleep_ms(int64_t ms);

/* The one lock of the process, around what every query shares. */
void mbz_lock(void);
void mbz_unlock(void);

/* ASCII case: the same in every locale. */
int mbz_ascii_casecmp(const char *a, const char *b);
int mbz_ascii_ncasecmp(const char *a, const char *b, size_t n);

#endif
