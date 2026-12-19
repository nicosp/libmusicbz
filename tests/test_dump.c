/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Every getter, through libmusicbrainz5's names (mb5_compat.h), of each
 * recorded answer in data/, against what data/<name>.expected says it
 * gives. The expected dumps were checked against what libmusicbrainz5
 * makes of the same answers in XML (tests/compare): the differences are
 * those README.md lists.
 *
 *   test_dump DATA_DIR NAME ENTITY ID      compare
 *   test_dump --write DATA_DIR NAME ...    write the expected dump again
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include <musicbz/mb5_compat.h>

#include "testing.h"

void mb5_dump_metadata(FILE *to, void *metadata);

static char *read_file(const char *path, size_t *size)
{
    FILE *f = fopen(path, "rb");
    if (!f)
        return NULL;
    size_t cap = 65536, n = 0;
    char *data = malloc(cap + 1);
    for (size_t got; data && (got = fread(data + n, 1, cap - n, f)) > 0;) {
        n += got;
        if (n == cap) {
            char *more = realloc(data, (cap *= 2) + 1);
            if (!more)
                free(data);
            data = more;
        }
    }
    fclose(f);
    if (data) {
        data[n] = '\0';
        if (size)
            *size = n;
    }
    return data;
}

/* @text without its '\r's, as git may have given the expected dump
   Windows's line ends. */
static size_t strip_cr(char *text)
{
    char *to = text;
    for (const char *from = text; *from; from++)
        if (*from != '\r')
            *to++ = *from;
    *to = '\0';
    return (size_t)(to - text);
}

int main(int argc, char **argv)
{
    int arg = 1;
    int write = argc > 1 && strcmp(argv[1], "--write") == 0;
    arg += write;
    if (argc - arg != 4) {
        fprintf(stderr, "usage: test_dump [--write] DATA_DIR NAME ENTITY ID\n");
        return 2;
    }
    const char *dir = argv[arg], *name = argv[arg + 1];
    char path[1024];
    snprintf(path, sizeof(path), "%s/%s.json", dir, name);
    char *json = read_file(path, NULL);
    if (!json) {
        fprintf(stderr, "%s: cannot read\n", path);
        return 1;
    }
    mbz_node *meta =
        mbz_metadata_from_answer(argv[arg + 2], argv[arg + 3], NULL, json);
    free(json);
    if (!meta) {
        fprintf(stderr, "%s: not parsed\n", path);
        return 1;
    }

    char got_path[1024];
    snprintf(got_path, sizeof(got_path), "%s.%s.dump", "test_dump", name);
    if (write)
        snprintf(got_path, sizeof(got_path), "%s/%s.expected", dir, name);
    FILE *out = fopen(got_path, "wb");
    if (!out) {
        fprintf(stderr, "%s: cannot write\n", got_path);
        return 1;
    }
    mb5_dump_metadata(out, meta);
    mb5_metadata_delete(meta);
    fclose(out);
    if (write)
        return 0;

    snprintf(path, sizeof(path), "%s/%s.expected", dir, name);
    char *want = read_file(path, NULL), *got = read_file(got_path, NULL);
    if (!want || !got) {
        fprintf(stderr, "%s: cannot read\n", want ? got_path : path);
        return 1;
    }
    strip_cr(want);
    strip_cr(got);
    int line = 1;
    const char *w = want, *g = got;
    for (; *w && *w == *g; w++, g++)
        line += *w == '\n';
    int same = *w == *g;
    if (!same) {
        const char *ws = w, *gs = g;
        while (ws > want && ws[-1] != '\n')
            ws--, gs--;
        fprintf(stderr,
                "%s: line %d differs from %s\n  want: %.*s\n  got:  %.*s\n",
                got_path, line, path, (int)strcspn(ws, "\n"), ws,
                (int)strcspn(gs, "\n"), gs);
    }
    free(want);
    free(got);
    return same ? 0 : 1;
}
