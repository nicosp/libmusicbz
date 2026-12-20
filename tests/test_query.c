/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Queries with canned answers in place of the server, and a clock the
 * test moves: the request each makes, how each answer ends, and when the
 * next request may go.
 */
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <musicbz/musicbz.h>

#include "test.h"
#include "testing.h"

/* What the next request gets, and what was asked. */
static mbz_test_answer next_answer;
static char last_url[2048];
static int sent;
static long long fake_now = 1000000;

static void transport(const char *url, mbz_test_answer *answer)
{
    snprintf(last_url, sizeof(last_url), "%s", url);
    sent++;
    *answer = next_answer;
}

static long long clock_now(void)
{
    return fake_now;
}

static void answer(long status, const char *headers, const char *body)
{
    next_answer = (mbz_test_answer){0, status, headers, body};
}

static const char *message(const mbz_query *q)
{
    static char buf[512];
    mbz_query_get_lasterrormessage(q, buf, sizeof(buf));
    return buf;
}

static const char release_json[] =
    "{\"id\":\"r1\",\"title\":\"Nevermind\",\"media\":[{\"position\":1,"
    "\"discs\":[{\"id\":\"disc-a\",\"sectors\":1}],\"track-count\":0,"
    "\"tracks\":[]},{\"position\":2,\"discs\":[{\"id\":\"disc-b\"}]}]}";

static void test_request(void)
{
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", "localhost", 8080);
    CHECK(q);
    answer(200, "HTTP/1.1 200 OK\r\n\r\n",
           "{\"releases\":[],\"release-count\":0}");
    const char *names[] = {"query", "limit", "inc", NULL};
    const char *values[] = {"title:\"a b\"&c", "5", "x", "skipped"};
    mbz_metadata *m =
        mbz_query_query(q, "release", NULL, NULL, 4, names, values);
    CHECK(m);
    /* In order of name, escaped, and fmt=json. */
    CHECK_STR(last_url, "http://localhost:8080/ws/2/release?inc=x&limit=5&"
                        "query=title%3A%22a%20b%22%26c&fmt=json");
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_SUCCESS);
    CHECK_INT(mbz_query_get_lasthttpcode(q), 200);
    CHECK_STR(message(q), "");
    /* A search with no results still has its list. */
    const mbz_release_list *list = mbz_metadata_get_releaselist(m);
    CHECK(list);
    CHECK_INT(mbz_release_list_size(list), 0);
    mbz_metadata_delete(m);

    answer(200, "HTTP/1.1 200 OK\r\n\r\n", release_json);
    mbz_release *r = mbz_query_lookup_release(q, "r1");
    CHECK(r);
    CHECK_STR(last_url,
              "http://localhost:8080/ws/2/release/r1?inc=artists%20labels%20"
              "recordings%20release-groups%20url-rels%20discids%20"
              "artist-credits&fmt=json");
    char title[4];
    /* The whole length, and as much as fits. */
    CHECK_INT(mbz_release_get_title(r, title, sizeof(title)), 9);
    CHECK_STR(title, "Nev");
    CHECK_INT(mbz_release_get_title(r, NULL, 0), 9);
    CHECK_INT(mbz_release_get_title(NULL, title, sizeof(title)), 0);
    CHECK_STR(title, "");

    mbz_medium_list *media = mbz_release_media_matching_discid(r, "disc-b");
    CHECK_INT(mbz_medium_list_size(media), 1);
    CHECK_INT(mbz_medium_get_position(mbz_medium_list_item(media, 0)), 2);
    mbz_medium_list_delete(media);
    const mbz_medium_list *all = mbz_release_get_mediumlist(r);
    CHECK(mbz_medium_contains_discid(mbz_medium_list_item(all, 0), "disc-a"));
    CHECK(!mbz_medium_contains_discid(mbz_medium_list_item(all, 0), "disc-b"));
    /* An empty list stays when the JSON gives its count, as the XML has
       it then; otherwise there is none. */
    CHECK(mbz_medium_get_tracklist(mbz_medium_list_item(all, 0)));
    mbz_release_delete(r);

    answer(200, "HTTP/1.1 200 OK\r\n\r\n",
           "{\"id\":\"d1\",\"sectors\":100,\"offsets\":[150],\"releases\":[]}");
    mbz_release_list *releases = mbz_query_lookup_discid(q, "d1");
    CHECK(releases);
    CHECK_INT(mbz_release_list_size(releases), 0);
    mbz_release_list_delete(releases);
    CHECK_STR(last_url, "http://localhost:8080/ws/2/discid/d1?fmt=json");
    mbz_query_delete(q);
}

