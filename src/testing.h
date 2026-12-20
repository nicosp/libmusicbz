/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * What the tests reach inside libmusicbz for (they link its objects):
 * canned answers in place of libcurl, a clock they move and a sleep that
 * moves it, and the parse of an answer alone. None of it is exported.
 */
#ifndef MUSICBZ_TESTING_H
#define MUSICBZ_TESTING_H

#include "node.h"

/* An answer as the server would give it. */
typedef struct {
    int curl_code;       /* a CURLcode: 0 if the answer came */
    long status;         /* the HTTP status */
    const char *headers; /* the header lines, the status line first */
    const char *body;
} mbz_test_answer;

/* Fills @answer for a GET of @url. */
typedef void (*mbz_test_transport)(const char *url, mbz_test_answer *answer);

/* Queries' requests go to @transport (NULL: libcurl again). */
void mbz_test_set_transport(mbz_test_transport transport);
/* The time, in milliseconds, is @clock's (NULL: the system's again). */
void mbz_test_set_clock(long long (*clock)(void));
/* Queries sleep with @sleep (NULL: the system's sleep again). */
void mbz_test_set_sleep(void (*sleep)(long long ms));
/* Every server's next time forgotten. */
void mbz_test_forget_servers(void);

/* The metadata of answer @text to a request of @entity, @id, @resource,
   as mbz_query_query() makes it; NULL if it is not a JSON object. */
mbz_node *mbz_metadata_from_answer(const char *entity, const char *id,
                                   const char *resource, const char *text);

#endif
