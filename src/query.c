/* SPDX-License-Identifier: LGPL-2.1-or-later
 *
 * Queries: a GET of MusicBrainz's web service with libcurl, the answer's
 * JSON made metadata (node.c), and the time each server may next be sent
 * a request, which every query of the process shares.
 */
#include <limits.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>

#include <cjson/cJSON.h>
#include <curl/curl.h>

#include <musicbz/musicbz.h>

#include "classes.h"
#include "node.h"
#include "testing.h"
#include "util.h"

/* MusicBrainz's own servers take a request a second from each client. */
#define PACE_MS 1000
/* How long to wait after a 429 or 503 that does not say. */
#define THROTTLE_DEFAULT_MS 2000
/* A Retry-After of more than a day is a day. */
#define THROTTLE_MAX_MS (24LL * 3600 * 1000)
/* How often a waiting query asks its cancel callback. */
#define CANCEL_POLL_MS 100
/* What an answer may be at most. */
#define MAX_ANSWER (64u * 1024 * 1024)

struct mbz_query {
    char *user_agent;
    char *server; /* the host */
    int port;
    bool https;
    char *path; /* what the web service is under: "" or "/...", no '/' last */
    char *user_name;
    char *password;
    char *proxy_host;
    int proxy_port;
    char *proxy_user_name;
    char *proxy_password;
    int interval_ms; /* less than 0: PACE_MS if paced(), else none */
    int attempts;    /* 0: the query does not wait */
    long long max_wait_ms;
    mbz_cancel_callback cancel;
    void *cancel_data;
    mbz_query_result last_result;
    int last_http_code;
    char *last_error;
};

/* What the tests put in place of libcurl and of the clock. */
static mbz_test_transport test_transport;
static long long (*test_clock)(void);
static void (*test_sleep)(long long ms);

void mbz_test_set_transport(mbz_test_transport transport)
{
    test_transport = transport;
}

void mbz_test_set_clock(long long (*clock)(void))
{
    test_clock = clock;
}

void mbz_test_set_sleep(void (*sleep)(long long ms))
{
    test_sleep = sleep;
}

static void sleep_ms(long long ms)
{
    if (ms <= 0)
        return;
    if (test_sleep)
        test_sleep(ms);
    else
        mbz_sleep_ms(ms);
}

static long long now_ms(void)
{
    return test_clock ? test_clock() : (long long)mbz_now_ms();
}

/* The servers queries have been sent to: when each may next be sent one,
   and the throttling answer that said so, which a request too soon gets
   again. Behind mbz_lock(). */
#define MAX_SERVERS 16

typedef struct {
    char server[256];
    int port;
    long long next_ms;
    int code;         /* 429 or 503, or 0 for MusicBrainz's pace */
    char message[256];
} server_time;

static server_time servers[MAX_SERVERS];
static int n_servers;

void mbz_test_forget_servers(void)
{
    mbz_lock();
    n_servers = 0;
    mbz_unlock();
}

/* MusicBrainz's own servers, whose pace libmusicbz keeps. */
static bool paced(const char *server)
{
    return strstr(server, "musicbrainz.org") != NULL;
}

/* @server's entry, made if it has none (the oldest replaced if full). */
static server_time *server_entry(const char *server, int port)
{
    for (int i = 0; i < n_servers; i++)
        if (servers[i].port == port &&
            mbz_ascii_casecmp(servers[i].server, server) == 0)
            return &servers[i];
    server_time *s;
    if (n_servers < MAX_SERVERS) {
        s = &servers[n_servers++];
    } else {
        s = &servers[0];
        for (int i = 1; i < MAX_SERVERS; i++)
            if (servers[i].next_ms < s->next_ms)
                s = &servers[i];
    }
    memset(s, 0, sizeof(*s));
    snprintf(s->server, sizeof(s->server), "%s", server);
    s->port = port;
    return s;
}

static long long wait_ms(const mbz_query *query)
{
    long long left = 0;
    mbz_lock();
    for (int i = 0; i < n_servers; i++)
        if (servers[i].port == query->port &&
            mbz_ascii_casecmp(servers[i].server, query->server) == 0) {
            left = servers[i].next_ms - now_ms();
            break;
        }
    mbz_unlock();
    return left > 0 ? left : 0;
}