static void test_search_score(void)
{
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", "localhost", 8080);
    answer(200, "HTTP/2 200\r\n\r\n",
           "{\"count\":7,\"offset\":2,\"releases\":[{\"id\":\"a\",\"score\":"
           "100},{\"id\":\"b\",\"score\":55}]}");
    const char *names[] = {"query", "offset"};
    const char *values[] = {"nevermind", "2"};
    mbz_metadata *m =
        mbz_query_query(q, "release", NULL, NULL, 2, names, values);
    const mbz_release_list *list = mbz_metadata_get_releaselist(m);
    CHECK_INT(mbz_release_list_size(list), 2);
    CHECK_INT(mbz_release_list_get_count(list), 7);
    CHECK_INT(mbz_release_list_get_offset(list), 2);
    const mbz_entity *e = mbz_release_entity(mbz_release_list_item(list, 1));
    char buf[32];
    CHECK_INT(mbz_entity_ext_attributes_size(e), 1);
    mbz_entity_ext_attribute_name(e, 0, buf, sizeof(buf));
    CHECK_STR(buf, "ext:score");
    mbz_entity_ext_attribute_value(e, 0, buf, sizeof(buf));
    CHECK_STR(buf, "55");
    CHECK_INT(mbz_entity_ext_attribute_name(e, 1, buf, sizeof(buf)), 0);
    mbz_metadata_delete(m);
    mbz_query_delete(q);
}

static void test_errors(void)
{
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", "localhost", 8080);
    static const struct {
        long status;
        const char *headers;
        mbz_query_result result;
        const char *message;
    } cases[] = {
        {404, "HTTP/1.1 404 Not Found\r\n\r\n", MBZ_QUERY_RESOURCE_NOT_FOUND,
         "404 Not Found"},
        /* HTTP/2 has no reason phrase: libmusicbz adds it. */
        {404, "HTTP/2 404\r\n\r\n", MBZ_QUERY_RESOURCE_NOT_FOUND,
         "404 Not Found"},
        {400, "HTTP/1.1 400 Bad Request\r\n\r\n", MBZ_QUERY_REQUEST_ERROR,
         "400 Bad Request"},
        {401, "HTTP/1.1 401 Unauthorized\r\n\r\n",
         MBZ_QUERY_AUTHENTICATION_ERROR, "401 Unauthorized"},
        {500, "HTTP/2 500\r\n\r\n", MBZ_QUERY_FETCH_ERROR,
         "500 Internal Server Error"},
        {302, "HTTP/2 302\r\n\r\n", MBZ_QUERY_FETCH_ERROR, "302"},
    };
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        answer(cases[i].status, cases[i].headers, "{\"error\":\"x\"}");
        CHECK(!mbz_query_lookup_release(q, "r"));
        CHECK_INT(mbz_query_get_lastresult(q), cases[i].result);
        CHECK_INT(mbz_query_get_lasthttpcode(q), cases[i].status);
        CHECK_STR(message(q), cases[i].message);
    }
    /* libcurl's own failures (CURLE_COULDNT_CONNECT, _OPERATION_TIMEDOUT). */
    next_answer = (mbz_test_answer){7, 0, NULL, NULL};
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_CONNECTION_ERROR);
    CHECK_INT(mbz_query_get_lasthttpcode(q), 0);
    next_answer = (mbz_test_answer){28, 0, NULL, NULL};
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_TIMEOUT);
    /* A body that is not JSON. */
    answer(200, "HTTP/1.1 200 OK\r\n\r\n", "<metadata/>");
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_FETCH_ERROR);
    /* Not paced: localhost is not MusicBrainz's. */
    CHECK_INT(mbz_query_get_wait(q), 0);
    mbz_query_delete(q);
}

static const char ok_json[] = "{\"id\":\"r\"}";

