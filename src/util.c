/* SPDX-License-Identifier: LGPL-2.1-or-later */
#if !defined(_WIN32) && !defined(_POSIX_C_SOURCE)
#define _POSIX_C_SOURCE 200809L
#endif

#include "util.h"

#include <errno.h>
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#ifdef _WIN32
#include <windows.h>
#else
#include <pthread.h>
#include <time.h>
#endif

char *mbz_strdup(const char *s)
{
    if (!s)
        return NULL;
    size_t n = strlen(s) + 1;
    char *copy = malloc(n);
    if (copy)
        memcpy(copy, s, n);
    return copy;
}

void mbz_format_number(char *buf, size_t size, double d)
{
    /* A whole number: not above its floor (never below it). */
    if (!(d > floor(d)) && fabs(d) < 9007199254740992.0) {
        snprintf(buf, size, "%lld", (long long)d);
        return;
    }
    snprintf(buf, size, "%.15g", d);
    /* The locale's decimal point, whatever it is, as '.'. */
    for (char *p = buf; *p; p++)
        if (*p == ',')
            *p = '.';
}

#ifdef _WIN32
int64_t mbz_now_ms(void)
{
    return (int64_t)GetTickCount64();
}

void mbz_sleep_ms(int64_t ms)
{
    while (ms > 0) {
        DWORD part = ms > 0x7FFFFFFF ? 0x7FFFFFFF : (DWORD)ms;
        Sleep(part);
        ms -= part;
    }
}

static SRWLOCK lock = SRWLOCK_INIT;

void mbz_lock(void)
{
    AcquireSRWLockExclusive(&lock);
}

void mbz_unlock(void)
{
    ReleaseSRWLockExclusive(&lock);
}
#else
int64_t mbz_now_ms(void)
{
    struct timespec ts;
    clock_gettime(CLOCK_MONOTONIC, &ts);
    return (int64_t)ts.tv_sec * 1000 + ts.tv_nsec / 1000000;
}

void mbz_sleep_ms(int64_t ms)
{
    if (ms <= 0)
        return;
    struct timespec ts = {(time_t)(ms / 1000), (long)(ms % 1000) * 1000000};
    /* Again for what is left if a signal woke it. */
    while (nanosleep(&ts, &ts) != 0 && errno == EINTR)
        ;
}

static pthread_mutex_t lock = PTHREAD_MUTEX_INITIALIZER;

void mbz_lock(void)
{
    pthread_mutex_lock(&lock);
}

void mbz_unlock(void)
{
    pthread_mutex_unlock(&lock);
}
#endif

static int lower(int c)
{
    return c >= 'A' && c <= 'Z' ? c - 'A' + 'a' : c;
}

int mbz_ascii_ncasecmp(const char *a, const char *b, size_t n)
{
    for (size_t i = 0; i < n; i++) {
        int x = lower((unsigned char)a[i]), y = lower((unsigned char)b[i]);
        if (x != y || !x)
            return x - y;
    }
    return 0;
}

int mbz_ascii_casecmp(const char *a, const char *b)
{
    return mbz_ascii_ncasecmp(a, b, (size_t)-1);
}