long long mbz_query_get_wait(const mbz_query *query)
{
    return query ? wait_ms(query) : 0;
}

void mbz_query_wait(const mbz_query *query)
{
    if (query)
        sleep_ms(wait_ms(query));
}

static void set_error(mbz_query *query, mbz_query_result result, int code,
                      const char *message)
{
    query->last_result = result;
    query->last_http_code = code;
    free(query->last_error);
    query->last_error = mbz_strdup(message ? message : "");
}

/* The least time between two requests of @query. */
static int interval(const mbz_query *query)
{
    if (query->interval_ms >= 0)
        return query->interval_ms;
    return paced(query->server) ? PACE_MS : 0;
}

/* Whether a request may be sent now; if so, the next may not be before
   the query's interval from now. If not, the query fails as throttled,
   without an HTTP code, as no answer came: its message the time left,
   and the throttling answer that set it, if one did. */
static bool take_turn(mbz_query *query)
{
    mbz_lock();
    server_time *s = server_entry(query->server, query->port);
    long long now = now_ms();
    if (now < s->next_ms) {
        long long left = s->next_ms - now;
        char message[384];
        if (s->code)
            snprintf(message, sizeof(message),
                     "not sent: wait %lld ms, after %s", left, s->message);
        else
            snprintf(message, sizeof(message), "not sent: wait %lld ms", left);
        mbz_unlock();
        set_error(query, MBZ_QUERY_THROTTLED, 0, message);
        return false;
    }
    s->code = 0;
    s->message[0] = '\0';
    if (interval(query) > 0)
        s->next_ms = now + interval(query);
    mbz_unlock();
    return true;
}

/* A throttling answer: no request before @delay_ms from now. */
static void throttled(const mbz_query *query, long long delay_ms, int code,
                      const char *message)
{
    mbz_lock();
    server_time *s = server_entry(query->server, query->port);
    long long next = now_ms() + delay_ms;
    if (next > s->next_ms)
        s->next_ms = next;
    s->code = code;
    snprintf(s->message, sizeof(s->message), "%.200s", message);
    mbz_unlock();
}

/* A Retry-After header's value, in milliseconds from now: seconds, or an
   HTTP date; -1 if it is neither. */
static long long retry_after_ms(const char *value)
{
    while (*value == ' ' || *value == '\t')
        value++;
    if (*value >= '0' && *value <= '9') {
        long long seconds = 0;
        for (; *value >= '0' && *value <= '9'; value++) {
            seconds = seconds * 10 + (*value - '0');
            if (seconds > THROTTLE_MAX_MS / 1000)
                return THROTTLE_MAX_MS;
        }
        return seconds * 1000;
    }
    time_t when = curl_getdate(value, NULL);
    if (when == (time_t)-1)
        return -1;
    double ms = difftime(when, time(NULL)) * 1000.0;
    if (ms < 0)
        return 0;
    return ms > (double)THROTTLE_MAX_MS ? THROTTLE_MAX_MS : (long long)ms;
}

/* What libcurl gives of an answer. */
typedef struct {
    char *data;
    size_t size;
    bool too_big;
    char status_line[256];
    long long retry_after_ms; /* -1 if none */
} answer;

static size_t on_data(char *ptr, size_t size, size_t nmemb, void *userdata)
{
    answer *a = userdata;
    size_t n = size * nmemb;
    if (n > MAX_ANSWER - a->size) {
        a->too_big = true;
        return 0;
    }
    char *data = realloc(a->data, a->size + n + 1);
    if (!data)
        return 0;
    memcpy(data + a->size, ptr, n);
    a->data = data;
    a->size += n;
    a->data[a->size] = '\0';
    return n;
}

/* The status line (each, as redirects and 100s have their own) and
   Retry-After. */