static void test_pace(void)
{
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", NULL, 0);
    mbz_query *other = mbz_query_new("other-2.0", "musicbrainz.org", 80);
    answer(200, "HTTP/1.1 200 OK\r\n\r\n", ok_json);
    CHECK_INT(mbz_query_get_wait(q), 0);
    mbz_release *r = mbz_query_lookup_release(q, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK(strncmp(last_url, "http://musicbrainz.org:80/ws/2/", 31) == 0);
    /* A second at most: the next is not sent, by any query. */
    CHECK_INT(mbz_query_get_wait(q), 1000);
    fake_now += 400;
    CHECK_INT(mbz_query_get_wait(other), 600);
    int before = sent;
    CHECK(!mbz_query_lookup_release(other, "r"));
    CHECK_INT(sent, before);
    CHECK_INT(mbz_query_get_lastresult(other), MBZ_QUERY_THROTTLED);
    CHECK_INT(mbz_query_get_lasthttpcode(other), 0);
    CHECK_STR(message(other), "not sent: wait 600 ms");
    fake_now += 600;
    CHECK_INT(mbz_query_get_wait(q), 0);
    r = mbz_query_lookup_release(other, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK_INT(sent, before + 1);
    mbz_query_delete(other);
    mbz_query_delete(q);
}

static void test_throttled(void)
{
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", "localhost", 8080);

    /* 503 with Retry-After in seconds. */
    answer(503, "HTTP/1.1 503 Service Unavailable\r\nretry-after: 5\r\n\r\n",
           "{\"error\":\"busy\"}");
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_THROTTLED);
    CHECK_INT(mbz_query_get_lasthttpcode(q), 503);
    CHECK_STR(message(q), "503 Service Unavailable");
    CHECK_INT(mbz_query_get_wait(q), 5000);
    /* Before then: not sent, no HTTP code, and the time left. */
    fake_now += 2000;
    int before = sent;
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(sent, before);
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_THROTTLED);
    CHECK_INT(mbz_query_get_lasthttpcode(q), 0);
    CHECK_STR(message(q), "not sent: wait 3000 ms, after 503 Service "
                          "Unavailable");
    CHECK_INT(mbz_query_get_wait(q), 3000);
    fake_now += 3000;
    CHECK_INT(mbz_query_get_wait(q), 0);
    answer(200, "HTTP/1.1 200 OK\r\n\r\n", ok_json);
    mbz_release *r = mbz_query_lookup_release(q, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK_INT(sent, before + 1);

    /* 429 without Retry-After: 2 seconds. */
    answer(429, "HTTP/2 429\r\n\r\n", "");
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_THROTTLED);
    CHECK_STR(message(q), "429 Too Many Requests");
    CHECK_INT(mbz_query_get_wait(q), 2000);
    fake_now += 2000;

    /* Retry-After as an HTTP date, ten seconds from now. A Retry-After
       of the status line before a redirect's is not the answer's. */
    char headers[256], date[64];
    time_t when = time(NULL) + 10;
    strftime(date, sizeof(date), "%a, %d %b %Y %H:%M:%S GMT", gmtime(&when));
    snprintf(headers, sizeof(headers),
             "HTTP/1.1 302 Found\r\nRetry-After: 100\r\n\r\n"
             "HTTP/1.1 503 Service Unavailable\r\nRetry-After: %s\r\n\r\n",
             date);
    answer(503, headers, "");
    CHECK(!mbz_query_lookup_release(q, "r"));
    long long wait = mbz_query_get_wait(q);
    CHECK(wait > 8000 && wait <= 10000);
    fake_now += wait;

    /* Retry-After past a day is a day. */
    answer(503, "HTTP/1.1 503 x\r\nRetry-After: 99999999999999\r\n\r\n", "");
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_wait(q), 24LL * 3600 * 1000);
    mbz_test_forget_servers();

    /* Retry-After that is neither: 2 seconds. */
    answer(503, "HTTP/1.1 503 x\r\nRetry-After: soon\r\n\r\n", "");
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_wait(q), 2000);
    mbz_query_delete(q);
}

