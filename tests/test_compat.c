/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * A program written for libmusicbrainz5, as cyanrip is, through
 * mb5_compat.h: a disc ID's releases and the media that have it, and a
 * throttled request, which libmusicbrainz5 has no result for but
 * eQuery_FetchError, with the HTTP code its retries look at.
 */
#include <stdio.h>
#include <string.h>

#include <musicbz/mb5_compat.h>

#include "test.h"
#include "testing.h"

static const char *body;
static long status;
static const char *headers;

static void transport(const char *url, mbz_test_answer *answer)
{
    (void)url;
    *answer = (mbz_test_answer){0, status, headers, body};
}

static long long now = 5000;

static long long clock_now(void)
{
    return now;
}

int main(void)
{
    mbz_test_set_transport(transport);
    mbz_test_set_clock(clock_now);

    Mb5Query q = mb5_query_new("cyanrip-0.9", NULL, 0);
    CHECK(q);
    status = 200;
    headers = "HTTP/1.1 200 OK\r\n\r\n";
    body = "{\"id\":\"d\",\"offsets\":[150],\"sectors\":1000,\"releases\":"
           "[{\"id\":\"r\",\"title\":\"T\",\"media\":[{\"position\":1,"
           "\"discs\":[{\"id\":\"x\"}]},{\"position\":2,\"discs\":[{\"id\":"
           "\"d\"}]}]}]}";
    Mb5ReleaseList list = mb5_query_lookup_discid(q, "d");
    CHECK(list);
    CHECK_INT(mb5_release_list_size(list), 1);
    Mb5Release r = mb5_release_list_item(list, 0);
    char buf[64];
    mb5_release_get_title(r, buf, sizeof(buf));
    CHECK_STR(buf, "T");
    Mb5MediumList media = mb5_release_media_matching_discid(r, "d");
    CHECK_INT(mb5_medium_list_size(media), 1);
    CHECK_INT(mb5_medium_get_position(mb5_medium_list_item(media, 0)), 2);
    CHECK(mb5_medium_contains_discid(mb5_medium_list_item(media, 0), "d"));
    mb5_medium_list_delete(media);
    mb5_release_list_delete(list);
    CHECK_INT(mb5_query_get_lastresult(q), eQuery_Success);

    /* MusicBrainz's pace: the next request at once is not sent. */
    CHECK(!mb5_query_lookup_discid(q, "d"));
    CHECK_INT(mb5_query_get_lastresult(q), eQuery_FetchError);
    /* No HTTP code in libmusicbz's own, 503 in libmusicbrainz5's. */
    CHECK_INT(mbz_query_get_lasthttpcode((const mbz_query *)q), 0);
    CHECK_INT(mb5_query_get_lasthttpcode(q), 503);
    now += 1000;

    status = 503;
    headers = "HTTP/1.1 503 Service Unavailable\r\nRetry-After: 1\r\n\r\n";
    CHECK(!mb5_query_lookup_discid(q, "d"));
    CHECK_INT(mb5_query_get_lastresult(q), eQuery_FetchError);
    CHECK_INT(mb5_query_get_lasthttpcode(q), 503);
    mb5_query_get_lasterrormessage(q, buf, sizeof(buf));
    CHECK_STR(buf, "503 Service Unavailable");

    status = 404;
    headers = "HTTP/1.1 404 Not Found\r\n\r\n";
    now += 1000;
    CHECK(!mb5_query_lookup_discid(q, "d"));
    CHECK_INT(mb5_query_get_lastresult(q), eQuery_ResourceNotFound);

    mb5_query_get_version(q, buf, sizeof(buf));
    CHECK(strncmp(buf, "libmusicbz-v", 12) == 0);
    mb5_query_delete(q);
    if (failures)
        fprintf(stderr, "%d checks failed\n", failures);
    return failures ? 1 : 0;
}