static size_t on_header(char *buffer, size_t size, size_t nitems,
                        void *userdata)
{
    answer *a = userdata;
    size_t n = size * nitems;
    char line[512];
    size_t len = n < sizeof(line) - 1 ? n : sizeof(line) - 1;
    memcpy(line, buffer, len);
    line[len] = '\0';
    while (len && (line[len - 1] == '\r' || line[len - 1] == '\n'))
        line[--len] = '\0';
    if (mbz_ascii_ncasecmp(line, "HTTP/", 5) == 0) {
        /* "HTTP/1.1 503 Service Unavailable": "503 Service Unavailable" */
        const char *code = strchr(line, ' ');
        snprintf(a->status_line, sizeof(a->status_line), "%s",
                 code ? code + 1 : "");
        a->retry_after_ms = -1;
    } else if (mbz_ascii_ncasecmp(line, "Retry-After:", 12) == 0) {
        a->retry_after_ms = retry_after_ms(line + 12);
    }
    return n;
}

static const char *reason_phrase(long status)
{
    switch (status) {
    case 400:
        return "Bad Request";
    case 401:
        return "Unauthorized";
    case 403:
        return "Forbidden";
    case 404:
        return "Not Found";
    case 407:
        return "Proxy Authentication Required";
    case 429:
        return "Too Many Requests";
    case 500:
        return "Internal Server Error";
    case 502:
        return "Bad Gateway";
    case 503:
        return "Service Unavailable";
    case 504:
        return "Gateway Timeout";
    default:
        return NULL;
    }
}

/* A string being built; failed true if memory ran out. */
typedef struct {
    char *s;
    size_t len;
    bool failed;
} buf;

static void add(buf *b, const char *s, size_t n)
{
    if (b->failed)
        return;
    char *p = realloc(b->s, b->len + n + 1);
    if (!p) {
        b->failed = true;
        return;
    }
    memcpy(p + b->len, s, n);
    b->s = p;
    b->len += n;
    b->s[b->len] = '\0';
}

static void adds(buf *b, const char *s)
{
    add(b, s, strlen(s));
}

static void add_escaped(buf *b, const char *s)
{
    char *e = curl_easy_escape(NULL, s, 0);
    if (!e) {
        b->failed = true;
        return;
    }
    adds(b, e);
    curl_free(e);
}

typedef struct {
    const char *name;
    const char *value;
} param;

static int by_name(const void *a, const void *b)
{
    return strcmp(((const param *)a)->name, ((const param *)b)->name);
}

/* The request's URL: its parameters in order of name, each once (the
   last given), as libmusicbrainz5 sends them, and fmt=json. NULL
   without memory. */
static char *request_url(const mbz_query *query, const char *entity,
                         const char *id, const char *resource, int n,
                         const char *const *names, const char *const *values)
{
    param *params = n > 0 ? calloc((size_t)n, sizeof(*params)) : NULL;
    int count = 0;
    if (n > 0 && !params)
        return NULL;
    for (int i = 0; i < n; i++) {
        if (!names || !values || !names[i] || !values[i] ||
            !strcmp(names[i], "fmt"))
            continue;
        int j;
        for (j = 0; j < count && strcmp(params[j].name, names[i]); j++)
            ;
        params[j].name = names[i];
        params[j].value = values[i];
        if (j == count)
            count++;
    }
    if (count > 1)
        qsort(params, (size_t)count, sizeof(*params), by_name);

    buf b = {0};
    char head[64];
    adds(&b, query->https ? "https://" : "http://");
    adds(&b, query->server);
    snprintf(head, sizeof(head), ":%d", query->port);
    adds(&b, head);
    adds(&b, query->path);
    adds(&b, "/ws/2/");
    adds(&b, entity ? entity : "");
    if (id && *id) {
        adds(&b, "/");
        adds(&b, id);
        if (resource && *resource) {
            adds(&b, "/");
            adds(&b, resource);
        }
    }
    for (int i = 0; i < count; i++) {
        adds(&b, i ? "&" : "?");
        adds(&b, params[i].name);
        adds(&b, "=");
        add_escaped(&b, params[i].value);
    }
    adds(&b, count ? "&fmt=json" : "?fmt=json");
    free(params);
    if (b.failed) {
        free(b.s);
        return NULL;
    }
    return b.s;
}