static void test_interval(void)
{
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", "localhost", 8080);
    answer(200, "HTTP/1.1 200 OK\r\n\r\n", ok_json);
    /* Any server may be given one. */
    mbz_query_set_interval(q, 250);
    mbz_release *r = mbz_query_lookup_release(q, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK_INT(mbz_query_get_wait(q), 250);
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_STR(message(q), "not sent: wait 250 ms");
    fake_now += 250;
    /* MusicBrainz's own: 0 is none, and less than 0 its second again. */
    mbz_query *mb = mbz_query_new("test-1.0", NULL, 0);
    mbz_query_set_interval(mb, 0);
    r = mbz_query_lookup_release(mb, "r");
    mbz_release_delete(r);
    CHECK_INT(mbz_query_get_wait(mb), 0);
    mbz_query_set_interval(mb, -5);
    r = mbz_query_lookup_release(mb, "r");
    mbz_release_delete(r);
    CHECK_INT(mbz_query_get_wait(mb), 1000);
    /* A clone has it too. */
    mbz_query *copy = mbz_query_clone(q);
    r = mbz_query_lookup_release(copy, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK_INT(mbz_query_get_wait(q), 250);
    mbz_query_delete(copy);
    mbz_query_delete(mb);
    mbz_query_delete(q);
}

/* Answers given in turn, the last again once they are all given. */
static mbz_test_answer answers[4];
static int n_answers, answered;
static long long slept;

static void transport_in_turn(const char *url, mbz_test_answer *answer)
{
    (void)url;
    sent++;
    *answer = answers[answered < n_answers ? answered : n_answers - 1];
    answered++;
}

static void sleep_fake(long long ms)
{
    slept += ms;
    fake_now += ms;
}

static int cancel_calls, cancel_at;

static bool cancel_after(void *data)
{
    int *calls = data;
    return ++*calls >= cancel_at;
}

static void in_turn(int n, const mbz_test_answer *list)
{
    memcpy(answers, list, sizeof(*list) * (size_t)n);
    n_answers = n;
    answered = 0;
    sent = 0;
    slept = 0;
}

static const mbz_test_answer ok_answer = {0, 200, "HTTP/1.1 200 OK\r\n\r\n",
                                          ok_json};
static const mbz_test_answer busy_answer = {
    0, 503, "HTTP/1.1 503 Service Unavailable\r\nRetry-After: 3\r\n\r\n", ""};
static const mbz_test_answer too_many = {0, 429, "HTTP/2 429\r\n\r\n", ""};

static void test_retry(void)
{
    mbz_test_set_transport(transport_in_turn);
    mbz_test_set_sleep(sleep_fake);
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", NULL, 0);
    mbz_query_set_retry(q, 4, 60000, NULL, NULL);

    /* A 503 with Retry-After 3, then a 429 without: 3 s, then 2 s. */
    in_turn(3, (mbz_test_answer[]){busy_answer, too_many, ok_answer});
    mbz_release *r = mbz_query_lookup_release(q, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK_INT(sent, 3);
    CHECK_INT(slept, 5000);
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_SUCCESS);
    /* Then MusicBrainz's second, waited for. */
    in_turn(1, &ok_answer);
    r = mbz_query_lookup_release(q, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK_INT(slept, 1000);

    /* Busy each time: its 4 attempts, then THROTTLED. */
    in_turn(1, &busy_answer);
    fake_now += 1000;
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(sent, 4);
    CHECK_INT(slept, 9000);
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_THROTTLED);
    CHECK_INT(mbz_query_get_lasthttpcode(q), 503);
    CHECK_STR(message(q), "503 Service Unavailable");

    /* More than its longest wait: none, and not sent. */
    mbz_query_set_retry(q, 4, 2000, NULL, NULL);
    in_turn(1, &ok_answer);
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(sent, 0);
    CHECK_INT(slept, 0);
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_THROTTLED);
    CHECK_INT(mbz_query_get_lasthttpcode(q), 0);
    CHECK_STR(message(q), "not sent: wait 3000 ms, after 503 Service "
                          "Unavailable");

    /* Cancelled while it waits: its callback asked each 100 ms. */
    cancel_calls = 0;
    cancel_at = 5;
    mbz_query_set_retry(q, 4, 60000, cancel_after, &cancel_calls);
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(sent, 0);
    CHECK_INT(cancel_calls, 5);
    CHECK_INT(slept, 400);
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_CANCELLED);
    CHECK_STR(message(q), "cancelled");
    /* Not asked when there is nothing to wait for. */
    fake_now += 3000;
    cancel_calls = 0;
    r = mbz_query_lookup_release(q, "r");
    CHECK(r);
    mbz_release_delete(r);
    CHECK_INT(cancel_calls, 0);

    /* Waiting off again: not sent, and THROTTLED at once. */
    mbz_query_set_retry(q, 0, 0, NULL, NULL);
    slept = 0;
    CHECK(!mbz_query_lookup_release(q, "r"));
    CHECK_INT(mbz_query_get_lastresult(q), MBZ_QUERY_THROTTLED);
    CHECK_INT(slept, 0);
    mbz_query_delete(q);
    mbz_test_set_sleep(NULL);
    mbz_test_set_transport(transport);
}

