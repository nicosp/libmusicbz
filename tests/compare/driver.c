/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * One query, and every getter of what it gives (mb5_dump.c): built with
 * libmusicbrainz5 (MB5_DUMP_LIBMUSICBRAINZ5) and with libmusicbz's
 * mb5_compat.h, the same program.
 *
 *   driver PORT ENTITY ID|- [NAME VALUE]...
 */
#include <stdlib.h>
#include <stdio.h>
#include <string.h>
#ifdef MB5_DUMP_LIBMUSICBRAINZ5
#include <musicbrainz5/mb5_c.h>
#else
#include <musicbz/mb5_compat.h>
#endif
void mb5_dump_metadata(FILE *to, void *metadata);

int main(int argc, char **argv)
{
    Mb5Query q = mb5_query_new("cmp-1.0", "localhost", atoi(argv[1]));
    char *names[8], *values[8];
    int n = 0;
    for (int i = 4; i + 1 < argc && n < 8; i += 2, n++) {
        names[n] = argv[i];
        values[n] = argv[i + 1];
    }
    Mb5Metadata m =
        mb5_query_query(q, argv[2], strcmp(argv[3], "-") ? argv[3] : NULL, NULL,
                        n, names, values);
    char err[256];
    mb5_query_get_lasterrormessage(q, err, sizeof(err));
    printf("result %d http %d error \"%s\"\n", (int)mb5_query_get_lastresult(q),
           mb5_query_get_lasthttpcode(q), err);
    if (m) {
        mb5_dump_metadata(stdout, m);
        mb5_metadata_delete(m);
    }
    mb5_query_delete(q);
    return 0;
}