/* A test's answer, given as libcurl gives one. */
static CURLcode perform_test(const char *url, answer *a, long *status)
{
    mbz_test_answer t = {0};
    test_transport(url, &t);
    for (const char *line = t.headers; line && *line;) {
        const char *end = strchr(line, '\n');
        size_t n = end ? (size_t)(end - line) + 1 : strlen(line);
        on_header((char *)(uintptr_t)line, 1, n, a);
        line += n;
    }
    if (t.body)
        on_data((char *)(uintptr_t)t.body, 1, strlen(t.body), a);
    *status = t.status;
    return (CURLcode)t.curl_code;
}

/* GETs @url with libcurl: what it gives, its error in @error. */
static CURLcode perform(const mbz_query *query, const char *url, answer *a,
                        char *error, long *status)
{
    if (test_transport)
        return perform_test(url, a, status);
    CURL *curl = curl_easy_init();
    if (!curl)
        return CURLE_OUT_OF_MEMORY;
    struct curl_slist *headers =
        curl_slist_append(NULL, "Accept: application/json");
    curl_easy_setopt(curl, CURLOPT_URL, url);
    curl_easy_setopt(curl, CURLOPT_USERAGENT, query->user_agent);
    curl_easy_setopt(curl, CURLOPT_HTTPHEADER, headers);
    curl_easy_setopt(curl, CURLOPT_ERRORBUFFER, error);
    curl_easy_setopt(curl, CURLOPT_NOSIGNAL, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_LIMIT, 1L);
    curl_easy_setopt(curl, CURLOPT_LOW_SPEED_TIME, 120L);
    curl_easy_setopt(curl, CURLOPT_WRITEFUNCTION, on_data);
    curl_easy_setopt(curl, CURLOPT_WRITEDATA, a);
    curl_easy_setopt(curl, CURLOPT_HEADERFUNCTION, on_header);
    curl_easy_setopt(curl, CURLOPT_HEADERDATA, a);
    curl_easy_setopt(curl, CURLOPT_ACCEPT_ENCODING, "");
    if (query->user_name) {
        curl_easy_setopt(curl, CURLOPT_USERNAME, query->user_name);
        curl_easy_setopt(curl, CURLOPT_PASSWORD,
                         query->password ? query->password : "");
        curl_easy_setopt(curl, CURLOPT_HTTPAUTH,
                         CURLAUTH_BASIC | CURLAUTH_DIGEST);
    }
    if (query->proxy_host) {
        curl_easy_setopt(curl, CURLOPT_PROXY, query->proxy_host);
        if (query->proxy_port)
            curl_easy_setopt(curl, CURLOPT_PROXYPORT, (long)query->proxy_port);
        if (query->proxy_user_name) {
            curl_easy_setopt(curl, CURLOPT_PROXYUSERNAME,
                             query->proxy_user_name);
            curl_easy_setopt(curl, CURLOPT_PROXYPASSWORD,
                             query->proxy_password ? query->proxy_password
                                                   : "");
            curl_easy_setopt(curl, CURLOPT_PROXYAUTH,
                             CURLAUTH_BASIC | CURLAUTH_DIGEST);
        }
    }

    CURLcode rc = curl_easy_perform(curl);
    curl_easy_getinfo(curl, CURLINFO_RESPONSE_CODE, status);
    curl_slist_free_all(headers);
    curl_easy_cleanup(curl);
    return rc;
}

/* GETs @url once: the answer's body if it was 200, else NULL with the
   query's result, code and message set, and *@sent false if the request
   was not sent as too soon. */