static void test_server_url(void)
{
    static const struct {
        const char *server;
        int port;
        const char *url; /* NULL: refused */
    } cases[] = {
        {"localhost", 8080, "http://localhost:8080/ws/2/release/r?fmt=json"},
        {"mb.example", 443, "https://mb.example:443/ws/2/release/r?fmt=json"},
        {"https://musicbrainz.org", 0,
         "https://musicbrainz.org:443/ws/2/release/r?fmt=json"},
        {"HTTP://mb.example/", 9,
         "http://mb.example:80/ws/2/release/r?fmt=json"},
        {"https://mb.example:8443/mirror/", 0,
         "https://mb.example:8443/mirror/ws/2/release/r?fmt=json"},
        {"http://[::1]:5000/mb", 0,
         "http://[::1]:5000/mb/ws/2/release/r?fmt=json"},
        {"http://[::1]", 0, "http://[::1]:80/ws/2/release/r?fmt=json"},
        {"ftp://mb.example", 0, NULL},
        {"http://", 0, NULL},
        {"http://:80", 0, NULL},
        {"http://mb.example:", 0, NULL},
        {"http://mb.example:0", 0, NULL},
        {"http://mb.example:65536", 0, NULL},
        {"http://mb.example:8x", 0, NULL},
        {"http://user@mb.example", 0, NULL},
        {"http://mb.example/?a=b", 0, NULL},
        {"http://mb.example#x", 0, NULL},
        {"http://[::1", 0, NULL},
        {"http://::1", 0, NULL},
    };
    answer(200, "HTTP/1.1 200 OK\r\n\r\n", ok_json);
    for (size_t i = 0; i < sizeof(cases) / sizeof(cases[0]); i++) {
        mbz_test_forget_servers();
        mbz_query *q =
            mbz_query_new("test-1.0", cases[i].server, cases[i].port);
        if (!cases[i].url) {
            if (q)
                fprintf(stderr, "%s: not refused\n", cases[i].server);
            CHECK(!q);
            mbz_query_delete(q);
            continue;
        }
        CHECK(q);
        mbz_query *copy = mbz_query_clone(q);
        mbz_query_delete(q);
        mbz_metadata *m =
            mbz_query_query(copy, "release", "r", NULL, 0, NULL, NULL);
        CHECK(m);
        mbz_metadata_delete(m);
        CHECK_STR(last_url, cases[i].url);
        mbz_query_delete(copy);
    }
    /* musicbrainz.org as a URL keeps its pace. */
    mbz_test_forget_servers();
    mbz_query *q = mbz_query_new("test-1.0", "https://musicbrainz.org", 0);
    mbz_release *r = mbz_query_lookup_release(q, "r");
    mbz_release_delete(r);
    CHECK_INT(mbz_query_get_wait(q), 1000);
    mbz_query_delete(q);
}

static void test_parse(void)
{
    static const char json[] =
        "{\"id\":\"r1\",\"title\":\"T\",\"media\":[{\"position\":1,"
        "\"tracks\":[{\"id\":\"t-mbid\",\"position\":1,\"number\":\"A1\","
        "\"title\":\"One\",\"recording\":{\"id\":\"rec\"}}]}]}";
    mbz_metadata *m = mbz_metadata_parse("release", "r1", NULL, json);
    CHECK(m);
    const mbz_release *rel = mbz_metadata_get_release(m);
    CHECK(rel);
    char buf[64];
    mbz_release_get_title(rel, buf, sizeof(buf));
    CHECK_STR(buf, "T");
    const mbz_medium *medium =
        mbz_medium_list_item(mbz_release_get_mediumlist(rel), 0);
    const mbz_track *track =
        mbz_track_list_item(mbz_medium_get_tracklist(medium), 0);
    CHECK(track);
    /* A track's MBID, which libmusicbrainz5 has no getter for. */
    CHECK_INT(mbz_track_get_id(track, buf, sizeof(buf)), 6);
    CHECK_STR(buf, "t-mbid");
    mbz_track_get_number(track, buf, sizeof(buf));
    CHECK_STR(buf, "A1");
    mbz_metadata_delete(m);
    CHECK(!mbz_metadata_parse("release", "r1", NULL, "[1]"));
    CHECK(!mbz_metadata_parse("release", "r1", NULL, "not json"));
    CHECK(!mbz_metadata_parse("release", "r1", NULL, NULL));
}

static void test_version(void)
{
    char buf[64];
    int n = mbz_query_get_version(NULL, buf, sizeof(buf));
    CHECK(n > 12);
    CHECK(strncmp(buf, "libmusicbz-v", 12) == 0);
}

int main(void)
{
    mbz_test_set_transport(transport);
    mbz_test_set_clock(clock_now);
    test_request();
    test_search_score();
    test_errors();
    test_pace();
    test_throttled();
    test_interval();
    test_retry();
    test_server_url();
    test_parse();
    test_version();
    if (failures)
        fprintf(stderr, "%d checks failed\n", failures);
    return failures ? 1 : 0;
}