static char *fetch_once(mbz_query *query, const char *url, bool *sent)
{
    *sent = take_turn(query);
    if (!*sent)
        return NULL;

    answer a = {.retry_after_ms = -1};
    char error[CURL_ERROR_SIZE] = "";
    long status = 0;
    CURLcode rc = perform(query, url, &a, error, &status);

    /* The message: libcurl's, or the status line ("404 Not Found"), with
       its reason phrase if HTTP/2 left it out. */
    char message[CURL_ERROR_SIZE + 64];
    if (rc != CURLE_OK && a.too_big)
        snprintf(message, sizeof(message), "the answer is too big");
    else if (rc != CURLE_OK)
        snprintf(message, sizeof(message), "%s",
                 error[0] ? error : curl_easy_strerror(rc));
    else if (strchr(a.status_line, ' '))
        snprintf(message, sizeof(message), "%s", a.status_line);
    else if (reason_phrase(status))
        snprintf(message, sizeof(message), "%ld %s", status,
                 reason_phrase(status));
    else
        snprintf(message, sizeof(message), "%ld", status);

    mbz_query_result result = MBZ_QUERY_SUCCESS;
    switch (rc) {
    case CURLE_OK:
        break;
    case CURLE_COULDNT_CONNECT:
    case CURLE_COULDNT_RESOLVE_HOST:
    case CURLE_COULDNT_RESOLVE_PROXY:
        result = MBZ_QUERY_CONNECTION_ERROR;
        break;
    case CURLE_OPERATION_TIMEDOUT:
        result = MBZ_QUERY_TIMEOUT;
        break;
    case CURLE_LOGIN_DENIED:
        result = MBZ_QUERY_AUTHENTICATION_ERROR;
        break;
    default:
        result = MBZ_QUERY_FETCH_ERROR;
        break;
    }
    if (result == MBZ_QUERY_SUCCESS) {
        switch (status) {
        case 200:
            break;
        case 400:
            result = MBZ_QUERY_REQUEST_ERROR;
            break;
        case 401:
        case 407:
            result = MBZ_QUERY_AUTHENTICATION_ERROR;
            break;
        case 404:
            result = MBZ_QUERY_RESOURCE_NOT_FOUND;
            break;
        case 429:
        case 503:
            result = MBZ_QUERY_THROTTLED;
            throttled(query,
                      a.retry_after_ms >= 0 ? a.retry_after_ms
                                            : THROTTLE_DEFAULT_MS,
                      (int)status, message);
            break;
        default:
            result = MBZ_QUERY_FETCH_ERROR;
            break;
        }
    }
    if (result != MBZ_QUERY_SUCCESS) {
        free(a.data);
        set_error(query, result, (int)status, message);
        return NULL;
    }
    set_error(query, MBZ_QUERY_SUCCESS, (int)status, "");
    if (!a.data)
        a.data = mbz_strdup("");
    return a.data;
}

/* For a query that waits (mbz_query_set_retry()): sleeps until its
   request may be sent, unless that is more than its longest wait (and
   then the request is not sent); false, cancelled, if its callback said
   to stop. */
static bool wait_turn(mbz_query *query)
{
    for (;;) {
        long long left = wait_ms(query);
        if (left <= 0 || left > query->max_wait_ms)
            return true;
        if (query->cancel && query->cancel(query->cancel_data)) {
            set_error(query, MBZ_QUERY_CANCELLED, 0, "cancelled");
            return false;
        }
        sleep_ms(left < CANCEL_POLL_MS ? left : CANCEL_POLL_MS);
    }
}

/* GETs @url, as fetch_once(); a query that waits waits for its turn
   first, and after a 429 or 503 sends again, its attempts in all. */
static char *fetch(mbz_query *query, const char *url)
{
    for (int attempt = 1;; attempt++) {
        if (query->attempts > 0 && !wait_turn(query))
            return NULL;
        bool sent;
        char *body = fetch_once(query, url, &sent);
        if (body || query->last_result != MBZ_QUERY_THROTTLED ||
            attempt >= query->attempts)
            return body;
        /* Not sent, as it would have been too long to wait. */
        if (!sent && wait_ms(query) > query->max_wait_ms)
            return NULL;
    }
}

/* Metadata */

static int prop_index(const mbz_class *cls, const char *name)
{
    for (int i = 0; i < cls->n_props; i++)
        if (strcmp(cls->props[i].name, name) == 0)
            return i;
    return -1;
}

/* Which object of the metadata a lookup of each entity fills. */
static const struct {
    const char *entity;
    const char *prop;
} lookups[] = {
    {"artist", "artist"},
    {"release", "release"},
    {"release-group", "releasegroup"},
    {"recording", "recording"},
    {"label", "label"},
    {"work", "work"},
    {"isrc", "isrc"},
    {"collection", "collection"},
};

/* The object @prop of @meta, from all of @json. */
static bool set_object(mbz_node *meta, const char *prop, const cJSON *json)
{
    int i = prop_index(meta->cls, prop);
    mbz_node *child = mbz_node_from_json(meta->cls->props[i].child, json);
    if (!child)
        return false;
    mbz_node_set_child(meta, i, child);
    return true;
}

/* The metadata of an answer to a request of @entity (@id, @resource). */
static mbz_node *metadata_from_json(const char *entity, const char *id,
                                    const char *resource, const cJSON *json)
{
    mbz_node *meta = mbz_node_new(&mbz_class_metadata);
    if (!meta)
        return NULL;
    bool ok =
        mbz_node_set_from_json(meta, prop_index(meta->cls, "created"), json);
    const char *object = NULL;
    bool lookup = id && *id && !(resource && *resource);
    if (lookup && entity && strcmp(entity, "discid") == 0) {
        /* The disc, or a CD stub; or, matched by its TOC alone, a list
           of releases. */
        if (cJSON_GetObjectItemCaseSensitive(json, "offsets") ||
            cJSON_GetObjectItemCaseSensitive(json, "sectors"))
            object = "disc";
        else if (cJSON_GetObjectItemCaseSensitive(json, "tracks"))
            object = "cdstub";
    } else if (lookup && entity) {
        for (size_t i = 0; i < sizeof(lookups) / sizeof(lookups[0]); i++)
            if (strcmp(lookups[i].entity, entity) == 0)
                object = lookups[i].prop;
    }
    if (object) {
        ok = ok && set_object(meta, object, json);
    } else {
        /* A search's or browse's lists. */
        for (int i = 0; ok && i < meta->cls->n_props; i++)
            if (meta->cls->props[i].kind == MBZ_LIST)
                ok = mbz_node_set_from_json(meta, i, json);
    }
    if (!ok) {
        mbz_node_free(meta);
        return NULL;
    }
    return meta;
}

/* For the tests: the metadata of answer @text, as a query would make it. */
mbz_metadata *mbz_metadata_parse(const char *entity, const char *id,
                                 const char *resource, const char *text)
{
    if (!text)
        return NULL;
    cJSON *json = cJSON_Parse(text);
    if (!cJSON_IsObject(json)) {
        cJSON_Delete(json);
        return NULL;
    }
    mbz_node *meta = metadata_from_json(entity, id, resource, json);
    cJSON_Delete(json);
    return (mbz_metadata *)meta;
}

mbz_metadata *mbz_query_query(mbz_query *query, const char *entity,
                              const char *id, const char *resource,
                              int num_params, const char *const *names,
                              const char *const *values)
{
    if (!query)
        return NULL;
    char *url =
        request_url(query, entity, id, resource, num_params, names, values);
    if (!url) {
        set_error(query, MBZ_QUERY_FETCH_ERROR, 0, "out of memory");
        return NULL;
    }
    char *body = fetch(query, url);
    free(url);
    if (!body)
        return NULL;
    cJSON *json = cJSON_Parse(body);
    free(body);
    if (!cJSON_IsObject(json)) {
        cJSON_Delete(json);
        set_error(query, MBZ_QUERY_FETCH_ERROR, query->last_http_code,
                  "the answer is not JSON");
        return NULL;
    }
    mbz_node *meta = metadata_from_json(entity, id, resource, json);
    cJSON_Delete(json);
    if (!meta)
        set_error(query, MBZ_QUERY_FETCH_ERROR, query->last_http_code,
                  "out of memory");
    return (mbz_metadata *)meta;
}

mbz_release_list *mbz_query_lookup_discid(mbz_query *query, const char *discid)
{
    mbz_metadata *meta =
        mbz_query_query(query, "discid", discid, NULL, 0, NULL, NULL);
    if (!meta)
        return NULL;
    const mbz_disc *disc = mbz_metadata_get_disc(meta);
    const mbz_release_list *releases =
        disc ? mbz_disc_get_releaselist(disc) : NULL;
    mbz_release_list *list =
        releases ? mbz_release_list_clone(releases)
                 : (mbz_release_list *)mbz_node_new(&mbz_class_release_list);
    mbz_metadata_delete(meta);
    if (!list)
        set_error(query, MBZ_QUERY_FETCH_ERROR, 0, "out of memory");
    return list;
}

mbz_release *mbz_query_lookup_release(mbz_query *query, const char *release)
{
    const char *names[] = {"inc"};
    const char *values[] = {"artists labels recordings release-groups "
                            "url-rels discids artist-credits"};
    mbz_metadata *meta =
        mbz_query_query(query, "release", release, NULL, 1, names, values);
    if (!meta)
        return NULL;
    const mbz_release *r = mbz_metadata_get_release(meta);
    mbz_release *copy = r ? mbz_release_clone(r)
                          : (mbz_release *)mbz_node_new(&mbz_class_release);
    mbz_metadata_delete(meta);
    if (!copy)
        set_error(query, MBZ_QUERY_FETCH_ERROR, 0, "out of memory");
    return copy;
}

/* The query itself */

/* @user_agent as MusicBrainz asks for it, name/version: a "name-version"
   has its last '-' made '/', unless it has a '/' already. Then
   libmusicbz's own. */
static char *user_agent(const char *ua)
{
    buf b = {0};
    if (ua && *ua) {
        size_t start = b.len;
        adds(&b, ua);
        if (!b.failed && !strchr(b.s + start, '/')) {
            char *dash = strrchr(b.s + start, '-');
            if (dash)
                *dash = '/';
        }
        adds(&b, " ");
    }
    adds(&b, "libmusicbz/v" MBZ_VERSION_STRING);
    if (b.failed) {
        free(b.s);
        return NULL;
    }
    return b.s;
}

/* @n bytes of @s, as a string of its own. */
static char *copy_part(const char *s, size_t n)
{
    char *copy = malloc(n + 1);
    if (copy) {
        memcpy(copy, s, n);
        copy[n] = '\0';
    }
    return copy;
}

/* The query's host, port, scheme and path, from @server, a host name or
   a URL; false if it is a URL libmusicbz cannot use (or without memory).
 */
static bool set_server(mbz_query *query, const char *server, int port)
{
    const char *rest = server ? strstr(server, "://") : NULL;
    if (!rest) {
        query->server = mbz_strdup(server ? server : "musicbrainz.org");
        query->port = port ? port : 80;
        query->https = query->port == 443;
        query->path = mbz_strdup("");
        return query->server && query->path;
    }
    size_t scheme = (size_t)(rest - server);
    if (scheme == 5 && mbz_ascii_ncasecmp(server, "https", 5) == 0)
        query->https = true;
    else if (scheme != 4 || mbz_ascii_ncasecmp(server, "http", 4) != 0)
        return false;
    rest += 3;
    /* The host, an IPv6 address in its brackets; then a port, if any. */
    size_t host = strcspn(rest, "/?#");
    const char *end = rest + host;
    const char *colon = NULL;
    for (const char *c = rest; c < end; c++)
        if (*c == ']')
            colon = NULL;
        else if (*c == ':')
            colon = c;
    query->port = query->https ? 443 : 80;
    if (colon) {
        long n = 0;
        if (colon + 1 == end)
            return false;
        for (const char *c = colon + 1; c < end; c++) {
            if (*c < '0' || *c > '9' || n > 65535)
                return false;
            n = n * 10 + (*c - '0');
        }
        if (n < 1 || n > 65535)
            return false;
        query->port = (int)n;
        host = (size_t)(colon - rest);
    }
    if (host == 0 || memchr(rest, '@', host) || *end == '?' || *end == '#')
        return false;
    if (*rest == '[' ? rest[host - 1] != ']' : memchr(rest, ':', host) != NULL)
        return false;
    /* The path, without its last '/'s. */
    size_t path = strlen(end);
    while (path > 0 && end[path - 1] == '/')
        path--;
    if (memchr(end, '?', path) || memchr(end, '#', path))
        return false;
    query->server = copy_part(rest, host);
    query->path = copy_part(end, path);
    return query->server && query->path;
}

mbz_query *mbz_query_new(const char *ua, const char *server, int port)
{
    if (curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
        return NULL;
    mbz_query *query = calloc(1, sizeof(*query));
    if (query) {
        query->user_agent = user_agent(ua);
        query->interval_ms = -1;
        query->last_error = mbz_strdup("");
    }
    if (!query || !query->user_agent || !set_server(query, server, port) ||
        !query->last_error) {
        mbz_query_delete(query);
        if (!query)
            curl_global_cleanup();
        return NULL;
    }
    return query;
}

void mbz_query_delete(mbz_query *query)
{
    if (!query)
        return;
    free(query->user_agent);
    free(query->server);
    free(query->path);
    free(query->user_name);
    free(query->password);
    free(query->proxy_host);
    free(query->proxy_user_name);
    free(query->proxy_password);
    free(query->last_error);
    free(query);
    curl_global_cleanup();
}

/* A copy of @s into *@to, false without memory (@s NULL is NULL). */
static bool copy_into(char **to, const char *s)
{
    *to = s ? mbz_strdup(s) : NULL;
    return !s || *to;
}

mbz_query *mbz_query_clone(const mbz_query *query)
{
    if (!query || curl_global_init(CURL_GLOBAL_DEFAULT) != CURLE_OK)
        return NULL;
    mbz_query *copy = calloc(1, sizeof(*copy));
    if (!copy) {
        curl_global_cleanup();
        return NULL;
    }
    copy->port = query->port;
    copy->https = query->https;
    copy->proxy_port = query->proxy_port;
    copy->interval_ms = query->interval_ms;
    copy->attempts = query->attempts;
    copy->max_wait_ms = query->max_wait_ms;
    copy->cancel = query->cancel;
    copy->cancel_data = query->cancel_data;
    copy->last_result = query->last_result;
    copy->last_http_code = query->last_http_code;
    if (!copy_into(&copy->user_agent, query->user_agent) ||
        !copy_into(&copy->server, query->server) ||
        !copy_into(&copy->path, query->path) ||
        !copy_into(&copy->user_name, query->user_name) ||
        !copy_into(&copy->password, query->password) ||
        !copy_into(&copy->proxy_host, query->proxy_host) ||
        !copy_into(&copy->proxy_user_name, query->proxy_user_name) ||
        !copy_into(&copy->proxy_password, query->proxy_password) ||
        !copy_into(&copy->last_error, query->last_error)) {
        mbz_query_delete(copy);
        return NULL;
    }
    return copy;
}

/* A setting: @value copied, NULL or "" for none. */
static void set_string(char **to, const char *value)
{
    free(*to);
    *to = value && *value ? mbz_strdup(value) : NULL;
}

void mbz_query_set_username(mbz_query *query, const char *s)
{
    if (query)
        set_string(&query->user_name, s);
}

void mbz_query_set_password(mbz_query *query, const char *s)
{
    if (query)
        set_string(&query->password, s);
}

void mbz_query_set_proxyhost(mbz_query *query, const char *s)
{
    if (query)
        set_string(&query->proxy_host, s);
}

void mbz_query_set_proxyport(mbz_query *query, int port)
{
    if (query)
        query->proxy_port = port;
}

void mbz_query_set_proxyusername(mbz_query *query, const char *s)
{
    if (query)
        set_string(&query->proxy_user_name, s);
}

void mbz_query_set_proxypassword(mbz_query *query, const char *s)
{
    if (query)
        set_string(&query->proxy_password, s);
}

void mbz_query_set_interval(mbz_query *query, int interval_ms)
{
    if (query)
        query->interval_ms = interval_ms < 0 ? -1 : interval_ms;
}

void mbz_query_set_retry(mbz_query *query, int attempts, long long max_wait_ms,
                         mbz_cancel_callback cancel, void *data)
{
    if (!query)
        return;
    query->attempts = attempts > 0 ? attempts : 0;
    query->max_wait_ms = max_wait_ms > 0 ? max_wait_ms : 0;
    query->cancel = cancel;
    query->cancel_data = data;
}

mbz_query_result mbz_query_get_lastresult(const mbz_query *query)
{
    return query ? query->last_result : MBZ_QUERY_SUCCESS;
}

int mbz_query_get_lasthttpcode(const mbz_query *query)
{
    return query ? query->last_http_code : 0;
}

int mbz_query_get_lasterrormessage(const mbz_query *query, char *str, int len)
{
    return mbz_copy_str(query ? query->last_error : NULL, str, len);
}

int mbz_query_get_version(const mbz_query *query, char *str, int len)
{
    (void)query;
    return mbz_copy_str("libmusicbz-v" MBZ_VERSION_STRING, str, len);
}
